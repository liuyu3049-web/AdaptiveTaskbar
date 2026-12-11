#include "taskbar_tap_site.h"

#include <cwchar>
#include <functional>
#include <new>
#include <string>

namespace adaptive_taskbar {

using namespace xaml_abi;

namespace {

enum AccentState : int {
    ACCENT_DISABLED = 0,
    ACCENT_ENABLE_GRADIENT = 1,
    ACCENT_ENABLE_TRANSPARENTGRADIENT = 2,
    ACCENT_ENABLE_BLURBEHIND = 3,
    ACCENT_ENABLE_ACRYLICBLURBEHIND = 4,
};

struct AccentPolicy {
    int AccentState;
    int AccentFlags;
    uint32_t GradientColor;
    int AnimationId;
};

struct WindowCompositionAttribData {
    int Attrib;
    void* pvData;
    size_t cbData;
};

using SetWindowCompositionAttributeFn = BOOL(WINAPI*)(HWND, WindowCompositionAttribData*);

struct RoInitGuard {
    bool initialized = false;
    RoInitGuard() noexcept {
        HRESULT hr = RoInitialize(RO_INIT_MULTITHREADED);
        initialized = SUCCEEDED(hr);
    }
    ~RoInitGuard() noexcept {
        if (initialized) {
            RoUninitialize();
        }
    }
};

uint32_t ArgbToAbgr(uint32_t argb) noexcept {
    uint32_t a = (argb >> 24) & 0xFFu;
    uint32_t r = (argb >> 16) & 0xFFu;
    uint32_t g = (argb >> 8) & 0xFFu;
    uint32_t b = argb & 0xFFu;
    return (a << 24) | (b << 16) | (g << 8) | r;
}

bool EndsWith(const wchar_t* str, const wchar_t* suffix) noexcept {
    if (!str || !suffix) return false;
    size_t len = std::wcslen(str);
    size_t slen = std::wcslen(suffix);
    if (slen > len) return false;
    return std::wcscmp(str + (len - slen), suffix) == 0;
}

bool Contains(const wchar_t* str, const wchar_t* needle) noexcept {
    if (!str || !needle) return false;
    return std::wcsstr(str, needle) != nullptr;
}

// Agile WinRT callback that owns a reference to TaskbarTapSite via RAII so refcounts
// can never leak even if CoreDispatcher drops queued callbacks during teardown.
class LambdaDispatchedHandler final : public IDispatchedHandler {
public:
    LambdaDispatchedHandler(TaskbarTapSite* owner, std::function<void()> fn) noexcept
        : owner_(owner), fn_(std::move(fn)) {
        if (owner_) {
            owner_->AddRef();
        }
    }

    ~LambdaDispatchedHandler() noexcept {
        if (owner_) {
            owner_->Release();
            owner_ = nullptr;
        }
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppvObject) override {
        if (!ppvObject) return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_IDispatchedHandler || riid == IID_IAgileObject) {
            *ppvObject = static_cast<IDispatchedHandler*>(this);
            AddRef();
            return S_OK;
        }
        *ppvObject = nullptr;
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override {
        return static_cast<ULONG>(++ref_count_);
    }

    ULONG STDMETHODCALLTYPE Release() override {
        ULONG c = static_cast<ULONG>(--ref_count_);
        if (c == 0) delete this;
        return c;
    }

    HRESULT STDMETHODCALLTYPE Invoke(void) override {
        try {
            if (fn_) fn_();
        } catch (...) {
        }
        return S_OK;
    }

private:
    std::atomic<long> ref_count_{1};
    TaskbarTapSite* owner_ = nullptr;
    std::function<void()> fn_;
};

std::wstring GetElementName(IInspectable* insp) noexcept {
    if (!insp) return {};
    ComPtr<IFrameworkElement> fe;
    if (FAILED(insp->QueryInterface(IID_IFrameworkElement, fe.PutVoid())) || !fe) {
        return {};
    }
    HSTRING hname = nullptr;
    if (FAILED(fe->get_Name(&hname)) || !hname) {
        return {};
    }
    UINT32 len = 0;
    const wchar_t* raw = WindowsGetStringRawBuffer(hname, &len);
    std::wstring result = raw ? std::wstring(raw, len) : std::wstring();
    WindowsDeleteString(hname);
    return result;
}

std::wstring GetRuntimeClassNameStr(IInspectable* insp) noexcept {
    if (!insp) return {};
    HSTRING hcls = nullptr;
    if (FAILED(insp->GetRuntimeClassName(&hcls)) || !hcls) {
        return {};
    }
    UINT32 len = 0;
    const wchar_t* raw = WindowsGetStringRawBuffer(hcls, &len);
    std::wstring result = raw ? std::wstring(raw, len) : std::wstring();
    WindowsDeleteString(hcls);
    return result;
}

} // namespace

TaskbarTapSite::TaskbarTapSite() noexcept {
    ++g_dllRefCount;
}

TaskbarTapSite::~TaskbarTapSite() noexcept {
    StopPipeClient();
    --g_dllRefCount;
}

HRESULT STDMETHODCALLTYPE TaskbarTapSite::QueryInterface(REFIID riid, void** ppvObject) {
    if (!ppvObject) return E_POINTER;
    if (riid == IID_IUnknown || riid == IID_IObjectWithSite) {
        *ppvObject = static_cast<IObjectWithSite*>(this);
        AddRef();
        return S_OK;
    }
    if (riid == IID_IVisualTreeServiceCallback || riid == IID_IVisualTreeServiceCallback2) {
        *ppvObject = static_cast<IVisualTreeServiceCallback2*>(this);
        AddRef();
        return S_OK;
    }
    *ppvObject = nullptr;
    return E_NOINTERFACE;
}

ULONG STDMETHODCALLTYPE TaskbarTapSite::AddRef() {
    return static_cast<ULONG>(++ref_count_);
}

ULONG STDMETHODCALLTYPE TaskbarTapSite::Release() {
    ULONG c = static_cast<ULONG>(--ref_count_);
    if (c == 0) {
        delete this;
    }
    return c;
}

HRESULT STDMETHODCALLTYPE TaskbarTapSite::SetSite(IUnknown* pUnkSite) {
    try {
        if (!pUnkSite) {
            StopPipeClient();

            // Extract COM references under lock, then call Unadvise outside lock to avoid deadlock
            ComPtr<IVisualTreeService> vts;
            std::vector<std::pair<HWND, ComPtr<ICoreDispatcher>>> toRestore;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                vts = std::move(visual_tree_service_);
                for (auto& [hwnd, tb] : taskbars_) {
                    toRestore.emplace_back(hwnd, tb.dispatcher);
                }
            }

            if (vts) {
                vts->UnadviseVisualTreeChange(this);
            }

            // Dispatch restore onto each taskbar's owning UI thread (never off-thread)
            for (auto& [hwnd, dispatcher] : toRestore) {
                if (!dispatcher) continue;
                boolean hasAccess = FALSE;
                if (SUCCEEDED(dispatcher->get_HasThreadAccess(&hasAccess)) && hasAccess) {
                    RestoreHwndOnUiThread(hwnd);
                } else {
                    HANDLE doneEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
                    ComPtr<IDispatchedHandler> handler;
                    handler.Attach(new (std::nothrow) LambdaDispatchedHandler(this, [this, hwnd, doneEvent]() {
                        RestoreHwndOnUiThread(hwnd);
                        if (doneEvent) SetEvent(doneEvent);
                    }));
                    if (handler) {
                        ComPtr<IInspectable> asyncAction;
                        if (SUCCEEDED(dispatcher->RunAsync(CoreDispatcherPriority::High, handler.Get(), asyncAction.Put()))) {
                            if (doneEvent) WaitForSingleObject(doneEvent, 500);
                        }
                    }
                    if (doneEvent) CloseHandle(doneEvent);
                }
            }

            std::lock_guard<std::mutex> lock(mutex_);
            taskbars_.clear();
            tracked_xaml_sources_.clear();
            source_content_to_hwnd_.clear();
            source_handle_to_content_id_.clear();
            pending_frame_handles_.clear();
            last_commands_.clear();
            has_broadcast_command_ = false;
            diagnostics_.Reset();
            site_.Reset();
            return S_OK;
        }

        ComPtr<IXamlDiagnostics> diag;
        ComPtr<IVisualTreeService> vts;
        if (FAILED(pUnkSite->QueryInterface(IID_IXamlDiagnostics, diag.PutVoid())) || !diag) {
            return E_NOINTERFACE;
        }
        if (FAILED(pUnkSite->QueryInterface(IID_IVisualTreeService, vts.PutVoid())) || !vts) {
            return E_NOINTERFACE;
        }

        {
            std::lock_guard<std::mutex> lock(mutex_);
            pUnkSite->AddRef();
            site_.Attach(pUnkSite);
            diagnostics_ = diag;
            visual_tree_service_ = vts;
        }

        HRESULT hr = vts->AdviseVisualTreeChange(this);
        StartPipeClient();
        return SUCCEEDED(hr) ? S_OK : hr;
    } catch (...) {
        return E_FAIL;
    }
}

HRESULT STDMETHODCALLTYPE TaskbarTapSite::GetSite(REFIID riid, void** ppvSite) {
    if (!ppvSite) return E_POINTER;
    ComPtr<IUnknown> site;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        site = site_;
    }
    if (!site) {
        *ppvSite = nullptr;
        return E_FAIL;
    }
    return site->QueryInterface(riid, ppvSite);
}

HRESULT STDMETHODCALLTYPE TaskbarTapSite::OnVisualTreeChange(
    ParentChildRelation /*relation*/,
    VisualElement element,
    VisualMutationType mutationType) {
    try {
        if (mutationType == VisualMutationType::Add) {
            if (element.Type) {
                if (EndsWith(element.Type, L"DesktopWindowXamlSource")) {
                    HandleDesktopWindowXamlSourceAdded(element.Handle);
                } else if (EndsWith(element.Type, L"TaskbarFrame")) {
                    HandleTaskbarFrameAdded(element.Handle);
                } else if (Contains(element.Type, L"SystemTrayFrame")) {
                    HandleLazyChildAdded(element.Handle, element.Name, true);
                } else if (Contains(element.Type, L"AdaptiveTextBlock")) {
                    HandleLazyChildAdded(element.Handle, element.Name, true);
                }
            }
            if (element.Name && (std::wcscmp(element.Name, L"BackgroundFill") == 0 ||
                                 std::wcscmp(element.Name, L"BackgroundStroke") == 0 ||
                                 Contains(element.Name, L"Language") ||
                                 Contains(element.Name, L"Input"))) {
                HandleLazyChildAdded(element.Handle, element.Name, false);
            }
            bool hasPending = false;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                hasPending = !pending_frame_handles_.empty();
            }
            if (hasPending) {
                TryResolvePendingFrames();
            }
        } else if (mutationType == VisualMutationType::Remove) {
            HandleElementRemoved(element.Handle);
        }
    } catch (...) {
    }
    return S_OK;
}

HRESULT STDMETHODCALLTYPE TaskbarTapSite::OnElementStateChanged(
    InstanceHandle /*element*/,
    VisualElementState /*elementState*/,
    LPCWSTR /*context*/) {
    return S_OK;
}

void TaskbarTapSite::StartPipeClient() noexcept {
    try {
        StopPipeClient();
        stop_pipe_.store(false);
        AddRef();
        pipe_thread_ = std::thread([this]() {
            PipeClientLoop();
            Release();
        });
    } catch (...) {
    }
}

void TaskbarTapSite::StopPipeClient() noexcept {
    stop_pipe_.store(true);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (pipe_handle_ != INVALID_HANDLE_VALUE) {
            CancelIoEx(pipe_handle_, nullptr);
            CloseHandle(pipe_handle_);
            pipe_handle_ = INVALID_HANDLE_VALUE;
        }
    }
    if (pipe_thread_.joinable()) {
        if (pipe_thread_.get_id() != std::this_thread::get_id()) {
            pipe_thread_.join();
        } else {
            pipe_thread_.detach();
        }
    }
}

void TaskbarTapSite::PipeClientLoop() noexcept {
    RoInitGuard roInit;

    DWORD sessionId = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &sessionId);
    std::wstring pipeName = L"\\\\.\\pipe\\AdaptiveTaskbar_" + std::to_wstring(sessionId);

    while (!stop_pipe_.load()) {
        HANDLE hPipe = CreateFileW(
            pipeName.c_str(),
            GENERIC_READ,
            0,
            nullptr,
            OPEN_EXISTING,
            0,
            nullptr);

        if (hPipe == INVALID_HANDLE_VALUE) {
            Sleep(300);
            continue;
        }

        {
            std::lock_guard<std::mutex> lock(mutex_);
            pipe_handle_ = hPipe;
        }

        TapCommandFrame frame{};
        uint8_t* raw = reinterpret_cast<uint8_t*>(&frame);

        while (!stop_pipe_.load()) {
            DWORD totalRead = 0;
            bool ok = true;
            while (totalRead < sizeof(TapCommandFrame)) {
                DWORD chunk = 0;
                if (!ReadFile(hPipe, raw + totalRead, static_cast<DWORD>(sizeof(TapCommandFrame) - totalRead), &chunk, nullptr) || chunk == 0) {
                    ok = false;
                    break;
                }
                totalRead += chunk;
            }
            if (!ok) {
                break;
            }

            if (ValidateFrame(frame)) {
                DispatchCommand(frame);
            }
        }

        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (pipe_handle_ == hPipe) {
                CloseHandle(pipe_handle_);
                pipe_handle_ = INVALID_HANDLE_VALUE;
            }
        }

        // Auto-restore taskbar if C# controller disconnected or exited unexpectedly
        TapCommandFrame restore{};
        restore.magic = kTapProtocolMagic;
        restore.version = kTapProtocolVersion;
        restore.command_type = static_cast<uint8_t>(TapCommandType::RestoreAll);
        DispatchCommand(restore);

        if (!stop_pipe_.load()) {
            Sleep(500);
        }
    }
}

void TaskbarTapSite::DispatchCommand(const TapCommandFrame& frame) noexcept {
    try {
        std::vector<std::pair<HWND, ComPtr<ICoreDispatcher>>> targets;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (frame.command_type == static_cast<uint8_t>(TapCommandType::SetTaskbarStyle)) {
                if (frame.target_hwnd == 0) {
                    has_broadcast_command_ = true;
                    last_broadcast_command_ = frame;
                } else {
                    last_commands_[reinterpret_cast<HWND>(static_cast<uintptr_t>(frame.target_hwnd))] = frame;
                }
            } else if (frame.command_type == static_cast<uint8_t>(TapCommandType::RestoreAll)) {
                has_broadcast_command_ = false;
                last_commands_.clear();
            }

            HWND filterHwnd = reinterpret_cast<HWND>(static_cast<uintptr_t>(frame.target_hwnd));
            for (auto& [hwnd, tb] : taskbars_) {
                if (tb.dispatcher && (filterHwnd == nullptr || hwnd == filterHwnd)) {
                    targets.emplace_back(hwnd, tb.dispatcher);
                }
            }
        }

        for (auto& [hwnd, dispatcher] : targets) {
            ComPtr<IDispatchedHandler> handler;
            handler.Attach(new (std::nothrow) LambdaDispatchedHandler(this, [this, hwnd, frame]() {
                if (frame.command_type == static_cast<uint8_t>(TapCommandType::RestoreAll)) {
                    RestoreHwndOnUiThread(hwnd);
                } else if (frame.command_type == static_cast<uint8_t>(TapCommandType::SetTaskbarStyle)) {
                    ApplyCommandToHwndOnUiThread(hwnd, frame);
                }
            }));
            if (!handler) continue;

            ComPtr<IInspectable> asyncAction;
            dispatcher->RunAsync(CoreDispatcherPriority::Normal, handler.Get(), asyncAction.Put());
        }
    } catch (...) {
    }
}

void TaskbarTapSite::ApplyCommandToHwndOnUiThread(HWND hwnd, const TapCommandFrame& frame) noexcept {
    try {
        TrackedTaskbar snapshot;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = taskbars_.find(hwnd);
            if (it == taskbars_.end()) return;
            snapshot = it->second;
        }

        // Execute all XAML COM operations outside mutex_ to prevent reentrant deadlock
        ApplyStyleToTaskbar(snapshot, frame);

        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = taskbars_.find(hwnd);
            if (it != taskbars_.end() && it->second.frame_handle == snapshot.frame_handle) {
                it->second = std::move(snapshot);
            }
        }
    } catch (...) {
    }
}

void TaskbarTapSite::RestoreHwndOnUiThread(HWND hwnd) noexcept {
    try {
        TrackedTaskbar snapshot;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = taskbars_.find(hwnd);
            if (it == taskbars_.end()) return;
            snapshot = it->second;
        }

        RestoreSingleTaskbar(snapshot);
    } catch (...) {
    }
}

void TaskbarTapSite::RestoreSingleTaskbar(TrackedTaskbar& tb) noexcept {
    try {
        if (tb.bg_fill_shape && tb.saved_fill_original && tb.original_fill_brush) {
            tb.bg_fill_shape->put_Fill(tb.original_fill_brush.Get());
        }
        if (tb.bg_fill_ui && tb.saved_fill_original) {
            tb.bg_fill_ui->put_Opacity(tb.original_fill_opacity);
        }
        if (tb.bg_stroke_ui && tb.saved_stroke_original) {
            tb.bg_stroke_ui->put_Opacity(tb.original_stroke_opacity);
        }
        if (tb.frame_fe2) {
            tb.frame_fe2->put_RequestedTheme(tb.saved_frame_theme_original ? tb.original_frame_theme : ElementTheme::Default);
        }
        if (tb.system_tray_fe2) {
            tb.system_tray_fe2->put_RequestedTheme(tb.saved_tray_theme_original ? tb.original_tray_theme : ElementTheme::Default);
        }
        RestoreImeElements(tb);
        if (tb.taskbar_hwnd) {
            ApplyWindowAccent(tb.taskbar_hwnd, TaskbarAppearanceMode::Default, 0);
        }
    } catch (...) {
    }
}

void TaskbarTapSite::ApplyStyleToTaskbar(TrackedTaskbar& tb, const TapCommandFrame& frame) noexcept {
    try {
        if (!tb.bg_fill_ui || !tb.bg_stroke_ui || !tb.system_tray_fe2 || tb.ime_text_blocks.empty()) {
            PopulateTaskbarChildren(tb);
        }
        CaptureOriginalsIfMissing(tb);

        auto mode = static_cast<TaskbarAppearanceMode>(frame.appearance);
        if (mode == TaskbarAppearanceMode::Default) {
            RestoreSingleTaskbar(tb);
            return;
        }

        auto theme = static_cast<ElementTheme>(frame.theme);
        bool hideBorder = (frame.flags & kFlagHideBorder) != 0;

        if (tb.frame_fe2) {
            tb.frame_fe2->put_RequestedTheme(theme);
        }
        if (tb.system_tray_fe2) {
            tb.system_tray_fe2->put_RequestedTheme(theme);
        }
        ApplyThemeToImeElements(tb, theme);

        if (tb.bg_stroke_ui) {
            tb.bg_stroke_ui->put_Opacity(hideBorder ? 0.0 : tb.original_stroke_opacity);
        }

        if (mode == TaskbarAppearanceMode::Solid) {
            WinUIColor c{
                static_cast<uint8_t>((frame.color_argb >> 24) & 0xFFu),
                static_cast<uint8_t>((frame.color_argb >> 16) & 0xFFu),
                static_cast<uint8_t>((frame.color_argb >> 8) & 0xFFu),
                static_cast<uint8_t>(frame.color_argb & 0xFFu)
            };

            if (!tb.reusable_solid_brush) {
                auto factory = GetSolidBrushFactory();
                if (factory) {
                    ComPtr<ISolidColorBrush> brush;
                    if (SUCCEEDED(factory->CreateInstanceWithColor(c, brush.Put())) && brush) {
                        ComPtr<IBrush> brushIface;
                        if (SUCCEEDED(brush->QueryInterface(IID_IBrush, brushIface.PutVoid())) && brushIface) {
                            tb.reusable_solid_brush = std::move(brush);
                            tb.reusable_solid_brush_iface = std::move(brushIface);
                        }
                    }
                }
            } else {
                tb.reusable_solid_brush->put_Color(c);
            }

            if (tb.bg_fill_shape && tb.reusable_solid_brush_iface) {
                tb.bg_fill_shape->put_Fill(tb.reusable_solid_brush_iface.Get());
            }
            if (tb.bg_fill_ui) {
                tb.bg_fill_ui->put_Opacity(1.0);
            }
            if (tb.taskbar_hwnd) {
                ApplyWindowAccent(tb.taskbar_hwnd, TaskbarAppearanceMode::Solid, frame.color_argb);
            }
        } else if (mode == TaskbarAppearanceMode::Acrylic || mode == TaskbarAppearanceMode::Blur) {
            // Use native WinUI HostBackdrop AcrylicBrush instead of legacy Win32 AccentPolicy
            // which renders pitch-black on Windows 11 24H2/26H2 XAML islands.
            uint8_t a = static_cast<uint8_t>((frame.color_argb >> 24) & 0xFFu);
            uint8_t r = static_cast<uint8_t>((frame.color_argb >> 16) & 0xFFu);
            uint8_t g = static_cast<uint8_t>((frame.color_argb >> 8) & 0xFFu);
            uint8_t b = static_cast<uint8_t>(frame.color_argb & 0xFFu);
            WinUIColor tint{255, r, g, b};
            double tintOpacity = static_cast<double>(a) / 255.0;

            if (!tb.reusable_acrylic_brush) {
                auto factory = GetAcrylicBrushFactory();
                if (factory) {
                    ComPtr<IInspectable> inner;
                    ComPtr<IAcrylicBrush> ab;
                    if (SUCCEEDED(factory->CreateInstance(nullptr, inner.Put(), ab.Put())) && ab) {
                        ComPtr<IBrush> brushIface;
                        ComPtr<IXamlCompositionBrushBase> comp;
                        if (SUCCEEDED(ab->QueryInterface(IID_IBrush, brushIface.PutVoid())) && brushIface) {
                            ab->QueryInterface(IID_IXamlCompositionBrushBase, comp.PutVoid());
                            tb.reusable_acrylic_brush = std::move(ab);
                            tb.reusable_acrylic_brush_iface = std::move(brushIface);
                            tb.reusable_acrylic_comp = std::move(comp);
                        }
                    }
                }
            }

            if (tb.reusable_acrylic_brush && tb.bg_fill_shape && tb.reusable_acrylic_brush_iface) {
                tb.reusable_acrylic_brush->put_BackgroundSource(AcrylicBackgroundSource::HostBackdrop);
                tb.reusable_acrylic_brush->put_AlwaysUseFallback(FALSE);
                tb.reusable_acrylic_brush->put_TintColor(tint);
                tb.reusable_acrylic_brush->put_TintOpacity(tintOpacity);
                if (tb.reusable_acrylic_comp) {
                    tb.reusable_acrylic_comp->put_FallbackColor(tint);
                }
                tb.bg_fill_shape->put_Fill(tb.reusable_acrylic_brush_iface.Get());
                if (tb.bg_fill_ui) {
                    tb.bg_fill_ui->put_Opacity(1.0);
                }
                if (tb.taskbar_hwnd) {
                    // Use ACCENT_DISABLED so WinUI HostBackdrop AcrylicBrush composites real wallpaper blur
                    ApplyWindowAccent(tb.taskbar_hwnd, TaskbarAppearanceMode::Default, 0);
                }
            } else {
                // Fallback if AcrylicBrush activation fails
                if (tb.bg_fill_ui) {
                    tb.bg_fill_ui->put_Opacity(0.0);
                }
                if (tb.taskbar_hwnd) {
                    // Use ACCENT_DISABLED so WinUI HostBackdrop AcrylicBrush composites real wallpaper blur
                    ApplyWindowAccent(tb.taskbar_hwnd, TaskbarAppearanceMode::Default, 0);
                }
            }
        } else {
            // Clear mode: hide XAML BackgroundFill and set transparent Win32 host layer
            if (tb.bg_fill_ui) {
                tb.bg_fill_ui->put_Opacity(0.0);
            }
            if (tb.taskbar_hwnd) {
                ApplyWindowAccent(tb.taskbar_hwnd, TaskbarAppearanceMode::Clear, 0);
            }
        }
    } catch (...) {
    }
}

void TaskbarTapSite::HandleDesktopWindowXamlSourceAdded(InstanceHandle handle) noexcept {
    ComPtr<IXamlDiagnostics> diag;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        diag = diagnostics_;
    }
    if (!diag) return;

    ComPtr<IInspectable> insp;
    if (FAILED(diag->GetIInspectableFromHandle(handle, insp.Put())) || !insp) return;

    ComPtr<IDesktopWindowXamlSourceNative> nativeSrc;
    if (FAILED(insp->QueryInterface(IID_IDesktopWindowXamlSourceNative, nativeSrc.PutVoid())) || !nativeSrc) return;

    HWND islandHwnd = nullptr;
    if (FAILED(nativeSrc->get_WindowHandle(&islandHwnd)) || !islandHwnd) return;

    HWND rootHwnd = GetAncestor(islandHwnd, GA_ROOT);
    if (!IsTaskbarWindowClass(rootHwnd)) return;

    ComPtr<IDesktopWindowXamlSource> xamlSrc;
    if (FAILED(insp->QueryInterface(IID_IDesktopWindowXamlSource, xamlSrc.PutVoid())) || !xamlSrc) return;

    // Always record the DesktopWindowXamlSource even if .Content is still null at Windows boot;
    // Content is frequently assigned right after the source enters the visual tree.
    {
        std::lock_guard<std::mutex> lock(mutex_);
        bool exists = false;
        for (auto& existing : tracked_xaml_sources_) {
            if (existing.handle == handle) {
                existing.taskbar_hwnd = rootHwnd;
                existing.source = xamlSrc;
                exists = true;
                break;
            }
        }
        if (!exists) {
            tracked_xaml_sources_.push_back(TrackedXamlSource{handle, rootHwnd, xamlSrc});
        }
    }

    RefreshXamlSourceContentMap();
    TryResolvePendingFrames();
}

void TaskbarTapSite::RefreshXamlSourceContentMap() noexcept {
    std::vector<TrackedXamlSource> sources;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        sources = tracked_xaml_sources_;
    }

    for (auto& s : sources) {
        if (!s.source || !s.taskbar_hwnd) continue;
        ComPtr<IUIElement> content;
        if (SUCCEEDED(s.source->get_Content(content.Put())) && content) {
            void* contentId = GetComIdentity(content.Get());
            if (contentId) {
                std::lock_guard<std::mutex> lock(mutex_);
                source_content_to_hwnd_[contentId] = s.taskbar_hwnd;
                source_handle_to_content_id_[s.handle] = contentId;
            }
        }
    }
}

void TaskbarTapSite::HandleTaskbarFrameAdded(InstanceHandle handle) noexcept {
    ComPtr<IXamlDiagnostics> diag;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        diag = diagnostics_;
    }
    if (!diag) return;

    ComPtr<IInspectable> insp;
    if (FAILED(diag->GetIInspectableFromHandle(handle, insp.Put())) || !insp) return;

    HWND taskbarHwnd = FindTaskbarHwndForElement(insp.Get());
    if (!taskbarHwnd) {
        std::lock_guard<std::mutex> lock(mutex_);
        pending_frame_handles_.push_back(handle);
        return;
    }

    TrackedTaskbar tb;
    tb.taskbar_hwnd = taskbarHwnd;
    tb.frame_handle = handle;
    tb.taskbar_frame = insp;
    insp->QueryInterface(IID_IFrameworkElement2, tb.frame_fe2.PutVoid());

    ComPtr<IDependencyObject> depObj;
    if (SUCCEEDED(insp->QueryInterface(IID_IDependencyObject, depObj.PutVoid())) && depObj) {
        depObj->get_Dispatcher(tb.dispatcher.Put());
    }

    PopulateTaskbarChildren(tb);
    CaptureOriginalsIfMissing(tb);

    bool hasCmd = false;
    TapCommandFrame pendingCmd{};
    {
        std::lock_guard<std::mutex> lock(mutex_);
        taskbars_.insert_or_assign(taskbarHwnd, tb);
        auto cmdIt = last_commands_.find(taskbarHwnd);
        if (cmdIt != last_commands_.end()) {
            hasCmd = true;
            pendingCmd = cmdIt->second;
        } else if (has_broadcast_command_) {
            hasCmd = true;
            pendingCmd = last_broadcast_command_;
        }
    }

    if (hasCmd) {
        ApplyCommandToHwndOnUiThread(taskbarHwnd, pendingCmd);
    }
}

void TaskbarTapSite::HandleLazyChildAdded(InstanceHandle handle, const wchar_t* elemName, bool isSystemTray) noexcept {
    ComPtr<IXamlDiagnostics> diag;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        diag = diagnostics_;
    }
    if (!diag) return;

    ComPtr<IInspectable> insp;
    if (FAILED(diag->GetIInspectableFromHandle(handle, insp.Put())) || !insp) return;

    HWND taskbarHwnd = FindTaskbarHwndForElement(insp.Get());
    if (!taskbarHwnd) return;

    TrackedTaskbar snapshot;
    bool found = false;
    bool hasCmd = false;
    TapCommandFrame pendingCmd{};
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = taskbars_.find(taskbarHwnd);
        if (it != taskbars_.end()) {
            snapshot = it->second;
            found = true;
            auto cmdIt = last_commands_.find(taskbarHwnd);
            if (cmdIt != last_commands_.end()) {
                hasCmd = true;
                pendingCmd = cmdIt->second;
            } else if (has_broadcast_command_) {
                hasCmd = true;
                pendingCmd = last_broadcast_command_;
            }
        }
    }
    if (!found) return;

    // Directly attach the newly added element instead of depending solely on DFS
    if (isSystemTray && !(elemName && (Contains(elemName, L"Language") || Contains(elemName, L"Input")))) {
        std::wstring cls = GetRuntimeClassNameStr(insp.Get());
        if (cls.find(L"SystemTrayFrame") != std::wstring::npos) {
            snapshot.system_tray_handle = handle;
            insp->QueryInterface(IID_IFrameworkElement2, snapshot.system_tray_fe2.PutVoid());
            insp->QueryInterface(IID_IDependencyObject, snapshot.system_tray_dep.PutVoid());
        }
        ComPtr<IDependencyObject> depObj;
        if (SUCCEEDED(insp->QueryInterface(IID_IDependencyObject, depObj.PutVoid())) && depObj) {
            CollectImeElementsInSubtree(snapshot, depObj.Get());
        }
    } else if (elemName && std::wcscmp(elemName, L"BackgroundFill") == 0) {
        snapshot.bg_fill_handle = handle;
        insp->QueryInterface(IID_IUIElement, snapshot.bg_fill_ui.PutVoid());
        insp->QueryInterface(IID_IShape, snapshot.bg_fill_shape.PutVoid());
    } else if (elemName && std::wcscmp(elemName, L"BackgroundStroke") == 0) {
        snapshot.bg_stroke_handle = handle;
        insp->QueryInterface(IID_IUIElement, snapshot.bg_stroke_ui.PutVoid());
    } else {
        ComPtr<IDependencyObject> depObj;
        if (SUCCEEDED(insp->QueryInterface(IID_IDependencyObject, depObj.PutVoid())) && depObj) {
            CollectImeElementsInSubtree(snapshot, depObj.Get());
        }
    }

    CaptureOriginalsIfMissing(snapshot);

    if (hasCmd) {
        ApplyStyleToTaskbar(snapshot, pendingCmd);
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = taskbars_.find(taskbarHwnd);
        if (it != taskbars_.end() && it->second.frame_handle == snapshot.frame_handle) {
            it->second = std::move(snapshot);
        }
    }
}

void TaskbarTapSite::HandleElementRemoved(InstanceHandle handle) noexcept {
    std::lock_guard<std::mutex> lock(mutex_);

    for (auto it = tracked_xaml_sources_.begin(); it != tracked_xaml_sources_.end();) {
        if (it->handle == handle) {
            it = tracked_xaml_sources_.erase(it);
        } else {
            ++it;
        }
    }

    auto srcIt = source_handle_to_content_id_.find(handle);
    if (srcIt != source_handle_to_content_id_.end()) {
        source_content_to_hwnd_.erase(srcIt->second);
        source_handle_to_content_id_.erase(srcIt);
    }

    for (auto it = taskbars_.begin(); it != taskbars_.end();) {
        auto& tb = it->second;
        if (tb.frame_handle == handle) {
            it = taskbars_.erase(it);
            continue;
        }
        if (tb.bg_fill_handle == handle) {
            tb.bg_fill_handle = 0;
            tb.bg_fill_ui.Reset();
            tb.bg_fill_shape.Reset();
            tb.saved_fill_original = false;
            tb.original_fill_brush.Reset();
        }
        if (tb.bg_stroke_handle == handle) {
            tb.bg_stroke_handle = 0;
            tb.bg_stroke_ui.Reset();
            tb.saved_stroke_original = false;
        }
        if (tb.system_tray_handle == handle) {
            tb.system_tray_handle = 0;
            tb.system_tray_fe2.Reset();
            tb.system_tray_dep.Reset();
            tb.saved_tray_theme_original = false;
        }
        ++it;
    }
}

void TaskbarTapSite::TryResolvePendingFrames() noexcept {
    std::vector<InstanceHandle> pending;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        pending.swap(pending_frame_handles_);
    }
    for (InstanceHandle h : pending) {
        HandleTaskbarFrameAdded(h);
    }
}

HWND TaskbarTapSite::FindTaskbarHwndForElement(IInspectable* element) noexcept {
    auto vth = GetVisualTreeHelper();
    if (!element || !vth) return nullptr;

    ComPtr<IDependencyObject> cur;
    if (FAILED(element->QueryInterface(IID_IDependencyObject, cur.PutVoid())) || !cur) {
        return nullptr;
    }

    std::vector<void*> ancestorIds;
    ancestorIds.reserve(16);

    // Walk up full ancestor chain (immune to Win11 26H2 Border->ScrollContentPresenter->ScrollViewer wrappers)
    for (int depth = 0; depth < 32 && cur; ++depth) {
        void* id = GetComIdentity(cur.Get());
        ancestorIds.push_back(id);
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = source_content_to_hwnd_.find(id);
            if (it != source_content_to_hwnd_.end()) {
                return it->second;
            }
        }

        ComPtr<IDependencyObject> parent;
        if (FAILED(vth->GetParent(cur.Get(), parent.Put())) || !parent) {
            break;
        }
        cur = std::move(parent);
    }

    // Boot-time fallback: DesktopWindowXamlSource.Content may have just been assigned after source creation
    RefreshXamlSourceContentMap();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (void* id : ancestorIds) {
            auto it = source_content_to_hwnd_.find(id);
            if (it != source_content_to_hwnd_.end()) {
                return it->second;
            }
        }
    }

    return nullptr;
}

void TaskbarTapSite::PopulateTaskbarChildren(TrackedTaskbar& tb) noexcept {
    auto vth = GetVisualTreeHelper();
    if (!tb.taskbar_frame || !vth) return;

    ComPtr<IDependencyObject> root;
    if (FAILED(tb.taskbar_frame->QueryInterface(IID_IDependencyObject, root.PutVoid())) || !root) return;

    std::vector<ComPtr<IDependencyObject>> stack;
    stack.push_back(root);

    int visited = 0;
    while (!stack.empty() && visited < 4096) {
        ComPtr<IDependencyObject> node = std::move(stack.back());
        stack.pop_back();
        ++visited;

        std::wstring name = GetElementName(node.Get());
        if (!tb.bg_fill_ui && name == L"BackgroundFill") {
            node->QueryInterface(IID_IUIElement, tb.bg_fill_ui.PutVoid());
            node->QueryInterface(IID_IShape, tb.bg_fill_shape.PutVoid());
        } else if (!tb.bg_stroke_ui && name == L"BackgroundStroke") {
            node->QueryInterface(IID_IUIElement, tb.bg_stroke_ui.PutVoid());
        } else if (name.find(L"Language") != std::wstring::npos ||
                   name.find(L"InputIndicator") != std::wstring::npos ||
                   name.find(L"Input") != std::wstring::npos ||
                   name.find(L"TextIcon") != std::wstring::npos ||
                   name.find(L"Ime") != std::wstring::npos) {
            CollectImeElementsInSubtree(tb, node.Get());
        } else {
            std::wstring cls = GetRuntimeClassNameStr(node.Get());
            if (cls.find(L"SystemTrayFrame") != std::wstring::npos) {
                if (!tb.system_tray_fe2) {
                    node->QueryInterface(IID_IFrameworkElement2, tb.system_tray_fe2.PutVoid());
                }
                if (!tb.system_tray_dep) {
                    node->QueryInterface(IID_IDependencyObject, tb.system_tray_dep.PutVoid());
                }
                CollectImeElementsInSubtree(tb, node.Get());
            } else if (cls.find(L"AdaptiveTextBlock") != std::wstring::npos ||
                       cls.find(L"TextIconContent") != std::wstring::npos ||
                       cls.find(L"Language") != std::wstring::npos ||
                       cls.find(L"Input") != std::wstring::npos) {
                CollectImeElementsInSubtree(tb, node.Get());
            }
        }

        int32_t count = 0;
        if (SUCCEEDED(vth->GetChildrenCount(node.Get(), &count)) && count > 0) {
            for (int32_t i = 0; i < count; ++i) {
                ComPtr<IDependencyObject> child;
                if (SUCCEEDED(vth->GetChild(node.Get(), i, child.Put())) && child) {
                    stack.push_back(std::move(child));
                }
            }
        }
    }
}

void TaskbarTapSite::CollectImeElementsInSubtree(TrackedTaskbar& tb, IDependencyObject* subtreeRoot) noexcept {
    auto vth = GetVisualTreeHelper();
    if (!subtreeRoot || !vth) return;

    std::vector<ComPtr<IDependencyObject>> stack;
    ComPtr<IDependencyObject> start;
    subtreeRoot->AddRef();
    start.Attach(subtreeRoot);
    stack.push_back(std::move(start));

    bool shouldDump = !tb.dumped_tray_tree && tb.system_tray_dep &&
                      GetComIdentity(subtreeRoot) == GetComIdentity(tb.system_tray_dep.Get());
    std::string dumpLines;

    int visited = 0;
    while (!stack.empty() && visited < 1024) {
        ComPtr<IDependencyObject> node = std::move(stack.back());
        stack.pop_back();
        ++visited;

        void* id = GetComIdentity(node.Get());
        std::wstring cls = GetRuntimeClassNameStr(node.Get());
        std::wstring nm = GetElementName(node.Get());

        if (shouldDump && visited <= 120) {
            auto narrow = [](const std::wstring& w) {
                std::string s;
                s.reserve(w.size());
                for (wchar_t ch : w) s.push_back(ch < 128 ? static_cast<char>(ch) : '?');
                return s;
            };
            dumpLines += narrow(cls) + " #" + narrow(nm) + "\n";
        }

        ComPtr<ITextBlock> textBlock;
        if (SUCCEEDED(node->QueryInterface(IID_ITextBlock, textBlock.PutVoid())) && textBlock) {
            bool exists = false;
            for (const auto& existing : tb.ime_text_blocks) {
                if (existing.identity == id) {
                    exists = true;
                    break;
                }
            }
            if (!exists) {
                TrackedImeTextBlock item;
                item.identity = id;
                item.text_block = textBlock;
                textBlock->get_Foreground(item.original_foreground.Put());
                if (SUCCEEDED(node->QueryInterface(IID_IFrameworkElement2, item.fe2.PutVoid())) && item.fe2) {
                    item.fe2->get_RequestedTheme(&item.original_theme);
                }
                tb.ime_text_blocks.push_back(std::move(item));
            }
        }

        if (cls.find(L"TextIcon") != std::wstring::npos ||
            cls.find(L"Input") != std::wstring::npos ||
            cls.find(L"Language") != std::wstring::npos ||
            cls.find(L"OmniButton") != std::wstring::npos ||
            cls.find(L"AdaptiveTextBlock") != std::wstring::npos ||
            nm.find(L"TextIcon") != std::wstring::npos ||
            nm.find(L"Input") != std::wstring::npos ||
            nm.find(L"Language") != std::wstring::npos) {
            ComPtr<IControl> ctrl;
            if (SUCCEEDED(node->QueryInterface(IID_IControl, ctrl.PutVoid())) && ctrl) {
                bool exists = false;
                for (const auto& existing : tb.ime_controls) {
                    if (existing.identity == id) {
                        exists = true;
                        break;
                    }
                }
                if (!exists) {
                    TrackedImeControl item;
                    item.identity = id;
                    item.control = ctrl;
                    ctrl->get_Foreground(item.original_foreground.Put());
                    tb.ime_controls.push_back(std::move(item));
                }
            }
        }

        ComPtr<IFrameworkElement2> fe2;
        if (SUCCEEDED(node->QueryInterface(IID_IFrameworkElement2, fe2.PutVoid())) && fe2) {
            bool exists = false;
            for (const auto& existing : tb.ime_containers) {
                if (existing.identity == id) {
                    exists = true;
                    break;
                }
            }
            if (!exists) {
                TrackedImeContainer c;
                c.identity = id;
                c.fe2 = fe2;
                fe2->get_RequestedTheme(&c.original_theme);
                tb.ime_containers.push_back(std::move(c));
            }
        }

        int32_t count = 0;
        if (SUCCEEDED(vth->GetChildrenCount(node.Get(), &count)) && count > 0) {
            for (int32_t i = 0; i < count; ++i) {
                ComPtr<IDependencyObject> child;
                if (SUCCEEDED(vth->GetChild(node.Get(), i, child.Put())) && child) {
                    stack.push_back(std::move(child));
                }
            }
        }
    }

    if (shouldDump) {
        tb.dumped_tray_tree = true;
        wchar_t localAppData[MAX_PATH]{};
        if (GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, MAX_PATH) > 0) {
            std::wstring dir = std::wstring(localAppData) + L"\\AdaptiveTaskbar";
            CreateDirectoryW(dir.c_str(), nullptr);
            std::wstring path = dir + L"\\xaml_tray_dump.log";
            HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (h != INVALID_HANDLE_VALUE) {
                DWORD written = 0;
                WriteFile(h, dumpLines.data(), static_cast<DWORD>(dumpLines.size()), &written, nullptr);
                CloseHandle(h);
            }
        }
    }
}

void TaskbarTapSite::ApplyThemeToImeElements(TrackedTaskbar& tb, ElementTheme theme) noexcept {
    if (tb.system_tray_dep) {
        CollectImeElementsInSubtree(tb, tb.system_tray_dep.Get());
    }

    if (theme == ElementTheme::Default) {
        RestoreImeElements(tb);
        return;
    }

    auto factory = GetSolidBrushFactory();
    if (factory) {
        if (!tb.white_text_brush) {
            ComPtr<ISolidColorBrush> b;
            if (SUCCEEDED(factory->CreateInstanceWithColor({255, 255, 255, 255}, b.Put())) && b) {
                b->QueryInterface(IID_IBrush, tb.white_text_brush.PutVoid());
            }
        }
        if (!tb.black_text_brush) {
            ComPtr<ISolidColorBrush> b;
            if (SUCCEEDED(factory->CreateInstanceWithColor({255, 20, 20, 20}, b.Put())) && b) {
                b->QueryInterface(IID_IBrush, tb.black_text_brush.PutVoid());
            }
        }
    }

    IBrush* fg = (theme == ElementTheme::Dark) ? tb.white_text_brush.Get() : tb.black_text_brush.Get();

    for (auto& c : tb.ime_containers) {
        if (c.fe2) {
            c.fe2->put_RequestedTheme(theme);
        }
    }
    for (auto& ctrl : tb.ime_controls) {
        if (ctrl.control && fg) {
            ctrl.control->put_Foreground(fg);
        }
    }
    for (auto& item : tb.ime_text_blocks) {
        if (item.fe2) {
            item.fe2->put_RequestedTheme(theme);
        }
        if (item.text_block && fg) {
            item.text_block->put_Foreground(fg);
        }
    }
}

void TaskbarTapSite::RestoreImeElements(TrackedTaskbar& tb) noexcept {
    for (auto& c : tb.ime_containers) {
        if (c.fe2) {
            c.fe2->put_RequestedTheme(c.original_theme);
        }
    }
    for (auto& ctrl : tb.ime_controls) {
        if (ctrl.control && ctrl.original_foreground) {
            ctrl.control->put_Foreground(ctrl.original_foreground.Get());
        }
    }
    for (auto& item : tb.ime_text_blocks) {
        if (item.fe2) {
            item.fe2->put_RequestedTheme(item.original_theme);
        }
        if (item.text_block && item.original_foreground) {
            item.text_block->put_Foreground(item.original_foreground.Get());
        }
    }
}

void TaskbarTapSite::CaptureOriginalsIfMissing(TrackedTaskbar& tb) noexcept {
    if (!tb.saved_fill_original && (tb.bg_fill_ui || tb.bg_fill_shape)) {
        if (tb.bg_fill_shape) {
            tb.bg_fill_shape->get_Fill(tb.original_fill_brush.Put());
        }
        if (tb.bg_fill_ui) {
            tb.bg_fill_ui->get_Opacity(&tb.original_fill_opacity);
        }
        tb.saved_fill_original = true;
    }
    if (!tb.saved_stroke_original && tb.bg_stroke_ui) {
        tb.bg_stroke_ui->get_Opacity(&tb.original_stroke_opacity);
        tb.saved_stroke_original = true;
    }
    if (!tb.saved_frame_theme_original && tb.frame_fe2) {
        tb.frame_fe2->get_RequestedTheme(&tb.original_frame_theme);
        tb.saved_frame_theme_original = true;
    }
    if (!tb.saved_tray_theme_original && tb.system_tray_fe2) {
        tb.system_tray_fe2->get_RequestedTheme(&tb.original_tray_theme);
        tb.saved_tray_theme_original = true;
    }
}

ComPtr<IVisualTreeHelperStatics> TaskbarTapSite::GetVisualTreeHelper() noexcept {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (vth_statics_) return vth_statics_;
    }

    static constexpr wchar_t kClassName[] = L"Windows.UI.Xaml.Media.VisualTreeHelper";
    HSTRING hstr = nullptr;
    if (FAILED(WindowsCreateString(kClassName, static_cast<UINT32>(std::wcslen(kClassName)), &hstr))) {
        return {};
    }
    ComPtr<IVisualTreeHelperStatics> created;
    HRESULT hr = RoGetActivationFactory(hstr, IID_IVisualTreeHelperStatics, created.PutVoid());
    WindowsDeleteString(hstr);
    if (FAILED(hr) || !created) return {};

    std::lock_guard<std::mutex> lock(mutex_);
    if (!vth_statics_) {
        vth_statics_ = created;
    }
    return vth_statics_;
}

ComPtr<ISolidColorBrushFactory> TaskbarTapSite::GetSolidBrushFactory() noexcept {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (solid_brush_factory_) return solid_brush_factory_;
    }

    static constexpr wchar_t kClassName[] = L"Windows.UI.Xaml.Media.SolidColorBrush";
    HSTRING hstr = nullptr;
    if (FAILED(WindowsCreateString(kClassName, static_cast<UINT32>(std::wcslen(kClassName)), &hstr))) {
        return {};
    }
    ComPtr<ISolidColorBrushFactory> created;
    HRESULT hr = RoGetActivationFactory(hstr, IID_ISolidColorBrushFactory, created.PutVoid());
    WindowsDeleteString(hstr);
    if (FAILED(hr) || !created) return {};

    std::lock_guard<std::mutex> lock(mutex_);
    if (!solid_brush_factory_) {
        solid_brush_factory_ = created;
    }
    return solid_brush_factory_;
}

ComPtr<IAcrylicBrushFactory> TaskbarTapSite::GetAcrylicBrushFactory() noexcept {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (acrylic_brush_factory_) return acrylic_brush_factory_;
    }

    static constexpr wchar_t kClassName[] = L"Windows.UI.Xaml.Media.AcrylicBrush";
    HSTRING hstr = nullptr;
    if (FAILED(WindowsCreateString(kClassName, static_cast<UINT32>(std::wcslen(kClassName)), &hstr))) {
        return {};
    }
    ComPtr<IAcrylicBrushFactory> created;
    HRESULT hr = RoGetActivationFactory(hstr, IID_IAcrylicBrushFactory, created.PutVoid());
    WindowsDeleteString(hstr);
    if (FAILED(hr) || !created) return {};

    std::lock_guard<std::mutex> lock(mutex_);
    if (!acrylic_brush_factory_) {
        acrylic_brush_factory_ = created;
    }
    return acrylic_brush_factory_;
}

void* TaskbarTapSite::GetComIdentity(IUnknown* unk) noexcept {
    if (!unk) return nullptr;
    ComPtr<IUnknown> identity;
    if (FAILED(unk->QueryInterface(IID_IUnknown, identity.PutVoid()))) {
        return unk;
    }
    return identity.Get();
}

bool TaskbarTapSite::IsTaskbarWindowClass(HWND hwnd) noexcept {
    if (!hwnd) return false;
    wchar_t cls[64]{};
    if (GetClassNameW(hwnd, cls, 64) == 0) return false;
    return std::wcscmp(cls, L"Shell_TrayWnd") == 0 ||
           std::wcscmp(cls, L"Shell_SecondaryTrayWnd") == 0;
}

void TaskbarTapSite::ApplyWindowAccent(HWND hwnd, TaskbarAppearanceMode mode, uint32_t colorArgb) noexcept {
    static auto fn = reinterpret_cast<SetWindowCompositionAttributeFn>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetWindowCompositionAttribute"));
    if (!fn || !hwnd) return;

    AccentPolicy policy{};
    switch (mode) {
        case TaskbarAppearanceMode::Clear:
            policy.AccentState = ACCENT_ENABLE_TRANSPARENTGRADIENT;
            policy.AccentFlags = 2;
            policy.GradientColor = 0x00000000u;
            break;
        case TaskbarAppearanceMode::Solid:
            policy.AccentState = ACCENT_ENABLE_GRADIENT;
            policy.AccentFlags = 2;
            policy.GradientColor = ArgbToAbgr(colorArgb);
            break;
        case TaskbarAppearanceMode::Acrylic:
            policy.AccentState = ACCENT_ENABLE_ACRYLICBLURBEHIND;
            policy.AccentFlags = 2;
            policy.GradientColor = ArgbToAbgr(colorArgb);
            break;
        case TaskbarAppearanceMode::Blur:
            policy.AccentState = ACCENT_ENABLE_BLURBEHIND;
            policy.AccentFlags = 2;
            policy.GradientColor = ArgbToAbgr(colorArgb);
            break;
        case TaskbarAppearanceMode::Default:
        default:
            policy.AccentState = ACCENT_DISABLED;
            policy.AccentFlags = 0;
            policy.GradientColor = 0;
            break;
    }

    WindowCompositionAttribData data{};
    data.Attrib = 19; // WCA_ACCENT_POLICY
    data.pvData = &policy;
    data.cbData = sizeof(policy);
    fn(hwnd, &data);
}

} // namespace adaptive_taskbar

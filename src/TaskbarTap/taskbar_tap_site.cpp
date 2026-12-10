#include "taskbar_tap_site.h"

#include <cwchar>
#include <functional>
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

class LambdaDispatchedHandler final : public IDispatchedHandler {
public:
    explicit LambdaDispatchedHandler(std::function<void()> fn) : fn_(std::move(fn)) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppvObject) override {
        if (!ppvObject) return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_IDispatchedHandler) {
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
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (visual_tree_service_) {
                    visual_tree_service_->UnadviseVisualTreeChange(this);
                }
            }
            RestoreAllOnUiThread();
            std::lock_guard<std::mutex> lock(mutex_);
            taskbars_.clear();
            source_content_to_hwnd_.clear();
            pending_frame_handles_.clear();
            visual_tree_service_.Reset();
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
    std::lock_guard<std::mutex> lock(mutex_);
    if (!site_) {
        *ppvSite = nullptr;
        return E_FAIL;
    }
    return site_->QueryInterface(riid, ppvSite);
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
                    HandleLazyChildAdded(element.Handle, true);
                }
            }
            if (element.Name && (std::wcscmp(element.Name, L"BackgroundFill") == 0 ||
                                 std::wcscmp(element.Name, L"BackgroundStroke") == 0)) {
                HandleLazyChildAdded(element.Handle, false);
            }
        } else if (mutationType == VisualMutationType::Remove) {
            std::lock_guard<std::mutex> lock(mutex_);
            for (auto it = taskbars_.begin(); it != taskbars_.end();) {
                if (it->second.frame_handle == element.Handle) {
                    it = taskbars_.erase(it);
                } else {
                    ++it;
                }
            }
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
        stop_pipe_.store(false);
        AddRef(); // Keep TaskbarTapSite alive while pipe thread runs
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
        std::vector<ComPtr<ICoreDispatcher>> dispatchers;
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

            for (auto& [hwnd, tb] : taskbars_) {
                if (tb.dispatcher) {
                    bool dup = false;
                    void* id = GetComIdentity(tb.dispatcher.Get());
                    for (auto& existing : dispatchers) {
                        if (GetComIdentity(existing.Get()) == id) {
                            dup = true;
                            break;
                        }
                    }
                    if (!dup) {
                        dispatchers.push_back(tb.dispatcher);
                    }
                }
            }
        }

        if (dispatchers.empty()) {
            return;
        }

        for (auto& dispatcher : dispatchers) {
            AddRef();
            ComPtr<IDispatchedHandler> handler;
            handler.Attach(new LambdaDispatchedHandler([this, frame]() {
                if (frame.command_type == static_cast<uint8_t>(TapCommandType::RestoreAll)) {
                    RestoreAllOnUiThread();
                } else if (frame.command_type == static_cast<uint8_t>(TapCommandType::SetTaskbarStyle)) {
                    ApplyCommandOnUiThread(frame);
                }
                Release();
            }));

            ComPtr<IInspectable> asyncAction;
            HRESULT hr = dispatcher->RunAsync(CoreDispatcherPriority::Normal, handler.Get(), asyncAction.Put());
            if (FAILED(hr)) {
                Release();
            }
        }
    } catch (...) {
    }
}

void TaskbarTapSite::ApplyCommandOnUiThread(const TapCommandFrame& frame) noexcept {
    try {
        std::lock_guard<std::mutex> lock(mutex_);
        HWND target = reinterpret_cast<HWND>(static_cast<uintptr_t>(frame.target_hwnd));
        for (auto& [hwnd, tb] : taskbars_) {
            if (target == nullptr || hwnd == target) {
                ApplyStyleToTaskbar(tb, frame);
            }
        }
    } catch (...) {
    }
}

void TaskbarTapSite::RestoreAllOnUiThread() noexcept {
    try {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto& [hwnd, tb] : taskbars_) {
            RestoreSingleTaskbar(tb);
        }
    } catch (...) {
    }
}

void TaskbarTapSite::RestoreSingleTaskbar(TrackedTaskbar& tb) noexcept {
    try {
        if (tb.bg_fill_shape && tb.originals_saved && tb.original_fill_brush) {
            tb.bg_fill_shape->put_Fill(tb.original_fill_brush.Get());
        }
        if (tb.bg_fill_ui && tb.originals_saved) {
            tb.bg_fill_ui->put_Opacity(tb.original_fill_opacity);
        }
        if (tb.bg_stroke_ui && tb.originals_saved) {
            tb.bg_stroke_ui->put_Opacity(tb.original_stroke_opacity);
        }
        if (tb.frame_fe2) {
            tb.frame_fe2->put_RequestedTheme(tb.originals_saved ? tb.original_frame_theme : ElementTheme::Default);
        }
        if (tb.system_tray_fe2) {
            tb.system_tray_fe2->put_RequestedTheme(tb.originals_saved ? tb.original_tray_theme : ElementTheme::Default);
        }
        if (tb.taskbar_hwnd) {
            ApplyWindowAccent(tb.taskbar_hwnd, TaskbarAppearanceMode::Default, 0);
        }
    } catch (...) {
    }
}

void TaskbarTapSite::ApplyStyleToTaskbar(TrackedTaskbar& tb, const TapCommandFrame& frame) noexcept {
    try {
        if (!tb.bg_fill_ui || !tb.system_tray_fe2) {
            PopulateTaskbarChildren(tb);
        }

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

            if (!tb.reusable_solid_brush && EnsureSolidBrushFactory()) {
                ComPtr<ISolidColorBrush> brush;
                if (SUCCEEDED(solid_brush_factory_->CreateInstanceWithColor(c, brush.Put())) && brush) {
                    ComPtr<IBrush> brushIface;
                    if (SUCCEEDED(brush->QueryInterface(IID_IBrush, brushIface.PutVoid())) && brushIface) {
                        tb.reusable_solid_brush = std::move(brush);
                        tb.reusable_solid_brush_iface = std::move(brushIface);
                    }
                }
            } else if (tb.reusable_solid_brush) {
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
        } else {
            // Clear, Acrylic, or Blur: hide XAML BackgroundFill and let DWM AccentPolicy render
            if (tb.bg_fill_ui) {
                tb.bg_fill_ui->put_Opacity(0.0);
            }
            if (tb.taskbar_hwnd) {
                ApplyWindowAccent(tb.taskbar_hwnd, mode, frame.color_argb);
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

    ComPtr<IUIElement> content;
    if (FAILED(xamlSrc->get_Content(content.Put())) || !content) return;

    void* contentId = GetComIdentity(content.Get());
    if (!contentId) return;

    {
        std::lock_guard<std::mutex> lock(mutex_);
        source_content_to_hwnd_[contentId] = rootHwnd;
    }

    TryResolvePendingFrames();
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

    std::lock_guard<std::mutex> lock(mutex_);
    auto [it, _] = taskbars_.insert_or_assign(taskbarHwnd, std::move(tb));

    auto cmdIt = last_commands_.find(taskbarHwnd);
    if (cmdIt != last_commands_.end()) {
        ApplyStyleToTaskbar(it->second, cmdIt->second);
    } else if (has_broadcast_command_) {
        ApplyStyleToTaskbar(it->second, last_broadcast_command_);
    }
}

void TaskbarTapSite::HandleLazyChildAdded(InstanceHandle handle, bool /*isSystemTray*/) noexcept {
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

    std::lock_guard<std::mutex> lock(mutex_);
    auto it = taskbars_.find(taskbarHwnd);
    if (it == taskbars_.end()) return;

    PopulateTaskbarChildren(it->second);
    auto cmdIt = last_commands_.find(taskbarHwnd);
    if (cmdIt != last_commands_.end()) {
        ApplyStyleToTaskbar(it->second, cmdIt->second);
    } else if (has_broadcast_command_) {
        ApplyStyleToTaskbar(it->second, last_broadcast_command_);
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
    if (!element || !EnsureVisualTreeHelper()) return nullptr;

    ComPtr<IDependencyObject> cur;
    if (FAILED(element->QueryInterface(IID_IDependencyObject, cur.PutVoid())) || !cur) {
        return nullptr;
    }

    // Walk up full ancestor chain (immune to Win11 26H2 Border->ScrollContentPresenter->ScrollViewer wrappers)
    for (int depth = 0; depth < 32 && cur; ++depth) {
        void* id = GetComIdentity(cur.Get());
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = source_content_to_hwnd_.find(id);
            if (it != source_content_to_hwnd_.end()) {
                return it->second;
            }
        }

        ComPtr<IDependencyObject> parent;
        if (FAILED(vth_statics_->GetParent(cur.Get(), parent.Put())) || !parent) {
            break;
        }
        cur = std::move(parent);
    }

    return nullptr;
}

void TaskbarTapSite::PopulateTaskbarChildren(TrackedTaskbar& tb) noexcept {
    if (!tb.taskbar_frame || !EnsureVisualTreeHelper()) return;

    ComPtr<IDependencyObject> root;
    if (FAILED(tb.taskbar_frame->QueryInterface(IID_IDependencyObject, root.PutVoid())) || !root) return;

    std::vector<ComPtr<IDependencyObject>> stack;
    stack.push_back(root);

    int visited = 0;
    while (!stack.empty() && visited < 512) {
        ComPtr<IDependencyObject> node = std::move(stack.back());
        stack.pop_back();
        ++visited;

        std::wstring name = GetElementName(node.Get());
        if (name == L"BackgroundFill") {
            node->QueryInterface(IID_IUIElement, tb.bg_fill_ui.PutVoid());
            node->QueryInterface(IID_IShape, tb.bg_fill_shape.PutVoid());
        } else if (name == L"BackgroundStroke") {
            node->QueryInterface(IID_IUIElement, tb.bg_stroke_ui.PutVoid());
        } else if (!tb.system_tray_fe2) {
            std::wstring cls = GetRuntimeClassNameStr(node.Get());
            if (cls.find(L"SystemTrayFrame") != std::wstring::npos) {
                node->QueryInterface(IID_IFrameworkElement2, tb.system_tray_fe2.PutVoid());
            }
        }

        int32_t count = 0;
        if (SUCCEEDED(vth_statics_->GetChildrenCount(node.Get(), &count)) && count > 0) {
            for (int32_t i = 0; i < count; ++i) {
                ComPtr<IDependencyObject> child;
                if (SUCCEEDED(vth_statics_->GetChild(node.Get(), i, child.Put())) && child) {
                    stack.push_back(std::move(child));
                }
            }
        }
    }

    if (!tb.originals_saved && (tb.bg_fill_ui || tb.bg_stroke_ui || tb.frame_fe2)) {
        if (tb.bg_fill_shape) {
            tb.bg_fill_shape->get_Fill(tb.original_fill_brush.Put());
        }
        if (tb.bg_fill_ui) {
            tb.bg_fill_ui->get_Opacity(&tb.original_fill_opacity);
        }
        if (tb.bg_stroke_ui) {
            tb.bg_stroke_ui->get_Opacity(&tb.original_stroke_opacity);
        }
        if (tb.frame_fe2) {
            tb.frame_fe2->get_RequestedTheme(&tb.original_frame_theme);
        }
        if (tb.system_tray_fe2) {
            tb.system_tray_fe2->get_RequestedTheme(&tb.original_tray_theme);
        }
        tb.originals_saved = true;
    }
}

bool TaskbarTapSite::EnsureVisualTreeHelper() noexcept {
    if (vth_statics_) return true;
    static constexpr wchar_t kClassName[] = L"Windows.UI.Xaml.Media.VisualTreeHelper";
    HSTRING hstr = nullptr;
    if (FAILED(WindowsCreateString(kClassName, static_cast<UINT32>(std::wcslen(kClassName)), &hstr))) {
        return false;
    }
    HRESULT hr = RoGetActivationFactory(hstr, IID_IVisualTreeHelperStatics, vth_statics_.PutVoid());
    WindowsDeleteString(hstr);
    return SUCCEEDED(hr) && vth_statics_;
}

bool TaskbarTapSite::EnsureSolidBrushFactory() noexcept {
    if (solid_brush_factory_) return true;
    static constexpr wchar_t kClassName[] = L"Windows.UI.Xaml.Media.SolidColorBrush";
    HSTRING hstr = nullptr;
    if (FAILED(WindowsCreateString(kClassName, static_cast<UINT32>(std::wcslen(kClassName)), &hstr))) {
        return false;
    }
    HRESULT hr = RoGetActivationFactory(hstr, IID_ISolidColorBrushFactory, solid_brush_factory_.PutVoid());
    WindowsDeleteString(hstr);
    return SUCCEEDED(hr) && solid_brush_factory_;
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

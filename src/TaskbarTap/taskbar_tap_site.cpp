#include "taskbar_tap_site.h"

#include <cstring>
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

bool IsAttentionRedBrush(IBrush* brush) noexcept {
    if (!brush) return false;
    ComPtr<ISolidColorBrush> solid;
    if (FAILED(brush->QueryInterface(IID_ISolidColorBrush, solid.PutVoid())) || !solid) {
        return false;
    }
    WinUIColor c{};
    if (FAILED(solid->get_Color(&c))) {
        return false;
    }
    // Windows 11 RequestingAttention uses reddish/pink/maroon CriticalBackground & CriticalBorder tint
    // (R notably > G and B), whereas normal/hover/active backplates are neutral grayscale/white (R ~= G ~= B).
    return c.A > 0 &&
           static_cast<int>(c.R) > static_cast<int>(c.G) + 12 &&
           static_cast<int>(c.R) > static_cast<int>(c.B) + 12;
}

bool IsSameComObject(IUnknown* a, IUnknown* b) noexcept {
    if (a == b) return true;
    if (!a || !b) return false;
    ComPtr<IUnknown> ia;
    ComPtr<IUnknown> ib;
    if (FAILED(a->QueryInterface(IID_IUnknown, ia.PutVoid()))) return false;
    if (FAILED(b->QueryInterface(IID_IUnknown, ib.PutVoid()))) return false;
    return ia.Get() == ib.Get();
}

bool IsStrokeElementName(const wchar_t* name) noexcept {
    if (!name) return false;
    return std::wcscmp(name, L"BackgroundStroke") == 0 ||
           std::wcscmp(name, L"ScreenEdgeStroke") == 0;
}

bool IsAttentionSurfaceName(const wchar_t* name) noexcept {
    if (!name) return false;
    return std::wcscmp(name, L"BackgroundElement") == 0 ||
           std::wcscmp(name, L"BackgroundRect") == 0 ||
           std::wcscmp(name, L"BackgroundBorder") == 0;
}

void SuppressAttentionBorderIfRed(IBorder* border, IBrush* transparentBrush, bool& suppressStroke) noexcept {
    if (!border || !transparentBrush) return;

    ComPtr<IBrush> bg;
    if (SUCCEEDED(border->get_Background(bg.Put())) && bg) {
        if (IsAttentionRedBrush(bg.Get())) {
            suppressStroke = true;
            border->put_Background(transparentBrush);
            border->put_BorderBrush(transparentBrush);
            return;
        }
        if (!IsSameComObject(bg.Get(), transparentBrush)) {
            suppressStroke = false;
        }
    }

    ComPtr<IBrush> bb;
    if (SUCCEEDED(border->get_BorderBrush(bb.Put())) && bb) {
        if (!IsSameComObject(bb.Get(), transparentBrush) &&
            (suppressStroke || IsAttentionRedBrush(bb.Get()))) {
            border->put_BorderBrush(transparentBrush);
        }
    }
}

void SuppressAttentionShapeIfRed(IShape* shape, IBrush* transparentBrush, bool& suppressStroke) noexcept {
    if (!shape || !transparentBrush) return;

    ComPtr<IBrush> fill;
    if (SUCCEEDED(shape->get_Fill(fill.Put())) && fill) {
        if (IsAttentionRedBrush(fill.Get())) {
            suppressStroke = true;
            shape->put_Fill(transparentBrush);
            shape->put_Stroke(transparentBrush);
            return;
        }
        if (!IsSameComObject(fill.Get(), transparentBrush)) {
            suppressStroke = false;
        }
    }

    ComPtr<IBrush> stroke;
    if (SUCCEEDED(shape->get_Stroke(stroke.Put())) && stroke) {
        if (!IsSameComObject(stroke.Get(), transparentBrush) &&
            (suppressStroke || IsAttentionRedBrush(stroke.Get()))) {
            shape->put_Stroke(transparentBrush);
        }
    }
}

class AttentionSurfaceChangedCallback final : public IDependencyPropertyChangedCallback {
public:
    AttentionSurfaceChangedCallback(
        ComPtr<IBrush> transparentBrush,
        ComPtr<IInspectable> primaryDp,
        ComPtr<IInspectable> strokeDp,
        bool initialSuppressStroke) noexcept
        : transparent_brush_(std::move(transparentBrush)),
          primary_dp_(std::move(primaryDp)),
          stroke_dp_(std::move(strokeDp)),
          suppress_stroke_(initialSuppressStroke) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppvObject) override {
        if (!ppvObject) return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_IDependencyPropertyChangedCallback || riid == IID_IAgileObject) {
            *ppvObject = static_cast<IDependencyPropertyChangedCallback*>(this);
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

    HRESULT STDMETHODCALLTYPE Invoke(IDependencyObject* sender, IInspectable* dp) override {
        try {
            if (!sender || !transparent_brush_) return S_OK;
            bool isStrokeChange = stroke_dp_ && dp && IsSameComObject(dp, stroke_dp_.Get());

            ComPtr<IShape> shape;
            if (SUCCEEDED(sender->QueryInterface(IID_IShape, shape.PutVoid())) && shape) {
                if (isStrokeChange) {
                    ComPtr<IBrush> stroke;
                    if (SUCCEEDED(shape->get_Stroke(stroke.Put())) && stroke &&
                        !IsSameComObject(stroke.Get(), transparent_brush_.Get()) &&
                        (suppress_stroke_ || IsAttentionRedBrush(stroke.Get()))) {
                        shape->put_Stroke(transparent_brush_.Get());
                    }
                } else {
                    SuppressAttentionShapeIfRed(shape.Get(), transparent_brush_.Get(), suppress_stroke_);
                }
                return S_OK;
            }

            ComPtr<IBorder> border;
            if (SUCCEEDED(sender->QueryInterface(IID_IBorder, border.PutVoid())) && border) {
                if (isStrokeChange) {
                    ComPtr<IBrush> bb;
                    if (SUCCEEDED(border->get_BorderBrush(bb.Put())) && bb &&
                        !IsSameComObject(bb.Get(), transparent_brush_.Get()) &&
                        (suppress_stroke_ || IsAttentionRedBrush(bb.Get()))) {
                        border->put_BorderBrush(transparent_brush_.Get());
                    }
                } else {
                    SuppressAttentionBorderIfRed(border.Get(), transparent_brush_.Get(), suppress_stroke_);
                }
            }
        } catch (...) {
        }
        return S_OK;
    }

private:
    std::atomic<long> ref_count_{1};
    ComPtr<IBrush> transparent_brush_;
    ComPtr<IInspectable> primary_dp_;
    ComPtr<IInspectable> stroke_dp_;
    bool suppress_stroke_ = false;
};

bool QuerySystemUsesLightTheme() noexcept {
    DWORD val = 1;
    DWORD size = sizeof(val);
    LONG rc = RegGetValueW(
        HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"SystemUsesLightTheme",
        RRF_RT_REG_DWORD,
        nullptr,
        &val,
        &size);
    return (rc == ERROR_SUCCESS) ? (val != 0) : true;
}

class LambdaPropertyChangedCallback final : public IDependencyPropertyChangedCallback {
public:
    LambdaPropertyChangedCallback(TaskbarTapSite* owner, std::function<void()> fn) noexcept
        : owner_(owner), fn_(std::move(fn)) {
        if (owner_) owner_->AddRef();
    }

    ~LambdaPropertyChangedCallback() noexcept {
        if (owner_) {
            owner_->Release();
            owner_ = nullptr;
        }
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppvObject) override {
        if (!ppvObject) return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_IDependencyPropertyChangedCallback || riid == IID_IAgileObject) {
            *ppvObject = static_cast<IDependencyPropertyChangedCallback*>(this);
            AddRef();
            return S_OK;
        }
        *ppvObject = nullptr;
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override { return static_cast<ULONG>(++ref_count_); }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG c = static_cast<ULONG>(--ref_count_);
        if (c == 0) delete this;
        return c;
    }

    HRESULT STDMETHODCALLTYPE Invoke(IDependencyObject* /*sender*/, IInspectable* /*dp*/) override {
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

// Agile WinRT callback owning TaskbarTapSite via RAII so refcounts never leak on teardown.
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
                } else if (Contains(element.Type, L"SystemTrayFrame") ||
                           Contains(element.Type, L"AdaptiveTextBlock") ||
                           Contains(element.Type, L"ImageIconContent") ||
                           Contains(element.Type, L"LanguageImageIconContent") ||
                           Contains(element.Type, L"NotifyIconView") ||
                           Contains(element.Type, L"IMEButton") ||
                           Contains(element.Type, L"InputIndicatorButton")) {
                    HandleLazyChildAdded(element.Handle, element.Name, true);
                }
            }
            if (element.Name && (std::wcscmp(element.Name, L"BackgroundFill") == 0 ||
                                 IsStrokeElementName(element.Name) ||
                                 IsAttentionSurfaceName(element.Name) ||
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

void TaskbarTapSite::RestoreSingleTaskbar(TrackedTaskbar& tb) noexcept {
    try {
        tb.current_theme = ElementTheme::Default;
        UnregisterAttentionSurfaces(tb);
        RestoreAndUnregisterTrayImages(tb);
        if (tb.bg_fill_shape && tb.saved_fill_original && tb.original_fill_brush) {
            tb.bg_fill_shape->put_Fill(tb.original_fill_brush.Get());
        }
        if (tb.bg_fill_ui && tb.saved_fill_original) {
            tb.bg_fill_ui->put_Opacity(tb.original_fill_opacity);
        }
        RestoreStrokeElements(tb);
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
        if (!tb.bg_fill_ui || tb.stroke_elements.empty() || !tb.system_tray_fe2 || tb.ime_text_blocks.empty() || tb.attention_surfaces.empty()) {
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
        tb.current_theme = theme;

        if (tb.frame_fe2) {
            tb.frame_fe2->put_RequestedTheme(theme);
        }
        if (tb.system_tray_fe2) {
            tb.system_tray_fe2->put_RequestedTheme(theme);
        }
        ApplyThemeToImeElements(tb, theme);
        ApplyThemeToTrayImages(tb, theme);

        // Strip any active dark-maroon RequestingAttention blocks & red outlines while preserving the red underline indicator
        auto transBrush = EnsureTransparentBrush(tb);
        if (transBrush) {
            for (auto& surface : tb.attention_surfaces) {
                if (surface.shape) {
                    SuppressAttentionShapeIfRed(surface.shape.Get(), transBrush.Get(), surface.suppressed_attention);
                }
                if (surface.border) {
                    SuppressAttentionBorderIfRed(surface.border.Get(), transBrush.Get(), surface.suppressed_attention);
                }
            }
        }

        ApplyDividerStyle(tb, hideBorder, theme);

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
        } else {
            // Clear mode: pure glass transparent desktop taskbar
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
    TrackedTaskbar previousTb;
    bool hadPrevious = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto existingIt = taskbars_.find(taskbarHwnd);
        if (existingIt != taskbars_.end()) {
            previousTb = std::move(existingIt->second);
            hadPrevious = true;
        }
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

    if (hadPrevious) {
        UnregisterAttentionSurfaces(previousTb);
        RestoreAndUnregisterTrayImages(previousTb);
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

    bool isAttentionSurface = IsAttentionSurfaceName(elemName);
    if (isAttentionSurface) {
        TrackAttentionSurface(snapshot, insp.Get(), handle);
    } else if (isSystemTray && !(elemName && (Contains(elemName, L"Language") || Contains(elemName, L"Input")))) {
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
    } else if (IsStrokeElementName(elemName)) {
        bool isScreenEdge = elemName && std::wcscmp(elemName, L"ScreenEdgeStroke") == 0;
        TrackStrokeElement(snapshot, insp.Get(), handle, isScreenEdge);
    } else {
        ComPtr<IDependencyObject> depObj;
        if (SUCCEEDED(insp->QueryInterface(IID_IDependencyObject, depObj.PutVoid())) && depObj) {
            CollectImeElementsInSubtree(snapshot, depObj.Get());
        }
    }

    CaptureOriginalsIfMissing(snapshot);

    if (hasCmd && !isAttentionSurface) {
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
    ComPtr<IInspectable> borderBgProp = GetBorderBackgroundProperty();
    ComPtr<IInspectable> borderBrushProp = GetBorderBorderBrushProperty();
    ComPtr<IInspectable> shapeFillProp = GetShapeFillProperty();
    ComPtr<IInspectable> shapeStrokeProp = GetShapeStrokeProperty();
    ComPtr<IInspectable> imageSrcProp = GetImageSourceProperty();
    std::vector<std::pair<ComPtr<IDependencyObject2>, int64_t>> borderBgToUnregister;
    std::vector<std::pair<ComPtr<IDependencyObject2>, int64_t>> borderBrushToUnregister;
    std::vector<std::pair<ComPtr<IDependencyObject2>, int64_t>> shapeFillToUnregister;
    std::vector<std::pair<ComPtr<IDependencyObject2>, int64_t>> shapeStrokeToUnregister;
    std::vector<std::pair<ComPtr<IDependencyObject2>, int64_t>> imageSrcToUnregister;

    {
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
                for (auto& surface : tb.attention_surfaces) {
                    if (surface.dep2) {
                        if (surface.border_bg_token != 0) borderBgToUnregister.emplace_back(surface.dep2, surface.border_bg_token);
                        if (surface.border_brush_token != 0) borderBrushToUnregister.emplace_back(surface.dep2, surface.border_brush_token);
                        if (surface.shape_fill_token != 0) shapeFillToUnregister.emplace_back(surface.dep2, surface.shape_fill_token);
                        if (surface.shape_stroke_token != 0) shapeStrokeToUnregister.emplace_back(surface.dep2, surface.shape_stroke_token);
                    }
                }
                for (auto& ti : tb.tray_images) {
                    if (ti.dep2 && ti.source_callback_token != 0) {
                        imageSrcToUnregister.emplace_back(ti.dep2, ti.source_callback_token);
                    }
                }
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
            for (auto sit = tb.stroke_elements.begin(); sit != tb.stroke_elements.end();) {
                if (sit->handle == handle) {
                    sit = tb.stroke_elements.erase(sit);
                } else {
                    ++sit;
                }
            }
            if (tb.system_tray_handle == handle) {
                tb.system_tray_handle = 0;
                tb.system_tray_fe2.Reset();
                tb.system_tray_dep.Reset();
                tb.saved_tray_theme_original = false;
            }
            for (auto tit = tb.tray_images.begin(); tit != tb.tray_images.end();) {
                if (tit->handle == handle) {
                    if (tit->dep2 && tit->source_callback_token != 0) {
                        imageSrcToUnregister.emplace_back(tit->dep2, tit->source_callback_token);
                    }
                    tit = tb.tray_images.erase(tit);
                } else {
                    ++tit;
                }
            }
            for (auto ait = tb.attention_surfaces.begin(); ait != tb.attention_surfaces.end();) {
                if (ait->handle == handle) {
                    if (ait->dep2) {
                        if (ait->border_bg_token != 0) borderBgToUnregister.emplace_back(ait->dep2, ait->border_bg_token);
                        if (ait->border_brush_token != 0) borderBrushToUnregister.emplace_back(ait->dep2, ait->border_brush_token);
                        if (ait->shape_fill_token != 0) shapeFillToUnregister.emplace_back(ait->dep2, ait->shape_fill_token);
                        if (ait->shape_stroke_token != 0) shapeStrokeToUnregister.emplace_back(ait->dep2, ait->shape_stroke_token);
                    }
                    ait = tb.attention_surfaces.erase(ait);
                } else {
                    ++ait;
                }
            }
            ++it;
        }
    }

    if (borderBgProp) {
        for (auto& [dep2, token] : borderBgToUnregister) {
            dep2->UnregisterPropertyChangedCallback(borderBgProp.Get(), token);
        }
    }
    if (borderBrushProp) {
        for (auto& [dep2, token] : borderBrushToUnregister) {
            dep2->UnregisterPropertyChangedCallback(borderBrushProp.Get(), token);
        }
    }
    if (shapeFillProp) {
        for (auto& [dep2, token] : shapeFillToUnregister) {
            dep2->UnregisterPropertyChangedCallback(shapeFillProp.Get(), token);
        }
    }
    if (shapeStrokeProp) {
        for (auto& [dep2, token] : shapeStrokeToUnregister) {
            dep2->UnregisterPropertyChangedCallback(shapeStrokeProp.Get(), token);
        }
    }
    if (imageSrcProp) {
        for (auto& [dep2, token] : imageSrcToUnregister) {
            dep2->UnregisterPropertyChangedCallback(imageSrcProp.Get(), token);
        }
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

    std::vector<ComPtr<IDependencyObject>> stack;
    ComPtr<IDependencyObject> root;
    if (SUCCEEDED(tb.taskbar_frame->QueryInterface(IID_IDependencyObject, root.PutVoid())) && root) {
        stack.push_back(std::move(root));
    }

    // Also inspect all DesktopWindowXamlSource roots belonging to this taskbar HWND so sibling
    // SystemTrayFrame islands (NotifyIconStack / IMEButton) are always discovered.
    std::vector<TrackedXamlSource> sources;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& s : tracked_xaml_sources_) {
            if (s.taskbar_hwnd == tb.taskbar_hwnd && s.source) {
                sources.push_back(s);
            }
        }
    }
    for (auto& s : sources) {
        ComPtr<IUIElement> content;
        if (SUCCEEDED(s.source->get_Content(content.Put())) && content) {
            ComPtr<IDependencyObject> contentDep;
            if (SUCCEEDED(content->QueryInterface(IID_IDependencyObject, contentDep.PutVoid())) && contentDep) {
                stack.push_back(std::move(contentDep));
            }
        }
    }

    int visited = 0;
    while (!stack.empty() && visited < 6144) {
        ComPtr<IDependencyObject> node = std::move(stack.back());
        stack.pop_back();
        ++visited;

        std::wstring name = GetElementName(node.Get());
        if (!tb.bg_fill_ui && name == L"BackgroundFill") {
            node->QueryInterface(IID_IUIElement, tb.bg_fill_ui.PutVoid());
            node->QueryInterface(IID_IShape, tb.bg_fill_shape.PutVoid());
        } else if (IsStrokeElementName(name.c_str())) {
            TrackStrokeElement(tb, node.Get(), 0, name == L"ScreenEdgeStroke");
        } else if (IsAttentionSurfaceName(name.c_str())) {
            TrackAttentionSurface(tb, node.Get(), 0);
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

void TaskbarTapSite::TrackStrokeElement(TrackedTaskbar& tb, IInspectable* elem, InstanceHandle handle, bool isScreenEdge) noexcept {
    if (!elem) return;
    ComPtr<IUIElement> ui;
    if (FAILED(elem->QueryInterface(IID_IUIElement, ui.PutVoid())) || !ui) return;

    void* id = GetComIdentity(elem);
    for (auto& existing : tb.stroke_elements) {
        if (existing.identity == id) {
            if (existing.handle == 0 && handle != 0) {
                existing.handle = handle;
            }
            return;
        }
    }

    TrackedStrokeElement item;
    item.handle = handle;
    item.identity = id;
    item.is_screen_edge = isScreenEdge;
    item.ui = ui;
    ui->get_Opacity(&item.original_opacity);

    if (SUCCEEDED(elem->QueryInterface(IID_IShape, item.shape.PutVoid())) && item.shape) {
        item.shape->get_Fill(item.original_fill.Put());
    } else if (SUCCEEDED(elem->QueryInterface(IID_IBorder, item.border.PutVoid())) && item.border) {
        item.border->get_Background(item.original_bg.Put());
        item.border->get_BorderBrush(item.original_border_brush.Put());
    }

    tb.stroke_elements.push_back(std::move(item));
}

void TaskbarTapSite::ApplyDividerStyle(TrackedTaskbar& tb, bool hideBorder, ElementTheme theme) noexcept {
    if (hideBorder) {
        for (auto& stroke : tb.stroke_elements) {
            if (stroke.ui) {
                stroke.ui->put_Opacity(0.0);
            }
        }
        return;
    }

    auto factory = GetSolidBrushFactory();
    if (factory) {
        if (!tb.light_divider_brush) {
            ComPtr<ISolidColorBrush> b;
            // Subtle 18% white hairline for dark taskbars (Win11 Fluent divider aesthetic)
            if (SUCCEEDED(factory->CreateInstanceWithColor({0x2E, 0xFF, 0xFF, 0xFF}, b.Put())) && b) {
                b->QueryInterface(IID_IBrush, tb.light_divider_brush.PutVoid());
            }
        }
        if (!tb.dark_divider_brush) {
            ComPtr<ISolidColorBrush> b;
            // Subtle 15% black hairline for light taskbars
            if (SUCCEEDED(factory->CreateInstanceWithColor({0x26, 0x00, 0x00, 0x00}, b.Put())) && b) {
                b->QueryInterface(IID_IBrush, tb.dark_divider_brush.PutVoid());
            }
        }
    }

    IBrush* adaptiveBrush = nullptr;
    if (theme == ElementTheme::Dark) {
        adaptiveBrush = tb.light_divider_brush.Get();
    } else if (theme == ElementTheme::Light) {
        adaptiveBrush = tb.dark_divider_brush.Get();
    }

    for (auto& stroke : tb.stroke_elements) {
        if (!stroke.ui) continue;

        // Keep ScreenEdgeStroke hidden so only the single clean window-facing divider (BackgroundStroke) renders
        if (stroke.is_screen_edge) {
            stroke.ui->put_Opacity(0.0);
            continue;
        }

        if (stroke.shape) {
            IBrush* fill = adaptiveBrush ? adaptiveBrush : stroke.original_fill.Get();
            if (fill) stroke.shape->put_Fill(fill);
        } else if (stroke.border) {
            IBrush* bg = adaptiveBrush ? adaptiveBrush : stroke.original_bg.Get();
            IBrush* bb = adaptiveBrush ? adaptiveBrush : stroke.original_border_brush.Get();
            if (bg) stroke.border->put_Background(bg);
            if (bb) stroke.border->put_BorderBrush(bb);
        }
        stroke.ui->put_Opacity(1.0);
    }
}

void TaskbarTapSite::RestoreStrokeElements(TrackedTaskbar& tb) noexcept {
    for (auto& stroke : tb.stroke_elements) {
        if (stroke.shape && stroke.original_fill) {
            stroke.shape->put_Fill(stroke.original_fill.Get());
        } else if (stroke.border) {
            if (stroke.original_bg) stroke.border->put_Background(stroke.original_bg.Get());
            if (stroke.original_border_brush) stroke.border->put_BorderBrush(stroke.original_border_brush.Get());
        }
        if (stroke.ui) {
            stroke.ui->put_Opacity(stroke.original_opacity);
        }
    }
}

void TaskbarTapSite::TrackAttentionSurface(TrackedTaskbar& tb, IInspectable* elem, InstanceHandle handle) noexcept {
    if (!elem) return;

    ComPtr<IShape> shape;
    elem->QueryInterface(IID_IShape, shape.PutVoid());
    ComPtr<IBorder> border;
    if (!shape) {
        elem->QueryInterface(IID_IBorder, border.PutVoid());
    }
    if (!shape && !border) {
        return;
    }

    auto trans = EnsureTransparentBrush(tb);
    if (!trans) return;

    void* id = GetComIdentity(elem);
    for (auto& existing : tb.attention_surfaces) {
        if (existing.identity == id) {
            if (existing.handle == 0 && handle != 0) {
                existing.handle = handle;
            }
            if (shape) SuppressAttentionShapeIfRed(shape.Get(), trans.Get(), existing.suppressed_attention);
            if (border) SuppressAttentionBorderIfRed(border.Get(), trans.Get(), existing.suppressed_attention);
            return;
        }
    }

    TrackedAttentionSurface item;
    item.handle = handle;
    item.identity = id;
    item.shape = shape;
    item.border = border;

    if (shape) SuppressAttentionShapeIfRed(shape.Get(), trans.Get(), item.suppressed_attention);
    if (border) SuppressAttentionBorderIfRed(border.Get(), trans.Get(), item.suppressed_attention);

    if (SUCCEEDED(elem->QueryInterface(IID_IDependencyObject2, item.dep2.PutVoid())) && item.dep2) {
        if (shape) {
            auto fillProp = GetShapeFillProperty();
            auto strokeProp = GetShapeStrokeProperty();
            ComPtr<IDependencyPropertyChangedCallback> cb;
            cb.Attach(new (std::nothrow) AttentionSurfaceChangedCallback(trans, fillProp, strokeProp, item.suppressed_attention));
            if (cb) {
                int64_t token = 0;
                if (fillProp && SUCCEEDED(item.dep2->RegisterPropertyChangedCallback(fillProp.Get(), cb.Get(), &token))) {
                    item.shape_fill_token = token;
                }
                token = 0;
                if (strokeProp && SUCCEEDED(item.dep2->RegisterPropertyChangedCallback(strokeProp.Get(), cb.Get(), &token))) {
                    item.shape_stroke_token = token;
                }
            }
        } else if (border) {
            auto bgProp = GetBorderBackgroundProperty();
            auto bbProp = GetBorderBorderBrushProperty();
            ComPtr<IDependencyPropertyChangedCallback> cb;
            cb.Attach(new (std::nothrow) AttentionSurfaceChangedCallback(trans, bgProp, bbProp, item.suppressed_attention));
            if (cb) {
                int64_t token = 0;
                if (bgProp && SUCCEEDED(item.dep2->RegisterPropertyChangedCallback(bgProp.Get(), cb.Get(), &token))) {
                    item.border_bg_token = token;
                }
                token = 0;
                if (bbProp && SUCCEEDED(item.dep2->RegisterPropertyChangedCallback(bbProp.Get(), cb.Get(), &token))) {
                    item.border_brush_token = token;
                }
            }
        }
    }

    tb.attention_surfaces.push_back(std::move(item));
}

void TaskbarTapSite::UnregisterAttentionSurfaces(TrackedTaskbar& tb) noexcept {
    auto borderBgProp = GetBorderBackgroundProperty();
    auto borderBrushProp = GetBorderBorderBrushProperty();
    auto shapeFillProp = GetShapeFillProperty();
    auto shapeStrokeProp = GetShapeStrokeProperty();
    for (auto& surface : tb.attention_surfaces) {
        if (surface.dep2) {
            if (borderBgProp && surface.border_bg_token != 0) {
                surface.dep2->UnregisterPropertyChangedCallback(borderBgProp.Get(), surface.border_bg_token);
                surface.border_bg_token = 0;
            }
            if (borderBrushProp && surface.border_brush_token != 0) {
                surface.dep2->UnregisterPropertyChangedCallback(borderBrushProp.Get(), surface.border_brush_token);
                surface.border_brush_token = 0;
            }
            if (shapeFillProp && surface.shape_fill_token != 0) {
                surface.dep2->UnregisterPropertyChangedCallback(shapeFillProp.Get(), surface.shape_fill_token);
                surface.shape_fill_token = 0;
            }
            if (shapeStrokeProp && surface.shape_stroke_token != 0) {
                surface.dep2->UnregisterPropertyChangedCallback(shapeStrokeProp.Get(), surface.shape_stroke_token);
                surface.shape_stroke_token = 0;
            }
        }
    }
    tb.attention_surfaces.clear();
}

ComPtr<IBrush> TaskbarTapSite::EnsureTransparentBrush(TrackedTaskbar& tb) noexcept {
    if (tb.transparent_brush) return tb.transparent_brush;
    auto factory = GetSolidBrushFactory();
    if (!factory) return {};

    ComPtr<ISolidColorBrush> b;
    if (SUCCEEDED(factory->CreateInstanceWithColor({0, 0, 0, 0}, b.Put())) && b) {
        b->QueryInterface(IID_IBrush, tb.transparent_brush.PutVoid());
    }
    return tb.transparent_brush;
}

void TaskbarTapSite::CollectImeElementsInSubtree(TrackedTaskbar& tb, IDependencyObject* subtreeRoot) noexcept {
    auto vth = GetVisualTreeHelper();
    if (!subtreeRoot || !vth) return;

    std::vector<ComPtr<IDependencyObject>> stack;
    ComPtr<IDependencyObject> start;
    subtreeRoot->AddRef();
    start.Attach(subtreeRoot);
    stack.push_back(std::move(start));

    int visited = 0;
    while (!stack.empty() && visited < 4096) {
        ComPtr<IDependencyObject> node = std::move(stack.back());
        stack.pop_back();
        ++visited;

        void* id = GetComIdentity(node.Get());
        std::wstring cls = GetRuntimeClassNameStr(node.Get());
        std::wstring nm = GetElementName(node.Get());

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

        ComPtr<IImage> trayImg;
        if (SUCCEEDED(node->QueryInterface(IID_IImage, trayImg.PutVoid())) && trayImg) {
            TrackTrayImage(tb, node.Get(), 0);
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

bool TaskbarTapSite::IsImeTrayImage(IDependencyObject* imgDep) noexcept {
    auto vth = GetVisualTreeHelper();
    if (!imgDep || !vth) return false;
    auto autoProps = GetAutomationProperties();

    ComPtr<IDependencyObject> cur;
    imgDep->AddRef();
    cur.Attach(imgDep);

    for (int depth = 0; depth < 14 && cur; ++depth) {
        std::wstring cls = GetRuntimeClassNameStr(cur.Get());
        if (IsImeClassName(cls)) {
            return true;
        }
        if (autoProps) {
            HSTRING hName = nullptr;
            if (SUCCEEDED(autoProps->GetName(cur.Get(), &hName)) && hName) {
                UINT32 len = 0;
                const wchar_t* raw = WindowsGetStringRawBuffer(hName, &len);
                std::wstring autoName = raw ? std::wstring(raw, len) : std::wstring();
                WindowsDeleteString(hName);
                if (IsImeAutomationName(autoName)) {
                    return true;
                }
            }
        }
        if (cls.find(L"SystemTrayFrame") != std::wstring::npos) {
            break;
        }
        ComPtr<IDependencyObject> parent;
        if (FAILED(vth->GetParent(cur.Get(), parent.Put())) || !parent) {
            break;
        }
        cur = std::move(parent);
    }
    return false;
}

void TaskbarTapSite::TrackTrayImage(TrackedTaskbar& tb, IInspectable* elem, InstanceHandle handle) noexcept {
    if (!elem || !tb.taskbar_hwnd) return;

    ComPtr<IImage> img;
    if (FAILED(elem->QueryInterface(IID_IImage, img.PutVoid())) || !img) return;
    ComPtr<IImage3> img3;
    if (FAILED(elem->QueryInterface(IID_IImage3, img3.PutVoid())) || !img3) return;
    ComPtr<IUIElement> ui;
    if (FAILED(elem->QueryInterface(IID_IUIElement, ui.PutVoid())) || !ui) return;
    ComPtr<IDependencyObject> dep;
    if (FAILED(elem->QueryInterface(IID_IDependencyObject, dep.PutVoid())) || !dep) return;

    void* id = GetComIdentity(elem);
    for (auto& existing : tb.tray_images) {
        if (existing.identity == id) {
            if (existing.handle == 0 && handle != 0) {
                existing.handle = handle;
            }
            if (!existing.is_ime_icon) {
                existing.is_ime_icon = IsImeTrayImage(dep.Get());
            }
            return;
        }
    }

    TrackedTrayImage item;
    item.handle = handle;
    item.identity = id;
    item.image = img;
    item.image3 = img3;
    item.ui_element = ui;
    item.dep_obj = dep;
    item.is_ime_icon = IsImeTrayImage(dep.Get());

    auto srcProp = GetImageSourceProperty();
    if (srcProp && SUCCEEDED(elem->QueryInterface(IID_IDependencyObject2, item.dep2.PutVoid())) && item.dep2) {
        HWND hwnd = tb.taskbar_hwnd;
        ComPtr<IDependencyPropertyChangedCallback> cb;
        cb.Attach(new (std::nothrow) LambdaPropertyChangedCallback(this, [this, hwnd, id]() {
            OnTrayImageSourceChanged(hwnd, id);
        }));
        if (cb) {
            int64_t token = 0;
            if (SUCCEEDED(item.dep2->RegisterPropertyChangedCallback(srcProp.Get(), cb.Get(), &token))) {
                item.source_callback_token = token;
            }
        }
    }

    tb.tray_images.push_back(std::move(item));
}

void TaskbarTapSite::ApplySingleTrayImageOverlay(
    TrackedTrayImage& item,
    ElementTheme theme,
    bool systemUsesLightTheme) noexcept {
    if (!item.ui_element || !item.image3) return;

    auto preview = GetElementCompositionPreview();
    if (!preview) return;

    if (!item.is_ime_icon && item.dep_obj) {
        item.is_ime_icon = IsImeTrayImage(item.dep_obj.Get());
    }
    if (!item.is_ime_icon) {
        return;
    }

    // Native WeType / third-party IME icons follow SystemUsesLightTheme:
    //   - System Light Mode (1) -> native icon is BLACK -> overlay WHITE when taskbar is Dark.
    //   - System Dark Mode  (0) -> native icon is WHITE -> overlay DARK  when taskbar is Light.
    bool needWhite = systemUsesLightTheme && (theme == ElementTheme::Dark);
    bool needDark = !systemUsesLightTheme && (theme == ElementTheme::Light);

    if (!needWhite && !needDark) {
        if (item.overlay_attached) {
            preview->SetElementChildVisual(item.ui_element.Get(), nullptr);
            item.overlay_attached = false;
        }
        return;
    }

    ComPtr<ICompositionBrush> alphaMask;
    if (FAILED(item.image3->GetAlphaMask(alphaMask.Put())) || !alphaMask) {
        return;
    }

    WinUIColor tintColor = needWhite ? WinUIColor{255, 255, 255, 255} : WinUIColor{255, 20, 20, 20};

    if (!item.overlay_visual || !item.mask_brush || !item.tint_brush) {
        ComPtr<IVisual> hostVisual;
        if (FAILED(preview->GetElementVisual(item.ui_element.Get(), hostVisual.Put())) || !hostVisual) return;

        ComPtr<ICompositionObject> compObj;
        if (FAILED(hostVisual->QueryInterface(IID_ICompositionObject, compObj.PutVoid())) || !compObj) return;

        ComPtr<ICompositor> compositor;
        if (FAILED(compObj->get_Compositor(compositor.Put())) || !compositor) return;

        ComPtr<ICompositor2> compositor2;
        if (FAILED(compositor->QueryInterface(IID_ICompositor2, compositor2.PutVoid())) || !compositor2) return;

        ComPtr<ICompositionColorBrush> colorBrush;
        if (FAILED(compositor->CreateColorBrush(colorBrush.Put())) || !colorBrush) return;
        colorBrush->put_Color(tintColor);

        ComPtr<ICompositionBrush> colorBrushBase;
        if (FAILED(colorBrush->QueryInterface(IID_ICompositionBrush, colorBrushBase.PutVoid())) || !colorBrushBase) return;

        ComPtr<ICompositionMaskBrush> maskBrush;
        if (FAILED(compositor2->CreateMaskBrush(maskBrush.Put())) || !maskBrush) return;
        maskBrush->put_Source(colorBrushBase.Get());
        maskBrush->put_Mask(alphaMask.Get());

        ComPtr<ICompositionBrush> maskBrushBase;
        if (FAILED(maskBrush->QueryInterface(IID_ICompositionBrush, maskBrushBase.PutVoid())) || !maskBrushBase) return;

        ComPtr<ISpriteVisual> sprite;
        if (FAILED(compositor->CreateSpriteVisual(sprite.Put())) || !sprite) return;
        sprite->put_Brush(maskBrushBase.Get());

        ComPtr<IVisual2> spriteVis2;
        if (SUCCEEDED(sprite->QueryInterface(IID_IVisual2, spriteVis2.PutVoid())) && spriteVis2) {
            spriteVis2->put_RelativeSizeAdjustment({1.0f, 1.0f});
        }

        ComPtr<IVisual> spriteVis;
        if (FAILED(sprite->QueryInterface(IID_IVisual, spriteVis.PutVoid())) || !spriteVis) return;

        item.tint_brush = std::move(colorBrush);
        item.mask_brush = std::move(maskBrush);
        item.overlay_visual = std::move(spriteVis);
    } else {
        item.tint_brush->put_Color(tintColor);
        item.mask_brush->put_Mask(alphaMask.Get());
    }

    if (SUCCEEDED(preview->SetElementChildVisual(item.ui_element.Get(), item.overlay_visual.Get()))) {
        item.overlay_attached = true;
    }
}

void TaskbarTapSite::ApplyThemeToTrayImages(TrackedTaskbar& tb, ElementTheme theme) noexcept {
    bool systemUsesLightTheme = QuerySystemUsesLightTheme();
    for (auto& item : tb.tray_images) {
        ApplySingleTrayImageOverlay(item, theme, systemUsesLightTheme);
    }
}

void TaskbarTapSite::OnTrayImageSourceChanged(HWND taskbarHwnd, void* imageIdentity) noexcept {
    try {
        TrackedTaskbar snapshot;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = taskbars_.find(taskbarHwnd);
            if (it == taskbars_.end()) return;
            snapshot = it->second;
        }

        bool systemUsesLightTheme = QuerySystemUsesLightTheme();
        bool modified = false;
        for (auto& item : snapshot.tray_images) {
            if (item.identity != imageIdentity) continue;
            ApplySingleTrayImageOverlay(item, snapshot.current_theme, systemUsesLightTheme);
            modified = true;
            break;
        }

        if (modified) {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = taskbars_.find(taskbarHwnd);
            if (it != taskbars_.end() && it->second.frame_handle == snapshot.frame_handle) {
                it->second = std::move(snapshot);
            }
        }
    } catch (...) {
    }
}

void TaskbarTapSite::RestoreAndUnregisterTrayImages(TrackedTaskbar& tb) noexcept {
    auto preview = GetElementCompositionPreview();
    auto srcProp = GetImageSourceProperty();
    for (auto& item : tb.tray_images) {
        if (preview && item.ui_element && item.overlay_attached) {
            preview->SetElementChildVisual(item.ui_element.Get(), nullptr);
            item.overlay_attached = false;
        }
        if (srcProp && item.dep2 && item.source_callback_token != 0) {
            item.dep2->UnregisterPropertyChangedCallback(srcProp.Get(), item.source_callback_token);
            item.source_callback_token = 0;
        }
    }
    tb.tray_images.clear();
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

ComPtr<IElementCompositionPreviewStatics> TaskbarTapSite::GetElementCompositionPreview() noexcept {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (comp_preview_statics_) return comp_preview_statics_;
    }

    static constexpr wchar_t kClassName[] = L"Windows.UI.Xaml.Hosting.ElementCompositionPreview";
    HSTRING hstr = nullptr;
    if (FAILED(WindowsCreateString(kClassName, static_cast<UINT32>(std::wcslen(kClassName)), &hstr))) {
        return {};
    }
    ComPtr<IElementCompositionPreviewStatics> created;
    HRESULT hr = RoGetActivationFactory(hstr, IID_IElementCompositionPreviewStatics, created.PutVoid());
    WindowsDeleteString(hstr);
    if (FAILED(hr) || !created) return {};

    std::lock_guard<std::mutex> lock(mutex_);
    if (!comp_preview_statics_) {
        comp_preview_statics_ = created;
    }
    return comp_preview_statics_;
}

ComPtr<IAutomationPropertiesStatics> TaskbarTapSite::GetAutomationProperties() noexcept {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (automation_props_statics_) return automation_props_statics_;
    }

    static constexpr wchar_t kClassName[] = L"Windows.UI.Xaml.Automation.AutomationProperties";
    HSTRING hstr = nullptr;
    if (FAILED(WindowsCreateString(kClassName, static_cast<UINT32>(std::wcslen(kClassName)), &hstr))) {
        return {};
    }
    ComPtr<IAutomationPropertiesStatics> created;
    HRESULT hr = RoGetActivationFactory(hstr, IID_IAutomationPropertiesStatics, created.PutVoid());
    WindowsDeleteString(hstr);
    if (FAILED(hr) || !created) return {};

    std::lock_guard<std::mutex> lock(mutex_);
    if (!automation_props_statics_) {
        automation_props_statics_ = created;
    }
    return automation_props_statics_;
}

ComPtr<IInspectable> TaskbarTapSite::GetImageSourceProperty() noexcept {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (image_source_property_) return image_source_property_;
    }

    static constexpr wchar_t kClassName[] = L"Windows.UI.Xaml.Controls.Image";
    HSTRING hstr = nullptr;
    if (FAILED(WindowsCreateString(kClassName, static_cast<UINT32>(std::wcslen(kClassName)), &hstr))) {
        return {};
    }
    ComPtr<IImageStatics> statics;
    HRESULT hr = RoGetActivationFactory(hstr, IID_IImageStatics, statics.PutVoid());
    WindowsDeleteString(hstr);
    if (FAILED(hr) || !statics) return {};

    ComPtr<IInspectable> prop;
    if (FAILED(statics->get_SourceProperty(prop.Put())) || !prop) return {};

    std::lock_guard<std::mutex> lock(mutex_);
    if (!image_source_property_) {
        image_source_property_ = prop;
    }
    return image_source_property_;
}

ComPtr<IInspectable> TaskbarTapSite::GetBorderBackgroundProperty() noexcept {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (border_bg_property_) return border_bg_property_;
    }

    static constexpr wchar_t kClassName[] = L"Windows.UI.Xaml.Controls.Border";
    HSTRING hstr = nullptr;
    if (FAILED(WindowsCreateString(kClassName, static_cast<UINT32>(std::wcslen(kClassName)), &hstr))) {
        return {};
    }
    ComPtr<IBorderStatics> statics;
    HRESULT hr = RoGetActivationFactory(hstr, IID_IBorderStatics, statics.PutVoid());
    WindowsDeleteString(hstr);
    if (FAILED(hr) || !statics) return {};

    ComPtr<IInspectable> prop;
    if (FAILED(statics->get_BackgroundProperty(prop.Put())) || !prop) return {};

    std::lock_guard<std::mutex> lock(mutex_);
    if (!border_bg_property_) {
        border_bg_property_ = prop;
    }
    return border_bg_property_;
}

ComPtr<IInspectable> TaskbarTapSite::GetBorderBorderBrushProperty() noexcept {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (border_brush_property_) return border_brush_property_;
    }

    static constexpr wchar_t kClassName[] = L"Windows.UI.Xaml.Controls.Border";
    HSTRING hstr = nullptr;
    if (FAILED(WindowsCreateString(kClassName, static_cast<UINT32>(std::wcslen(kClassName)), &hstr))) {
        return {};
    }
    ComPtr<IBorderStatics> statics;
    HRESULT hr = RoGetActivationFactory(hstr, IID_IBorderStatics, statics.PutVoid());
    WindowsDeleteString(hstr);
    if (FAILED(hr) || !statics) return {};

    ComPtr<IInspectable> prop;
    if (FAILED(statics->get_BorderBrushProperty(prop.Put())) || !prop) return {};

    std::lock_guard<std::mutex> lock(mutex_);
    if (!border_brush_property_) {
        border_brush_property_ = prop;
    }
    return border_brush_property_;
}

ComPtr<IInspectable> TaskbarTapSite::GetShapeFillProperty() noexcept {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (shape_fill_property_) return shape_fill_property_;
    }

    static constexpr wchar_t kClassName[] = L"Windows.UI.Xaml.Shapes.Shape";
    HSTRING hstr = nullptr;
    if (FAILED(WindowsCreateString(kClassName, static_cast<UINT32>(std::wcslen(kClassName)), &hstr))) {
        return {};
    }
    ComPtr<IShapeStatics> statics;
    HRESULT hr = RoGetActivationFactory(hstr, IID_IShapeStatics, statics.PutVoid());
    WindowsDeleteString(hstr);
    if (FAILED(hr) || !statics) return {};

    ComPtr<IInspectable> prop;
    if (FAILED(statics->get_FillProperty(prop.Put())) || !prop) return {};

    std::lock_guard<std::mutex> lock(mutex_);
    if (!shape_fill_property_) {
        shape_fill_property_ = prop;
    }
    return shape_fill_property_;
}

ComPtr<IInspectable> TaskbarTapSite::GetShapeStrokeProperty() noexcept {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (shape_stroke_property_) return shape_stroke_property_;
    }

    static constexpr wchar_t kClassName[] = L"Windows.UI.Xaml.Shapes.Shape";
    HSTRING hstr = nullptr;
    if (FAILED(WindowsCreateString(kClassName, static_cast<UINT32>(std::wcslen(kClassName)), &hstr))) {
        return {};
    }
    ComPtr<IShapeStatics> statics;
    HRESULT hr = RoGetActivationFactory(hstr, IID_IShapeStatics, statics.PutVoid());
    WindowsDeleteString(hstr);
    if (FAILED(hr) || !statics) return {};

    ComPtr<IInspectable> prop;
    if (FAILED(statics->get_StrokeProperty(prop.Put())) || !prop) return {};

    std::lock_guard<std::mutex> lock(mutex_);
    if (!shape_stroke_property_) {
        shape_stroke_property_ = prop;
    }
    return shape_stroke_property_;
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

#pragma once

#include "protocol.h"
#include "tray_icon_classifier.h"
#include "xaml_abi.h"

#include <atomic>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

namespace adaptive_taskbar {

// {A8D4F192-7C3E-4B85-9E12-6F0B4C8D2A11}
constexpr GUID CLSID_TaskbarTapSite =
    {0xA8D4F192, 0x7C3E, 0x4B85, {0x9E, 0x12, 0x6F, 0x0B, 0x4C, 0x8D, 0x2A, 0x11}};

extern std::atomic<long> g_dllRefCount;

struct TrackedXamlSource {
    xaml_abi::InstanceHandle handle = 0;
    HWND taskbar_hwnd = nullptr;
    xaml_abi::ComPtr<xaml_abi::IDesktopWindowXamlSource> source;
};

struct TrackedImeTextBlock {
    void* identity = nullptr;
    xaml_abi::ComPtr<xaml_abi::ITextBlock> text_block;
    xaml_abi::ComPtr<xaml_abi::IFrameworkElement2> fe2;
    xaml_abi::ComPtr<xaml_abi::IBrush> original_foreground;
    xaml_abi::ElementTheme original_theme = xaml_abi::ElementTheme::Default;
};

struct TrackedImeControl {
    void* identity = nullptr;
    xaml_abi::ComPtr<xaml_abi::IControl> control;
    xaml_abi::ComPtr<xaml_abi::IBrush> original_foreground;
};

struct TrackedImeContainer {
    void* identity = nullptr;
    xaml_abi::ComPtr<xaml_abi::IFrameworkElement2> fe2;
    xaml_abi::ElementTheme original_theme = xaml_abi::ElementTheme::Default;
};

struct TrackedStrokeElement {
    xaml_abi::InstanceHandle handle = 0;
    void* identity = nullptr;
    bool is_screen_edge = false;
    xaml_abi::ComPtr<xaml_abi::IUIElement> ui;
    xaml_abi::ComPtr<xaml_abi::IShape> shape;
    xaml_abi::ComPtr<xaml_abi::IBorder> border;
    xaml_abi::ComPtr<xaml_abi::IBrush> original_fill;
    xaml_abi::ComPtr<xaml_abi::IBrush> original_bg;
    xaml_abi::ComPtr<xaml_abi::IBrush> original_border_brush;
    double original_opacity = 1.0;
};

struct TrackedTrayImage {
    xaml_abi::InstanceHandle handle = 0;
    void* identity = nullptr;
    xaml_abi::ComPtr<xaml_abi::IImage> image;
    xaml_abi::ComPtr<xaml_abi::IUIElement> ui_element;
    xaml_abi::ComPtr<xaml_abi::IDependencyObject2> dep2;
    xaml_abi::ComPtr<xaml_abi::IImageSource> original_source;
    xaml_abi::ComPtr<xaml_abi::IImageSource> inverted_source;
    int64_t source_callback_token = 0;
    TrayImageClass classification = TrayImageClass::Unclassified;
    bool capture_in_flight = false;
    uint8_t empty_retries = 0;
    uint64_t generation = 0;
};

struct TrackedAttentionSurface {
    xaml_abi::InstanceHandle handle = 0;
    void* identity = nullptr;
    xaml_abi::ComPtr<xaml_abi::IBorder> border;
    xaml_abi::ComPtr<xaml_abi::IShape> shape;
    xaml_abi::ComPtr<xaml_abi::IDependencyObject2> dep2;
    int64_t border_bg_token = 0;
    int64_t border_brush_token = 0;
    int64_t shape_fill_token = 0;
    int64_t shape_stroke_token = 0;
    bool suppressed_attention = false;
};

struct TrackedTaskbar {
    HWND taskbar_hwnd = nullptr;
    xaml_abi::InstanceHandle frame_handle = 0;
    xaml_abi::InstanceHandle bg_fill_handle = 0;
    xaml_abi::InstanceHandle system_tray_handle = 0;

    xaml_abi::ComPtr<IInspectable> taskbar_frame;
    xaml_abi::ComPtr<xaml_abi::IDependencyObject> system_tray_dep;
    xaml_abi::ComPtr<xaml_abi::ICoreDispatcher> dispatcher;
    xaml_abi::ComPtr<xaml_abi::IFrameworkElement2> frame_fe2;
    xaml_abi::ComPtr<xaml_abi::IFrameworkElement2> system_tray_fe2;
    xaml_abi::ComPtr<xaml_abi::IUIElement> bg_fill_ui;
    xaml_abi::ComPtr<xaml_abi::IShape> bg_fill_shape;
    xaml_abi::ComPtr<xaml_abi::ISolidColorBrush> reusable_solid_brush;
    xaml_abi::ComPtr<xaml_abi::IBrush> reusable_solid_brush_iface;
    xaml_abi::ComPtr<xaml_abi::IBrush> white_text_brush;
    xaml_abi::ComPtr<xaml_abi::IBrush> black_text_brush;
    xaml_abi::ComPtr<xaml_abi::IBrush> light_divider_brush;
    xaml_abi::ComPtr<xaml_abi::IBrush> dark_divider_brush;
    xaml_abi::ComPtr<xaml_abi::IBrush> transparent_brush;

    std::vector<TrackedStrokeElement> stroke_elements;
    std::vector<TrackedImeTextBlock> ime_text_blocks;
    std::vector<TrackedImeControl> ime_controls;
    std::vector<TrackedImeContainer> ime_containers;
    std::vector<TrackedTrayImage> tray_images;
    std::vector<TrackedAttentionSurface> attention_surfaces;

    xaml_abi::ElementTheme current_theme = xaml_abi::ElementTheme::Default;

    bool saved_fill_original = false;
    bool saved_frame_theme_original = false;
    bool saved_tray_theme_original = false;

    xaml_abi::ComPtr<xaml_abi::IBrush> original_fill_brush;
    double original_fill_opacity = 1.0;
    xaml_abi::ElementTheme original_frame_theme = xaml_abi::ElementTheme::Default;
    xaml_abi::ElementTheme original_tray_theme = xaml_abi::ElementTheme::Default;
};

class TaskbarTapSite final : public IObjectWithSite, public xaml_abi::IVisualTreeServiceCallback2 {
public:
    TaskbarTapSite() noexcept;
    ~TaskbarTapSite() noexcept;

    // IUnknown
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppvObject) override;
    ULONG STDMETHODCALLTYPE AddRef() override;
    ULONG STDMETHODCALLTYPE Release() override;

    // IObjectWithSite
    HRESULT STDMETHODCALLTYPE SetSite(IUnknown* pUnkSite) override;
    HRESULT STDMETHODCALLTYPE GetSite(REFIID riid, void** ppvSite) override;

    // IVisualTreeServiceCallback2
    HRESULT STDMETHODCALLTYPE OnVisualTreeChange(
        xaml_abi::ParentChildRelation relation,
        xaml_abi::VisualElement element,
        xaml_abi::VisualMutationType mutationType) override;

    HRESULT STDMETHODCALLTYPE OnElementStateChanged(
        xaml_abi::InstanceHandle element,
        xaml_abi::VisualElementState elementState,
        LPCWSTR context) override;

private:
    void StartPipeClient() noexcept;
    void StopPipeClient() noexcept;
    void PipeClientLoop() noexcept;

    void DispatchCommand(const TapCommandFrame& frame) noexcept;
    void ApplyCommandToHwndOnUiThread(HWND hwnd, const TapCommandFrame& frame) noexcept;
    void RestoreHwndOnUiThread(HWND hwnd) noexcept;
    void RestoreSingleTaskbar(TrackedTaskbar& tb) noexcept;
    void ApplyStyleToTaskbar(TrackedTaskbar& tb, const TapCommandFrame& frame) noexcept;

    void HandleDesktopWindowXamlSourceAdded(xaml_abi::InstanceHandle handle) noexcept;
    void HandleTaskbarFrameAdded(xaml_abi::InstanceHandle handle) noexcept;
    void HandleLazyChildAdded(xaml_abi::InstanceHandle handle, const wchar_t* elemName, bool isSystemTray) noexcept;
    void HandleElementRemoved(xaml_abi::InstanceHandle handle) noexcept;
    void RefreshXamlSourceContentMap() noexcept;
    void TryResolvePendingFrames() noexcept;

    HWND FindTaskbarHwndForElement(IInspectable* element) noexcept;
    void PopulateTaskbarChildren(TrackedTaskbar& tb) noexcept;
    void CollectImeElementsInSubtree(TrackedTaskbar& tb, xaml_abi::IDependencyObject* subtreeRoot) noexcept;
    void ApplyThemeToImeElements(TrackedTaskbar& tb, xaml_abi::ElementTheme theme) noexcept;
    void RestoreImeElements(TrackedTaskbar& tb) noexcept;

    void TrackTrayImage(TrackedTaskbar& tb, IInspectable* elem, xaml_abi::InstanceHandle handle) noexcept;
    void ApplyThemeToTrayImages(TrackedTaskbar& tb, xaml_abi::ElementTheme theme) noexcept;
    void ApplySingleTrayImageTheme(TrackedTrayImage& item, xaml_abi::ElementTheme theme) noexcept;
    void StartTrayImageCapture(HWND taskbarHwnd, xaml_abi::ComPtr<xaml_abi::ICoreDispatcher> dispatcher, TrackedTrayImage& item) noexcept;
    void FinishTrayImageCaptureOnUiThread(
        HWND taskbarHwnd,
        void* imageIdentity,
        uint64_t expectedGeneration,
        TrayImageClass classification,
        int32_t width,
        int32_t height,
        std::vector<uint8_t> invertedPixels) noexcept;
    void OnTrayImageSourceChanged(HWND taskbarHwnd, void* imageIdentity) noexcept;
    void RestoreAndUnregisterTrayImages(TrackedTaskbar& tb) noexcept;

    void TrackStrokeElement(TrackedTaskbar& tb, IInspectable* elem, xaml_abi::InstanceHandle handle, bool isScreenEdge) noexcept;
    void ApplyDividerStyle(TrackedTaskbar& tb, bool hideBorder, xaml_abi::ElementTheme theme) noexcept;
    void RestoreStrokeElements(TrackedTaskbar& tb) noexcept;
    void TrackAttentionSurface(TrackedTaskbar& tb, IInspectable* elem, xaml_abi::InstanceHandle handle) noexcept;
    void UnregisterAttentionSurfaces(TrackedTaskbar& tb) noexcept;
    xaml_abi::ComPtr<xaml_abi::IBrush> EnsureTransparentBrush(TrackedTaskbar& tb) noexcept;
    void CaptureOriginalsIfMissing(TrackedTaskbar& tb) noexcept;

    xaml_abi::ComPtr<xaml_abi::IVisualTreeHelperStatics> GetVisualTreeHelper() noexcept;
    xaml_abi::ComPtr<xaml_abi::ISolidColorBrushFactory> GetSolidBrushFactory() noexcept;
    xaml_abi::ComPtr<xaml_abi::IWriteableBitmapFactory> GetWriteableBitmapFactory() noexcept;
    xaml_abi::ComPtr<IInspectable> GetImageSourceProperty() noexcept;
    xaml_abi::ComPtr<IInspectable> GetBorderBackgroundProperty() noexcept;
    xaml_abi::ComPtr<IInspectable> GetBorderBorderBrushProperty() noexcept;
    xaml_abi::ComPtr<IInspectable> GetShapeFillProperty() noexcept;
    xaml_abi::ComPtr<IInspectable> GetShapeStrokeProperty() noexcept;

    static void* GetComIdentity(IUnknown* unk) noexcept;
    static bool IsTaskbarWindowClass(HWND hwnd) noexcept;
    static void ApplyWindowAccent(HWND hwnd, TaskbarAppearanceMode mode, uint32_t colorArgb) noexcept;

    std::atomic<long> ref_count_{1};
    std::mutex mutex_;

    xaml_abi::ComPtr<IUnknown> site_;
    xaml_abi::ComPtr<xaml_abi::IXamlDiagnostics> diagnostics_;
    xaml_abi::ComPtr<xaml_abi::IVisualTreeService> visual_tree_service_;
    xaml_abi::ComPtr<xaml_abi::IVisualTreeHelperStatics> vth_statics_;
    xaml_abi::ComPtr<xaml_abi::ISolidColorBrushFactory> solid_brush_factory_;
    xaml_abi::ComPtr<xaml_abi::IWriteableBitmapFactory> writeable_bitmap_factory_;
    xaml_abi::ComPtr<IInspectable> image_source_property_;
    xaml_abi::ComPtr<IInspectable> border_bg_property_;
    xaml_abi::ComPtr<IInspectable> border_brush_property_;
    xaml_abi::ComPtr<IInspectable> shape_fill_property_;
    xaml_abi::ComPtr<IInspectable> shape_stroke_property_;

    std::vector<TrackedXamlSource> tracked_xaml_sources_;
    std::unordered_map<void*, HWND> source_content_to_hwnd_;
    std::unordered_map<xaml_abi::InstanceHandle, void*> source_handle_to_content_id_;
    std::unordered_map<HWND, TrackedTaskbar> taskbars_;
    std::unordered_map<HWND, TapCommandFrame> last_commands_;
    std::vector<xaml_abi::InstanceHandle> pending_frame_handles_;
    bool has_broadcast_command_ = false;
    TapCommandFrame last_broadcast_command_{};

    std::atomic<bool> stop_pipe_{false};
    HANDLE pipe_handle_ = INVALID_HANDLE_VALUE;
    std::thread pipe_thread_;
};

} // namespace adaptive_taskbar

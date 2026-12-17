#pragma once

#include <windows.h>
#include <inspectable.h>
#include <ocidl.h>
#include <roapi.h>
#include <winstring.h>
#include <cstdint>

namespace xaml_abi {

// All GUIDs and vtable layouts below are verified verbatim against
// Microsoft Windows 11 SDK 10.0.26100.0 (xamlOM.h, windows.ui.xaml*.h, windows.ui.core.h).

using InstanceHandle = uint64_t;

enum class VisualMutationType : int {
    Add = 0,
    Remove = 1
};

enum class VisualElementState : int {
    ErrorResolved = 0,
    ErrorResourceNotFound = 1,
    ErrorInvalidResource = 2
};

struct SourceInfo {
    BSTR FileName;
    unsigned int LineNumber;
    unsigned int ColumnNumber;
    unsigned int CharPosition;
    BSTR Hash;
};

struct ParentChildRelation {
    InstanceHandle Parent;
    InstanceHandle Child;
    unsigned int ChildIndex;
};

struct VisualElement {
    InstanceHandle Handle;
    SourceInfo SrcInfo;
    BSTR Type;
    BSTR Name;
    unsigned int NumChildren;
};

struct WinUIColor {
    uint8_t A;
    uint8_t R;
    uint8_t G;
    uint8_t B;
};

struct WinUISize {
    float Width;
    float Height;
};

struct WinUIPoint {
    float X;
    float Y;
};

struct WinUIRect {
    float X;
    float Y;
    float Width;
    float Height;
};

struct WinUIThickness {
    double Left;
    double Top;
    double Right;
    double Bottom;
};

enum class ElementTheme : int {
    Default = 0,
    Light = 1,
    Dark = 2
};

enum class CoreDispatcherPriority : int {
    Idle = -2,
    Low = -1,
    Normal = 0,
    High = 1
};

enum class AsyncStatus : int {
    Started = 0,
    Completed = 1,
    Canceled = 2,
    Error = 3
};

// {AA7A8931-80E4-4FEC-8F3B-553F87B4966E}
constexpr GUID IID_IVisualTreeServiceCallback =
    {0xAA7A8931, 0x80E4, 0x4FEC, {0x8F, 0x3B, 0x55, 0x3F, 0x87, 0xB4, 0x96, 0x6E}};

struct IVisualTreeServiceCallback : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE OnVisualTreeChange(
        ParentChildRelation relation,
        VisualElement element,
        VisualMutationType mutationType) = 0;
};

// {BAD9EB88-AE77-4397-B948-5FA2DB0A19EA}
constexpr GUID IID_IVisualTreeServiceCallback2 =
    {0xBAD9EB88, 0xAE77, 0x4397, {0xB9, 0x48, 0x5F, 0xA2, 0xDB, 0x0A, 0x19, 0xEA}};

struct IVisualTreeServiceCallback2 : public IVisualTreeServiceCallback {
    virtual HRESULT STDMETHODCALLTYPE OnElementStateChanged(
        InstanceHandle element,
        VisualElementState elementState,
        LPCWSTR context) = 0;
};

// {A593B11A-D17F-48BB-8F66-83910731C8A5}
constexpr GUID IID_IVisualTreeService =
    {0xA593B11A, 0xD17F, 0x48BB, {0x8F, 0x66, 0x83, 0x91, 0x07, 0x31, 0xC8, 0xA5}};

struct IVisualTreeService : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE AdviseVisualTreeChange(IVisualTreeServiceCallback* pCallback) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnadviseVisualTreeChange(IVisualTreeServiceCallback* pCallback) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetEnums(unsigned int* pCount, void** ppEnums) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateInstance(BSTR typeName, BSTR value, InstanceHandle* pInstanceHandle) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPropertyValuesChain(InstanceHandle instanceHandle, unsigned int* pSourceCount, void** ppPropertySources, unsigned int* pPropertyCount, void** ppPropertyValues) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetProperty(InstanceHandle instanceHandle, InstanceHandle value, unsigned int propertyIndex) = 0;
    virtual HRESULT STDMETHODCALLTYPE ClearProperty(InstanceHandle instanceHandle, unsigned int propertyIndex) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCollectionCount(InstanceHandle instanceHandle, unsigned int* pCollectionSize) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCollectionElements(InstanceHandle instanceHandle, unsigned int startIndex, unsigned int* pElementCount, void** ppElementValues) = 0;
    virtual HRESULT STDMETHODCALLTYPE AddChild(InstanceHandle parent, InstanceHandle child, unsigned int index) = 0;
    virtual HRESULT STDMETHODCALLTYPE RemoveChild(InstanceHandle parent, unsigned int index) = 0;
    virtual HRESULT STDMETHODCALLTYPE ClearChildren(InstanceHandle parent) = 0;
};

// {18C9E2B6-3F43-4116-9F2B-FF935D7770D2}
constexpr GUID IID_IXamlDiagnostics =
    {0x18C9E2B6, 0x3F43, 0x4116, {0x9F, 0x2B, 0xFF, 0x93, 0x5D, 0x77, 0x70, 0xD2}};

struct IXamlDiagnostics : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetDispatcher(IInspectable** ppDispatcher) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetUiLayer(IInspectable** ppLayer) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetApplication(IInspectable** ppApplication) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetIInspectableFromHandle(InstanceHandle instanceHandle, IInspectable** ppInstance) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetHandleFromIInspectable(IInspectable* pInstance, InstanceHandle* pHandle) = 0;
    virtual HRESULT STDMETHODCALLTYPE HitTest(RECT rect, unsigned int* pCount, InstanceHandle** ppInstanceHandles) = 0;
    virtual HRESULT STDMETHODCALLTYPE RegisterInstance(IInspectable* pInstance, InstanceHandle* pInstanceHandle) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetInitializationData(BSTR* pInitializationData) = 0;
};

// {3CBCF1BF-2F76-4E9C-96AB-E84B37972554}
constexpr GUID IID_IDesktopWindowXamlSourceNative =
    {0x3CBCF1BF, 0x2F76, 0x4E9C, {0x96, 0xAB, 0xE8, 0x4B, 0x37, 0x97, 0x25, 0x54}};

struct IDesktopWindowXamlSourceNative : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE AttachToWindow(HWND parentWnd) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_WindowHandle(HWND* hWnd) = 0;
};

// {D585BFE1-00FF-51BE-BA1D-A1329956EA0A}
constexpr GUID IID_IDesktopWindowXamlSource =
    {0xD585BFE1, 0x00FF, 0x51BE, {0xBA, 0x1D, 0xA1, 0x32, 0x99, 0x56, 0xEA, 0x0A}};

struct IUIElement;
struct IDependencyObject;
struct ICoreDispatcher;
struct IBrush;

struct IDesktopWindowXamlSource : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Content(IUIElement** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Content(IUIElement* value) = 0;
};

// {D1F276C4-98D8-4636-BF49-EB79507548E9}
constexpr GUID IID_IDispatchedHandler =
    {0xD1F276C4, 0x98D8, 0x4636, {0xBF, 0x49, 0xEB, 0x79, 0x50, 0x75, 0x48, 0xE9}};

struct IDispatchedHandler : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Invoke(void) = 0;
};

// {60DB2FA8-B705-4FDE-A7D6-EBBB1891D39E}
constexpr GUID IID_ICoreDispatcher =
    {0x60DB2FA8, 0xB705, 0x4FDE, {0xA7, 0xD6, 0xEB, 0xBB, 0x18, 0x91, 0xD3, 0x9E}};

struct ICoreDispatcher : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_HasThreadAccess(boolean* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE ProcessEvents(int options) = 0;
    virtual HRESULT STDMETHODCALLTYPE RunAsync(CoreDispatcherPriority priority, IDispatchedHandler* agileCallback, IInspectable** asyncAction) = 0;
    virtual HRESULT STDMETHODCALLTYPE RunIdleAsync(IUnknown* agileCallback, IInspectable** asyncAction) = 0;
};

// {5C526665-F60E-4912-AF59-5FE0680F089D}
constexpr GUID IID_IDependencyObject =
    {0x5C526665, 0xF60E, 0x4912, {0xAF, 0x59, 0x5F, 0xE0, 0x68, 0x0F, 0x08, 0x9D}};

struct IDependencyObject : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE GetValue(IInspectable* dp, IInspectable** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetValue(IInspectable* dp, IInspectable* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE ClearValue(IInspectable* dp) = 0;
    virtual HRESULT STDMETHODCALLTYPE ReadLocalValue(IInspectable* dp, IInspectable** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetAnimationBaseValue(IInspectable* dp, IInspectable** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Dispatcher(ICoreDispatcher** value) = 0;
};

// {45883D16-27BF-4BC1-AC26-94C1601F3A49}
constexpr GUID IID_IDependencyPropertyChangedCallback =
    {0x45883D16, 0x27BF, 0x4BC1, {0xAC, 0x26, 0x94, 0xC1, 0x60, 0x1F, 0x3A, 0x49}};

struct IDependencyPropertyChangedCallback : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Invoke(IDependencyObject* sender, IInspectable* dp) = 0;
};

// {29FED85D-3D22-43A1-ADD0-17027C08B212}
constexpr GUID IID_IDependencyObject2 =
    {0x29FED85D, 0x3D22, 0x43A1, {0xAD, 0xD0, 0x17, 0x02, 0x7C, 0x08, 0xB2, 0x12}};

struct IDependencyObject2 : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE RegisterPropertyChangedCallback(
        IInspectable* dp,
        IDependencyPropertyChangedCallback* callback,
        int64_t* result) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterPropertyChangedCallback(
        IInspectable* dp,
        int64_t token) = 0;
};

// {676D0BE9-B65C-41C6-BA40-58CF87F201C1}
constexpr GUID IID_IUIElement =
    {0x676D0BE9, 0xB65C, 0x41C6, {0xBA, 0x40, 0x58, 0xCF, 0x87, 0xF2, 0x01, 0xC1}};

struct IUIElement : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_DesiredSize(WinUISize* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_AllowDrop(boolean* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_AllowDrop(boolean value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Opacity(double* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Opacity(double value) = 0;
};

// {A391D09B-4A99-4B7C-9D8D-6FA5D01F6FBF}
constexpr GUID IID_IFrameworkElement =
    {0xA391D09B, 0x4A99, 0x4B7C, {0x9D, 0x8D, 0x6F, 0xA5, 0xD0, 0x1F, 0x6F, 0xBF}};

struct IFrameworkElement : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Triggers(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Resources(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Resources(IInspectable* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Tag(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Tag(IInspectable* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Language(HSTRING* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Language(HSTRING value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ActualWidth(double* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ActualHeight(double* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Width(double* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Width(double value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Height(double* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Height(double value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_MinWidth(double* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_MinWidth(double value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_MaxWidth(double* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_MaxWidth(double value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_MinHeight(double* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_MinHeight(double value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_MaxHeight(double* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_MaxHeight(double value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_HorizontalAlignment(int* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_HorizontalAlignment(int value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_VerticalAlignment(int* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_VerticalAlignment(int value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Margin(WinUIThickness* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Margin(WinUIThickness value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Name(HSTRING* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Name(HSTRING value) = 0;
};

// {F19104BE-422A-4904-A52F-EE72010429E5}
constexpr GUID IID_IFrameworkElement2 =
    {0xF19104BE, 0x422A, 0x4904, {0xA5, 0x2F, 0xEE, 0x72, 0x01, 0x04, 0x29, 0xE5}};

struct IFrameworkElement2 : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_RequestedTheme(ElementTheme* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_RequestedTheme(ElementTheme value) = 0;
};

// {8806A321-1E06-422C-A1CC-01696559E021}
constexpr GUID IID_IBrush =
    {0x8806A321, 0x1E06, 0x422C, {0xA1, 0xCC, 0x01, 0x69, 0x65, 0x59, 0xE0, 0x21}};

struct IBrush : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Opacity(double* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Opacity(double value) = 0;
};

// {786F2B75-9AA0-454D-AE06-A2466E37C832}
constexpr GUID IID_IShape =
    {0x786F2B75, 0x9AA0, 0x454D, {0xAE, 0x06, 0xA2, 0x46, 0x6E, 0x37, 0xC8, 0x32}};

struct IShape : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Fill(IBrush** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Fill(IBrush* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Stroke(IBrush** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Stroke(IBrush* value) = 0;
};

// {1D7B4C55-9DF3-48DC-9194-9D306FAA6089}
constexpr GUID IID_IShapeStatics =
    {0x1D7B4C55, 0x9DF3, 0x48DC, {0x91, 0x94, 0x9D, 0x30, 0x6F, 0xAA, 0x60, 0x89}};

struct IShapeStatics : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_FillProperty(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_StrokeProperty(IInspectable** value) = 0;
};

// {9D850850-66F3-48DF-9A8F-824BD5E070AF}
constexpr GUID IID_ISolidColorBrush =
    {0x9D850850, 0x66F3, 0x48DF, {0x9A, 0x8F, 0x82, 0x4B, 0xD5, 0xE0, 0x70, 0xAF}};

struct ISolidColorBrush : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Color(WinUIColor* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Color(WinUIColor value) = 0;
};

// {D935CE0C-86F5-4DA6-8A27-B1619EF7F92B}
constexpr GUID IID_ISolidColorBrushFactory =
    {0xD935CE0C, 0x86F5, 0x4DA6, {0x8A, 0x27, 0xB1, 0x61, 0x9E, 0xF7, 0xF9, 0x2B}};

struct ISolidColorBrushFactory : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE CreateInstanceWithColor(WinUIColor color, ISolidColorBrush** value) = 0;
};

// {797C4539-45BD-4633-A044-BFB02EF5170F}
constexpr GUID IID_IBorder =
    {0x797C4539, 0x45BD, 0x4633, {0xA0, 0x44, 0xBF, 0xB0, 0x2E, 0xF5, 0x17, 0x0F}};

struct IBorder : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_BorderBrush(IBrush** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_BorderBrush(IBrush* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_BorderThickness(WinUIThickness* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_BorderThickness(WinUIThickness value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Background(IBrush** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Background(IBrush* value) = 0;
};

// {B81D1639-E911-4FD7-A4C4-B9C7F008B7FC}
constexpr GUID IID_IBorderStatics =
    {0xB81D1639, 0xE911, 0x4FD7, {0xA4, 0xC4, 0xB9, 0xC7, 0xF0, 0x08, 0xB7, 0xFC}};

struct IBorderStatics : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_BorderBrushProperty(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_BorderThicknessProperty(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_BackgroundProperty(IInspectable** value) = 0;
};

// {AE2D9271-3B4A-45FC-8468-F7949548F4D5}
constexpr GUID IID_ITextBlock =
    {0xAE2D9271, 0x3B4A, 0x45FC, {0x84, 0x68, 0xF7, 0x94, 0x95, 0x48, 0xF4, 0xD5}};

struct ITextBlock : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_FontSize(double* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_FontSize(double value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_FontFamily(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_FontFamily(IInspectable* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_FontWeight(uint16_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_FontWeight(uint16_t value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_FontStyle(int* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_FontStyle(int value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_FontStretch(int* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_FontStretch(int value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_CharacterSpacing(int32_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_CharacterSpacing(int32_t value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Foreground(IBrush** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Foreground(IBrush* value) = 0;
};

// {A8912263-2951-4F58-A9C5-5A134EAA7F07}
constexpr GUID IID_IControl =
    {0xA8912263, 0x2951, 0x4F58, {0xA9, 0xC5, 0x5A, 0x13, 0x4E, 0xAA, 0x7F, 0x07}};

struct IControl : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_FontSize(double* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_FontSize(double value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_FontFamily(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_FontFamily(IInspectable* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_FontWeight(uint16_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_FontWeight(uint16_t value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_FontStyle(int* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_FontStyle(int value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_FontStretch(int* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_FontStretch(int value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_CharacterSpacing(int32_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_CharacterSpacing(int32_t value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Foreground(IBrush** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Foreground(IBrush* value) = 0;
};

// {E75758C4-D25D-4B1D-971F-596F17F12BAA}
constexpr GUID IID_IVisualTreeHelperStatics =
    {0xE75758C4, 0xD25D, 0x4B1D, {0x97, 0x1F, 0x59, 0x6F, 0x17, 0xF1, 0x2B, 0xAA}};

struct IVisualTreeHelperStatics : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE FindElementsInHostCoordinatesPoint(WinUIPoint p, IUIElement* subtree, IInspectable** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE FindElementsInHostCoordinatesRect(WinUIRect r, IUIElement* subtree, IInspectable** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE FindAllElementsInHostCoordinatesPoint(WinUIPoint p, IUIElement* subtree, boolean includeAll, IInspectable** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE FindAllElementsInHostCoordinatesRect(WinUIRect r, IUIElement* subtree, boolean includeAll, IInspectable** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetChild(IDependencyObject* reference, int32_t childIndex, IDependencyObject** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetChildrenCount(IDependencyObject* reference, int32_t* result) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetParent(IDependencyObject* reference, IDependencyObject** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE DisconnectChildrenRecursive(IUIElement* element) = 0;
};

// {737EF309-EA41-4D96-A71C-98E98EFCAB07}
constexpr GUID IID_IImageSource =
    {0x737EF309, 0xEA41, 0x4D96, {0xA7, 0x1C, 0x98, 0xE9, 0x8E, 0xFC, 0xAB, 0x07}};

struct IImageSource : public IInspectable {
};

// {495B7402-9AF3-4E50-AA90-03388F3086D2}
constexpr GUID IID_IImage =
    {0x495B7402, 0x9AF3, 0x4E50, {0xAA, 0x90, 0x03, 0x38, 0x8F, 0x30, 0x86, 0xD2}};

struct IImage : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Source(IImageSource** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Source(IImageSource* value) = 0;
};

// {89903772-C336-43D1-9D51-C3BBD5D5D691}
constexpr GUID IID_IImageStatics =
    {0x89903772, 0xC336, 0x43D1, {0x9D, 0x51, 0xC3, 0xBB, 0xD5, 0xD5, 0xD6, 0x91}};

struct IImageStatics : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_SourceProperty(IInspectable** value) = 0;
};

// {905A0FE0-BC53-11DF-8C49-001E4FC686DA}
constexpr GUID IID_IBuffer =
    {0x905A0FE0, 0xBC53, 0x11DF, {0x8C, 0x49, 0x00, 0x1E, 0x4F, 0xC6, 0x86, 0xDA}};

struct IBuffer : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Capacity(uint32_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Length(uint32_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Length(uint32_t value) = 0;
};

// {905A0FEF-BC53-11DF-8C49-001E4FC686DA}
constexpr GUID IID_IBufferByteAccess =
    {0x905A0FEF, 0xBC53, 0x11DF, {0x8C, 0x49, 0x00, 0x1E, 0x4F, 0xC6, 0x86, 0xDA}};

struct IBufferByteAccess : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Buffer(uint8_t** value) = 0;
};

struct IAsyncAction;

// {A4ED5C81-76C9-40BD-8BE6-B1D90FB20AE7}
constexpr GUID IID_IAsyncActionCompletedHandler =
    {0xA4ED5C81, 0x76C9, 0x40BD, {0x8B, 0xE6, 0xB1, 0xD9, 0x0F, 0xB2, 0x0A, 0xE7}};

struct IAsyncActionCompletedHandler : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Invoke(IAsyncAction* action, AsyncStatus status) = 0;
};

// {5A648006-843A-4DA9-865B-9D26E5DFAD7B}
constexpr GUID IID_IAsyncAction =
    {0x5A648006, 0x843A, 0x4DA9, {0x86, 0x5B, 0x9D, 0x26, 0xE5, 0xDF, 0xAD, 0x7B}};

struct IAsyncAction : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE put_Completed(IAsyncActionCompletedHandler* handler) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Completed(IAsyncActionCompletedHandler** handler) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetResults(void) = 0;
};

struct IAsyncOperation_IBuffer;

// {51C3D2FD-B8A1-5620-B746-7EE6D533ACA3}
constexpr GUID IID_IAsyncOperationCompletedHandler_IBuffer =
    {0x51C3D2FD, 0xB8A1, 0x5620, {0xB7, 0x46, 0x7E, 0xE6, 0xD5, 0x33, 0xAC, 0xA3}};

struct IAsyncOperationCompletedHandler_IBuffer : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Invoke(IAsyncOperation_IBuffer* op, AsyncStatus status) = 0;
};

// {3BEE8834-B9A7-5A80-A746-5EF097227878}
constexpr GUID IID_IAsyncOperation_IBuffer =
    {0x3BEE8834, 0xB9A7, 0x5A80, {0xA7, 0x46, 0x5E, 0xF0, 0x97, 0x22, 0x78, 0x78}};

struct IAsyncOperation_IBuffer : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE put_Completed(IAsyncOperationCompletedHandler_IBuffer* handler) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Completed(IAsyncOperationCompletedHandler_IBuffer** handler) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetResults(IBuffer** results) = 0;
};

// {500DEE81-893C-4C0A-8FEC-4678AC717589}
constexpr GUID IID_IRenderTargetBitmap =
    {0x500DEE81, 0x893C, 0x4C0A, {0x8F, 0xEC, 0x46, 0x78, 0xAC, 0x71, 0x75, 0x89}};

struct IRenderTargetBitmap : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_PixelWidth(int32_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_PixelHeight(int32_t* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE RenderAsync(IUIElement* element, IAsyncAction** returnValue) = 0;
    virtual HRESULT STDMETHODCALLTYPE RenderScaledAsync(IUIElement* element, int32_t scaledWidth, int32_t scaledHeight, IAsyncAction** returnValue) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPixelsAsync(IAsyncOperation_IBuffer** returnValue) = 0;
};

// {BF0B7E6F-DF7C-4A85-8413-A1216285835C}
constexpr GUID IID_IWriteableBitmap =
    {0xBF0B7E6F, 0xDF7C, 0x4A85, {0x84, 0x13, 0xA1, 0x21, 0x62, 0x85, 0x83, 0x5C}};

struct IWriteableBitmap : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_PixelBuffer(IBuffer** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE Invalidate(void) = 0;
};

// {5563EBB1-3EF2-42C5-9C6D-1CF5DCC041FF}
constexpr GUID IID_IWriteableBitmapFactory =
    {0x5563EBB1, 0x3EF2, 0x42C5, {0x9C, 0x6D, 0x1C, 0xF5, 0xDC, 0xC0, 0x41, 0xFF}};

struct IWriteableBitmapFactory : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE CreateInstanceWithDimensions(int32_t pixelWidth, int32_t pixelHeight, IWriteableBitmap** value) = 0;
};

// Minimal RAII COM smart pointer (zero external WRL/ATL dependency)
template <typename T>
class ComPtr {
public:
    ComPtr() noexcept = default;
    ComPtr(std::nullptr_t) noexcept {}
    ~ComPtr() noexcept { Reset(); }

    ComPtr(const ComPtr& other) noexcept : ptr_(other.ptr_) {
        if (ptr_) ptr_->AddRef();
    }
    ComPtr& operator=(const ComPtr& other) noexcept {
        if (this != &other) {
            Reset();
            ptr_ = other.ptr_;
            if (ptr_) ptr_->AddRef();
        }
        return *this;
    }
    ComPtr(ComPtr&& other) noexcept : ptr_(other.ptr_) {
        other.ptr_ = nullptr;
    }
    ComPtr& operator=(ComPtr&& other) noexcept {
        if (this != &other) {
            Reset();
            ptr_ = other.ptr_;
            other.ptr_ = nullptr;
        }
        return *this;
    }

    void Reset() noexcept {
        if (ptr_) {
            ptr_->Release();
            ptr_ = nullptr;
        }
    }

    T* Get() const noexcept { return ptr_; }
    T* operator->() const noexcept { return ptr_; }
    explicit operator bool() const noexcept { return ptr_ != nullptr; }

    T** Put() noexcept {
        Reset();
        return &ptr_;
    }

    void** PutVoid() noexcept {
        Reset();
        return reinterpret_cast<void**>(&ptr_);
    }

    void Attach(T* p) noexcept {
        Reset();
        ptr_ = p;
    }

private:
    T* ptr_ = nullptr;
};

} // namespace xaml_abi

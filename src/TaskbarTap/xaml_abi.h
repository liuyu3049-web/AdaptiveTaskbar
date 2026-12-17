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

struct WinUIVector2 {
    float X;
    float Y;
};

struct WinUIVector3 {
    float X;
    float Y;
    float Z;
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

struct ICompositionBrush;
struct ICompositionColorBrush;
struct ICompositionMaskBrush;
struct IVisual;
struct ISpriteVisual;
struct ICompositor;

// {AB0D7608-30C0-40E9-B568-B60A6BD1FB46}
constexpr GUID IID_ICompositionBrush =
    {0xAB0D7608, 0x30C0, 0x40E9, {0xB5, 0x68, 0xB6, 0x0A, 0x6B, 0xD1, 0xFB, 0x46}};

struct ICompositionBrush : public IInspectable {
};

// {2B264C5E-BF35-4831-8642-CF70C20FFF2F}
constexpr GUID IID_ICompositionColorBrush =
    {0x2B264C5E, 0xBF35, 0x4831, {0x86, 0x42, 0xCF, 0x70, 0xC2, 0x0F, 0xFF, 0x2F}};

struct ICompositionColorBrush : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Color(WinUIColor* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Color(WinUIColor value) = 0;
};

// {522CF09E-BE6B-4F41-BE49-F9226D471B4A}
constexpr GUID IID_ICompositionMaskBrush =
    {0x522CF09E, 0xBE6B, 0x4F41, {0xBE, 0x49, 0xF9, 0x22, 0x6D, 0x47, 0x1B, 0x4A}};

struct ICompositionMaskBrush : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Mask(ICompositionBrush** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Mask(ICompositionBrush* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Source(ICompositionBrush** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Source(ICompositionBrush* value) = 0;
};

// {06EBE792-47C2-4D92-A488-8CD685D06ACA}
constexpr GUID IID_IImage3 =
    {0x06EBE792, 0x47C2, 0x4D92, {0xA4, 0x88, 0x8C, 0xD6, 0x85, 0xD0, 0x6A, 0xCA}};

struct IImage3 : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE GetAlphaMask(ICompositionBrush** value) = 0;
};

// {BCB4AD45-7609-4550-934F-16002A68FDED}
constexpr GUID IID_ICompositionObject =
    {0xBCB4AD45, 0x7609, 0x4550, {0x93, 0x4F, 0x16, 0x00, 0x2A, 0x68, 0xFD, 0xED}};

struct ICompositionObject : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Compositor(ICompositor** value) = 0;
};

// {117E202D-A859-4C89-873B-C2AA566788E3}
constexpr GUID IID_IVisual =
    {0x117E202D, 0xA859, 0x4C89, {0x87, 0x3B, 0xC2, 0xAA, 0x56, 0x67, 0x88, 0xE3}};

struct IVisual : public IInspectable {
};

// {3052B611-56C3-4C3E-8BF3-F6E1AD473F06}
constexpr GUID IID_IVisual2 =
    {0x3052B611, 0x56C3, 0x4C3E, {0x8B, 0xF3, 0xF6, 0xE1, 0xAD, 0x47, 0x3F, 0x06}};

struct IVisual2 : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_ParentForTransform(IVisual** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_ParentForTransform(IVisual* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_RelativeOffsetAdjustment(WinUIVector3* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_RelativeOffsetAdjustment(WinUIVector3 value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_RelativeSizeAdjustment(WinUIVector2* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_RelativeSizeAdjustment(WinUIVector2 value) = 0;
};

// {08E05581-1AD1-4F97-9757-402D76E4233B}
constexpr GUID IID_ISpriteVisual =
    {0x08E05581, 0x1AD1, 0x4F97, {0x97, 0x57, 0x40, 0x2D, 0x76, 0xE4, 0x23, 0x3B}};

struct ISpriteVisual : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Brush(ICompositionBrush** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Brush(ICompositionBrush* value) = 0;
};

// {B403CA50-7F8C-4E83-985F-CC45060036D8}
constexpr GUID IID_ICompositor =
    {0xB403CA50, 0x7F8C, 0x4E83, {0x98, 0x5F, 0xCC, 0x45, 0x06, 0x00, 0x36, 0xD8}};

struct ICompositor : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE CreateColorKeyFrameAnimation(IInspectable** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateColorBrush(ICompositionColorBrush** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateColorBrushWithColor(WinUIColor color, ICompositionColorBrush** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateContainerVisual(IInspectable** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateCubicBezierEasingFunction(WinUIVector2 cp1, WinUIVector2 cp2, IInspectable** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateEffectFactory(IInspectable* graphicsEffect, IInspectable** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateEffectFactoryWithProperties(IInspectable* graphicsEffect, IInspectable* animatableProperties, IInspectable** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateExpressionAnimation(IInspectable** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateExpressionAnimationWithExpression(HSTRING expression, IInspectable** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateInsetClip(IInspectable** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateInsetClipWithInsets(float l, float t, float r, float b, IInspectable** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateLinearEasingFunction(IInspectable** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreatePropertySet(IInspectable** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateQuaternionKeyFrameAnimation(IInspectable** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateScalarKeyFrameAnimation(IInspectable** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateScopedBatch(int batchType, IInspectable** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateSpriteVisual(ISpriteVisual** result) = 0;
};

// {735081DC-5E24-45DA-A38F-E32CC349A9A0}
constexpr GUID IID_ICompositor2 =
    {0x735081DC, 0x5E24, 0x45DA, {0xA3, 0x8F, 0xE3, 0x2C, 0xC3, 0x49, 0xA9, 0xA0}};

struct ICompositor2 : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE CreateAmbientLight(IInspectable** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateAnimationGroup(IInspectable** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateBackdropBrush(IInspectable** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateDistantLight(IInspectable** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateDropShadow(IInspectable** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateImplicitAnimationCollection(IInspectable** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateLayerVisual(IInspectable** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateMaskBrush(ICompositionMaskBrush** result) = 0;
};

// {08C92B38-EC99-4C55-BC85-A1C180B27646}
constexpr GUID IID_IElementCompositionPreviewStatics =
    {0x08C92B38, 0xEC99, 0x4C55, {0xBC, 0x85, 0xA1, 0xC1, 0x80, 0xB2, 0x76, 0x46}};

struct IElementCompositionPreviewStatics : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE GetElementVisual(IUIElement* element, IVisual** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetElementChildVisual(IUIElement* element, IVisual** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetElementChildVisual(IUIElement* element, IVisual* visual) = 0;
};

// {B618FD7B-32D0-4970-9C42-7C039AC7BE78}
constexpr GUID IID_IAutomationPropertiesStatics =
    {0xB618FD7B, 0x32D0, 0x4970, {0x9C, 0x42, 0x7C, 0x03, 0x9A, 0xC7, 0xBE, 0x78}};

struct IAutomationPropertiesStatics : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_AcceleratorKeyProperty(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetAcceleratorKey(IDependencyObject* element, HSTRING* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetAcceleratorKey(IDependencyObject* element, HSTRING value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_AccessKeyProperty(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetAccessKey(IDependencyObject* element, HSTRING* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetAccessKey(IDependencyObject* element, HSTRING value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_AutomationIdProperty(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetAutomationId(IDependencyObject* element, HSTRING* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetAutomationId(IDependencyObject* element, HSTRING value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_HelpTextProperty(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetHelpText(IDependencyObject* element, HSTRING* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetHelpText(IDependencyObject* element, HSTRING value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsRequiredForFormProperty(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetIsRequiredForForm(IDependencyObject* element, boolean* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetIsRequiredForForm(IDependencyObject* element, boolean value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ItemStatusProperty(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetItemStatus(IDependencyObject* element, HSTRING* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetItemStatus(IDependencyObject* element, HSTRING value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ItemTypeProperty(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetItemType(IDependencyObject* element, HSTRING* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetItemType(IDependencyObject* element, HSTRING value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_LabeledByProperty(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetLabeledBy(IDependencyObject* element, IUIElement** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetLabeledBy(IDependencyObject* element, IUIElement* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_NameProperty(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetName(IDependencyObject* element, HSTRING* value) = 0;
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

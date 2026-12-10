#include "taskbar_tap_site.h"

#include <atomic>
#include <new>

namespace adaptive_taskbar {

std::atomic<long> g_dllRefCount{0};

class TaskbarTapClassFactory final : public IClassFactory {
public:
    TaskbarTapClassFactory() noexcept { ++g_dllRefCount; }
    ~TaskbarTapClassFactory() noexcept { --g_dllRefCount; }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppvObject) override {
        if (!ppvObject) return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_IClassFactory) {
            *ppvObject = static_cast<IClassFactory*>(this);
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

    HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* pUnkOuter, REFIID riid, void** ppvObject) override {
        if (!ppvObject) return E_POINTER;
        *ppvObject = nullptr;
        if (pUnkOuter != nullptr) return CLASS_E_NOAGGREGATION;

        auto* site = new (std::nothrow) TaskbarTapSite();
        if (!site) return E_OUTOFMEMORY;

        HRESULT hr = site->QueryInterface(riid, ppvObject);
        site->Release();
        return hr;
    }

    HRESULT STDMETHODCALLTYPE LockServer(BOOL fLock) override {
        if (fLock) {
            ++g_dllRefCount;
        } else {
            --g_dllRefCount;
        }
        return S_OK;
    }

private:
    std::atomic<long> ref_count_{1};
};

} // namespace adaptive_taskbar

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID /*lpReserved*/) {
    if (ul_reason_for_call == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
    }
    return TRUE;
}

extern "C" HRESULT STDMETHODCALLTYPE DllGetClassObject(REFCLSID rclsid, REFIID riid, LPVOID* ppv) {
    if (!ppv) return E_POINTER;
    *ppv = nullptr;
    if (rclsid != adaptive_taskbar::CLSID_TaskbarTapSite) {
        return CLASS_E_CLASSNOTAVAILABLE;
    }

    auto* factory = new (std::nothrow) adaptive_taskbar::TaskbarTapClassFactory();
    if (!factory) return E_OUTOFMEMORY;

    HRESULT hr = factory->QueryInterface(riid, ppv);
    factory->Release();
    return hr;
}

extern "C" HRESULT STDMETHODCALLTYPE DllCanUnloadNow(void) {
    return adaptive_taskbar::g_dllRefCount.load() == 0 ? S_OK : S_FALSE;
}

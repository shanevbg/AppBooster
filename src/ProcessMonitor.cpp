#include "appbooster/ProcessMonitor.h"
#include "appbooster/Constants.h"
#include "appbooster/Log.h"

#include <comdef.h>

// ---- EventSink ----

EventSink::EventSink(ProcessMonitor* monitor)
    : m_monitor(monitor) {
}

ULONG STDMETHODCALLTYPE EventSink::AddRef() {
    return InterlockedIncrement(&m_refCount);
}

ULONG STDMETHODCALLTYPE EventSink::Release() {
    LONG count = InterlockedDecrement(&m_refCount);
    if (count == 0) delete this;
    return count;
}

HRESULT STDMETHODCALLTYPE EventSink::QueryInterface(REFIID riid, void** ppv) {
    if (riid == IID_IUnknown || riid == IID_IWbemObjectSink) {
        *ppv = static_cast<IWbemObjectSink*>(this);
        AddRef();
        return S_OK;
    }
    *ppv = nullptr;
    return E_NOINTERFACE;
}

HRESULT STDMETHODCALLTYPE EventSink::Indicate(
    LONG lObjectCount, IWbemClassObject** apObjArray) {

    for (LONG i = 0; i < lObjectCount; ++i) {
        IWbemClassObject* pObj = apObjArray[i];
        if (!pObj) continue;

        // Get TargetInstance property
        VARIANT vtProp;
        VariantInit(&vtProp);
        HRESULT hr = pObj->Get(L"TargetInstance", 0, &vtProp, nullptr, nullptr);
        if (SUCCEEDED(hr) && vtProp.vt == VT_UNKNOWN) {
            IWbemClassObject* pTargetInstance = nullptr;
            hr = vtProp.punkVal->QueryInterface(IID_IWbemClassObject, (void**)&pTargetInstance);
            if (SUCCEEDED(hr) && pTargetInstance) {
                // Get ProcessId
                VARIANT vtPid;
                VariantInit(&vtPid);
                hr = pTargetInstance->Get(L"ProcessId", 0, &vtPid, nullptr, nullptr);
                if (SUCCEEDED(hr) && vtPid.vt == VT_I4) {
                    DWORD pid = (DWORD)vtPid.intVal;
                    if (m_monitor) {
                        m_monitor->OnProcessCreated(pid);
                    }
                }
                VariantClear(&vtPid);
                pTargetInstance->Release();
            }
        }
        VariantClear(&vtProp);
    }

    return WBEM_S_NO_ERROR;
}

HRESULT STDMETHODCALLTYPE EventSink::SetStatus(
    LONG /*lFlags*/, HRESULT /*hResult*/,
    BSTR /*strParam*/, IWbemClassObject* /*pObjParam*/) {
    return WBEM_S_NO_ERROR;
}

// ---- ProcessMonitor ----

ProcessMonitor::ProcessMonitor(HWND hNotifyWnd)
    : m_hNotifyWnd(hNotifyWnd) {
}

ProcessMonitor::~ProcessMonitor() {
    Stop();
}

void ProcessMonitor::OnProcessCreated(DWORD pid) {
    if (m_hNotifyWnd) {
        PostMessageW(m_hNotifyWnd, Constants::WM_PROCESS_EVENT, (WPARAM)pid, 0);
    }
}

bool ProcessMonitor::Start() {
    if (m_running) return true;

    HRESULT hr;

    // Create WbemLocator
    hr = CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER,
        IID_IWbemLocator, (void**)&m_pLocator);
    if (FAILED(hr)) {
        LOG_ERROR(L"Failed to create WbemLocator: 0x%08X", hr);
        return false;
    }

    // Connect to ROOT\CIMV2
    hr = m_pLocator->ConnectServer(
        _bstr_t(L"ROOT\\CIMV2"), nullptr, nullptr, nullptr,
        0, nullptr, nullptr, &m_pServices);
    if (FAILED(hr)) {
        LOG_ERROR(L"Failed to connect to WMI: 0x%08X", hr);
        Stop();
        return false;
    }

    // Set security on proxy
    hr = CoSetProxyBlanket(m_pServices, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr,
        RPC_C_AUTHN_LEVEL_CALL, RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE);
    if (FAILED(hr)) {
        LOG_ERROR(L"Failed to set proxy blanket: 0x%08X", hr);
        Stop();
        return false;
    }

    // Create unsecured apartment
    hr = CoCreateInstance(CLSID_UnsecuredApartment, nullptr, CLSCTX_LOCAL_SERVER,
        IID_IUnsecuredApartment, (void**)&m_pUnsecApp);
    if (FAILED(hr)) {
        LOG_ERROR(L"Failed to create UnsecuredApartment: 0x%08X", hr);
        Stop();
        return false;
    }

    // Create event sink
    m_pSink = new EventSink(this);

    // Create stub sink
    IUnknown* pStubUnk = nullptr;
    hr = m_pUnsecApp->CreateObjectStub(m_pSink, &pStubUnk);
    if (FAILED(hr)) {
        LOG_ERROR(L"Failed to create object stub: 0x%08X", hr);
        Stop();
        return false;
    }

    hr = pStubUnk->QueryInterface(IID_IWbemObjectSink, (void**)&m_pStubSink);
    pStubUnk->Release();
    if (FAILED(hr)) {
        LOG_ERROR(L"Failed to get IWbemObjectSink from stub: 0x%08X", hr);
        Stop();
        return false;
    }

    // Subscribe to process creation events
    hr = m_pServices->ExecNotificationQueryAsync(
        _bstr_t(L"WQL"),
        _bstr_t(L"SELECT * FROM __InstanceCreationEvent WITHIN 1 "
                 L"WHERE TargetInstance ISA 'Win32_Process'"),
        WBEM_FLAG_SEND_STATUS, nullptr, m_pStubSink);
    if (FAILED(hr)) {
        LOG_ERROR(L"Failed to subscribe to process events: 0x%08X", hr);
        Stop();
        return false;
    }

    m_running = true;
    LOG_INFO(L"Process monitor started (WMI event subscription active)");
    return true;
}

void ProcessMonitor::Stop() {
    if (m_pServices && m_pStubSink) {
        m_pServices->CancelAsyncCall(m_pStubSink);
    }

    if (m_pStubSink) { m_pStubSink->Release(); m_pStubSink = nullptr; }
    if (m_pSink) { m_pSink->Release(); m_pSink = nullptr; }
    if (m_pUnsecApp) { m_pUnsecApp->Release(); m_pUnsecApp = nullptr; }
    if (m_pServices) { m_pServices->Release(); m_pServices = nullptr; }
    if (m_pLocator) { m_pLocator->Release(); m_pLocator = nullptr; }

    if (m_running) {
        LOG_INFO(L"Process monitor stopped");
    }
    m_running = false;
}

bool ProcessMonitor::IsRunning() const {
    return m_running;
}

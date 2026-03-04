#pragma once

#include <Windows.h>
#include <Wbemidl.h>

class EventSink;

class ProcessMonitor {
public:
    ProcessMonitor(HWND hNotifyWnd);
    ~ProcessMonitor();

    bool Start();
    void Stop();
    bool IsRunning() const;

    // Called by the event sink -- posts WM_PROCESS_EVENT to the hidden window
    void OnProcessCreated(DWORD pid);

private:
    HWND m_hNotifyWnd = nullptr;
    bool m_running = false;

    IWbemLocator* m_pLocator = nullptr;
    IWbemServices* m_pServices = nullptr;
    EventSink* m_pSink = nullptr;
    IUnsecuredApartment* m_pUnsecApp = nullptr;
    IWbemObjectSink* m_pStubSink = nullptr;
};

// COM event sink implementing IWbemObjectSink
class EventSink : public IWbemObjectSink {
public:
    EventSink(ProcessMonitor* monitor);

    // IUnknown
    ULONG STDMETHODCALLTYPE AddRef() override;
    ULONG STDMETHODCALLTYPE Release() override;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override;

    // IWbemObjectSink
    HRESULT STDMETHODCALLTYPE Indicate(
        LONG lObjectCount,
        IWbemClassObject** apObjArray) override;
    HRESULT STDMETHODCALLTYPE SetStatus(
        LONG lFlags, HRESULT hResult,
        BSTR strParam, IWbemClassObject* pObjParam) override;

private:
    LONG m_refCount = 1;
    ProcessMonitor* m_monitor = nullptr;
};

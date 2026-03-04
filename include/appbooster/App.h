#pragma once

#include <Windows.h>
#include <memory>

class TrayIcon;
class MainWindow;
class SettingsManager;
class RuleManager;
class ProcessMonitor;
class PriorityEnforcer;

class App {
public:
    static App& Instance();

    int Run(HINSTANCE hInstance, int nCmdShow);
    void Quit();

    HINSTANCE GetInstance() const;
    HWND GetHiddenWindow() const;
    SettingsManager* GetSettingsManager() const;
    RuleManager* GetRuleManager() const;
    ProcessMonitor* GetProcessMonitor() const;
    PriorityEnforcer* GetPriorityEnforcer() const;
    TrayIcon* GetTrayIcon() const;
    MainWindow* GetMainWindow() const;

    bool IsMonitoringEnabled() const;
    void SetMonitoringEnabled(bool enabled);

private:
    App();
    ~App();
    App(const App&) = delete;
    App& operator=(const App&) = delete;

    bool Initialize(HINSTANCE hInstance);
    void Shutdown();
    void MessageLoop();
    void SaveRulesToSettings();

    static bool IsRunningElevated();
    static bool RelaunchElevated();

    HINSTANCE m_hInstance = nullptr;
    HWND m_hWndHidden = nullptr;
    HANDLE m_hMutex = nullptr;
    bool m_monitoringEnabled = true;

    std::unique_ptr<TrayIcon> m_trayIcon;
    std::unique_ptr<MainWindow> m_mainWindow;
    std::unique_ptr<SettingsManager> m_settingsManager;
    std::unique_ptr<RuleManager> m_ruleManager;
    std::unique_ptr<ProcessMonitor> m_processMonitor;
    std::unique_ptr<PriorityEnforcer> m_priorityEnforcer;

    static LRESULT CALLBACK HiddenWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
};

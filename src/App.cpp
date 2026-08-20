#include "appbooster/App.h"
#include "appbooster/Constants.h"
#include "appbooster/Log.h"
#include "appbooster/TrayIcon.h"
#include "appbooster/MainWindow.h"
#include "appbooster/SettingsManager.h"
#include "appbooster/RuleManager.h"
#include "appbooster/ProcessMonitor.h"
#include "appbooster/PriorityEnforcer.h"

#include <shellapi.h>

App& App::Instance() {
    static App instance;
    return instance;
}

App::App() = default;
App::~App() = default;

int App::Run(HINSTANCE hInstance, int nCmdShow) {
    (void)nCmdShow;

    if (!Initialize(hInstance)) {
        Shutdown();
        return 1;
    }

    MessageLoop();
    Shutdown();
    return 0;
}

void App::Quit() {
    PostQuitMessage(0);
}

HINSTANCE App::GetInstance() const { return m_hInstance; }
HWND App::GetHiddenWindow() const { return m_hWndHidden; }
SettingsManager* App::GetSettingsManager() const { return m_settingsManager.get(); }
RuleManager* App::GetRuleManager() const { return m_ruleManager.get(); }
ProcessMonitor* App::GetProcessMonitor() const { return m_processMonitor.get(); }
PriorityEnforcer* App::GetPriorityEnforcer() const { return m_priorityEnforcer.get(); }
TrayIcon* App::GetTrayIcon() const { return m_trayIcon.get(); }
MainWindow* App::GetMainWindow() const { return m_mainWindow.get(); }

bool App::IsMonitoringEnabled() const { return m_monitoringEnabled; }

void App::SetMonitoringEnabled(bool enabled) {
    m_monitoringEnabled = enabled;

    if (enabled) {
        // Start polling timer
        auto& s = m_settingsManager->GetSettings();
        SetTimer(m_hWndHidden, Constants::TIMER_POLL_ENFORCE,
                 s.pollIntervalSeconds * 1000, nullptr);
        // Start WMI monitor
        if (m_processMonitor && !m_processMonitor->IsRunning()) {
            m_processMonitor->Start();
        }
        LOG_INFO(L"Monitoring enabled");
    } else {
        KillTimer(m_hWndHidden, Constants::TIMER_POLL_ENFORCE);
        if (m_processMonitor) {
            m_processMonitor->Stop();
        }
        LOG_INFO(L"Monitoring disabled");
    }

    // Save state
    m_settingsManager->GetSettings().monitoringEnabled = enabled;
    m_settingsManager->Save();
}

bool App::Initialize(HINSTANCE hInstance) {
    m_hInstance = hInstance;

    // Single-instance check
    m_hMutex = CreateMutexW(nullptr, TRUE, Constants::APP_MUTEX);
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        LOG_WARN(L"Another instance of AppBooster is already running");
        HWND hExisting = FindWindowExW(HWND_MESSAGE, nullptr, Constants::APP_WINDOW_CLASS, nullptr);
        if (hExisting) {
            PostMessageW(hExisting, WM_COMMAND, Constants::IDM_OPEN, 1);
        }
        return false;
    }

    // Load settings early for elevation check
    m_settingsManager = std::make_unique<SettingsManager>();

    // Check elevation
    if (!IsRunningElevated() && !m_settingsManager->GetSettings().skipElevationCheck) {
        int choice = MessageBoxW(nullptr,
            L"AppBooster works best with administrator privileges to manage process priorities.\n\n"
            L"Click Yes to relaunch as administrator.\n"
            L"Click No to continue without elevation (some processes may be inaccessible).\n\n"
            L"You can disable this prompt in Settings.",
            L"AppBooster - Elevation Required",
            MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON1);

        if (choice == IDYES) {
            if (RelaunchElevated()) {
                return false; // exit this instance
            }
            // ShellExecute failed, continue unelevated
        }
    }

    // Register hidden window class
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.lpfnWndProc = HiddenWndProc;
    wc.hInstance = m_hInstance;
    wc.lpszClassName = Constants::APP_WINDOW_CLASS;
    if (!RegisterClassExW(&wc)) {
        LOG_ERROR(L"Failed to register hidden window class: %u", GetLastError());
        return false;
    }

    // Create hidden message-only window
    m_hWndHidden = CreateWindowExW(
        0, Constants::APP_WINDOW_CLASS, Constants::APP_NAME,
        0, 0, 0, 0, 0,
        HWND_MESSAGE, nullptr, m_hInstance, nullptr);
    if (!m_hWndHidden) {
        LOG_ERROR(L"Failed to create hidden window: %u", GetLastError());
        return false;
    }

    SetWindowLongPtrW(m_hWndHidden, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));

    // Try to get debug privilege for priority changes
    PriorityEnforcer::EnableDebugPrivilege();
    auto& settings = m_settingsManager->GetSettings();
    m_monitoringEnabled = settings.monitoringEnabled;

    m_ruleManager = std::make_unique<RuleManager>();
    m_ruleManager->SetRules(settings.rules);

    m_priorityEnforcer = std::make_unique<PriorityEnforcer>(m_ruleManager.get());

    m_processMonitor = std::make_unique<ProcessMonitor>(m_hWndHidden);

    m_mainWindow = std::make_unique<MainWindow>(m_hInstance);

    m_trayIcon = std::make_unique<TrayIcon>(m_hWndHidden, m_hInstance);
    m_trayIcon->Show();

    // Start monitoring if enabled
    if (m_monitoringEnabled) {
        m_processMonitor->Start();
        SetTimer(m_hWndHidden, Constants::TIMER_POLL_ENFORCE,
                 settings.pollIntervalSeconds * 1000, nullptr);

        // Initial enforcement scan
        m_priorityEnforcer->EnforceAll();
    }

    // Show main window on startup if not starting minimized
    if (!settings.startMinimized) {
        m_mainWindow->Show();
    }

    LOG_INFO(L"AppBooster %s initialized (%d rules loaded)",
             Constants::APP_VERSION, (int)settings.rules.size());
    return true;
}

void App::Shutdown() {
    // Save rules back to settings
    SaveRulesToSettings();

    if (m_processMonitor) m_processMonitor->Stop();

    KillTimer(m_hWndHidden, Constants::TIMER_POLL_ENFORCE);

    m_mainWindow.reset();
    m_trayIcon.reset();
    m_priorityEnforcer.reset();
    m_processMonitor.reset();
    m_ruleManager.reset();
    m_settingsManager.reset();

    if (m_hWndHidden) {
        DestroyWindow(m_hWndHidden);
        m_hWndHidden = nullptr;
    }

    UnregisterClassW(Constants::APP_WINDOW_CLASS, m_hInstance);

    if (m_hMutex) {
        ReleaseMutex(m_hMutex);
        CloseHandle(m_hMutex);
        m_hMutex = nullptr;
    }

    LOG_INFO(L"AppBooster shutdown complete");
}

void App::SaveRulesToSettings() {
    if (m_settingsManager && m_ruleManager) {
        m_settingsManager->GetSettings().rules = m_ruleManager->GetRules();
        m_settingsManager->Save();
    }
}

void App::MessageLoop() {
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

LRESULT CALLBACK App::HiddenWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    App* app = reinterpret_cast<App*>(GetWindowLongPtrW(hWnd, GWLP_USERDATA));

    switch (msg) {
        case Constants::WM_TRAYICON:
            if (app && app->m_trayIcon) {
                app->m_trayIcon->HandleTrayMessage(wParam, lParam);
            }
            return 0;

        case Constants::WM_PROCESS_EVENT: {
            // New process detected via WMI
            if (app && app->m_monitoringEnabled && app->m_priorityEnforcer) {
                DWORD pid = (DWORD)wParam;
                auto action = app->m_priorityEnforcer->EnforceProcess(pid);

                // Show notification if priority was changed
                if (action.success && app->m_settingsManager->GetSettings().showNotifications) {
                    wchar_t notif[256];
                    _snwprintf_s(notif, _countof(notif), _TRUNCATE,
                        L"%s set to %s priority",
                        action.processName.c_str(),
                        RuleManager::PriorityClassToString(action.newPriority));
                    app->m_trayIcon->ShowBalloonNotification(L"AppBooster", notif);
                }

                // Persist the rule's last-triggered stamp and refresh the UI
                if (action.success) {
                    app->SaveRulesToSettings();
                }

                // Update main window if visible
                if (app->m_mainWindow && app->m_mainWindow->IsVisible()) {
                    app->m_mainWindow->RefreshLog();
                    if (action.success) {
                        app->m_mainWindow->RefreshRulesList();
                        app->m_mainWindow->RefreshProcessList();
                    }
                }
            }
            return 0;
        }

        case WM_TIMER: {
            if (wParam == Constants::TIMER_POLL_ENFORCE) {
                if (app && app->m_monitoringEnabled && app->m_priorityEnforcer) {
                    auto actions = app->m_priorityEnforcer->EnforceAll();

                    // Persist last-triggered stamps only when something changed
                    if (!actions.empty()) {
                        app->SaveRulesToSettings();
                    }

                    // Update main window status if visible
                    if (app->m_mainWindow && app->m_mainWindow->IsVisible()) {
                        app->m_mainWindow->RefreshStatus();
                        if (!actions.empty()) {
                            app->m_mainWindow->RefreshLog();
                            app->m_mainWindow->RefreshRulesList();
                            app->m_mainWindow->RefreshProcessList();
                        }
                    }
                }
            }
            return 0;
        }

        case WM_COMMAND: {
            UINT cmdId = LOWORD(wParam);
            if (!app) break;

            if (cmdId == Constants::IDM_OPEN) {
                if (app->m_mainWindow) {
                    if (app->m_mainWindow->IsVisible() && lParam == 0)
                        app->m_mainWindow->Hide();
                    else
                        app->m_mainWindow->Show();
                }
            } else if (cmdId == Constants::IDM_ENABLE_MONITORING) {
                app->SetMonitoringEnabled(!app->m_monitoringEnabled);
                // Update main window status
                if (app->m_mainWindow && app->m_mainWindow->IsVisible()) {
                    app->m_mainWindow->RefreshStatus();
                }
            } else if (cmdId == Constants::IDM_EXIT) {
                app->Quit();
            }
            return 0;
        }

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }

    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

bool App::IsRunningElevated() {
    BOOL elevated = FALSE;
    HANDLE hToken = nullptr;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hToken)) {
        TOKEN_ELEVATION te = {};
        DWORD size = sizeof(te);
        if (GetTokenInformation(hToken, TokenElevation, &te, sizeof(te), &size)) {
            elevated = te.TokenIsElevated;
        }
        CloseHandle(hToken);
    }
    return elevated != FALSE;
}

bool App::RelaunchElevated() {
    wchar_t exePath[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);

    SHELLEXECUTEINFOW sei = {};
    sei.cbSize = sizeof(sei);
    sei.lpVerb = L"runas";
    sei.lpFile = exePath;
    sei.nShow = SW_SHOWNORMAL;
    return ShellExecuteExW(&sei) != FALSE;
}

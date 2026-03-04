#pragma once

#include <Windows.h>
#include <string>
#include <vector>

class RuleManager;

struct EnforcementAction {
    DWORD pid = 0;
    std::wstring processName;
    std::wstring ruleName;
    DWORD oldPriority = 0;
    DWORD newPriority = 0;
    bool success = false;
    std::wstring timestamp;
};

class PriorityEnforcer {
public:
    PriorityEnforcer(RuleManager* ruleManager);

    // Enforce priority on a single process by PID (called on WMI event)
    EnforcementAction EnforceProcess(DWORD pid);

    // Enforce priorities on ALL running processes (called on poll timer)
    std::vector<EnforcementAction> EnforceAll();

    // Get recent actions log
    const std::vector<EnforcementAction>& GetRecentActions() const;
    void ClearRecentActions();

    // Stats
    int GetActiveRulesCount() const;
    int GetMonitoredProcessCount() const;

    // Try to enable SeDebugPrivilege
    static bool EnableDebugPrivilege();

private:
    struct ProcessInfo {
        DWORD pid = 0;
        std::wstring exeName;
        std::wstring exePath;
        std::wstring windowTitle;
    };

    ProcessInfo GetProcessInfo(DWORD pid);
    std::vector<ProcessInfo> EnumerateAllProcesses();
    std::wstring GetCurrentTimestamp() const;

    RuleManager* m_ruleManager = nullptr;
    std::vector<EnforcementAction> m_recentActions;
    int m_lastMonitoredCount = 0;
    static constexpr size_t MAX_RECENT_ACTIONS = 100;
};

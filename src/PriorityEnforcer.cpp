#include "appbooster/PriorityEnforcer.h"
#include "appbooster/RuleManager.h"
#include "appbooster/ListSort.h"
#include "appbooster/Log.h"

#include <TlHelp32.h>
#include <Psapi.h>
#include <ctime>

PriorityEnforcer::PriorityEnforcer(RuleManager* ruleManager)
    : m_ruleManager(ruleManager) {
}

bool PriorityEnforcer::EnableDebugPrivilege() {
    HANDLE hToken = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken)) {
        LOG_WARN(L"Failed to open process token for debug privilege");
        return false;
    }

    TOKEN_PRIVILEGES tp = {};
    tp.PrivilegeCount = 1;
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;

    if (!LookupPrivilegeValueW(nullptr, SE_DEBUG_NAME, &tp.Privileges[0].Luid)) {
        CloseHandle(hToken);
        LOG_WARN(L"Failed to lookup SeDebugPrivilege");
        return false;
    }

    bool result = AdjustTokenPrivileges(hToken, FALSE, &tp, sizeof(tp), nullptr, nullptr) != 0;
    DWORD err = GetLastError();
    CloseHandle(hToken);

    if (result && err == ERROR_SUCCESS) {
        LOG_INFO(L"SeDebugPrivilege enabled");
        return true;
    }

    LOG_WARN(L"Failed to enable SeDebugPrivilege (error %u) - some processes may not be modifiable", err);
    return false;
}

EnforcementAction PriorityEnforcer::EnforceProcess(DWORD pid) {
    EnforcementAction action;
    action.pid = pid;
    action.timestamp = GetCurrentTimestamp();

    if (!m_ruleManager) return action;

    ProcessInfo info = GetProcessInfo(pid);
    if (info.exeName.empty()) return action;

    action.processName = info.exeName;

    DWORD targetPriority = m_ruleManager->EvaluateProcess(info.exeName, info.windowTitle, info.exePath);
    if (targetPriority == 0) return action;

    action.ruleName = m_ruleManager->GetLastMatchedRuleName();
    action.newPriority = targetPriority;

    HANDLE hProcess = OpenProcess(PROCESS_SET_INFORMATION | PROCESS_QUERY_INFORMATION, FALSE, pid);
    if (!hProcess) return action;

    action.oldPriority = GetPriorityClass(hProcess);

    if (action.oldPriority != targetPriority) {
        action.success = SetPriorityClass(hProcess, targetPriority) != 0;
        if (action.success) {
            LOG_INFO(L"Set %s (PID %u) priority: %s -> %s [Rule: %s]",
                info.exeName.c_str(), pid,
                RuleManager::PriorityClassToString(action.oldPriority),
                RuleManager::PriorityClassToString(targetPriority),
                action.ruleName.c_str());

            int matchedIndex = m_ruleManager->GetLastMatchedRuleIndex();
            if (matchedIndex >= 0) {
                m_ruleManager->MarkRuleTriggered(static_cast<size_t>(matchedIndex),
                                                 action.timestamp);
            }
        } else {
            LOG_WARN(L"Failed to set priority for %s (PID %u): error %u",
                info.exeName.c_str(), pid, GetLastError());
        }

        // Add to recent actions
        m_recentActions.push_back(action);
        if (m_recentActions.size() > MAX_RECENT_ACTIONS) {
            m_recentActions.erase(m_recentActions.begin());
        }
    }

    CloseHandle(hProcess);
    return action;
}

std::vector<EnforcementAction> PriorityEnforcer::EnforceAll() {
    std::vector<EnforcementAction> actions;
    auto processes = EnumerateAllProcesses();
    m_lastMonitoredCount = (int)processes.size();

    for (const auto& proc : processes) {
        auto action = EnforceProcess(proc.pid);
        if (!action.ruleName.empty() && action.oldPriority != action.newPriority) {
            actions.push_back(action);
        }
    }

    return actions;
}

const std::vector<EnforcementAction>& PriorityEnforcer::GetRecentActions() const {
    return m_recentActions;
}

void PriorityEnforcer::ClearRecentActions() {
    m_recentActions.clear();
}

int PriorityEnforcer::GetActiveRulesCount() const {
    if (!m_ruleManager) return 0;
    int count = 0;
    for (const auto& rule : m_ruleManager->GetRules()) {
        if (rule.enabled) ++count;
    }
    return count;
}

int PriorityEnforcer::GetMonitoredProcessCount() const {
    return m_lastMonitoredCount;
}

PriorityEnforcer::ProcessInfo PriorityEnforcer::GetProcessInfo(DWORD pid) {
    ProcessInfo info;
    info.pid = pid;

    HANDLE hProcess = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
    if (!hProcess) {
        hProcess = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    }
    if (!hProcess) return info;

    // Get full path
    wchar_t path[MAX_PATH] = {};
    DWORD pathSize = MAX_PATH;
    if (QueryFullProcessImageNameW(hProcess, 0, path, &pathSize)) {
        info.exePath = path;
        // Extract exe name
        auto pos = info.exePath.find_last_of(L'\\');
        if (pos != std::wstring::npos) {
            info.exeName = info.exePath.substr(pos + 1);
        } else {
            info.exeName = info.exePath;
        }
    }

    CloseHandle(hProcess);

    // Get window title (enumerate windows for this PID)
    struct EnumData {
        DWORD pid;
        std::wstring title;
    } enumData = { pid, L"" };

    EnumWindows([](HWND hWnd, LPARAM lParam) -> BOOL {
        auto* data = reinterpret_cast<EnumData*>(lParam);
        DWORD wndPid = 0;
        GetWindowThreadProcessId(hWnd, &wndPid);
        if (wndPid == data->pid && IsWindowVisible(hWnd)) {
            wchar_t title[256] = {};
            GetWindowTextW(hWnd, title, 256);
            if (title[0] != L'\0') {
                data->title = title;
                return FALSE; // Stop enumeration
            }
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&enumData));

    info.windowTitle = enumData.title;
    return info;
}

std::vector<PriorityEnforcer::ProcessInfo> PriorityEnforcer::EnumerateAllProcesses() {
    std::vector<ProcessInfo> result;

    HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnapshot == INVALID_HANDLE_VALUE) return result;

    PROCESSENTRY32W pe = {};
    pe.dwSize = sizeof(pe);

    if (Process32FirstW(hSnapshot, &pe)) {
        do {
            if (pe.th32ProcessID == 0) continue; // Skip System Idle
            ProcessInfo info;
            info.pid = pe.th32ProcessID;
            info.exeName = pe.szExeFile;
            result.push_back(std::move(info));
        } while (Process32NextW(hSnapshot, &pe));
    }

    CloseHandle(hSnapshot);
    return result;
}

std::wstring PriorityEnforcer::GetCurrentTimestamp() const {
    SYSTEMTIME st;
    GetLocalTime(&st);
    return ListSort::MakeTimestamp(st);
}

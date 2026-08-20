#include "appbooster/ListSort.h"

#include "appbooster/PriorityEnforcer.h"
#include "appbooster/RuleManager.h"

#include <algorithm>
#include <cstdio>
#include <cwchar>
#include <string.h>

namespace {

int CompareStringsNoCase(const std::wstring& a, const std::wstring& b) {
    return _wcsicmp(a.c_str(), b.c_str());
}

template <typename T>
int CompareScalar(T a, T b) {
    return (a < b) ? -1 : (a > b) ? 1 : 0;
}

// Empty ("Never") sorts after every real timestamp in ascending order.
int CompareTimestamps(const std::wstring& a, const std::wstring& b) {
    if (a.empty() && b.empty()) return 0;
    if (a.empty()) return 1;
    if (b.empty()) return -1;
    return a.compare(b);
}

}  // namespace

namespace ListSort {

const wchar_t* PriorityString(DWORD priorityClass) {
    // Unlike RuleManager::PriorityClassToString (which falls back to Normal for
    // stored rule values), an unreadable process priority must not claim to be
    // Normal -- the process list shows Unknown for it.
    switch (priorityClass) {
        case REALTIME_PRIORITY_CLASS:     return L"Realtime";
        case HIGH_PRIORITY_CLASS:         return L"High";
        case ABOVE_NORMAL_PRIORITY_CLASS: return L"Above Normal";
        case NORMAL_PRIORITY_CLASS:       return L"Normal";
        case BELOW_NORMAL_PRIORITY_CLASS: return L"Below Normal";
        case IDLE_PRIORITY_CLASS:         return L"Low (Idle)";
        default:                          return L"Unknown";
    }
}

int PriorityRank(DWORD priorityClass) {
    switch (priorityClass) {
        case REALTIME_PRIORITY_CLASS:     return 6;
        case HIGH_PRIORITY_CLASS:         return 5;
        case ABOVE_NORMAL_PRIORITY_CLASS: return 4;
        case NORMAL_PRIORITY_CLASS:       return 3;
        case BELOW_NORMAL_PRIORITY_CLASS: return 2;
        case IDLE_PRIORITY_CLASS:         return 1;
        default:                          return 0;
    }
}

int CompareProcess(const ProcessEntry& a, const ProcessEntry& b, int col) {
    switch (col) {
        case 0: return CompareStringsNoCase(a.exeName, b.exeName);
        case 1: return CompareScalar(a.pid, b.pid);
        case 2: return CompareScalar(a.memoryMB, b.memoryMB);
        case 3: return CompareScalar(PriorityRank(a.currentPriority),
                                     PriorityRank(b.currentPriority));
        case 4: return CompareStringsNoCase(a.windowTitle, b.windowTitle);
        default: return 0;
    }
}

int CompareLog(const EnforcementAction& a, const EnforcementAction& b, int col) {
    switch (col) {
        case 0: return a.timestamp.compare(b.timestamp);
        case 1: return CompareStringsNoCase(a.processName, b.processName);
        case 2: return CompareStringsNoCase(a.ruleName, b.ruleName);
        case 3: return CompareScalar(PriorityRank(a.newPriority),
                                     PriorityRank(b.newPriority));
        case 4: return CompareScalar(a.success ? 1 : 0, b.success ? 1 : 0);
        default: return 0;
    }
}

int CompareRule(const Rule& a, size_t aIndex, const Rule& b, size_t bIndex, int col) {
    switch (col) {
        case 0: return CompareStringsNoCase(a.name, b.name);
        case 1: return CompareScalar(a.matchType, b.matchType);
        case 2: return CompareStringsNoCase(a.matchPattern, b.matchPattern);
        case 3: return CompareScalar(PriorityRank(a.priorityClass),
                                     PriorityRank(b.priorityClass));
        case 4: return CompareScalar(a.enabled ? 0 : 1, b.enabled ? 0 : 1);
        case 5: return CompareTimestamps(a.lastTriggered, b.lastTriggered);
        case 6: return CompareScalar(aIndex, bIndex);
        default: return 0;
    }
}

std::vector<size_t> BuildRuleOrder(const std::vector<Rule>& rules, int col, bool ascending) {
    std::vector<size_t> order(rules.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;

    if (col == 6 && ascending) return order;   // natural evaluation order

    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        int cmp = CompareRule(rules[a], a, rules[b], b, col);
        return ascending ? cmp < 0 : cmp > 0;
    });
    return order;
}

std::wstring FormatLastTriggered(const std::wstring& stamp, const SYSTEMTIME& now) {
    if (stamp.empty()) return L"Never";
    if (stamp.size() != 19 || stamp[4] != L'-' || stamp[7] != L'-' ||
        stamp[10] != L' ' || stamp[13] != L':' || stamp[16] != L':') {
        return stamp;
    }

    wchar_t today[11];
    _snwprintf_s(today, _countof(today), _TRUNCATE, L"%04u-%02u-%02u",
                 now.wYear, now.wMonth, now.wDay);

    if (stamp.compare(0, 10, today) == 0) {
        return stamp.substr(11);            // HH:MM:SS
    }
    return stamp.substr(5, 5) + L" " + stamp.substr(11, 5);   // MM-DD HH:MM
}

std::wstring MakeTimestamp(const SYSTEMTIME& st) {
    wchar_t buf[20];
    _snwprintf_s(buf, _countof(buf), _TRUNCATE, L"%04u-%02u-%02u %02u:%02u:%02u",
                 st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return buf;
}

}  // namespace ListSort

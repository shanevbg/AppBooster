# Sortable Rules, Last-Triggered Tracking & Themed Process Context Menu — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Make all three AppBooster list views sortable, show each rule's last-triggered time, and give the process list a fully themed right-click menu with priority changes (all six Windows classes), rule creation, and process termination.

**Architecture:** Pure comparison/formatting logic moves out of the 1800-line `MainWindow.cpp` into a testable `ListSort` unit backed by a new console test target. Rule triggering is recorded in `RuleManager` (matched index + `MarkRuleTriggered`) and stamped by `PriorityEnforcer`. The context menu is built by a new owner-drawn `ThemedMenu` unit so it paints in the app's palette instead of Windows' system colors.

**Tech Stack:** C++17, Win32 (comctl32 ListView/Header, owner-draw menus), CMake 3.20 + Visual Studio 17 2022 generator, nlohmann/json (vendored), CTest.

**Spec:** `docs/superpowers/specs/2026-08-20-list-sorting-context-menu-design.md`

## Global Constraints

- C++17, `/W4 /WX /utf-8 /permissive-`, `UNICODE`/`_UNICODE`, `NOMINMAX`, `WIN32_LEAN_AND_MEAN`. **Warnings are errors — a build with any warning is a failed build.**
- Static CRT (`MultiThreaded$<$<CONFIG:Debug>:Debug>`); no new external dependencies.
- Build: `cmake --build build --config Release`. Tests: `ctest --test-dir build -C Release --output-on-failure`.
- All user-visible priority names come from `RuleManager::PriorityClassToString`: `Realtime`, `High`, `Above Normal`, `Normal`, `Below Normal`, `Low (Idle)`. **All six classes must be offered everywhere a priority can be chosen.**
- Timestamp storage format is exactly `YYYY-MM-DD HH:MM:SS` (matches `PriorityEnforcer::GetCurrentTimestamp` style so string compare == chronological compare).
- New source/header files must be added to both `APPBOOSTER_SOURCES`/`APPBOOSTER_HEADERS` in `CMakeLists.txt`.
- Rules evaluate first-match-wins in stored order; sorting the rules ListView must never reorder the stored rules.

---

### Task 1: Test harness + `/WX` + testable `ListSort` unit

**Files:**
- Create: `tests/TestRunner.h`
- Create: `tests/test_listsort.cpp`
- Create: `include/appbooster/ProcessEntry.h`
- Create: `include/appbooster/ListSort.h`
- Create: `src/ListSort.cpp`
- Modify: `CMakeLists.txt`
- Modify: `include/appbooster/MainWindow.h` (replace nested `ProcessEntry` with alias)
- Modify: `src/MainWindow.cpp` (delete local `GetPriorityString`/`GetPriorityRank`, include `ListSort.h`)

**Interfaces:**
- Consumes: `Rule` from `RuleManager.h`, `EnforcementAction` from `PriorityEnforcer.h`.
- Produces:
  - `struct ProcessEntry { DWORD pid; std::wstring exeName, exePath, windowTitle; DWORD currentPriority; SIZE_T memoryMB; };`
  - `namespace ListSort { const wchar_t* PriorityString(DWORD pc); int PriorityRank(DWORD pc); int CompareProcess(const ProcessEntry&, const ProcessEntry&, int col); int CompareLog(const EnforcementAction&, const EnforcementAction&, int col); int CompareRule(const Rule&, size_t aIndex, const Rule&, size_t bIndex, int col); std::wstring FormatLastTriggered(const std::wstring& stamp, const SYSTEMTIME& now); std::wstring MakeTimestamp(const SYSTEMTIME& st); }`
  - Every `Compare*` returns <0 / 0 / >0 (ascending sense); callers negate for descending.
  - CMake target `AppBoosterTests` registered with CTest as test name `unit`.

- [ ] **Step 1: Write the failing test**

Create `tests/TestRunner.h`:

```cpp
#pragma once

#include <cstdio>
#include <string>
#include <vector>

namespace testing {

inline int& FailureCount() { static int n = 0; return n; }
inline int& CheckCount()   { static int n = 0; return n; }

inline void ReportFailure(const char* file, int line, const char* expr) {
    ++FailureCount();
    std::printf("  FAIL %s:%d  %s\n", file, line, expr);
}

struct TestCase {
    const char* name;
    void (*fn)();
};

inline std::vector<TestCase>& Registry() { static std::vector<TestCase> r; return r; }

struct Registrar {
    Registrar(const char* name, void (*fn)()) { Registry().push_back({name, fn}); }
};

inline int RunAll() {
    for (const auto& t : Registry()) {
        int before = FailureCount();
        std::printf("[ RUN ] %s\n", t.name);
        t.fn();
        std::printf(FailureCount() == before ? "[  OK ] %s\n" : "[FAILED] %s\n", t.name);
    }
    std::printf("\n%d checks, %d failures\n", CheckCount(), FailureCount());
    return FailureCount() == 0 ? 0 : 1;
}

}  // namespace testing

#define TEST(name)                                                        \
    static void name();                                                   \
    static testing::Registrar name##_registrar(#name, name);              \
    static void name()

#define CHECK(expr)                                                       \
    do {                                                                  \
        ++testing::CheckCount();                                          \
        if (!(expr)) testing::ReportFailure(__FILE__, __LINE__, #expr);   \
    } while (0)

#define CHECK_EQ(a, b)                                                    \
    do {                                                                  \
        ++testing::CheckCount();                                          \
        if (!((a) == (b))) testing::ReportFailure(__FILE__, __LINE__, #a " == " #b); \
    } while (0)

#define CHECK_LT(a, b)                                                    \
    do {                                                                  \
        ++testing::CheckCount();                                          \
        if (!((a) < (b))) testing::ReportFailure(__FILE__, __LINE__, #a " < " #b); \
    } while (0)
```

Create `tests/test_listsort.cpp`:

```cpp
#include "TestRunner.h"

#include "appbooster/ListSort.h"
#include "appbooster/PriorityEnforcer.h"
#include "appbooster/RuleManager.h"

static ProcessEntry MakeProc(const wchar_t* name, DWORD pid, SIZE_T mem,
                             DWORD prio, const wchar_t* title) {
    ProcessEntry e;
    e.exeName = name;
    e.pid = pid;
    e.memoryMB = mem;
    e.currentPriority = prio;
    e.windowTitle = title;
    return e;
}

TEST(PriorityRankOrdersAllSixClasses) {
    CHECK_LT(ListSort::PriorityRank(IDLE_PRIORITY_CLASS),
             ListSort::PriorityRank(BELOW_NORMAL_PRIORITY_CLASS));
    CHECK_LT(ListSort::PriorityRank(BELOW_NORMAL_PRIORITY_CLASS),
             ListSort::PriorityRank(NORMAL_PRIORITY_CLASS));
    CHECK_LT(ListSort::PriorityRank(NORMAL_PRIORITY_CLASS),
             ListSort::PriorityRank(ABOVE_NORMAL_PRIORITY_CLASS));
    CHECK_LT(ListSort::PriorityRank(ABOVE_NORMAL_PRIORITY_CLASS),
             ListSort::PriorityRank(HIGH_PRIORITY_CLASS));
    CHECK_LT(ListSort::PriorityRank(HIGH_PRIORITY_CLASS),
             ListSort::PriorityRank(REALTIME_PRIORITY_CLASS));
}

TEST(PriorityStringCoversAllSixClasses) {
    CHECK(std::wstring(ListSort::PriorityString(REALTIME_PRIORITY_CLASS)) == L"Realtime");
    CHECK(std::wstring(ListSort::PriorityString(HIGH_PRIORITY_CLASS)) == L"High");
    CHECK(std::wstring(ListSort::PriorityString(ABOVE_NORMAL_PRIORITY_CLASS)) == L"Above Normal");
    CHECK(std::wstring(ListSort::PriorityString(NORMAL_PRIORITY_CLASS)) == L"Normal");
    CHECK(std::wstring(ListSort::PriorityString(BELOW_NORMAL_PRIORITY_CLASS)) == L"Below Normal");
    CHECK(std::wstring(ListSort::PriorityString(IDLE_PRIORITY_CLASS)) == L"Low (Idle)");
}

TEST(CompareProcessSortsEachColumn) {
    ProcessEntry a = MakeProc(L"alpha.exe", 100, 50, NORMAL_PRIORITY_CLASS, L"Alpha Window");
    ProcessEntry b = MakeProc(L"beta.exe", 200, 900, HIGH_PRIORITY_CLASS, L"Beta Window");

    CHECK_LT(ListSort::CompareProcess(a, b, 0), 0);   // exe name
    CHECK_LT(ListSort::CompareProcess(a, b, 1), 0);   // pid
    CHECK_LT(ListSort::CompareProcess(a, b, 2), 0);   // memory
    CHECK_LT(ListSort::CompareProcess(a, b, 3), 0);   // priority rank: Normal < High
    CHECK_LT(ListSort::CompareProcess(a, b, 4), 0);   // window title
    CHECK_EQ(ListSort::CompareProcess(a, a, 0), 0);
}

TEST(CompareProcessIgnoresExeNameCase) {
    ProcessEntry a = MakeProc(L"ALPHA.exe", 1, 1, NORMAL_PRIORITY_CLASS, L"");
    ProcessEntry b = MakeProc(L"alpha.exe", 2, 1, NORMAL_PRIORITY_CLASS, L"");
    CHECK_EQ(ListSort::CompareProcess(a, b, 0), 0);
}

TEST(CompareLogSortsEachColumn) {
    EnforcementAction a;
    a.timestamp = L"2026-08-20 09:00:00";
    a.processName = L"aaa.exe";
    a.ruleName = L"Alpha";
    a.newPriority = NORMAL_PRIORITY_CLASS;
    a.success = false;

    EnforcementAction b;
    b.timestamp = L"2026-08-20 10:00:00";
    b.processName = L"bbb.exe";
    b.ruleName = L"Beta";
    b.newPriority = HIGH_PRIORITY_CLASS;
    b.success = true;

    CHECK_LT(ListSort::CompareLog(a, b, 0), 0);   // timestamp
    CHECK_LT(ListSort::CompareLog(a, b, 1), 0);   // process
    CHECK_LT(ListSort::CompareLog(a, b, 2), 0);   // rule
    CHECK_LT(ListSort::CompareLog(a, b, 3), 0);   // priority rank
    CHECK_LT(ListSort::CompareLog(a, b, 4), 0);   // failed sorts before OK
}

TEST(CompareRuleSortsEachColumnAndOrderIndex) {
    Rule a;
    a.name = L"Alpha";
    a.matchType = 0;
    a.matchPattern = L"a*.exe";
    a.priorityClass = NORMAL_PRIORITY_CLASS;
    a.enabled = false;
    a.lastTriggered = L"2026-08-20 09:00:00";

    Rule b;
    b.name = L"Beta";
    b.matchType = 1;
    b.matchPattern = L"b*.exe";
    b.priorityClass = HIGH_PRIORITY_CLASS;
    b.enabled = true;
    b.lastTriggered = L"2026-08-20 10:00:00";

    CHECK_LT(ListSort::CompareRule(a, 0, b, 1, 0), 0);   // name
    CHECK_LT(ListSort::CompareRule(a, 0, b, 1, 1), 0);   // match type
    CHECK_LT(ListSort::CompareRule(a, 0, b, 1, 2), 0);   // pattern
    CHECK_LT(ListSort::CompareRule(a, 0, b, 1, 3), 0);   // priority rank
    CHECK_LT(ListSort::CompareRule(a, 0, b, 1, 5), 0);   // last triggered
    CHECK_LT(ListSort::CompareRule(a, 0, b, 1, 6), 0);   // order index
    CHECK_LT(ListSort::CompareRule(b, 1, a, 0, 4), 0);   // status: Enabled before Disabled
}

TEST(CompareRuleSortsNeverLastAscending) {
    Rule never;
    never.lastTriggered = L"";
    Rule triggered;
    triggered.lastTriggered = L"2020-01-01 00:00:00";

    CHECK_LT(ListSort::CompareRule(triggered, 0, never, 1, 5), 0);
    CHECK(ListSort::CompareRule(never, 0, triggered, 1, 5) > 0);
    CHECK_EQ(ListSort::CompareRule(never, 0, never, 1, 5), 0);
}

TEST(FormatLastTriggeredHandlesEmptyTodayAndOlder) {
    SYSTEMTIME now = {};
    now.wYear = 2026;
    now.wMonth = 8;
    now.wDay = 20;

    CHECK(ListSort::FormatLastTriggered(L"", now) == L"Never");
    CHECK(ListSort::FormatLastTriggered(L"2026-08-20 14:32:01", now) == L"14:32:01");
    CHECK(ListSort::FormatLastTriggered(L"2026-08-19 14:32:01", now) == L"08-19 14:32");
    CHECK(ListSort::FormatLastTriggered(L"garbage", now) == L"garbage");
}

TEST(MakeTimestampFormatsSortableString) {
    SYSTEMTIME st = {};
    st.wYear = 2026;
    st.wMonth = 8;
    st.wDay = 5;
    st.wHour = 7;
    st.wMinute = 3;
    st.wSecond = 9;
    CHECK(ListSort::MakeTimestamp(st) == L"2026-08-05 07:03:09");
}

int main() {
    return testing::RunAll();
}
```

- [ ] **Step 2: Run test to verify it fails**

Add the test target first (it cannot fail to compile *and* be run otherwise). Append to `CMakeLists.txt`:

```cmake
# ---- Unit tests (pure-logic units only; no UI code) ----
enable_testing()

add_executable(AppBoosterTests
    tests/test_listsort.cpp
    tests/test_rules.cpp
    src/ListSort.cpp
    src/RuleManager.cpp
)

target_include_directories(AppBoosterTests PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/tests
)

add_test(NAME unit COMMAND AppBoosterTests)
```

Create a placeholder `tests/test_rules.cpp` containing only `// tests added in Task 2` so the target configures. Then:

Run: `cmake -S . -B build && cmake --build build --config Release --target AppBoosterTests`
Expected: FAIL — `Cannot open include file: 'appbooster/ListSort.h'`.

- [ ] **Step 3: Write minimal implementation**

Create `include/appbooster/ProcessEntry.h`:

```cpp
#pragma once

#include <Windows.h>
#include <string>

// A snapshot of one running process, as shown in the process ListView.
struct ProcessEntry {
    DWORD pid = 0;
    std::wstring exeName;
    std::wstring exePath;
    std::wstring windowTitle;
    DWORD currentPriority = 0;
    SIZE_T memoryMB = 0;
};
```

Create `include/appbooster/ListSort.h`:

```cpp
#pragma once

#include "appbooster/ProcessEntry.h"

#include <Windows.h>
#include <string>

struct Rule;
struct EnforcementAction;

// Pure comparison and formatting helpers for the main window's list views.
// No UI dependencies, so this unit is directly unit-testable.
namespace ListSort {

const wchar_t* PriorityString(DWORD priorityClass);
int PriorityRank(DWORD priorityClass);

// All Compare* functions return <0, 0 or >0 in ascending sense.
int CompareProcess(const ProcessEntry& a, const ProcessEntry& b, int col);
int CompareLog(const EnforcementAction& a, const EnforcementAction& b, int col);
int CompareRule(const Rule& a, size_t aIndex, const Rule& b, size_t bIndex, int col);

// "" -> "Never"; today -> "HH:MM:SS"; otherwise -> "MM-DD HH:MM".
// Anything not in "YYYY-MM-DD HH:MM:SS" form is returned unchanged.
std::wstring FormatLastTriggered(const std::wstring& stamp, const SYSTEMTIME& now);

std::wstring MakeTimestamp(const SYSTEMTIME& st);

}  // namespace ListSort
```

Create `src/ListSort.cpp`:

```cpp
#include "appbooster/ListSort.h"

#include "appbooster/PriorityEnforcer.h"
#include "appbooster/RuleManager.h"

#include <cstdio>
#include <cwchar>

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
    return RuleManager::PriorityClassToString(priorityClass);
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
```

Add `lastTriggered` to `Rule` in `include/appbooster/RuleManager.h` (needed for `CompareRule` to compile — full persistence lands in Task 2):

```cpp
struct Rule {
    std::wstring name;
    int matchType = 0;          // 0=ExeName, 1=WindowTitle, 2=Path
    std::wstring matchPattern;  // Supports wildcards (* and ?)
    DWORD priorityClass = NORMAL_PRIORITY_CLASS;
    bool enabled = true;
    std::wstring lastTriggered; // "YYYY-MM-DD HH:MM:SS", empty = never
};
```

Wire the new files into `CMakeLists.txt`: add `src/ListSort.cpp` to `APPBOOSTER_SOURCES` and `include/appbooster/ListSort.h` + `include/appbooster/ProcessEntry.h` to `APPBOOSTER_HEADERS`. Add `/WX` to the MSVC options line so it reads:

```cmake
    add_compile_options(/W4 /WX /utf-8 /permissive-)
```

In `include/appbooster/MainWindow.h`, add `#include "appbooster/ProcessEntry.h"` and replace the nested struct with an alias so existing `MainWindow::ProcessEntry` references keep compiling:

```cpp
    using ProcessEntry = ::ProcessEntry;
```

In `src/MainWindow.cpp`, add `#include "appbooster/ListSort.h"`, delete the file-local `GetPriorityString` and `GetPriorityRank`, and replace their call sites with `ListSort::PriorityString(...)` (returns `const wchar_t*`, so `std::wstring prioStr = ListSort::PriorityString(e.currentPriority);` still works) and `ListSort::PriorityRank(...)`. Replace the inline comparator lambdas in `PopulateProcessList`, `SortProcessList` and `SortLogList` with calls to `ListSort::CompareProcess` / `ListSort::CompareLog`:

```cpp
    std::sort(newEntries.begin(), newEntries.end(),
        [col, asc](const ProcessEntry& a, const ProcessEntry& b) {
            int cmp = ListSort::CompareProcess(a, b, col);
            return asc ? cmp < 0 : cmp > 0;
        });
```

Note: `PriorityString` now returns `Low (Idle)` where `MainWindow`'s deleted local returned `Idle`; that is the intended unification with `RuleManager::PriorityClassToString`.

- [ ] **Step 4: Run test to verify it passes**

Run: `cmake --build build --config Release 2>&1 | grep -iE "warning|error"` — expect no output (`/WX` means any warning is a build failure; fix each one at its source, do not suppress with pragmas).
Run: `ctest --test-dir build -C Release --output-on-failure`
Expected: PASS — `unit` test passes, `0 failures` in the runner output.

- [ ] **Step 5: Commit**

```bash
git add CMakeLists.txt tests include/appbooster/ProcessEntry.h include/appbooster/ListSort.h include/appbooster/RuleManager.h src/ListSort.cpp src/MainWindow.cpp
git commit -m "test: add unit test target and extract list sort/format helpers"
```

---

### Task 2: Rule trigger tracking (`RuleManager` + `PriorityEnforcer` + persistence)

**Files:**
- Modify: `include/appbooster/RuleManager.h`
- Modify: `src/RuleManager.cpp`
- Modify: `src/PriorityEnforcer.cpp`
- Modify: `src/SettingsManager.cpp`
- Modify: `src/App.cpp`
- Test: `tests/test_rules.cpp` (replace the Task 1 placeholder)

**Interfaces:**
- Consumes: `Rule::lastTriggered` and `ListSort::MakeTimestamp` from Task 1.
- Produces:
  - `int RuleManager::GetLastMatchedRuleIndex() const;` — index of the rule that satisfied the most recent `EvaluateProcess`, or `-1` if none matched.
  - `void RuleManager::MarkRuleTriggered(size_t index, const std::wstring& timestamp);`
  - `settings.json` rule objects gain a `lastTriggered` string field.

- [ ] **Step 1: Write the failing test**

Replace `tests/test_rules.cpp` with:

```cpp
#include "TestRunner.h"

#include "appbooster/ListSort.h"
#include "appbooster/RuleManager.h"

static Rule MakeRule(const wchar_t* name, int matchType, const wchar_t* pattern,
                     DWORD prio, bool enabled) {
    Rule r;
    r.name = name;
    r.matchType = matchType;
    r.matchPattern = pattern;
    r.priorityClass = prio;
    r.enabled = enabled;
    return r;
}

TEST(EvaluateProcessMatchesExeNameWithWildcards) {
    RuleManager rm;
    rm.AddRule(MakeRule(L"Games", 0, L"*game*.exe", HIGH_PRIORITY_CLASS, true));

    CHECK_EQ(rm.EvaluateProcess(L"mygame64.exe", L"", L"C:\\g\\mygame64.exe"),
             (DWORD)HIGH_PRIORITY_CLASS);
    CHECK_EQ(rm.EvaluateProcess(L"notepad.exe", L"", L"C:\\w\\notepad.exe"), (DWORD)0);
}

TEST(EvaluateProcessUsesFirstMatchingEnabledRule) {
    RuleManager rm;
    rm.AddRule(MakeRule(L"First", 0, L"app.exe", IDLE_PRIORITY_CLASS, true));
    rm.AddRule(MakeRule(L"Second", 0, L"app.exe", REALTIME_PRIORITY_CLASS, true));

    CHECK_EQ(rm.EvaluateProcess(L"app.exe", L"", L""), (DWORD)IDLE_PRIORITY_CLASS);
    CHECK(rm.GetLastMatchedRuleName() == L"First");
    CHECK_EQ(rm.GetLastMatchedRuleIndex(), 0);
}

TEST(EvaluateProcessSkipsDisabledRules) {
    RuleManager rm;
    rm.AddRule(MakeRule(L"Off", 0, L"app.exe", IDLE_PRIORITY_CLASS, false));
    rm.AddRule(MakeRule(L"On", 0, L"app.exe", REALTIME_PRIORITY_CLASS, true));

    CHECK_EQ(rm.EvaluateProcess(L"app.exe", L"", L""), (DWORD)REALTIME_PRIORITY_CLASS);
    CHECK_EQ(rm.GetLastMatchedRuleIndex(), 1);
}

TEST(EvaluateProcessReportsNoMatchIndex) {
    RuleManager rm;
    rm.AddRule(MakeRule(L"Games", 0, L"*game*.exe", HIGH_PRIORITY_CLASS, true));
    CHECK_EQ(rm.EvaluateProcess(L"notepad.exe", L"", L""), (DWORD)0);
    CHECK_EQ(rm.GetLastMatchedRuleIndex(), -1);
}

TEST(EvaluateProcessMatchesWindowTitleAndPath) {
    RuleManager rm;
    rm.AddRule(MakeRule(L"ByTitle", 1, L"*Editor*", ABOVE_NORMAL_PRIORITY_CLASS, true));
    rm.AddRule(MakeRule(L"ByPath", 2, L"C:\\Tools\\*", BELOW_NORMAL_PRIORITY_CLASS, true));

    CHECK_EQ(rm.EvaluateProcess(L"x.exe", L"My Editor - file", L""),
             (DWORD)ABOVE_NORMAL_PRIORITY_CLASS);
    CHECK_EQ(rm.EvaluateProcess(L"y.exe", L"", L"C:\\Tools\\y.exe"),
             (DWORD)BELOW_NORMAL_PRIORITY_CLASS);
}

TEST(MarkRuleTriggeredStampsOnlyThatRule) {
    RuleManager rm;
    rm.AddRule(MakeRule(L"A", 0, L"a.exe", HIGH_PRIORITY_CLASS, true));
    rm.AddRule(MakeRule(L"B", 0, L"b.exe", HIGH_PRIORITY_CLASS, true));

    rm.MarkRuleTriggered(1, L"2026-08-20 12:00:00");

    CHECK(rm.GetRules()[0].lastTriggered.empty());
    CHECK(rm.GetRules()[1].lastTriggered == L"2026-08-20 12:00:00");
}

TEST(MarkRuleTriggeredIgnoresOutOfRangeIndex) {
    RuleManager rm;
    rm.AddRule(MakeRule(L"A", 0, L"a.exe", HIGH_PRIORITY_CLASS, true));
    rm.MarkRuleTriggered(5, L"2026-08-20 12:00:00");   // must not crash
    CHECK(rm.GetRules()[0].lastTriggered.empty());
}

TEST(PriorityClassStringRoundTripsAllSixClasses) {
    const DWORD classes[] = {
        REALTIME_PRIORITY_CLASS, HIGH_PRIORITY_CLASS, ABOVE_NORMAL_PRIORITY_CLASS,
        NORMAL_PRIORITY_CLASS, BELOW_NORMAL_PRIORITY_CLASS, IDLE_PRIORITY_CLASS,
    };
    for (DWORD pc : classes) {
        CHECK_EQ(RuleManager::StringToPriorityClass(
                     RuleManager::PriorityClassToString(pc)), pc);
    }
}
```

Note: `test_listsort.cpp` owns `main()`; this file must not define one.

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build build --config Release --target AppBoosterTests`
Expected: FAIL — `'GetLastMatchedRuleIndex': is not a member of 'RuleManager'`.

- [ ] **Step 3: Write minimal implementation**

In `include/appbooster/RuleManager.h`, add to the public section:

```cpp
    // Index of the rule matched by the most recent EvaluateProcess, or -1.
    int GetLastMatchedRuleIndex() const;

    // Record that a rule caused a successful priority change.
    void MarkRuleTriggered(size_t index, const std::wstring& timestamp);
```

and to the private section:

```cpp
    mutable int m_lastMatchedRuleIndex = -1;
```

In `src/RuleManager.cpp`, inside `EvaluateProcess`, set `m_lastMatchedRuleIndex = -1;` alongside the existing reset of `m_lastMatchedRuleName`, set `m_lastMatchedRuleIndex = static_cast<int>(i);` where the matched name is recorded, and add:

```cpp
int RuleManager::GetLastMatchedRuleIndex() const {
    return m_lastMatchedRuleIndex;
}

void RuleManager::MarkRuleTriggered(size_t index, const std::wstring& timestamp) {
    if (index >= m_rules.size()) return;
    m_rules[index].lastTriggered = timestamp;
}
```

If `EvaluateProcess`'s loop is index-free, convert it to an indexed `for (size_t i = 0; i < m_rules.size(); ++i)` loop.

In `src/PriorityEnforcer.cpp`, after a successful `SetPriorityClass` in `EnforceProcess` (inside `if (action.success) { ... }`, next to the existing `LOG_INFO`), add:

```cpp
            int matchedIndex = m_ruleManager->GetLastMatchedRuleIndex();
            if (matchedIndex >= 0) {
                m_ruleManager->MarkRuleTriggered(static_cast<size_t>(matchedIndex),
                                                 action.timestamp);
            }
```

`EvaluateProcess` is called immediately above in the same function, so the index still refers to this action's rule.

Make `PriorityEnforcer::GetCurrentTimestamp` produce the storage format by delegating to the shared helper (add `#include "appbooster/ListSort.h"`):

```cpp
std::wstring PriorityEnforcer::GetCurrentTimestamp() const {
    SYSTEMTIME st;
    GetLocalTime(&st);
    return ListSort::MakeTimestamp(st);
}
```

In `src/SettingsManager.cpp`, persist the field — in `Load()`'s rule loop:

```cpp
                rule.lastTriggered = JsonUtil::Utf8ToWide(rj.value("lastTriggered", ""));
```

and in `Save()`'s rule loop:

```cpp
        rj["lastTriggered"] = JsonUtil::WideToUtf8(rule.lastTriggered);
```

In `src/App.cpp`, wherever an enforcement pass reports actions and refreshes the log (the `WM_PROCESS_EVENT` handler around line 244 and the poll-timer handler around line 253), persist the updated rules and refresh the rules view. Add after the existing refresh calls in each branch:

```cpp
                    if (app->m_settingsManager && app->m_ruleManager) {
                        app->m_settingsManager->GetSettings().rules =
                            app->m_ruleManager->GetRules();
                        app->m_settingsManager->Save();
                    }
                    if (app->m_mainWindow) app->m_mainWindow->RefreshRulesList();
```

Guard each with the same "an action actually occurred" condition already used for `RefreshLog()` / `RefreshStatus()` in that branch, so idle polls do not write the settings file. Use the member names `App` actually declares in `include/appbooster/App.h` — check them before writing.

- [ ] **Step 4: Run test to verify it passes**

Run: `cmake --build build --config Release 2>&1 | grep -iE "warning|error"` — expect no output.
Run: `ctest --test-dir build -C Release --output-on-failure`
Expected: PASS.

- [ ] **Step 5: Commit**

```bash
git add include/appbooster/RuleManager.h src/RuleManager.cpp src/PriorityEnforcer.cpp src/SettingsManager.cpp src/App.cpp tests/test_rules.cpp
git commit -m "feat: record and persist when each rule last changed a priority"
```

---

### Task 3: Rules list — Last Triggered column, `#` column, sorting, row-to-index mapping

**Files:**
- Modify: `include/appbooster/MainWindow.h`
- Modify: `src/MainWindow.cpp`
- Test: `tests/test_listsort.cpp` (add mapping tests)

**Interfaces:**
- Consumes: `ListSort::CompareRule`, `ListSort::FormatLastTriggered` (Task 1); `Rule::lastTriggered` (Task 2).
- Produces:
  - `std::vector<size_t> ListSort::BuildRuleOrder(const std::vector<Rule>& rules, int col, bool ascending);` — view row -> rule index mapping; identity when `col == 6 && ascending`.
  - `MainWindow` members `m_ruleSortCol` (default 6), `m_ruleSortAsc` (default true), `m_ruleRowToIndex`.
  - `int MainWindow::SelectedRuleIndex() const;` — rule index for the selected view row, or -1.

- [ ] **Step 1: Write the failing test**

Append to `tests/test_listsort.cpp` (above `main()`):

```cpp
TEST(BuildRuleOrderIsIdentityForNaturalOrder) {
    std::vector<Rule> rules(3);
    rules[0].name = L"Charlie";
    rules[1].name = L"Alpha";
    rules[2].name = L"Bravo";

    auto order = ListSort::BuildRuleOrder(rules, 6, true);
    CHECK_EQ(order.size(), (size_t)3);
    CHECK_EQ(order[0], (size_t)0);
    CHECK_EQ(order[1], (size_t)1);
    CHECK_EQ(order[2], (size_t)2);
}

TEST(BuildRuleOrderSortsByNameAndKeepsIndices) {
    std::vector<Rule> rules(3);
    rules[0].name = L"Charlie";
    rules[1].name = L"Alpha";
    rules[2].name = L"Bravo";

    auto asc = ListSort::BuildRuleOrder(rules, 0, true);
    CHECK_EQ(asc[0], (size_t)1);
    CHECK_EQ(asc[1], (size_t)2);
    CHECK_EQ(asc[2], (size_t)0);

    auto desc = ListSort::BuildRuleOrder(rules, 0, false);
    CHECK_EQ(desc[0], (size_t)0);
    CHECK_EQ(desc[1], (size_t)2);
    CHECK_EQ(desc[2], (size_t)1);
}

TEST(BuildRuleOrderIsStableForEqualKeys) {
    std::vector<Rule> rules(3);
    rules[0].name = L"Same";
    rules[1].name = L"Same";
    rules[2].name = L"Same";

    auto order = ListSort::BuildRuleOrder(rules, 0, true);
    CHECK_EQ(order[0], (size_t)0);
    CHECK_EQ(order[1], (size_t)1);
    CHECK_EQ(order[2], (size_t)2);
}
```

Add `#include <vector>` and `#include "appbooster/RuleManager.h"` to the test file if not already present.

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build build --config Release --target AppBoosterTests`
Expected: FAIL — `'BuildRuleOrder': is not a member of 'ListSort'`.

- [ ] **Step 3: Write minimal implementation**

Declare in `include/appbooster/ListSort.h` (add `#include <vector>`):

```cpp
// Maps view row -> rule index for the given sort. Identity for (col 6, ascending).
std::vector<size_t> BuildRuleOrder(const std::vector<Rule>& rules, int col, bool ascending);
```

Implement in `src/ListSort.cpp` (add `#include <algorithm>`):

```cpp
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
```

In `include/appbooster/MainWindow.h`, add members and helpers:

```cpp
    // Sort state for rules list (col 6 == "#", natural evaluation order)
    int m_ruleSortCol = 6;
    bool m_ruleSortAsc = true;
    std::vector<size_t> m_ruleRowToIndex;

    void SortRulesList(int col);
    int SelectedRuleIndex() const;
    bool IsRulesNaturalOrder() const;
    void UpdateRuleButtonStates();
```

In `src/MainWindow.cpp`:

1. Extend the rules columns in `CreateControls()` to seven:

```cpp
    LVCOLUMNW cols[] = {
        { LVCF_TEXT | LVCF_WIDTH, 0, DpiScale(110), (LPWSTR)L"Rule Name" },
        { LVCF_TEXT | LVCF_WIDTH, 0, DpiScale(70),  (LPWSTR)L"Match Type" },
        { LVCF_TEXT | LVCF_WIDTH, 0, DpiScale(110), (LPWSTR)L"Pattern" },
        { LVCF_TEXT | LVCF_WIDTH, 0, DpiScale(80),  (LPWSTR)L"Priority" },
        { LVCF_TEXT | LVCF_WIDTH, 0, DpiScale(55),  (LPWSTR)L"Status" },
        { LVCF_TEXT | LVCF_WIDTH, 0, DpiScale(95),  (LPWSTR)L"Last Triggered" },
        { LVCF_TEXT | LVCF_WIDTH, 0, DpiScale(32),  (LPWSTR)L"#" },
    };
    for (int i = 0; i < 7; ++i) {
        ListView_InsertColumn(m_hListRules, i, &cols[i]);
    }
```

2. Rewrite `PopulateRulesList()` to build the order, fill all seven columns, remember the mapping, keep the sort arrow, and refresh button states:

```cpp
void MainWindow::PopulateRulesList() {
    m_populatingRules = true;
    ListView_DeleteAllItems(m_hListRules);
    m_ruleRowToIndex.clear();

    auto* rm = App::Instance().GetRuleManager();
    if (!rm) { m_populatingRules = false; return; }

    const auto& rules = rm->GetRules();
    m_ruleRowToIndex = ListSort::BuildRuleOrder(rules, m_ruleSortCol, m_ruleSortAsc);

    SYSTEMTIME now;
    GetLocalTime(&now);

    for (int row = 0; row < (int)m_ruleRowToIndex.size(); ++row) {
        size_t ri = m_ruleRowToIndex[row];
        const auto& r = rules[ri];

        LVITEMW item = {};
        item.mask = LVIF_TEXT;
        item.iItem = row;
        item.pszText = (LPWSTR)r.name.c_str();
        ListView_InsertItem(m_hListRules, &item);
        ListView_SetCheckState(m_hListRules, row, r.enabled ? TRUE : FALSE);

        ListView_SetItemText(m_hListRules, row, 1,
            (LPWSTR)RuleManager::MatchTypeToString(r.matchType));
        ListView_SetItemText(m_hListRules, row, 2, (LPWSTR)r.matchPattern.c_str());
        ListView_SetItemText(m_hListRules, row, 3,
            (LPWSTR)RuleManager::PriorityClassToString(r.priorityClass));
        ListView_SetItemText(m_hListRules, row, 4,
            (LPWSTR)(r.enabled ? L"Enabled" : L"Disabled"));

        std::wstring lastTrig = ListSort::FormatLastTriggered(r.lastTriggered, now);
        ListView_SetItemText(m_hListRules, row, 5, (LPWSTR)lastTrig.c_str());

        wchar_t orderStr[16];
        _snwprintf_s(orderStr, _countof(orderStr), _TRUNCATE, L"%zu", ri + 1);
        ListView_SetItemText(m_hListRules, row, 6, orderStr);
    }

    SetSortArrow(m_hListRules, m_ruleSortCol, m_ruleSortAsc);
    m_populatingRules = false;
    UpdateRuleButtonStates();
}
```

Keep whatever the existing implementation did after its loop (e.g. clearing `m_populatingRules`) — the version above already handles it; delete the old body entirely rather than merging.

3. Add the sort entry point and helpers:

```cpp
void MainWindow::SortRulesList(int col) {
    if (col == m_ruleSortCol) {
        m_ruleSortAsc = !m_ruleSortAsc;
    } else {
        m_ruleSortCol = col;
        m_ruleSortAsc = true;
    }
    PopulateRulesList();
    UpdateStatusBar();
}

bool MainWindow::IsRulesNaturalOrder() const {
    return m_ruleSortCol == 6 && m_ruleSortAsc;
}

int MainWindow::SelectedRuleIndex() const {
    int row = ListView_GetNextItem(m_hListRules, -1, LVNI_SELECTED);
    if (row < 0 || row >= (int)m_ruleRowToIndex.size()) return -1;
    return (int)m_ruleRowToIndex[row];
}

void MainWindow::UpdateRuleButtonStates() {
    BOOL natural = IsRulesNaturalOrder() ? TRUE : FALSE;
    if (m_hBtnMoveUp) EnableWindow(m_hBtnMoveUp, natural);
    if (m_hBtnMoveDown) EnableWindow(m_hBtnMoveDown, natural);
}
```

4. In `OnNotify`, handle the rules header click:

```cpp
    if (pNMHDR->idFrom == MW_LIST_RULES && pNMHDR->code == LVN_COLUMNCLICK) {
        auto* pLV = reinterpret_cast<NMLISTVIEW*>(pNMHDR);
        SortRulesList(pLV->iSubItem);
    }
```

5. Map row -> rule index everywhere a rule row is acted on. In the `LVN_ITEMCHANGED` checkbox handler, replace `int index = pLV->iItem;` and its bounds check with:

```cpp
                int row = pLV->iItem;
                if (row < 0 || row >= (int)m_ruleRowToIndex.size()) break;
                int index = (int)m_ruleRowToIndex[row];
```

and update the status-text write to use the row, not the index:

```cpp
                    bool checked = ListView_GetCheckState(m_hListRules, row) != 0;
                    ...
                    ListView_SetItemText(m_hListRules, row, 4,
                        (LPWSTR)(checked ? L"Enabled" : L"Disabled"));
```

(That handler sits inside an `if` block, not a loop — if `break` is not valid there, use nested `if`s instead.)

In `DoEditRule`, `DoRemoveRule`, `DoMoveRuleUp` and `DoMoveRuleDown`, replace each `ListView_GetNextItem(m_hListRules, -1, LVNI_SELECTED)` lookup with `int sel = SelectedRuleIndex(); if (sel < 0) { ...existing "select a rule" message... }`. `DoMoveRuleUp`/`DoMoveRuleDown` additionally start with:

```cpp
    if (!IsRulesNaturalOrder()) return;   // buttons are disabled in sorted views
```

Re-selecting after a move must use the view row: since moves only run in natural order, row == index there, so existing selection code continues to work.

6. In `UpdateStatusBar()`, append a hint when the view is sorted. Locate the existing status text composition and add before it is set:

```cpp
    if (!IsRulesNaturalOrder()) {
        status += L"  |  Rules sorted for viewing - click # to restore order for Move Up/Down";
    }
```

Match the local variable name the function actually uses.

7. Call `UpdateRuleButtonStates()` once after the initial `PopulateRulesList()` in `Show()` so the buttons start correct.

- [ ] **Step 4: Run test to verify it passes**

Run: `cmake --build build --config Release 2>&1 | grep -iE "warning|error"` — expect no output.
Run: `ctest --test-dir build -C Release --output-on-failure`
Expected: PASS.

Manual check — run `build\Release\AppBooster.exe`, then with at least three rules defined:
- Click each rules header: rows reorder, arrow moves, `#` keeps showing original positions.
- With a sorted view, Move Up / Move Down are greyed and the status bar shows the hint.
- Click `#` (ascending): natural order returns, Move buttons re-enable.
- In a name-sorted view, toggle a checkbox on a row whose `#` is not its row position; confirm the Status cell on **that** row flips and, after clicking `#`, the correct rule is the one enabled/disabled.

- [ ] **Step 5: Commit**

```bash
git add include/appbooster/ListSort.h src/ListSort.cpp include/appbooster/MainWindow.h src/MainWindow.cpp tests/test_listsort.cpp
git commit -m "feat: sortable rules list with last-triggered and evaluation-order columns"
```

---

### Task 4: Log list keeps its sort across refreshes

**Files:**
- Modify: `src/MainWindow.cpp` (`PopulateLogList`, `SortLogList`)

**Interfaces:**
- Consumes: `ListSort::CompareLog` (Task 1), `m_logSortCol` / `m_logSortAsc` (existing).
- Produces: nothing new; `SortLogList(col)` becomes a thin wrapper over `PopulateLogList()`.

- [ ] **Step 1: Write the failing test**

This is UI-state behavior with no seam a unit test can reach (the data comes from the live `PriorityEnforcer` singleton). The comparator it relies on is already covered by `CompareLogSortsEachColumn` in Task 1. Verify by the manual check in Step 4 instead — do not invent a test that only re-tests the comparator.

- [ ] **Step 2: Run test to verify it fails**

Run `build\Release\AppBooster.exe`, let at least two enforcement actions appear in the log, sort the log by Process, then trigger another action (start a matching process or wait for a poll).
Expected: FAIL — the log jumps back to newest-first while the Process header still shows a sort arrow.

- [ ] **Step 3: Write minimal implementation**

Replace `PopulateLogList()` so it owns sorting, and reduce `SortLogList()` to toggling state:

```cpp
void MainWindow::PopulateLogList() {
    ListView_DeleteAllItems(m_hListLog);

    auto* pe = App::Instance().GetPriorityEnforcer();
    if (!pe) return;

    auto actions = pe->GetRecentActions();   // copy so we can order it

    if (m_logSortCol < 0) {
        std::reverse(actions.begin(), actions.end());   // default: newest first
    } else {
        int col = m_logSortCol;
        bool asc = m_logSortAsc;
        std::stable_sort(actions.begin(), actions.end(),
            [col, asc](const EnforcementAction& a, const EnforcementAction& b) {
                int cmp = ListSort::CompareLog(a, b, col);
                return asc ? cmp < 0 : cmp > 0;
            });
    }

    for (int i = 0; i < (int)actions.size(); ++i) {
        const auto& a = actions[i];

        LVITEMW item = {};
        item.mask = LVIF_TEXT;
        item.iItem = i;
        item.pszText = (LPWSTR)a.timestamp.c_str();
        ListView_InsertItem(m_hListLog, &item);

        ListView_SetItemText(m_hListLog, i, 1, (LPWSTR)a.processName.c_str());
        ListView_SetItemText(m_hListLog, i, 2, (LPWSTR)a.ruleName.c_str());

        std::wstring change = std::wstring(RuleManager::PriorityClassToString(a.oldPriority))
            + L" -> " + RuleManager::PriorityClassToString(a.newPriority);
        ListView_SetItemText(m_hListLog, i, 3, (LPWSTR)change.c_str());

        ListView_SetItemText(m_hListLog, i, 4, (LPWSTR)(a.success ? L"OK" : L"Failed"));
    }

    if (m_logSortCol >= 0) SetSortArrow(m_hListLog, m_logSortCol, m_logSortAsc);
}

void MainWindow::SortLogList(int col) {
    if (col == m_logSortCol) {
        m_logSortAsc = !m_logSortAsc;
    } else {
        m_logSortCol = col;
        m_logSortAsc = true;
    }
    PopulateLogList();
}
```

- [ ] **Step 4: Run test to verify it passes**

Run: `cmake --build build --config Release 2>&1 | grep -iE "warning|error"` — expect no output.
Manual: repeat the Step 2 procedure — the log stays sorted by Process (arrow and order agree) after new actions arrive.

- [ ] **Step 5: Commit**

```bash
git add src/MainWindow.cpp
git commit -m "fix: preserve activity log sort order across refreshes"
```

---

### Task 5: `ThemedMenu` — owner-drawn popup menu in the app palette

**Files:**
- Create: `include/appbooster/ThemedMenu.h`
- Create: `src/ThemedMenu.cpp`
- Modify: `CMakeLists.txt`

**Interfaces:**
- Consumes: nothing from earlier tasks.
- Produces:
  - `struct ThemedMenuColors { COLORREF bg, text, disabledText, selBg, selText, separator; };`
  - `class ThemedMenu` with:
    - `explicit ThemedMenu(const ThemedMenuColors& colors, HFONT font, UINT dpi);`
    - `void AddItem(UINT id, const std::wstring& text, bool enabled = true, bool radioChecked = false);`
    - `void AddSeparator();`
    - `void AddSubMenu(const std::wstring& text, ThemedMenu& submenu);` — the submenu must outlive the `TrackPopupMenu` call.
    - `int Track(HWND owner, POINT screenPt);` — returns the chosen command id, or 0.
    - `bool OnMeasureItem(MEASUREITEMSTRUCT* mis) const;` / `bool OnDrawItem(const DRAWITEMSTRUCT* dis) const;` — return `false` when the message is not one of this menu's items.
  - Non-copyable; destructor destroys the `HMENU` and the background brush.

- [ ] **Step 1: Write the failing test**

`ThemedMenu` is pure Win32 GDI/menu code — `HMENU`, `HDC` and `TrackPopupMenu` need a real message loop and a real device context, so there is no unit-testable seam here. Verification is the compile plus the manual checklist in Task 6 Step 4. Do not add a test that merely constructs the object and asserts nothing.

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build build --config Release`
Expected: FAIL — `Cannot open include file: 'appbooster/ThemedMenu.h'` once Task 6 references it. Before Task 6 exists, confirm the new files compile clean on their own by building this task's changes.

- [ ] **Step 3: Write minimal implementation**

Create `include/appbooster/ThemedMenu.h`:

```cpp
#pragma once

#include <Windows.h>
#include <memory>
#include <string>
#include <vector>

struct ThemedMenuColors {
    COLORREF bg = 0;
    COLORREF text = 0;
    COLORREF disabledText = 0;
    COLORREF selBg = 0;
    COLORREF selText = 0;
    COLORREF separator = 0;
};

// A popup menu drawn in the application's palette instead of the system's.
// Items are MF_OWNERDRAW; the host window forwards WM_MEASUREITEM and
// WM_DRAWITEM to OnMeasureItem/OnDrawItem while the menu is up.
class ThemedMenu {
public:
    ThemedMenu(const ThemedMenuColors& colors, HFONT font, UINT dpi);
    ~ThemedMenu();

    ThemedMenu(const ThemedMenu&) = delete;
    ThemedMenu& operator=(const ThemedMenu&) = delete;

    void AddItem(UINT id, const std::wstring& text, bool enabled = true,
                 bool radioChecked = false);
    void AddSeparator();
    void AddSubMenu(const std::wstring& text, ThemedMenu& submenu);

    // Returns the selected command id, or 0 if dismissed.
    int Track(HWND owner, POINT screenPt);

    bool OnMeasureItem(MEASUREITEMSTRUCT* mis) const;
    bool OnDrawItem(const DRAWITEMSTRUCT* dis) const;

    HMENU Handle() const { return m_hMenu; }

private:
    struct Item {
        std::wstring text;
        bool separator = false;
        bool radioChecked = false;
        bool enabled = true;
    };

    const Item* FindItem(ULONG_PTR itemData) const;
    int Scale(int value) const;

    ThemedMenuColors m_colors;
    HFONT m_font = nullptr;
    UINT m_dpi = 96;
    HMENU m_hMenu = nullptr;
    HBRUSH m_hBrBack = nullptr;
    std::vector<std::unique_ptr<Item>> m_items;
};
```

Create `src/ThemedMenu.cpp`:

```cpp
#include "appbooster/ThemedMenu.h"

ThemedMenu::ThemedMenu(const ThemedMenuColors& colors, HFONT font, UINT dpi)
    : m_colors(colors), m_font(font), m_dpi(dpi) {
    m_hMenu = CreatePopupMenu();
    m_hBrBack = CreateSolidBrush(m_colors.bg);

    MENUINFO mi = {};
    mi.cbSize = sizeof(mi);
    mi.fMask = MIM_BACKGROUND | MIM_APPLYTOSUBMENUS;
    mi.hbrBack = m_hBrBack;
    SetMenuInfo(m_hMenu, &mi);
}

ThemedMenu::~ThemedMenu() {
    if (m_hMenu) DestroyMenu(m_hMenu);
    if (m_hBrBack) DeleteObject(m_hBrBack);
}

int ThemedMenu::Scale(int value) const {
    return MulDiv(value, (int)m_dpi, 96);
}

void ThemedMenu::AddItem(UINT id, const std::wstring& text, bool enabled,
                         bool radioChecked) {
    auto item = std::make_unique<Item>();
    item->text = text;
    item->radioChecked = radioChecked;
    item->enabled = enabled;

    MENUITEMINFOW mii = {};
    mii.cbSize = sizeof(mii);
    mii.fMask = MIIM_FTYPE | MIIM_ID | MIIM_DATA | MIIM_STATE;
    mii.fType = MFT_OWNERDRAW;
    mii.wID = id;
    mii.dwItemData = reinterpret_cast<ULONG_PTR>(item.get());
    mii.fState = enabled ? MFS_ENABLED : MFS_DISABLED;
    InsertMenuItemW(m_hMenu, GetMenuItemCount(m_hMenu), TRUE, &mii);

    m_items.push_back(std::move(item));
}

void ThemedMenu::AddSeparator() {
    auto item = std::make_unique<Item>();
    item->separator = true;

    MENUITEMINFOW mii = {};
    mii.cbSize = sizeof(mii);
    mii.fMask = MIIM_FTYPE | MIIM_DATA | MIIM_STATE;
    mii.fType = MFT_OWNERDRAW;
    mii.dwItemData = reinterpret_cast<ULONG_PTR>(item.get());
    mii.fState = MFS_DISABLED;
    InsertMenuItemW(m_hMenu, GetMenuItemCount(m_hMenu), TRUE, &mii);

    m_items.push_back(std::move(item));
}

void ThemedMenu::AddSubMenu(const std::wstring& text, ThemedMenu& submenu) {
    auto item = std::make_unique<Item>();
    item->text = text;

    MENUITEMINFOW mii = {};
    mii.cbSize = sizeof(mii);
    mii.fMask = MIIM_FTYPE | MIIM_DATA | MIIM_STATE | MIIM_SUBMENU;
    mii.fType = MFT_OWNERDRAW;
    mii.dwItemData = reinterpret_cast<ULONG_PTR>(item.get());
    mii.fState = MFS_ENABLED;
    mii.hSubMenu = submenu.Handle();
    InsertMenuItemW(m_hMenu, GetMenuItemCount(m_hMenu), TRUE, &mii);

    m_items.push_back(std::move(item));
}

int ThemedMenu::Track(HWND owner, POINT screenPt) {
    return (int)TrackPopupMenu(m_hMenu,
        TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY,
        screenPt.x, screenPt.y, 0, owner, nullptr);
}

const ThemedMenu::Item* ThemedMenu::FindItem(ULONG_PTR itemData) const {
    for (const auto& item : m_items) {
        if (reinterpret_cast<ULONG_PTR>(item.get()) == itemData) return item.get();
    }
    return nullptr;
}

bool ThemedMenu::OnMeasureItem(MEASUREITEMSTRUCT* mis) const {
    if (!mis || mis->CtlType != ODT_MENU) return false;
    const Item* item = FindItem(mis->itemData);
    if (!item) return false;

    if (item->separator) {
        mis->itemWidth = Scale(60);
        mis->itemHeight = Scale(7);
        return true;
    }

    HDC hdc = GetDC(nullptr);
    HFONT old = (HFONT)SelectObject(hdc, m_font);
    SIZE sz = {};
    GetTextExtentPoint32W(hdc, item->text.c_str(), (int)item->text.size(), &sz);
    TEXTMETRICW tm = {};
    GetTextMetricsW(hdc, &tm);
    SelectObject(hdc, old);
    ReleaseDC(nullptr, hdc);

    mis->itemWidth = (UINT)(sz.cx + Scale(46));    // gutter + right padding
    mis->itemHeight = (UINT)(tm.tmHeight + Scale(10));
    return true;
}

bool ThemedMenu::OnDrawItem(const DRAWITEMSTRUCT* dis) const {
    if (!dis || dis->CtlType != ODT_MENU) return false;
    const Item* item = FindItem(dis->itemData);
    if (!item) return false;

    RECT rc = dis->rcItem;

    if (item->separator) {
        HBRUSH bg = CreateSolidBrush(m_colors.bg);
        FillRect(dis->hDC, &rc, bg);
        DeleteObject(bg);

        HPEN pen = CreatePen(PS_SOLID, 1, m_colors.separator);
        HPEN oldPen = (HPEN)SelectObject(dis->hDC, pen);
        int y = (rc.top + rc.bottom) / 2;
        MoveToEx(dis->hDC, rc.left + Scale(4), y, nullptr);
        LineTo(dis->hDC, rc.right - Scale(4), y);
        SelectObject(dis->hDC, oldPen);
        DeleteObject(pen);
        return true;
    }

    bool selected = (dis->itemState & ODS_SELECTED) != 0;
    bool disabled = (dis->itemState & (ODS_DISABLED | ODS_GRAYED)) != 0;

    HBRUSH bg = CreateSolidBrush(selected ? m_colors.selBg : m_colors.bg);
    FillRect(dis->hDC, &rc, bg);
    DeleteObject(bg);

    int savedDC = SaveDC(dis->hDC);
    SelectObject(dis->hDC, m_font);
    SetBkMode(dis->hDC, TRANSPARENT);
    SetTextColor(dis->hDC,
        disabled ? m_colors.disabledText : (selected ? m_colors.selText : m_colors.text));

    if (item->radioChecked) {
        RECT rcMark = rc;
        rcMark.left += Scale(6);
        rcMark.right = rcMark.left + Scale(16);
        DrawTextW(dis->hDC, L"\u2022", 1, &rcMark,
                  DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_NOPREFIX);
    }

    RECT rcText = rc;
    rcText.left += Scale(26);
    rcText.right -= Scale(12);
    DrawTextW(dis->hDC, item->text.c_str(), (int)item->text.size(), &rcText,
              DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_NOPREFIX);

    RestoreDC(dis->hDC, savedDC);
    return true;
}
```

Note: Windows draws the submenu arrow itself for owner-draw items with a popup, so no arrow glyph is drawn here.

Add `src/ThemedMenu.cpp` to `APPBOOSTER_SOURCES` and `include/appbooster/ThemedMenu.h` to `APPBOOSTER_HEADERS` in `CMakeLists.txt`.

- [ ] **Step 4: Run test to verify it passes**

Run: `cmake --build build --config Release 2>&1 | grep -iE "warning|error"` — expect no output. (`ThemedMenu` has no callers yet; MSVC does not warn about unused non-static functions, so a clean build is the pass condition. If `/WX` flags an unreferenced local or conversion, fix it here.)

- [ ] **Step 5: Commit**

```bash
git add CMakeLists.txt include/appbooster/ThemedMenu.h src/ThemedMenu.cpp
git commit -m "feat: add owner-drawn themed popup menu"
```

---

### Task 6: Process list context menu — set priority, create rule, end process

**Files:**
- Modify: `include/appbooster/MainWindow.h`
- Modify: `src/MainWindow.cpp`

**Interfaces:**
- Consumes: `ThemedMenu` / `ThemedMenuColors` (Task 5), `ListSort::PriorityString` (Task 1).
- Produces:
  - Command ids `MW_CTX_PRIO_REALTIME` (2110) … `MW_CTX_PRIO_IDLE` (2115), `MW_CTX_END_PROCESS` (2116).
  - `void MainWindow::ShowProcessContextMenu(POINT screenPt);`
  - `void MainWindow::DoSetProcessPriority(DWORD priorityClass);`
  - `void MainWindow::DoEndProcess();`
  - `void MainWindow::OnMeasureItem(MEASUREITEMSTRUCT* mis);`
  - `ThemedMenuColors MainWindow::MenuColors() const;`

- [ ] **Step 1: Write the failing test**

Priority setting and termination act on live OS processes through `SetPriorityClass` / `TerminateProcess`; there is no seam to unit-test without a process-API abstraction that this change does not justify building. The priority *names and ordering* they depend on are covered by `PriorityStringCoversAllSixClasses` and `PriorityRankOrdersAllSixClasses` (Task 1). Verify the rest with the manual checklist in Step 4.

- [ ] **Step 2: Run test to verify it fails**

Run `build\Release\AppBooster.exe`, right-click a process row.
Expected: FAIL — a white system-colored menu appears with only the two "Create Rule" entries, no priority submenu and no End Process; right-clicking a row that is not selected acts on the previously selected row.

- [ ] **Step 3: Write minimal implementation**

In `src/MainWindow.cpp`, add `#include "appbooster/ThemedMenu.h"` and the new ids next to the existing context ids:

```cpp
static constexpr int MW_CTX_PRIO_REALTIME = 2110;
static constexpr int MW_CTX_PRIO_HIGH = 2111;
static constexpr int MW_CTX_PRIO_ABOVE = 2112;
static constexpr int MW_CTX_PRIO_NORMAL = 2113;
static constexpr int MW_CTX_PRIO_BELOW = 2114;
static constexpr int MW_CTX_PRIO_IDLE = 2115;
static constexpr int MW_CTX_END_PROCESS = 2116;
```

Declare in `include/appbooster/MainWindow.h` (private):

```cpp
    void ShowProcessContextMenu(POINT screenPt);
    void DoSetProcessPriority(DWORD priorityClass);
    void DoEndProcess();
    void OnMeasureItem(MEASUREITEMSTRUCT* mis);
    ThemedMenuColors MenuColors() const;

    ThemedMenu* m_activeMenu = nullptr;      // set only while a menu is up
    ThemedMenu* m_activeSubMenu = nullptr;
```

with a forward declaration `class ThemedMenu;` and `#include "appbooster/ThemedMenu.h"` (the struct return type needs the full definition, so include it).

Implement the palette accessor:

```cpp
ThemedMenuColors MainWindow::MenuColors() const {
    ThemedMenuColors c;
    if (m_isDarkEffective) {
        bool isGreenDark = (m_themeMode == ThemeMode::Dark);
        c.bg = m_clrBg;
        c.text = m_clrText;
        c.disabledText = isGreenDark ? RGB(20, 120, 20) : RGB(130, 130, 130);
        c.selBg = isGreenDark ? CLR_DARK_SEL_BG : RGB(0, 80, 120);
        c.selText = isGreenDark ? CLR_DARK_SEL_TEXT : RGB(255, 255, 255);
        c.separator = isGreenDark ? RGB(0, 90, 0) : RGB(80, 80, 80);
    } else {
        c.bg = GetSysColor(COLOR_MENU);
        c.text = GetSysColor(COLOR_MENUTEXT);
        c.disabledText = GetSysColor(COLOR_GRAYTEXT);
        c.selBg = GetSysColor(COLOR_HIGHLIGHT);
        c.selText = GetSysColor(COLOR_HIGHLIGHTTEXT);
        c.separator = GetSysColor(COLOR_BTNSHADOW);
    }
    return c;
}
```

Replace the `NM_RCLICK` branch in `OnNotify` with a hit-test that selects the clicked row first:

```cpp
    if (pNMHDR->idFrom == MW_LIST_PROCESSES && pNMHDR->code == NM_RCLICK) {
        auto* pIA = reinterpret_cast<NMITEMACTIVATE*>(pNMHDR);
        if (pIA->iItem >= 0) {
            ListView_SetItemState(m_hListProcesses, pIA->iItem,
                LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
            POINT pt;
            GetCursorPos(&pt);
            ShowProcessContextMenu(pt);
        }
    }
```

Build and track the menu:

```cpp
void MainWindow::ShowProcessContextMenu(POINT screenPt) {
    int sel = ListView_GetNextItem(m_hListProcesses, -1, LVNI_SELECTED);
    if (sel < 0 || sel >= (int)m_processEntries.size()) return;
    const auto& proc = m_processEntries[sel];

    ThemedMenuColors colors = MenuColors();

    ThemedMenu prio(colors, m_hFont, m_currentDpi);
    struct PrioEntry { int id; DWORD pc; };
    const PrioEntry prios[] = {
        { MW_CTX_PRIO_REALTIME, REALTIME_PRIORITY_CLASS },
        { MW_CTX_PRIO_HIGH,     HIGH_PRIORITY_CLASS },
        { MW_CTX_PRIO_ABOVE,    ABOVE_NORMAL_PRIORITY_CLASS },
        { MW_CTX_PRIO_NORMAL,   NORMAL_PRIORITY_CLASS },
        { MW_CTX_PRIO_BELOW,    BELOW_NORMAL_PRIORITY_CLASS },
        { MW_CTX_PRIO_IDLE,     IDLE_PRIORITY_CLASS },
    };
    for (const auto& p : prios) {
        prio.AddItem((UINT)p.id, ListSort::PriorityString(p.pc), true,
                     proc.currentPriority == p.pc);
    }

    ThemedMenu menu(colors, m_hFont, m_currentDpi);
    menu.AddSubMenu(L"Set Priority", prio);
    menu.AddSeparator();
    menu.AddItem(MW_CTX_RULE_BY_EXE, L"Create Rule from Exe Name...");
    if (!proc.windowTitle.empty()) {
        menu.AddItem(MW_CTX_RULE_BY_TITLE, L"Create Rule from Window Title...");
    }
    menu.AddSeparator();
    menu.AddItem(MW_CTX_END_PROCESS, L"End Process...");

    m_activeMenu = &menu;
    m_activeSubMenu = &prio;
    int cmd = menu.Track(m_hWnd, screenPt);
    m_activeMenu = nullptr;
    m_activeSubMenu = nullptr;

    if (cmd > 0) {
        SendMessageW(m_hWnd, WM_COMMAND, MAKEWPARAM(cmd, 0), 0);
    }
}
```

`TPM_RETURNCMD` means the menu returns the id instead of posting it, so the explicit `WM_COMMAND` keeps all handling in `OnCommand`.

Route the new commands in `OnCommand`:

```cpp
        case MW_CTX_PRIO_REALTIME: DoSetProcessPriority(REALTIME_PRIORITY_CLASS); break;
        case MW_CTX_PRIO_HIGH:     DoSetProcessPriority(HIGH_PRIORITY_CLASS); break;
        case MW_CTX_PRIO_ABOVE:    DoSetProcessPriority(ABOVE_NORMAL_PRIORITY_CLASS); break;
        case MW_CTX_PRIO_NORMAL:   DoSetProcessPriority(NORMAL_PRIORITY_CLASS); break;
        case MW_CTX_PRIO_BELOW:    DoSetProcessPriority(BELOW_NORMAL_PRIORITY_CLASS); break;
        case MW_CTX_PRIO_IDLE:     DoSetProcessPriority(IDLE_PRIORITY_CLASS); break;
        case MW_CTX_END_PROCESS:   DoEndProcess(); break;
```

Implement the two actions:

```cpp
void MainWindow::DoSetProcessPriority(DWORD priorityClass) {
    int sel = ListView_GetNextItem(m_hListProcesses, -1, LVNI_SELECTED);
    if (sel < 0 || sel >= (int)m_processEntries.size()) return;
    const auto& proc = m_processEntries[sel];

    HANDLE hProc = OpenProcess(
        PROCESS_SET_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, proc.pid);
    if (!hProc) {
        wchar_t msg[256];
        _snwprintf_s(msg, _countof(msg), _TRUNCATE,
            L"Cannot open %s (PID %u): error %u.",
            proc.exeName.c_str(), proc.pid, GetLastError());
        MessageBoxW(m_hWnd, msg, L"AppBooster", MB_OK | MB_ICONERROR);
        return;
    }

    BOOL ok = SetPriorityClass(hProc, priorityClass);
    DWORD err = GetLastError();
    DWORD actual = GetPriorityClass(hProc);   // Realtime is silently downgraded
                                              // without SeIncreaseBasePriorityPrivilege
    CloseHandle(hProc);

    if (!ok) {
        wchar_t msg[256];
        _snwprintf_s(msg, _countof(msg), _TRUNCATE,
            L"Failed to set priority for %s (PID %u): error %u.",
            proc.exeName.c_str(), proc.pid, err);
        MessageBoxW(m_hWnd, msg, L"AppBooster", MB_OK | MB_ICONERROR);
        return;
    }

    LOG_INFO(L"Manually set %s (PID %u) priority to %s (actual: %s)",
        proc.exeName.c_str(), proc.pid,
        ListSort::PriorityString(priorityClass), ListSort::PriorityString(actual));

    wchar_t status[256];
    if (actual != priorityClass) {
        _snwprintf_s(status, _countof(status), _TRUNCATE,
            L"%s (PID %u): Windows applied %s instead of %s",
            proc.exeName.c_str(), proc.pid,
            ListSort::PriorityString(actual), ListSort::PriorityString(priorityClass));
    } else {
        auto* rm = App::Instance().GetRuleManager();
        bool ruled = rm && rm->EvaluateProcess(proc.exeName, proc.windowTitle,
                                               proc.exePath) != 0;
        _snwprintf_s(status, _countof(status), _TRUNCATE,
            ruled ? L"%s (PID %u) set to %s - a rule matches and may override it"
                  : L"%s (PID %u) set to %s",
            proc.exeName.c_str(), proc.pid, ListSort::PriorityString(actual));
    }
    SendMessageW(m_hStatusBar, SB_SETTEXT, 0, (LPARAM)status);

    PopulateProcessList();
}

void MainWindow::DoEndProcess() {
    int sel = ListView_GetNextItem(m_hListProcesses, -1, LVNI_SELECTED);
    if (sel < 0 || sel >= (int)m_processEntries.size()) return;
    const auto& proc = m_processEntries[sel];

    wchar_t prompt[512];
    _snwprintf_s(prompt, _countof(prompt), _TRUNCATE,
        L"End %s (PID %u)?\n\nUnsaved work in this process will be lost.",
        proc.exeName.c_str(), proc.pid);
    if (MessageBoxW(m_hWnd, prompt, L"AppBooster - End Process",
                    MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
        return;
    }

    DWORD pid = proc.pid;
    std::wstring name = proc.exeName;

    HANDLE hProc = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
    if (!hProc || !TerminateProcess(hProc, 1)) {
        DWORD err = GetLastError();
        if (hProc) CloseHandle(hProc);
        wchar_t msg[256];
        _snwprintf_s(msg, _countof(msg), _TRUNCATE,
            L"Could not end %s (PID %u): error %u.\n\n"
            L"Protected system processes cannot be terminated.",
            name.c_str(), pid, err);
        MessageBoxW(m_hWnd, msg, L"AppBooster", MB_OK | MB_ICONERROR);
        return;
    }
    CloseHandle(hProc);

    LOG_INFO(L"Terminated %s (PID %u)", name.c_str(), pid);

    wchar_t status[256];
    _snwprintf_s(status, _countof(status), _TRUNCATE,
        L"Ended %s (PID %u)", name.c_str(), pid);
    SendMessageW(m_hStatusBar, SB_SETTEXT, 0, (LPARAM)status);

    PopulateProcessList();
}
```

`proc` is a reference into `m_processEntries`, which `PopulateProcessList()` rebuilds — copy `pid`/`exeName` before any call that repopulates, as `DoEndProcess` does above.

Forward the owner-draw messages. In `WndProc`, add:

```cpp
        case WM_MEASUREITEM:
            if (pThis) {
                pThis->OnMeasureItem(reinterpret_cast<MEASUREITEMSTRUCT*>(lParam));
                return TRUE;
            }
            break;
```

matching the existing `WM_DRAWITEM` case's style and the pointer name that case already uses. Implement:

```cpp
void MainWindow::OnMeasureItem(MEASUREITEMSTRUCT* mis) {
    if (!mis || mis->CtlType != ODT_MENU) return;
    if (m_activeSubMenu && m_activeSubMenu->OnMeasureItem(mis)) return;
    if (m_activeMenu) m_activeMenu->OnMeasureItem(mis);
}
```

and at the top of `OnDrawItem`, before its existing button handling:

```cpp
    if (pDIS->CtlType == ODT_MENU) {
        if (m_activeSubMenu && m_activeSubMenu->OnDrawItem(pDIS)) return;
        if (m_activeMenu) m_activeMenu->OnDrawItem(pDIS);
        return;
    }
```

- [ ] **Step 4: Run test to verify it passes**

Run: `cmake --build build --config Release 2>&1 | grep -iE "warning|error"` — expect no output.
Run: `ctest --test-dir build -C Release --output-on-failure` — expect PASS.

Manual checklist with `build\Release\AppBooster.exe` (repeat in Dark, Light, and System themes):
- Right-click a row that is **not** selected: that row becomes selected and the menu targets it.
- The menu background, text, separators and hover highlight match the active theme — no white rectangle, no light border strip in dark mode.
- `Set Priority` opens a submenu with all six classes; the process's current class shows the radio dot.
- Set a user-mode process to Above Normal: the Priority column updates after the list refreshes.
- Set a process to Low (Idle) and back to Normal: both apply.
- Set a process to Realtime: it either applies or the status bar reports the class Windows actually used.
- Set the priority of a process that a rule matches: the status bar warns that the rule may override it.
- `End Process...` on a scratch process (e.g. a spare `notepad.exe`): confirm prompt appears, No cancels, Yes terminates and the row disappears on refresh.
- `End Process...` on a protected process (e.g. `csrss.exe`): an error message box reports the failure; the app stays responsive.
- Repeat the menu checks at 150% display scaling: item height and text are not clipped.

- [ ] **Step 5: Commit**

```bash
git add include/appbooster/MainWindow.h src/MainWindow.cpp
git commit -m "feat: themed process context menu with priority, rule and end-process actions"
```

---

### Task 7: Documentation

**Files:**
- Modify: `README.md`

**Interfaces:**
- Consumes: the finished behavior from Tasks 1-6.
- Produces: nothing code-facing.

- [ ] **Step 1: Write the failing test**

Documentation has no automated test. The check is that every claim below is one you have personally exercised in Task 3/4/6's manual checklists — do not document behavior you have not run.

- [ ] **Step 2: Run test to verify it fails**

Run: `grep -n "Last Triggered\|End Process\|context menu" README.md`
Expected: no matches for the new behavior — the Features list still describes sorting as process-list-and-log only.

- [ ] **Step 3: Write minimal implementation**

Update the **Sortable columns** bullet to cover all three lists and the rules-order caveat, and add bullets for rule activity tracking and the context menu:

```markdown
- **Sortable columns** — Click column headers on any list (processes, rules, activity log) to sort by that field, with ascending/descending toggle and sort arrows. Sorting the rules list is view-only: the `#` column shows each rule's evaluation position, and Move Up / Move Down are disabled until you click `#` to restore evaluation order.
- **Rule activity** — The rules list shows when each rule last changed a process's priority ("Never" until it does), persisted across restarts.
- **Process context menu** — Right-click any process to set its priority (all six Windows classes, including Realtime and Low (Idle)), create a rule from its exe name or window title, or end the process. The menu is drawn in the active theme.
```

Add a note under Usage that a priority set from the context menu is a one-off change that a matching rule will override on the next enforcement pass, and that Realtime may be downgraded to High by Windows when the required privilege is unavailable.

Add a **Building and testing** line documenting the test target:

```markdown
Unit tests: `cmake --build build --config Release && ctest --test-dir build -C Release --output-on-failure`
```

- [ ] **Step 4: Run test to verify it passes**

Run: `grep -n "Last Triggered\|End Process\|ctest" README.md`
Expected: matches for each new claim.

- [ ] **Step 5: Commit**

```bash
git add README.md
git commit -m "docs: describe rules sorting, rule activity and process context menu"
```

---

## Self-Review

**Spec coverage:**

| Spec section | Task |
|---|---|
| 1. Rules list sorting vs. rule order (`#` column, view-only sort, disabled Move buttons, row-to-index mapping) | 3 |
| 2. Last Triggered (Rule field, matched index, MarkRuleTriggered, enforcer stamp, persistence, formatting, sorting) | 1 (format/compare), 2 (tracking/persistence), 3 (display) |
| 3. Process context menu (hit-test select, six priority classes, realtime read-back, rule-override note, End Process with confirm) | 6 |
| 4. Themed menu (owner-draw, MENUINFO background, measure/draw forwarding, light-mode path) | 5 (unit), 6 (wiring) |
| 5. Supporting refactor (`ProcessEntry.h`, `ListSort` unit) | 1 |
| 6. Build policy (`/WX`) | 1 |
| Testing (`AppBoosterTests`, `TestRunner.h`, both test files, CTest) | 1, 2, 3 |
| Log sort lost on refresh (spec Problem #1) | 4 |

**Type consistency:** `ProcessEntry` is defined once in Task 1 and aliased inside `MainWindow`. `ListSort::CompareRule` takes `(const Rule&, size_t, const Rule&, size_t, int)` in Tasks 1 and 3. `BuildRuleOrder` returns `std::vector<size_t>` and is consumed as `m_ruleRowToIndex` of that type. `ThemedMenu::AddItem(UINT, const std::wstring&, bool, bool)` matches every call site in Task 6. Rule column indices are consistent throughout: 0 name, 1 match type, 2 pattern, 3 priority, 4 status, 5 last triggered, 6 order.

**Known gaps accepted:** `ThemedMenu` drawing, `TerminateProcess`, and `SetPriorityClass` have no automated coverage; each is verified by an explicit manual checklist rather than a test that would only re-assert already-tested helpers.

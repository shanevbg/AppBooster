#include "TestRunner.h"

#include "appbooster/ListSort.h"
#include "appbooster/PriorityEnforcer.h"
#include "appbooster/RuleManager.h"

#include <vector>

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

TEST(PriorityStringReportsUnreadablePriorityAsUnknown) {
    CHECK(std::wstring(ListSort::PriorityString(0)) == L"Unknown");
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

int main() {
    return testing::RunAll();
}

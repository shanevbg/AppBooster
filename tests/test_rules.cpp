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

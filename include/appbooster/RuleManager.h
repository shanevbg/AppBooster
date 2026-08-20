#pragma once

#include <Windows.h>
#include <string>
#include <vector>

struct Rule {
    std::wstring name;
    int matchType = 0;          // 0=ExeName, 1=WindowTitle, 2=Path
    std::wstring matchPattern;  // Supports wildcards (* and ?)
    DWORD priorityClass = NORMAL_PRIORITY_CLASS;
    bool enabled = true;
    std::wstring lastTriggered; // "YYYY-MM-DD HH:MM:SS", empty = never
};

class RuleManager {
public:
    void AddRule(const Rule& rule);
    void UpdateRule(size_t index, const Rule& rule);
    void RemoveRule(size_t index);
    void MoveRule(size_t from, size_t to);

    const std::vector<Rule>& GetRules() const;
    void SetRules(const std::vector<Rule>& rules);

    // Evaluate a process against all rules; returns the priority class
    // of the first matching enabled rule, or 0 if no match.
    DWORD EvaluateProcess(const std::wstring& exeName,
                          const std::wstring& windowTitle,
                          const std::wstring& exePath) const;

    // Get the rule name that matched (for logging)
    std::wstring GetLastMatchedRuleName() const;

    // Index of the rule matched by the most recent EvaluateProcess, or -1.
    int GetLastMatchedRuleIndex() const;

    // Record that a rule caused a successful priority change.
    void MarkRuleTriggered(size_t index, const std::wstring& timestamp);

    static const wchar_t* PriorityClassToString(DWORD pc);
    static DWORD StringToPriorityClass(const std::wstring& s);
    static const wchar_t* MatchTypeToString(int mt);

private:
    bool MatchesPattern(const std::wstring& text,
                        const std::wstring& pattern) const;
    std::vector<Rule> m_rules;
    mutable std::wstring m_lastMatchedRuleName;
    mutable int m_lastMatchedRuleIndex = -1;
};

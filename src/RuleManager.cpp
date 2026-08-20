#include "appbooster/RuleManager.h"
#include "appbooster/Constants.h"

#include <algorithm>
#include <cwctype>

void RuleManager::AddRule(const Rule& rule) {
    m_rules.push_back(rule);
}

void RuleManager::UpdateRule(size_t index, const Rule& rule) {
    if (index < m_rules.size()) {
        m_rules[index] = rule;
    }
}

void RuleManager::RemoveRule(size_t index) {
    if (index < m_rules.size()) {
        m_rules.erase(m_rules.begin() + index);
    }
}

void RuleManager::MoveRule(size_t from, size_t to) {
    if (from >= m_rules.size() || to >= m_rules.size() || from == to) return;
    Rule rule = std::move(m_rules[from]);
    m_rules.erase(m_rules.begin() + from);
    m_rules.insert(m_rules.begin() + to, std::move(rule));
}

const std::vector<Rule>& RuleManager::GetRules() const {
    return m_rules;
}

void RuleManager::SetRules(const std::vector<Rule>& rules) {
    m_rules = rules;
}

DWORD RuleManager::EvaluateProcess(const std::wstring& exeName,
                                    const std::wstring& windowTitle,
                                    const std::wstring& exePath) const {
    m_lastMatchedRuleName.clear();
    m_lastMatchedRuleIndex = -1;

    for (size_t i = 0; i < m_rules.size(); ++i) {
        const auto& rule = m_rules[i];
        if (!rule.enabled) continue;

        bool matched = false;
        switch (rule.matchType) {
            case Constants::MATCH_EXE_NAME:
                matched = MatchesPattern(exeName, rule.matchPattern);
                break;
            case Constants::MATCH_WINDOW_TITLE:
                matched = MatchesPattern(windowTitle, rule.matchPattern);
                break;
            case Constants::MATCH_FILE_PATH:
                matched = MatchesPattern(exePath, rule.matchPattern);
                break;
        }

        if (matched) {
            m_lastMatchedRuleName = rule.name;
            m_lastMatchedRuleIndex = static_cast<int>(i);
            return rule.priorityClass;
        }
    }
    return 0;
}

std::wstring RuleManager::GetLastMatchedRuleName() const {
    return m_lastMatchedRuleName;
}

int RuleManager::GetLastMatchedRuleIndex() const {
    return m_lastMatchedRuleIndex;
}

void RuleManager::MarkRuleTriggered(size_t index, const std::wstring& timestamp) {
    if (index >= m_rules.size()) return;
    m_rules[index].lastTriggered = timestamp;
}

// Case-insensitive wildcard matching (* and ?)
bool RuleManager::MatchesPattern(const std::wstring& text,
                                  const std::wstring& pattern) const {
    size_t ti = 0, pi = 0;
    size_t starTi = std::wstring::npos, starPi = std::wstring::npos;

    while (ti < text.size()) {
        if (pi < pattern.size() && (towlower(pattern[pi]) == towlower(text[ti]) || pattern[pi] == L'?')) {
            ++ti;
            ++pi;
        } else if (pi < pattern.size() && pattern[pi] == L'*') {
            starPi = pi;
            starTi = ti;
            ++pi;
        } else if (starPi != std::wstring::npos) {
            pi = starPi + 1;
            ti = ++starTi;
        } else {
            return false;
        }
    }

    while (pi < pattern.size() && pattern[pi] == L'*') {
        ++pi;
    }

    return pi == pattern.size();
}

const wchar_t* RuleManager::PriorityClassToString(DWORD pc) {
    switch (pc) {
        case REALTIME_PRIORITY_CLASS:      return L"Realtime";
        case HIGH_PRIORITY_CLASS:          return L"High";
        case ABOVE_NORMAL_PRIORITY_CLASS:  return L"Above Normal";
        case NORMAL_PRIORITY_CLASS:        return L"Normal";
        case BELOW_NORMAL_PRIORITY_CLASS:  return L"Below Normal";
        case IDLE_PRIORITY_CLASS:          return L"Low (Idle)";
        default:                           return L"Normal";
    }
}

DWORD RuleManager::StringToPriorityClass(const std::wstring& s) {
    if (s == L"Realtime")      return REALTIME_PRIORITY_CLASS;
    if (s == L"High")          return HIGH_PRIORITY_CLASS;
    if (s == L"Above Normal")  return ABOVE_NORMAL_PRIORITY_CLASS;
    if (s == L"Normal")        return NORMAL_PRIORITY_CLASS;
    if (s == L"Below Normal")  return BELOW_NORMAL_PRIORITY_CLASS;
    if (s == L"Low (Idle)")    return IDLE_PRIORITY_CLASS;
    return NORMAL_PRIORITY_CLASS;
}

const wchar_t* RuleManager::MatchTypeToString(int mt) {
    switch (mt) {
        case Constants::MATCH_EXE_NAME:     return L"Exe Name";
        case Constants::MATCH_WINDOW_TITLE: return L"Window Title";
        case Constants::MATCH_FILE_PATH:    return L"File Path";
        default:                             return L"Exe Name";
    }
}

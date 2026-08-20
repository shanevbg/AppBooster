#pragma once

#include "appbooster/ProcessEntry.h"

#include <Windows.h>
#include <string>
#include <vector>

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

// Maps view row -> rule index for the given sort. Identity for (col 6, ascending).
std::vector<size_t> BuildRuleOrder(const std::vector<Rule>& rules, int col, bool ascending);

// "" -> "Never"; today -> "HH:MM:SS"; otherwise -> "MM-DD HH:MM".
// Anything not in "YYYY-MM-DD HH:MM:SS" form is returned unchanged.
std::wstring FormatLastTriggered(const std::wstring& stamp, const SYSTEMTIME& now);

std::wstring MakeTimestamp(const SYSTEMTIME& st);

}  // namespace ListSort

# AppBooster — Sortable Rules, Last-Triggered Tracking, Themed Process Context Menu

Date: 2026-08-20
Status: Approved for implementation (user pre-authorized autonomous execution)

## Problem

Three gaps in the AppBooster main window:

1. **Sorting is incomplete.** The process list and activity log already sort on
   header click; the rules list does not. The log's sort is also lost on every
   refresh — `PopulateLogList()` ignores the current sort state and re-inserts
   newest-first while the header keeps showing a stale sort arrow.
2. **No visibility into rule activity.** A user cannot tell which rules are
   actually doing anything. There is no record of when a rule last acted.
3. **The process list right-click menu is thin and untidy.** It offers only two
   rule-creation entries, it operates on the *selected* row rather than the row
   under the cursor, and Windows draws it in system colors — a bright white
   menu on top of the green-on-black dark theme.

## Goals

- Every list (processes, rules, log) sorts by any column, with a sort arrow
  that survives refresh.
- The rules list shows when each rule last changed a process's priority.
- The process list right-click menu offers: set priority (all six Windows
  classes), create rule (by exe name / window title), and end process — painted
  in the active theme.

## Non-goals

- Persisting sort state across app restarts.
- A rule-list context menu (the rule buttons already cover those actions).
- Any change to how rules are matched or evaluated.

## Design

### 1. Rules list sorting vs. rule order

Rules are evaluated first-match-wins in list order, so display order carries
meaning and **Move Up / Move Down edit that order**. Sorting the view must not
silently break that relationship.

- A new trailing **`#`** column shows the 1-based evaluation index of each rule.
- Clicking any header sorts the *view* only; the underlying rule order is
  untouched. `#` ascending is the natural (evaluation) order and is the default.
- **Move Up / Move Down are disabled** (greyed) whenever the active sort is
  anything other than `#` ascending, and the status bar explains why. Clicking
  the `#` header restores natural order and re-enables them.
- Sort state (`m_ruleSortCol`, `m_ruleSortAsc`) is respected by
  `PopulateRulesList()`, so refreshes preserve it.
- The checkbox stays on column 0 (Rule Name) — `LVS_EX_CHECKBOXES` requires it.
  Because a sorted view reorders rows, the checkbox handler and every rule
  action must map **view row → rule index** through a per-row index vector
  (`m_ruleRowToIndex`) rather than assuming row == rule index. This is the main
  correctness risk in this change and is covered by unit tests on the mapping.

Rules list columns become: `Rule Name | Match Type | Pattern | Priority |
Status | Last Triggered | #`.

### 2. Last Triggered

**Semantics:** "triggered" = the rule matched a process **and** a priority
change was successfully applied. A rule that matches a process already at the
target priority does not update the timestamp. (The alternative — "last
matched" — would refresh every poll interval for every running match and read
"now" for everything, carrying no information.)

- `Rule` gains `std::wstring lastTriggered` in `YYYY-MM-DD HH:MM:SS` form,
  persisted in `settings.json` as `lastTriggered` (absent → empty → "Never").
- `RuleManager::EvaluateProcess()` already records the matched rule name; it
  additionally records the matched **index** (`GetLastMatchedRuleIndex()`), and
  gains `MarkRuleTriggered(size_t index, const std::wstring& timestamp)`.
- `PriorityEnforcer` calls `MarkRuleTriggered` after a successful
  `SetPriorityClass`, using the same timestamp it stamps on the log action.
- `App` already syncs `settings.rules = rm->GetRules()` and saves when
  enforcement actions occur; that path persists the new field. Because a
  timestamp only changes on an actual priority change, save frequency does not
  meaningfully increase.
- Display: `Never` when empty; `HH:MM:SS` when the timestamp is from today;
  `MM-DD HH:MM` otherwise. Sorting uses the stored string (lexicographic ==
  chronological); empty values sort last in ascending order.
- Export/import carries the field through unchanged; it is informational.

### 3. Process context menu

Right-click first **selects the row under the cursor** (`LVHITTESTINFO`), then
shows:

```
Set Priority  >  Realtime
                 High
                 Above Normal
                 Normal
                 Below Normal
                 Low (Idle)
-------------------------
Create Rule from Exe Name...
Create Rule from Window Title...   (only when the process has a window title)
-------------------------
End Process...
```

- The submenu radio-checks the process's current priority class.
- **All six classes are offered, including Realtime and Low (Idle).** Realtime
  is applied without a nag dialog; Windows silently downgrades it to High when
  the caller lacks `SeIncreaseBasePriorityPrivilege`, so after
  `SetPriorityClass` the code **reads the priority back** and reports the actual
  resulting class in the status bar. Failure reports `GetLastError()`.
- A priority set from this menu is a one-shot change, not a rule; if a matching
  enabled rule exists, the next enforcement pass will override it, and the
  status bar says so.
- **End Process** confirms first (`MB_YESNO | MB_ICONWARNING`, naming exe and
  PID), then `TerminateProcess` via `PROCESS_TERMINATE`. Protected system
  processes fail with access denied; the error is surfaced, not swallowed. The
  process list refreshes afterwards.

### 4. Themed menu

Win32 popup menus ignore dark mode, and AppBooster's dark theme is not Windows'
dark grey — it is a green-on-black palette — so the undocumented uxtheme
dark-menu ordinals would not match it either. The menu is therefore
**owner-drawn**:

- New unit `ThemedMenu` (`include/appbooster/ThemedMenu.h`, `src/ThemedMenu.cpp`):
  builds an `HMENU` whose items are `MF_OWNERDRAW`, sets `MENUINFO.hbrBack` to a
  theme brush so the popup's margin and border match, owns the item data for the
  menu's lifetime, and exposes `OnMeasureItem` / `OnDrawItem` for the host window
  to forward `WM_MEASUREITEM` / `WM_DRAWITEM` to.
- Items: text, command id, enabled/disabled, radio-checked, separator, submenu.
  The radio check is drawn as a glyph in a left gutter; separators as a 1px
  line; selection uses the theme's selection colors (`CLR_DARK_SEL_*` for the
  green dark theme, `COLOR_HIGHLIGHT` in light mode).
- Light mode uses system menu colors through the same code path, so there is one
  drawing path to maintain.
- `MainWindow` adds `OnMeasureItem` and extends `OnDrawItem` to dispatch
  `ODT_MENU` to the active `ThemedMenu`.

### 5. Supporting refactor

`MainWindow.cpp` is ~1800 lines and holds the comparison and formatting logic
that most needs testing. Pure logic moves out:

- `include/appbooster/ProcessEntry.h` — `ProcessEntry` becomes a free struct
  (`MainWindow::ProcessEntry` remains as a type alias so existing call sites
  compile).
- `include/appbooster/ListSort.h` / `src/ListSort.cpp` — `GetPriorityString`,
  `GetPriorityRank`, `CompareProcessEntries`, `CompareLogActions`,
  `CompareRules`, `FormatLastTriggered`, `MakeTimestamp`, and the view-row to
  rule-index mapping helper. No Win32 UI dependencies, so it is unit-testable.

### 6. Build policy

`/WX` is added to the MSVC options so warnings fail the build, matching the
project owner's standing rule that warnings are errors. Any warning surfaced by
enabling it is fixed as part of this work.

## Testing

The app is a Win32 GUI binary with no existing test infrastructure. A minimal
console test target is added: `AppBoosterTests`, built from `tests/` plus
`RuleManager.cpp` and `ListSort.cpp` (neither pulls in UI code), registered with
CTest.

- `tests/TestRunner.h` — header-only assertion/reporting harness (~60 lines).
- `tests/test_rules.cpp` — wildcard matching, first-match-wins evaluation,
  disabled-rule skipping, matched-index reporting, `MarkRuleTriggered`,
  priority-class string round-trips for **all six** classes.
- `tests/test_listsort.cpp` — comparators for every process/log/rule column,
  priority rank ordering (Realtime > High > ... > Idle), "Never" sorting last,
  `FormatLastTriggered` today/other-day/empty cases, row-to-index mapping.

UI behavior that cannot be unit-tested (menu drawing, TerminateProcess, disabled
Move buttons) is verified by building and launching the app, plus a manual
checklist in the plan.

## Risks

| Risk | Mitigation |
|---|---|
| Sorted rules view desynchronizes row from rule index, so checkbox/edit/remove hit the wrong rule | Single `m_ruleRowToIndex` mapping used by every rule action; unit-tested |
| Owner-drawn menu measures wrong at high DPI | Measure with the window's scaled font and DPI-scaled padding |
| Realtime silently downgraded | Read the priority back and report the actual class |
| Terminating a critical process | Confirmation dialog; Windows blocks protected processes and the error is shown |
| `/WX` breaks the existing build | Fix surfaced warnings as part of this work |

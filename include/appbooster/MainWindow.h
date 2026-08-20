#pragma once

#include "appbooster/ProcessEntry.h"
#include "appbooster/ThemedMenu.h"

#include <Windows.h>
#include <commctrl.h>
#include <string>
#include <vector>

class MainWindow {
public:
    MainWindow(HINSTANCE hInstance);
    ~MainWindow();

    void Show();
    void Hide();
    bool IsVisible() const;
    HWND GetHwnd() const;

    // Called by App when enforcement actions occur
    void RefreshLog();
    void RefreshStatus();
    void RefreshRulesList();
    void RefreshProcessList();

    enum class ThemeMode { Dark = 0, Light = 1, System = 2 };

    using ProcessEntry = ::ProcessEntry;

private:
    bool RegisterWindowClass();
    bool CreateMainWnd();
    void CreateControls();
    void PopulateProcessList();
    void PopulateRulesList();
    void PopulateLogList();
    void UpdateStatusBar();

    // Message handlers
    static LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
    void OnCommand(WORD id, WORD code, HWND hCtl);
    void OnNotify(NMHDR* pNMHDR);
    void OnSize(UINT width, UINT height);
    void OnDpiChanged(UINT dpi, const RECT* pRect);
    void OnClose();
    void OnDrawItem(DRAWITEMSTRUCT* pDIS);
    void OnMeasureItem(MEASUREITEMSTRUCT* mis);
    LRESULT OnCtlColor(HDC hdc, HWND hCtl);

    // Process actions
    void ShowProcessContextMenu(POINT screenPt);
    void DoSetProcessPriority(DWORD priorityClass);
    void DoEndProcess();
    ThemedMenuColors MenuColors() const;

    // Rule actions
    void DoAddRule();
    void DoAddRuleFromProcess();
    void DoEditRule();
    void DoRemoveRule();
    void DoMoveRuleUp();
    void DoMoveRuleDown();
    void DoExportProfile();
    void DoImportProfile();

    // Dialog
    static INT_PTR CALLBACK RuleDialogProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam);

    // Helpers
    int DpiScale(int value) const;
    HFONT CreateScaledFont(int pointSize, bool bold = false);
    void LayoutControls();

    // Theme
    void ApplyTheme();
    void SetListViewColors(HWND hLV);
    bool IsSystemDarkMode() const;
    ThemeMode GetEffectiveTheme() const;

    HINSTANCE m_hInstance = nullptr;
    HWND m_hWnd = nullptr;
    bool m_classRegistered = false;

    // Controls - Process list (left panel)
    HWND m_hListProcesses = nullptr;
    HWND m_hBtnRefreshProcs = nullptr;
    HWND m_hBtnCreateRule = nullptr;

    // Controls - Rules (right panel)
    HWND m_hListRules = nullptr;
    HWND m_hBtnAdd = nullptr;
    HWND m_hBtnEdit = nullptr;
    HWND m_hBtnRemove = nullptr;
    HWND m_hBtnMoveUp = nullptr;
    HWND m_hBtnMoveDown = nullptr;
    HWND m_hBtnSelectAll = nullptr;
    HWND m_hBtnDeselectAll = nullptr;

    // Controls - Log
    HWND m_hListLog = nullptr;

    // Controls - Settings
    HWND m_hComboTheme = nullptr;
    HWND m_hLabelTheme = nullptr;
    HWND m_hChkStartMin = nullptr;
    HWND m_hChkNotifications = nullptr;
    HWND m_hChkRunAtStartup = nullptr;
    HWND m_hChkCloseToTray = nullptr;
    HWND m_hChkSkipElevation = nullptr;
    HWND m_hBtnExport = nullptr;
    HWND m_hBtnImport = nullptr;
    HWND m_hLabelPollSec = nullptr;
    HWND m_hEditPollSec = nullptr;
    HWND m_hSpinPollSec = nullptr;

    // Status bar
    HWND m_hStatusBar = nullptr;

    // Font
    HFONT m_hFont = nullptr;
    UINT m_currentDpi = 96;

    // Theme state
    ThemeMode m_themeMode = ThemeMode::Dark;
    HBRUSH m_hBrBackground = nullptr;
    HBRUSH m_hBrCtrlBg = nullptr;
    COLORREF m_clrBg = 0;
    COLORREF m_clrText = 0;
    COLORREF m_clrListBg = 0;
    COLORREF m_clrListText = 0;
    COLORREF m_clrBtnFace = 0;
    COLORREF m_clrBtnText = 0;
    bool m_isDarkEffective = false;

    // Guard to prevent LVN_ITEMCHANGED during programmatic updates
    bool m_populatingRules = false;

    // Sort state for process list
    int m_procSortCol = 0;
    bool m_procSortAsc = true;

    // Sort state for rules list (col 6 == "#", natural evaluation order)
    int m_ruleSortCol = 6;
    bool m_ruleSortAsc = true;
    std::vector<size_t> m_ruleRowToIndex;

    void SortRulesList(int col);
    int SelectedRuleIndex() const;
    bool IsRulesNaturalOrder() const;
    void UpdateRuleButtonStates();
    void SizeRulesColumns(int listWidth);

    // Sort state for log list
    int m_logSortCol = -1;
    bool m_logSortAsc = true;

    void SortProcessList(int col);
    void SortLogList(int col);
    void SetSortArrow(HWND hLV, int col, bool ascending);

    std::vector<ProcessEntry> m_processEntries;

    // Set only while a context menu is being tracked
    ThemedMenu* m_activeMenu = nullptr;
    ThemedMenu* m_activeSubMenu = nullptr;

    static constexpr wchar_t WINDOW_CLASS[] = L"AppBoosterMainWindow";
};

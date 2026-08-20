#include "appbooster/MainWindow.h"
#include "appbooster/Constants.h"
#include "appbooster/Log.h"
#include "appbooster/App.h"
#include "appbooster/SettingsManager.h"
#include "appbooster/RuleManager.h"
#include "appbooster/PriorityEnforcer.h"
#include "appbooster/ListSort.h"
#include "appbooster/ThemedMenu.h"
#include "../resources/resource.h"

#include <dwmapi.h>
#include <uxtheme.h>
#include <commdlg.h>
#include <algorithm>
#include <TlHelp32.h>
#include <Psapi.h>

// Control IDs (2000+ range)
static constexpr int MW_LIST_PROCESSES = 2001;
static constexpr int MW_BTN_REFRESH_PROCS = 2002;
static constexpr int MW_BTN_CREATE_RULE = 2003;
static constexpr int MW_LIST_RULES = 2004;
static constexpr int MW_BTN_ADD = 2005;
static constexpr int MW_BTN_EDIT = 2006;
static constexpr int MW_BTN_REMOVE = 2007;
static constexpr int MW_BTN_MOVE_UP = 2008;
static constexpr int MW_BTN_MOVE_DOWN = 2009;
static constexpr int MW_COMBO_THEME = 2010;
static constexpr int MW_LABEL_THEME = 2011;
static constexpr int MW_CHK_START_MIN = 2012;
static constexpr int MW_CHK_NOTIFICATIONS = 2013;
static constexpr int MW_CHK_RUN_AT_STARTUP = 2014;
static constexpr int MW_LABEL_POLL_SEC = 2015;
static constexpr int MW_EDIT_POLL_SEC = 2016;
static constexpr int MW_SPIN_POLL_SEC = 2017;
static constexpr int MW_CHK_CLOSE_TO_TRAY = 2018;
static constexpr int MW_CHK_SKIP_ELEVATION = 2021;
static constexpr int MW_LIST_LOG = 2019;
static constexpr int MW_STATUSBAR = 2020;

static constexpr int MW_BTN_SELECT_ALL = 2022;
static constexpr int MW_BTN_DESELECT_ALL = 2023;
static constexpr int MW_BTN_EXPORT = 2024;
static constexpr int MW_BTN_IMPORT = 2025;

// Context menu IDs
static constexpr int MW_CTX_RULE_BY_EXE = 2100;
static constexpr int MW_CTX_RULE_BY_TITLE = 2101;
static constexpr int MW_CTX_PRIO_REALTIME = 2110;
static constexpr int MW_CTX_PRIO_HIGH = 2111;
static constexpr int MW_CTX_PRIO_ABOVE = 2112;
static constexpr int MW_CTX_PRIO_NORMAL = 2113;
static constexpr int MW_CTX_PRIO_BELOW = 2114;
static constexpr int MW_CTX_PRIO_IDLE = 2115;
static constexpr int MW_CTX_END_PROCESS = 2116;

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

// Dark theme colors (green on black) - matches sPos
static constexpr COLORREF CLR_DARK_BG       = RGB(18, 18, 18);
static constexpr COLORREF CLR_DARK_TEXT      = RGB(30, 235, 30);
static constexpr COLORREF CLR_DARK_LIST_BG   = RGB(6, 6, 6);
static constexpr COLORREF CLR_DARK_LIST_TEXT  = RGB(40, 245, 40);
static constexpr COLORREF CLR_DARK_BTN_FACE  = RGB(48, 54, 48);
static constexpr COLORREF CLR_DARK_BTN_TEXT   = RGB(40, 245, 40);
static constexpr COLORREF CLR_DARK_SEL_BG    = RGB(0, 100, 0);
static constexpr COLORREF CLR_DARK_SEL_TEXT   = RGB(60, 255, 60);

// System dark mode colors (white on dark gray)
static constexpr COLORREF CLR_SYSDARK_BG       = RGB(32, 32, 32);
static constexpr COLORREF CLR_SYSDARK_TEXT      = RGB(240, 240, 240);
static constexpr COLORREF CLR_SYSDARK_LIST_BG   = RGB(25, 25, 25);
static constexpr COLORREF CLR_SYSDARK_LIST_TEXT  = RGB(240, 240, 240);
static constexpr COLORREF CLR_SYSDARK_BTN_FACE  = RGB(50, 50, 50);
static constexpr COLORREF CLR_SYSDARK_BTN_TEXT   = RGB(240, 240, 240);

// ---- Rule dialog data ----
struct RuleDialogData {
    Rule rule;
    bool isEdit = false;
    MainWindow::ThemeMode themeMode = MainWindow::ThemeMode::Dark;
    bool isDarkEffective = false;
    COLORREF clrBg = 0;
    COLORREF clrText = 0;
    COLORREF clrListBg = 0;
    COLORREF clrListText = 0;
    HBRUSH hBrBg = nullptr;
};

MainWindow::MainWindow(HINSTANCE hInstance)
    : m_hInstance(hInstance) {
    m_currentDpi = GetDpiForSystem();

    auto* sm = App::Instance().GetSettingsManager();
    if (sm) {
        m_themeMode = static_cast<ThemeMode>(sm->GetSettings().themeMode);
    }
}

MainWindow::~MainWindow() {
    if (m_hFont) DeleteObject(m_hFont);
    if (m_hBrBackground) DeleteObject(m_hBrBackground);
    if (m_hBrCtrlBg) DeleteObject(m_hBrCtrlBg);
    if (m_hWnd) DestroyWindow(m_hWnd);
    if (m_classRegistered) UnregisterClassW(WINDOW_CLASS, m_hInstance);
}

void MainWindow::Show() {
    if (!m_hWnd) {
        if (!RegisterWindowClass()) return;
        if (!CreateMainWnd()) return;
        CreateControls();
        ApplyTheme();
        PopulateProcessList();
        PopulateRulesList();
        PopulateLogList();
        UpdateStatusBar();
    }

    ShowWindow(m_hWnd, SW_SHOW);
    SetForegroundWindow(m_hWnd);
}

void MainWindow::Hide() {
    if (m_hWnd) ShowWindow(m_hWnd, SW_HIDE);
}

bool MainWindow::IsVisible() const {
    return m_hWnd && ::IsWindowVisible(m_hWnd);
}

HWND MainWindow::GetHwnd() const {
    return m_hWnd;
}

void MainWindow::RefreshLog() {
    if (m_hWnd && m_hListLog) PopulateLogList();
}

void MainWindow::RefreshStatus() {
    if (m_hWnd && m_hStatusBar) UpdateStatusBar();
}

void MainWindow::RefreshRulesList() {
    if (m_hWnd && m_hListRules) PopulateRulesList();
}

void MainWindow::RefreshProcessList() {
    if (m_hWnd && m_hListProcesses) PopulateProcessList();
}

bool MainWindow::RegisterWindowClass() {
    if (m_classRegistered) return true;

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = m_hInstance;
    wc.hIcon = LoadIconW(m_hInstance, MAKEINTRESOURCEW(IDI_APPBOOSTER));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = WINDOW_CLASS;
    wc.hIconSm = LoadIconW(m_hInstance, MAKEINTRESOURCEW(IDI_APPBOOSTER));

    if (!RegisterClassExW(&wc)) {
        LOG_ERROR(L"Failed to register main window class: %u", GetLastError());
        return false;
    }
    m_classRegistered = true;
    return true;
}

bool MainWindow::CreateMainWnd() {
    int w = DpiScale(960);
    int h = DpiScale(620);

    m_hWnd = CreateWindowExW(
        0, WINDOW_CLASS,
        L"AppBooster - Process Priority Manager",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, w, h,
        nullptr, nullptr, m_hInstance, this);

    if (!m_hWnd) {
        LOG_ERROR(L"Failed to create main window: %u", GetLastError());
        return false;
    }
    return true;
}

void MainWindow::CreateControls() {
    m_hFont = CreateScaledFont(9);

    auto makeBtn = [&](int id, const wchar_t* text) -> HWND {
        HWND btn = CreateWindowExW(0, L"BUTTON", text,
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            0, 0, 0, 0, m_hWnd, (HMENU)(UINT_PTR)id, m_hInstance, nullptr);
        SendMessageW(btn, WM_SETFONT, (WPARAM)m_hFont, TRUE);
        return btn;
    };

    // ---- Process ListView (left panel) ----
    m_hListProcesses = CreateWindowExW(
        WS_EX_CLIENTEDGE, WC_LISTVIEWW, nullptr,
        WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
        0, 0, 0, 0, m_hWnd, (HMENU)(UINT_PTR)MW_LIST_PROCESSES, m_hInstance, nullptr);
    ListView_SetExtendedListViewStyle(m_hListProcesses, LVS_EX_FULLROWSELECT);
    SendMessageW(m_hListProcesses, WM_SETFONT, (WPARAM)m_hFont, TRUE);

    LVCOLUMNW procCols[] = {
        { LVCF_TEXT | LVCF_WIDTH, 0, DpiScale(140), (LPWSTR)L"Exe Name" },
        { LVCF_TEXT | LVCF_WIDTH, 0, DpiScale(55),  (LPWSTR)L"PID" },
        { LVCF_TEXT | LVCF_WIDTH, 0, DpiScale(70),  (LPWSTR)L"Memory" },
        { LVCF_TEXT | LVCF_WIDTH, 0, DpiScale(80),  (LPWSTR)L"Priority" },
        { LVCF_TEXT | LVCF_WIDTH, 0, DpiScale(130), (LPWSTR)L"Window Title" },
    };
    for (int i = 0; i < 5; ++i) {
        ListView_InsertColumn(m_hListProcesses, i, &procCols[i]);
    }

    m_hBtnRefreshProcs = makeBtn(MW_BTN_REFRESH_PROCS, L"Refresh");
    m_hBtnCreateRule = makeBtn(MW_BTN_CREATE_RULE, L"Create Rule");

    // ---- Rules ListView (right panel) ----
    m_hListRules = CreateWindowExW(
        WS_EX_CLIENTEDGE, WC_LISTVIEWW, nullptr,
        WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
        0, 0, 0, 0, m_hWnd, (HMENU)(UINT_PTR)MW_LIST_RULES, m_hInstance, nullptr);
    ListView_SetExtendedListViewStyle(m_hListRules, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT);
    SendMessageW(m_hListRules, WM_SETFONT, (WPARAM)m_hFont, TRUE);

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

    // ---- Rule action buttons ----
    m_hBtnAdd = makeBtn(MW_BTN_ADD, L"Add");
    m_hBtnEdit = makeBtn(MW_BTN_EDIT, L"Edit");
    m_hBtnRemove = makeBtn(MW_BTN_REMOVE, L"Remove");
    m_hBtnMoveUp = makeBtn(MW_BTN_MOVE_UP, L"Move Up");
    m_hBtnMoveDown = makeBtn(MW_BTN_MOVE_DOWN, L"Move Down");
    m_hBtnSelectAll = makeBtn(MW_BTN_SELECT_ALL, L"All On");
    m_hBtnDeselectAll = makeBtn(MW_BTN_DESELECT_ALL, L"All Off");

    // ---- Theme label + combo ----
    m_hLabelTheme = CreateWindowExW(0, L"STATIC", L"Theme:",
        WS_CHILD | WS_VISIBLE | SS_LEFT,
        0, 0, 0, 0, m_hWnd, (HMENU)(UINT_PTR)MW_LABEL_THEME, m_hInstance, nullptr);
    SendMessageW(m_hLabelTheme, WM_SETFONT, (WPARAM)m_hFont, TRUE);

    m_hComboTheme = CreateWindowExW(0, L"COMBOBOX", nullptr,
        WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
        0, 0, 0, DpiScale(200), m_hWnd, (HMENU)(UINT_PTR)MW_COMBO_THEME, m_hInstance, nullptr);
    SendMessageW(m_hComboTheme, WM_SETFONT, (WPARAM)m_hFont, TRUE);
    SendMessageW(m_hComboTheme, CB_ADDSTRING, 0, (LPARAM)L"Dark (Green)");
    SendMessageW(m_hComboTheme, CB_ADDSTRING, 0, (LPARAM)L"Light");
    SendMessageW(m_hComboTheme, CB_ADDSTRING, 0, (LPARAM)L"System");
    SendMessageW(m_hComboTheme, CB_SETCURSEL, (WPARAM)m_themeMode, 0);

    // ---- Settings checkboxes ----
    auto makeChk = [&](int id, const wchar_t* text) -> HWND {
        HWND chk = CreateWindowExW(0, L"BUTTON", text,
            WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
            0, 0, 0, 0, m_hWnd, (HMENU)(UINT_PTR)id, m_hInstance, nullptr);
        SendMessageW(chk, WM_SETFONT, (WPARAM)m_hFont, TRUE);
        return chk;
    };

    m_hChkStartMin = makeChk(MW_CHK_START_MIN, L"Start minimized");
    m_hChkNotifications = makeChk(MW_CHK_NOTIFICATIONS, L"Notifications");
    m_hChkRunAtStartup = makeChk(MW_CHK_RUN_AT_STARTUP, L"Run at startup");
    m_hChkCloseToTray = makeChk(MW_CHK_CLOSE_TO_TRAY, L"Close to tray");
    m_hChkSkipElevation = makeChk(MW_CHK_SKIP_ELEVATION, L"Skip elevation prompt");

    // Sync from settings
    auto* sm = App::Instance().GetSettingsManager();
    if (sm) {
        auto& s = sm->GetSettings();
        SendMessageW(m_hChkStartMin, BM_SETCHECK, s.startMinimized ? BST_CHECKED : BST_UNCHECKED, 0);
        SendMessageW(m_hChkNotifications, BM_SETCHECK, s.showNotifications ? BST_CHECKED : BST_UNCHECKED, 0);
        SendMessageW(m_hChkRunAtStartup, BM_SETCHECK, sm->GetRunAtStartup() ? BST_CHECKED : BST_UNCHECKED, 0);
        SendMessageW(m_hChkCloseToTray, BM_SETCHECK, s.closeToTray ? BST_CHECKED : BST_UNCHECKED, 0);
        SendMessageW(m_hChkSkipElevation, BM_SETCHECK, s.skipElevationCheck ? BST_CHECKED : BST_UNCHECKED, 0);
    }

    // ---- Poll interval ----
    m_hLabelPollSec = CreateWindowExW(0, L"STATIC", L"Poll:",
        WS_CHILD | WS_VISIBLE | SS_LEFT,
        0, 0, 0, 0, m_hWnd, (HMENU)(UINT_PTR)MW_LABEL_POLL_SEC, m_hInstance, nullptr);
    SendMessageW(m_hLabelPollSec, WM_SETFONT, (WPARAM)m_hFont, TRUE);

    m_hEditPollSec = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", nullptr,
        WS_CHILD | WS_VISIBLE | ES_NUMBER | ES_RIGHT,
        0, 0, 0, 0, m_hWnd, (HMENU)(UINT_PTR)MW_EDIT_POLL_SEC, m_hInstance, nullptr);
    SendMessageW(m_hEditPollSec, WM_SETFONT, (WPARAM)m_hFont, TRUE);

    m_hSpinPollSec = CreateWindowExW(0, UPDOWN_CLASSW, nullptr,
        WS_CHILD | WS_VISIBLE | UDS_ALIGNRIGHT | UDS_SETBUDDYINT | UDS_ARROWKEYS,
        0, 0, 0, 0, m_hWnd, (HMENU)(UINT_PTR)MW_SPIN_POLL_SEC, m_hInstance, nullptr);
    SendMessageW(m_hSpinPollSec, UDM_SETBUDDY, (WPARAM)m_hEditPollSec, 0);
    SendMessageW(m_hSpinPollSec, UDM_SETRANGE32, 2, 60);
    int pollSec = sm ? sm->GetSettings().pollIntervalSeconds : 5;
    SendMessageW(m_hSpinPollSec, UDM_SETPOS32, 0, pollSec);

    // ---- Export / Import buttons ----
    m_hBtnExport = makeBtn(MW_BTN_EXPORT, L"Export");
    m_hBtnImport = makeBtn(MW_BTN_IMPORT, L"Import");

    // ---- Log ListView ----
    m_hListLog = CreateWindowExW(
        WS_EX_CLIENTEDGE, WC_LISTVIEWW, nullptr,
        WS_CHILD | WS_VISIBLE | LVS_REPORT,
        0, 0, 0, 0, m_hWnd, (HMENU)(UINT_PTR)MW_LIST_LOG, m_hInstance, nullptr);
    ListView_SetExtendedListViewStyle(m_hListLog, LVS_EX_FULLROWSELECT);
    SendMessageW(m_hListLog, WM_SETFONT, (WPARAM)m_hFont, TRUE);

    LVCOLUMNW logCols[] = {
        { LVCF_TEXT | LVCF_WIDTH, 0, DpiScale(80),  (LPWSTR)L"Time" },
        { LVCF_TEXT | LVCF_WIDTH, 0, DpiScale(120), (LPWSTR)L"Process" },
        { LVCF_TEXT | LVCF_WIDTH, 0, DpiScale(100), (LPWSTR)L"Rule" },
        { LVCF_TEXT | LVCF_WIDTH, 0, DpiScale(200), (LPWSTR)L"Priority Change" },
        { LVCF_TEXT | LVCF_WIDTH, 0, DpiScale(60),  (LPWSTR)L"Result" },
    };
    for (int i = 0; i < 5; ++i) {
        ListView_InsertColumn(m_hListLog, i, &logCols[i]);
    }

    // ---- Status bar ----
    m_hStatusBar = CreateWindowExW(0, STATUSCLASSNAMEW, nullptr,
        WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP,
        0, 0, 0, 0, m_hWnd, (HMENU)(UINT_PTR)MW_STATUSBAR, m_hInstance, nullptr);
    SendMessageW(m_hStatusBar, WM_SETFONT, (WPARAM)m_hFont, TRUE);

    LayoutControls();
}

// ---- Process enumeration ----

struct EnumWindowData {
    DWORD pid;
    std::wstring title;
};

static BOOL CALLBACK EnumWindowsForPid(HWND hwnd, LPARAM lParam) {
    auto* data = reinterpret_cast<EnumWindowData*>(lParam);
    DWORD windowPid = 0;
    GetWindowThreadProcessId(hwnd, &windowPid);
    if (windowPid == data->pid && IsWindowVisible(hwnd)) {
        wchar_t title[256] = {};
        GetWindowTextW(hwnd, title, 256);
        if (title[0] != L'\0') {
            data->title = title;
            return FALSE; // found one, stop
        }
    }
    return TRUE;
}

static std::vector<MainWindow::ProcessEntry> EnumerateProcesses() {
    std::vector<MainWindow::ProcessEntry> entries;

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return entries;

    PROCESSENTRY32W pe = {};
    pe.dwSize = sizeof(pe);

    if (Process32FirstW(snap, &pe)) {
        do {
            if (pe.th32ProcessID <= 4) continue;

            MainWindow::ProcessEntry entry;
            entry.pid = pe.th32ProcessID;
            entry.exeName = pe.szExeFile;

            // Priority and path need only QUERY_LIMITED_INFORMATION. Memory also
            // needs VM_READ, which is denied far more often -- asking for both at
            // once would leave the priority column reading "Unknown" for every
            // process whose memory we cannot see.
            HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
            if (hProc) {
                entry.currentPriority = GetPriorityClass(hProc);

                wchar_t path[MAX_PATH] = {};
                DWORD pathLen = MAX_PATH;
                if (QueryFullProcessImageNameW(hProc, 0, path, &pathLen)) {
                    entry.exePath = path;
                }
                CloseHandle(hProc);
            }

            HANDLE hMem = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ,
                                      FALSE, pe.th32ProcessID);
            if (hMem) {
                PROCESS_MEMORY_COUNTERS pmc = {};
                pmc.cb = sizeof(pmc);
                if (GetProcessMemoryInfo(hMem, &pmc, sizeof(pmc))) {
                    entry.memoryMB = pmc.WorkingSetSize / (1024 * 1024);
                }
                CloseHandle(hMem);
            }

            EnumWindowData ewData = { pe.th32ProcessID, L"" };
            EnumWindows(EnumWindowsForPid, (LPARAM)&ewData);
            entry.windowTitle = ewData.title;

            entries.push_back(std::move(entry));
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return entries;
}

void MainWindow::PopulateProcessList() {
    auto newEntries = EnumerateProcesses();

    // Check if we can do an incremental update (same set of PIDs in same order after sort)
    bool canUpdate = !m_processEntries.empty() && newEntries.size() == m_processEntries.size();

    // Sort new entries with current sort settings
    bool asc = m_procSortAsc;
    int col = m_procSortCol;
    std::sort(newEntries.begin(), newEntries.end(),
        [col, asc](const ProcessEntry& a, const ProcessEntry& b) {
            int cmp = ListSort::CompareProcess(a, b, col);
            return asc ? cmp < 0 : cmp > 0;
        });

    if (canUpdate) {
        // Verify PIDs match after sort
        for (size_t i = 0; i < newEntries.size(); ++i) {
            if (newEntries[i].pid != m_processEntries[i].pid) {
                canUpdate = false;
                break;
            }
        }
    }

    if (canUpdate) {
        // Incremental update: only update rows where data changed
        for (int i = 0; i < (int)newEntries.size(); ++i) {
            const auto& oldE = m_processEntries[i];
            const auto& newE = newEntries[i];

            if (oldE.currentPriority != newE.currentPriority) {
                std::wstring prioStr = ListSort::PriorityString(newE.currentPriority);
                ListView_SetItemText(m_hListProcesses, i, 3, (LPWSTR)prioStr.c_str());
            }
            if (oldE.memoryMB != newE.memoryMB) {
                wchar_t memStr[32];
                _snwprintf_s(memStr, _countof(memStr), _TRUNCATE, L"%llu MB", (unsigned long long)newE.memoryMB);
                ListView_SetItemText(m_hListProcesses, i, 2, memStr);
            }
            if (oldE.windowTitle != newE.windowTitle) {
                ListView_SetItemText(m_hListProcesses, i, 4, (LPWSTR)newE.windowTitle.c_str());
            }
        }
        m_processEntries = std::move(newEntries);
    } else {
        // Full repopulate: process list changed
        m_processEntries = std::move(newEntries);
        ListView_DeleteAllItems(m_hListProcesses);

        for (int i = 0; i < (int)m_processEntries.size(); ++i) {
            const auto& e = m_processEntries[i];

            LVITEMW item = {};
            item.mask = LVIF_TEXT;
            item.iItem = i;
            item.pszText = (LPWSTR)e.exeName.c_str();
            ListView_InsertItem(m_hListProcesses, &item);

            wchar_t pidStr[16];
            _snwprintf_s(pidStr, _countof(pidStr), _TRUNCATE, L"%u", e.pid);
            ListView_SetItemText(m_hListProcesses, i, 1, pidStr);

            wchar_t memStr[32];
            _snwprintf_s(memStr, _countof(memStr), _TRUNCATE, L"%llu MB", (unsigned long long)e.memoryMB);
            ListView_SetItemText(m_hListProcesses, i, 2, memStr);

            std::wstring prioStr = ListSort::PriorityString(e.currentPriority);
            ListView_SetItemText(m_hListProcesses, i, 3, (LPWSTR)prioStr.c_str());

            ListView_SetItemText(m_hListProcesses, i, 4, (LPWSTR)e.windowTitle.c_str());
        }

        SetSortArrow(m_hListProcesses, m_procSortCol, m_procSortAsc);
    }
}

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

        ListView_SetItemText(m_hListRules, row, 1, (LPWSTR)RuleManager::MatchTypeToString(r.matchType));
        ListView_SetItemText(m_hListRules, row, 2, (LPWSTR)r.matchPattern.c_str());
        ListView_SetItemText(m_hListRules, row, 3, (LPWSTR)RuleManager::PriorityClassToString(r.priorityClass));
        ListView_SetItemText(m_hListRules, row, 4, (LPWSTR)(r.enabled ? L"Enabled" : L"Disabled"));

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

// The "#" column is how the user returns to evaluation order, so every rules
// column has to fit the panel without horizontal scrolling.
void MainWindow::SizeRulesColumns(int listWidth) {
    if (!m_hListRules) return;

    int orderW = DpiScale(30);
    int avail = listWidth - orderW - DpiScale(24);   // scrollbar + borders
    if (avail < DpiScale(240)) avail = DpiScale(240);

    // Rule Name, Match Type, Pattern, Priority, Status, Last Triggered
    const int weights[6] = { 24, 14, 24, 15, 10, 13 };
    int used = 0;
    for (int i = 0; i < 6; ++i) {
        int w = (i == 5) ? (avail - used) : (avail * weights[i] / 100);
        ListView_SetColumnWidth(m_hListRules, i, w);
        used += w;
    }
    ListView_SetColumnWidth(m_hListRules, 6, orderW);
}

void MainWindow::UpdateRuleButtonStates() {
    BOOL natural = IsRulesNaturalOrder() ? TRUE : FALSE;
    if (m_hBtnMoveUp) EnableWindow(m_hBtnMoveUp, natural);
    if (m_hBtnMoveDown) EnableWindow(m_hBtnMoveDown, natural);
}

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

    SYSTEMTIME now;
    GetLocalTime(&now);

    for (int i = 0; i < (int)actions.size(); ++i) {
        const auto& a = actions[i];

        // Timestamps are stored in full "YYYY-MM-DD HH:MM:SS" form so they sort
        // correctly across midnight; the column shows the compact form.
        std::wstring when = ListSort::FormatLastTriggered(a.timestamp, now);

        LVITEMW item = {};
        item.mask = LVIF_TEXT;
        item.iItem = i;
        item.pszText = (LPWSTR)when.c_str();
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

void MainWindow::UpdateStatusBar() {
    auto* pe = App::Instance().GetPriorityEnforcer();
    bool monitoring = App::Instance().IsMonitoringEnabled();

    int activeRules = pe ? pe->GetActiveRulesCount() : 0;
    int monitored = pe ? pe->GetMonitoredProcessCount() : 0;

    wchar_t status[256];
    _snwprintf_s(status, _countof(status), _TRUNCATE,
        L" %d rules active | %d processes monitored | Monitoring: %s%s",
        activeRules, monitored, monitoring ? L"ON" : L"OFF",
        IsRulesNaturalOrder()
            ? L""
            : L" | Rules sorted for viewing - click # to restore order for Move Up/Down");
    SendMessageW(m_hStatusBar, SB_SETTEXTW, 0, (LPARAM)status);
}

// ---- Theme ----

bool MainWindow::IsSystemDarkMode() const {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        DWORD value = 1, size = sizeof(DWORD);
        RegQueryValueExW(hKey, L"AppsUseLightTheme", nullptr, nullptr, (BYTE*)&value, &size);
        RegCloseKey(hKey);
        return value == 0;
    }
    return false;
}

MainWindow::ThemeMode MainWindow::GetEffectiveTheme() const {
    if (m_themeMode == ThemeMode::System) {
        return IsSystemDarkMode() ? ThemeMode::Dark : ThemeMode::Light;
    }
    return m_themeMode;
}

void MainWindow::SetListViewColors(HWND hLV) {
    ListView_SetBkColor(hLV, m_clrListBg);
    ListView_SetTextColor(hLV, m_clrListText);
    ListView_SetTextBkColor(hLV, m_clrListBg);

    if (m_isDarkEffective) {
        SetWindowTheme(hLV, L"DarkMode_Explorer", nullptr);
    } else {
        SetWindowTheme(hLV, L"Explorer", nullptr);
    }
    InvalidateRect(hLV, nullptr, TRUE);
}

void MainWindow::ApplyTheme() {
    if (!m_hWnd) return;

    ThemeMode effective = GetEffectiveTheme();
    m_isDarkEffective = (effective == ThemeMode::Dark);

    if (m_isDarkEffective) {
        bool isSystemDark = (m_themeMode == ThemeMode::System);
        if (isSystemDark) {
            m_clrBg = CLR_SYSDARK_BG;
            m_clrText = CLR_SYSDARK_TEXT;
            m_clrListBg = CLR_SYSDARK_LIST_BG;
            m_clrListText = CLR_SYSDARK_LIST_TEXT;
            m_clrBtnFace = CLR_SYSDARK_BTN_FACE;
            m_clrBtnText = CLR_SYSDARK_BTN_TEXT;
        } else {
            m_clrBg = CLR_DARK_BG;
            m_clrText = CLR_DARK_TEXT;
            m_clrListBg = CLR_DARK_LIST_BG;
            m_clrListText = CLR_DARK_LIST_TEXT;
            m_clrBtnFace = CLR_DARK_BTN_FACE;
            m_clrBtnText = CLR_DARK_BTN_TEXT;
        }
    } else {
        m_clrBg = GetSysColor(COLOR_BTNFACE);
        m_clrText = GetSysColor(COLOR_BTNTEXT);
        m_clrListBg = GetSysColor(COLOR_WINDOW);
        m_clrListText = GetSysColor(COLOR_WINDOWTEXT);
        m_clrBtnFace = GetSysColor(COLOR_BTNFACE);
        m_clrBtnText = GetSysColor(COLOR_BTNTEXT);
    }

    if (m_hBrBackground) DeleteObject(m_hBrBackground);
    m_hBrBackground = CreateSolidBrush(m_clrBg);
    if (m_hBrCtrlBg) DeleteObject(m_hBrCtrlBg);
    m_hBrCtrlBg = CreateSolidBrush(m_clrBg);

    // Dark title bar
    BOOL useDarkMode = m_isDarkEffective ? TRUE : FALSE;
    DwmSetWindowAttribute(m_hWnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &useDarkMode, sizeof(useDarkMode));

    // ListViews
    if (m_hListProcesses) SetListViewColors(m_hListProcesses);
    if (m_hListRules) SetListViewColors(m_hListRules);
    if (m_hListLog) SetListViewColors(m_hListLog);

    // Status bar
    if (m_hStatusBar) {
        SendMessageW(m_hStatusBar, SB_SETBKCOLOR, 0, (LPARAM)m_clrBg);
        SetWindowTheme(m_hStatusBar, m_isDarkEffective ? L"DarkMode_Explorer" : nullptr, nullptr);
        InvalidateRect(m_hStatusBar, nullptr, TRUE);
    }

    // Combo boxes
    auto setComboTheme = [&](HWND hCombo) {
        if (!hCombo) return;
        SetWindowTheme(hCombo, m_isDarkEffective ? L"DarkMode_CFD" : nullptr, nullptr);
        InvalidateRect(hCombo, nullptr, TRUE);
    };
    setComboTheme(m_hComboTheme);

    // Spinner
    if (m_hSpinPollSec) {
        SetWindowTheme(m_hSpinPollSec, m_isDarkEffective ? L"DarkMode_Explorer" : nullptr, nullptr);
    }

    // Checkboxes
    auto setChkTheme = [&](HWND hChk) {
        if (!hChk) return;
        SetWindowTheme(hChk, m_isDarkEffective ? L"DarkMode_Explorer" : nullptr, nullptr);
        InvalidateRect(hChk, nullptr, TRUE);
    };
    setChkTheme(m_hChkStartMin);
    setChkTheme(m_hChkNotifications);
    setChkTheme(m_hChkRunAtStartup);
    setChkTheme(m_hChkCloseToTray);
    setChkTheme(m_hChkSkipElevation);

    // Invalidate buttons
    auto invalidBtn = [](HWND h) { if (h) InvalidateRect(h, nullptr, TRUE); };
    invalidBtn(m_hBtnAdd);
    invalidBtn(m_hBtnEdit);
    invalidBtn(m_hBtnRemove);
    invalidBtn(m_hBtnMoveUp);
    invalidBtn(m_hBtnMoveDown);
    invalidBtn(m_hBtnSelectAll);
    invalidBtn(m_hBtnDeselectAll);
    invalidBtn(m_hBtnRefreshProcs);
    invalidBtn(m_hBtnCreateRule);
    invalidBtn(m_hBtnExport);
    invalidBtn(m_hBtnImport);

    // Invalidate labels
    if (m_hLabelTheme) InvalidateRect(m_hLabelTheme, nullptr, TRUE);
    if (m_hLabelPollSec) InvalidateRect(m_hLabelPollSec, nullptr, TRUE);

    InvalidateRect(m_hWnd, nullptr, TRUE);
}

// ---- WndProc ----

LRESULT CALLBACK MainWindow::WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    MainWindow* self = nullptr;

    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<MainWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hWnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(hWnd, GWLP_USERDATA));
    }

    if (!self) return DefWindowProcW(hWnd, msg, wParam, lParam);

    switch (msg) {
        case WM_COMMAND:
            self->OnCommand(LOWORD(wParam), HIWORD(wParam), (HWND)lParam);
            return 0;

        case WM_NOTIFY:
            self->OnNotify(reinterpret_cast<NMHDR*>(lParam));
            return 0;

        case WM_SIZE:
            self->OnSize(LOWORD(lParam), HIWORD(lParam));
            return 0;

        case WM_DPICHANGED: {
            UINT dpi = HIWORD(wParam);
            auto* pRect = reinterpret_cast<RECT*>(lParam);
            self->OnDpiChanged(dpi, pRect);
            return 0;
        }

        case WM_CLOSE:
            self->OnClose();
            return 0;

        case WM_ERASEBKGND: {
            if (self->m_hBrBackground) {
                HDC hdc = (HDC)wParam;
                RECT rc;
                GetClientRect(hWnd, &rc);
                FillRect(hdc, &rc, self->m_hBrBackground);
                return 1;
            }
            break;
        }

        case WM_DRAWITEM:
            self->OnDrawItem(reinterpret_cast<DRAWITEMSTRUCT*>(lParam));
            return TRUE;

        case WM_MEASUREITEM:
            self->OnMeasureItem(reinterpret_cast<MEASUREITEMSTRUCT*>(lParam));
            return TRUE;

        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORBTN: {
            LRESULT lr = self->OnCtlColor((HDC)wParam, (HWND)lParam);
            if (lr) return lr;
            break;
        }
    }

    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

void MainWindow::OnDrawItem(DRAWITEMSTRUCT* pDIS) {
    if (pDIS->CtlType == ODT_MENU) {
        if (m_activeSubMenu && m_activeSubMenu->OnDrawItem(pDIS)) return;
        if (m_activeMenu) m_activeMenu->OnDrawItem(pDIS);
        return;
    }
    if (pDIS->CtlType != ODT_BUTTON) return;

    HDC hdc = pDIS->hDC;
    RECT rc = pDIS->rcItem;

    COLORREF bgColor = m_clrBtnFace;
    if (pDIS->itemState & ODS_SELECTED) {
        bgColor = m_isDarkEffective
            ? RGB(GetRValue(m_clrBtnFace) + 20, GetGValue(m_clrBtnFace) + 20, GetBValue(m_clrBtnFace) + 20)
            : GetSysColor(COLOR_BTNSHADOW);
    }

    HBRUSH hBr = CreateSolidBrush(bgColor);
    FillRect(hdc, &rc, hBr);
    DeleteObject(hBr);

    HPEN hPen = CreatePen(PS_SOLID, 1,
        m_isDarkEffective ? RGB(80, 80, 80) : GetSysColor(COLOR_BTNSHADOW));
    HPEN hOldPen = (HPEN)SelectObject(hdc, hPen);
    HBRUSH hOldBr = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, rc.left, rc.top, rc.right, rc.bottom);
    SelectObject(hdc, hOldBr);
    SelectObject(hdc, hOldPen);
    DeleteObject(hPen);

    if (pDIS->itemState & ODS_FOCUS) {
        RECT focusRc = rc;
        InflateRect(&focusRc, -3, -3);
        DrawFocusRect(hdc, &focusRc);
    }

    wchar_t text[64] = {};
    GetWindowTextW(pDIS->hwndItem, text, 64);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, m_clrBtnText);
    SelectObject(hdc, m_hFont);
    DrawTextW(hdc, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

LRESULT MainWindow::OnCtlColor(HDC hdc, HWND hCtl) {
    if (!m_isDarkEffective) return 0;

    if (hCtl == m_hLabelTheme || hCtl == m_hLabelPollSec ||
        hCtl == m_hChkStartMin || hCtl == m_hChkNotifications ||
        hCtl == m_hChkRunAtStartup ||
        hCtl == m_hChkCloseToTray ||
        hCtl == m_hChkSkipElevation) {
        SetTextColor(hdc, m_clrText);
        SetBkColor(hdc, m_clrBg);
        return (LRESULT)m_hBrCtrlBg;
    }

    if (hCtl == m_hEditPollSec) {
        SetTextColor(hdc, m_clrListText);
        SetBkColor(hdc, m_clrListBg);
        static HBRUSH s_editBrush = nullptr;
        if (s_editBrush) DeleteObject(s_editBrush);
        s_editBrush = CreateSolidBrush(m_clrListBg);
        return (LRESULT)s_editBrush;
    }

    return 0;
}

void MainWindow::OnCommand(WORD id, WORD code, HWND hCtl) {
    (void)hCtl;
    switch (id) {
        case MW_BTN_ADD:           DoAddRule(); break;
        case MW_BTN_EDIT:          DoEditRule(); break;
        case MW_BTN_REMOVE:        DoRemoveRule(); break;
        case MW_BTN_MOVE_UP:       DoMoveRuleUp(); break;
        case MW_BTN_MOVE_DOWN:     DoMoveRuleDown(); break;
        case MW_BTN_SELECT_ALL:
        case MW_BTN_DESELECT_ALL: {
            bool enable = (id == MW_BTN_SELECT_ALL);
            auto* rm = App::Instance().GetRuleManager();
            if (rm) {
                auto rules = rm->GetRules();
                for (auto& r : rules) r.enabled = enable;
                rm->SetRules(rules);
                App::Instance().GetSettingsManager()->GetSettings().rules = rules;
                App::Instance().GetSettingsManager()->Save();
                PopulateRulesList();
                UpdateStatusBar();
            }
            break;
        }
        case MW_BTN_REFRESH_PROCS: PopulateProcessList(); break;
        case MW_BTN_CREATE_RULE:   DoAddRuleFromProcess(); break;

        case MW_CTX_RULE_BY_EXE:   DoAddRuleFromProcess(); break;

        case MW_CTX_PRIO_REALTIME: DoSetProcessPriority(REALTIME_PRIORITY_CLASS); break;
        case MW_CTX_PRIO_HIGH:     DoSetProcessPriority(HIGH_PRIORITY_CLASS); break;
        case MW_CTX_PRIO_ABOVE:    DoSetProcessPriority(ABOVE_NORMAL_PRIORITY_CLASS); break;
        case MW_CTX_PRIO_NORMAL:   DoSetProcessPriority(NORMAL_PRIORITY_CLASS); break;
        case MW_CTX_PRIO_BELOW:    DoSetProcessPriority(BELOW_NORMAL_PRIORITY_CLASS); break;
        case MW_CTX_PRIO_IDLE:     DoSetProcessPriority(IDLE_PRIORITY_CLASS); break;
        case MW_CTX_END_PROCESS:   DoEndProcess(); break;
        case MW_CTX_RULE_BY_TITLE: {
            int sel = ListView_GetNextItem(m_hListProcesses, -1, LVNI_SELECTED);
            if (sel < 0 || sel >= (int)m_processEntries.size()) break;
            const auto& proc = m_processEntries[sel];
            if (proc.windowTitle.empty()) {
                MessageBoxW(m_hWnd, L"Selected process has no window title.", L"AppBooster", MB_OK | MB_ICONINFORMATION);
                break;
            }

            RuleDialogData data;
            data.isEdit = false;
            data.rule.name = proc.windowTitle;
            data.rule.matchType = Constants::MATCH_WINDOW_TITLE;
            data.rule.matchPattern = L"*" + proc.windowTitle + L"*";
            data.rule.priorityClass = HIGH_PRIORITY_CLASS;
            data.rule.enabled = true;
            data.themeMode = m_themeMode;
            data.isDarkEffective = m_isDarkEffective;
            data.clrBg = m_clrBg;
            data.clrText = m_clrText;
            data.clrListBg = m_clrListBg;
            data.clrListText = m_clrListText;

            alignas(4) BYTE dlgBuf[2048] = {};
            DLGTEMPLATE* pDlg = reinterpret_cast<DLGTEMPLATE*>(dlgBuf);
            pDlg->style = DS_MODALFRAME | WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_CENTER;
            pDlg->cdit = 0;
            pDlg->cx = 220; pDlg->cy = 145;

            INT_PTR result = DialogBoxIndirectParamW(
                m_hInstance, pDlg, m_hWnd, RuleDialogProc,
                reinterpret_cast<LPARAM>(&data));

            if (result == IDOK) {
                auto* rm = App::Instance().GetRuleManager();
                if (rm) {
                    rm->AddRule(data.rule);
                    App::Instance().GetSettingsManager()->GetSettings().rules = rm->GetRules();
                    App::Instance().GetSettingsManager()->Save();
                    PopulateRulesList();
                    UpdateStatusBar();
                }
            }
            break;
        }

        case MW_COMBO_THEME:
            if (code == CBN_SELCHANGE) {
                int sel = (int)SendMessageW(m_hComboTheme, CB_GETCURSEL, 0, 0);
                if (sel >= 0) {
                    m_themeMode = static_cast<ThemeMode>(sel);
                    ApplyTheme();
                    auto* sm = App::Instance().GetSettingsManager();
                    if (sm) {
                        sm->GetSettings().themeMode = sel;
                        sm->Save();
                    }
                }
            }
            break;

        case MW_CHK_START_MIN: {
            auto* sm = App::Instance().GetSettingsManager();
            if (sm) {
                sm->GetSettings().startMinimized = (SendMessageW(m_hChkStartMin, BM_GETCHECK, 0, 0) == BST_CHECKED);
                sm->Save();
            }
            break;
        }
        case MW_CHK_NOTIFICATIONS: {
            auto* sm = App::Instance().GetSettingsManager();
            if (sm) {
                sm->GetSettings().showNotifications = (SendMessageW(m_hChkNotifications, BM_GETCHECK, 0, 0) == BST_CHECKED);
                sm->Save();
            }
            break;
        }
        case MW_CHK_RUN_AT_STARTUP: {
            auto* sm = App::Instance().GetSettingsManager();
            if (sm) {
                bool enable = (SendMessageW(m_hChkRunAtStartup, BM_GETCHECK, 0, 0) == BST_CHECKED);
                sm->SetRunAtStartup(enable);
            }
            break;
        }
        case MW_CHK_CLOSE_TO_TRAY: {
            auto* sm = App::Instance().GetSettingsManager();
            if (sm) {
                sm->GetSettings().closeToTray = (SendMessageW(m_hChkCloseToTray, BM_GETCHECK, 0, 0) == BST_CHECKED);
                sm->Save();
            }
            break;
        }
        case MW_CHK_SKIP_ELEVATION: {
            auto* sm = App::Instance().GetSettingsManager();
            if (sm) {
                sm->GetSettings().skipElevationCheck = (SendMessageW(m_hChkSkipElevation, BM_GETCHECK, 0, 0) == BST_CHECKED);
                sm->Save();
            }
            break;
        }
        case MW_BTN_EXPORT: DoExportProfile(); break;
        case MW_BTN_IMPORT: DoImportProfile(); break;
    }

    // Poll interval change (from spin control notification)
    if (id == MW_EDIT_POLL_SEC && code == EN_CHANGE) {
        int val = (int)SendMessageW(m_hSpinPollSec, UDM_GETPOS32, 0, 0);
        if (val >= 2 && val <= 60) {
            auto* sm = App::Instance().GetSettingsManager();
            if (sm) {
                sm->GetSettings().pollIntervalSeconds = val;
                sm->Save();

                // Restart timer with new interval if monitoring
                if (App::Instance().IsMonitoringEnabled()) {
                    HWND hHidden = App::Instance().GetHiddenWindow();
                    KillTimer(hHidden, Constants::TIMER_POLL_ENFORCE);
                    SetTimer(hHidden, Constants::TIMER_POLL_ENFORCE, val * 1000, nullptr);
                }
            }
        }
    }
}

void MainWindow::OnNotify(NMHDR* pNMHDR) {
    // Double-click on process list to create rule from it
    if (pNMHDR->idFrom == MW_LIST_PROCESSES && pNMHDR->code == NM_DBLCLK) {
        DoAddRuleFromProcess();
    }

    // Right-click on process list: select the row under the cursor, then show the menu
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

    // Column click to sort process list
    if (pNMHDR->idFrom == MW_LIST_PROCESSES && pNMHDR->code == LVN_COLUMNCLICK) {
        auto* pLV = reinterpret_cast<NMLISTVIEW*>(pNMHDR);
        SortProcessList(pLV->iSubItem);
    }

    // Column click to sort rules list (view-only; stored rule order is untouched)
    if (pNMHDR->idFrom == MW_LIST_RULES && pNMHDR->code == LVN_COLUMNCLICK) {
        auto* pLV = reinterpret_cast<NMLISTVIEW*>(pNMHDR);
        SortRulesList(pLV->iSubItem);
    }

    // Column click to sort log list
    if (pNMHDR->idFrom == MW_LIST_LOG && pNMHDR->code == LVN_COLUMNCLICK) {
        auto* pLV = reinterpret_cast<NMLISTVIEW*>(pNMHDR);
        SortLogList(pLV->iSubItem);
    }

    // Double-click to edit rule
    if (pNMHDR->idFrom == MW_LIST_RULES && pNMHDR->code == NM_DBLCLK) {
        DoEditRule();
    }

    // Checkbox toggle in rules list (skip during programmatic population)
    if (pNMHDR->idFrom == MW_LIST_RULES && pNMHDR->code == LVN_ITEMCHANGED && !m_populatingRules) {
        auto* pLV = reinterpret_cast<NMLISTVIEW*>(pNMHDR);
        if (pLV->uChanged & LVIF_STATE) {
            if ((pLV->uOldState & LVIS_STATEIMAGEMASK) != (pLV->uNewState & LVIS_STATEIMAGEMASK)) {
                int row = pLV->iItem;
                int index = (row >= 0 && row < (int)m_ruleRowToIndex.size())
                    ? (int)m_ruleRowToIndex[row] : -1;
                auto* rm = App::Instance().GetRuleManager();
                if (rm && index >= 0 && index < (int)rm->GetRules().size()) {
                    bool checked = ListView_GetCheckState(m_hListRules, row) != 0;
                    Rule rule = rm->GetRules()[index];
                    rule.enabled = checked;
                    rm->UpdateRule(index, rule);

                    ListView_SetItemText(m_hListRules, row, 4, (LPWSTR)(checked ? L"Enabled" : L"Disabled"));

                    App::Instance().GetSettingsManager()->GetSettings().rules = rm->GetRules();
                    App::Instance().GetSettingsManager()->Save();
                    UpdateStatusBar();
                }
            }
        }
    }

    // Custom draw for dark mode selection colors
    if ((pNMHDR->idFrom == MW_LIST_PROCESSES || pNMHDR->idFrom == MW_LIST_RULES || pNMHDR->idFrom == MW_LIST_LOG) &&
        pNMHDR->code == NM_CUSTOMDRAW && m_isDarkEffective) {
        auto* pCD = reinterpret_cast<NMLVCUSTOMDRAW*>(pNMHDR);

        switch (pCD->nmcd.dwDrawStage) {
            case CDDS_PREPAINT:
                SetWindowLongPtrW(m_hWnd, DWLP_MSGRESULT, CDRF_NOTIFYITEMDRAW);
                return;

            case CDDS_ITEMPREPAINT: {
                bool isGreenDark = (m_themeMode == ThemeMode::Dark);
                if (pCD->nmcd.uItemState & CDIS_SELECTED) {
                    pCD->clrText = isGreenDark ? CLR_DARK_SEL_TEXT : RGB(255, 255, 255);
                    pCD->clrTextBk = isGreenDark ? CLR_DARK_SEL_BG : RGB(0, 80, 120);
                } else {
                    pCD->clrText = m_clrListText;
                    pCD->clrTextBk = m_clrListBg;
                }
                SetWindowLongPtrW(m_hWnd, DWLP_MSGRESULT, CDRF_NEWFONT);
                return;
            }
        }
    }
}

void MainWindow::OnSize(UINT /*width*/, UINT /*height*/) {
    LayoutControls();
    SendMessageW(m_hStatusBar, WM_SIZE, 0, 0);
}

void MainWindow::OnDpiChanged(UINT dpi, const RECT* pRect) {
    m_currentDpi = dpi;

    SetWindowPos(m_hWnd, nullptr,
        pRect->left, pRect->top,
        pRect->right - pRect->left, pRect->bottom - pRect->top,
        SWP_NOZORDER | SWP_NOACTIVATE);

    if (m_hFont) DeleteObject(m_hFont);
    m_hFont = CreateScaledFont(9);

    auto setFont = [&](HWND h) {
        if (h) SendMessageW(h, WM_SETFONT, (WPARAM)m_hFont, TRUE);
    };
    setFont(m_hListProcesses);
    setFont(m_hListRules);
    setFont(m_hListLog);
    setFont(m_hBtnRefreshProcs);
    setFont(m_hBtnCreateRule);
    setFont(m_hBtnAdd);
    setFont(m_hBtnEdit);
    setFont(m_hBtnRemove);
    setFont(m_hBtnMoveUp);
    setFont(m_hBtnMoveDown);
    setFont(m_hBtnSelectAll);
    setFont(m_hBtnDeselectAll);
    setFont(m_hComboTheme);
    setFont(m_hLabelTheme);
    setFont(m_hChkStartMin);
    setFont(m_hChkNotifications);
    setFont(m_hChkRunAtStartup);
    setFont(m_hChkCloseToTray);
    setFont(m_hChkSkipElevation);
    setFont(m_hLabelPollSec);
    setFont(m_hEditPollSec);
    setFont(m_hBtnExport);
    setFont(m_hBtnImport);
    setFont(m_hStatusBar);

    LayoutControls();
}

void MainWindow::OnClose() {
    auto* sm = App::Instance().GetSettingsManager();
    if (sm && sm->GetSettings().closeToTray) {
        Hide();
    } else {
        ShowWindow(m_hWnd, SW_MINIMIZE);
    }
}

// ---- Rule actions ----

void MainWindow::DoAddRule() {
    RuleDialogData data;
    data.isEdit = false;
    data.rule.priorityClass = HIGH_PRIORITY_CLASS;
    data.themeMode = m_themeMode;
    data.isDarkEffective = m_isDarkEffective;
    data.clrBg = m_clrBg;
    data.clrText = m_clrText;
    data.clrListBg = m_clrListBg;
    data.clrListText = m_clrListText;

    alignas(4) BYTE dlgBuf[2048] = {};
    DLGTEMPLATE* pDlg = reinterpret_cast<DLGTEMPLATE*>(dlgBuf);
    pDlg->style = DS_MODALFRAME | WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_CENTER;
    pDlg->dwExtendedStyle = 0;
    pDlg->cdit = 0;
    pDlg->x = 0; pDlg->y = 0;
    pDlg->cx = 220; pDlg->cy = 145;

    INT_PTR result = DialogBoxIndirectParamW(
        m_hInstance, pDlg, m_hWnd, RuleDialogProc,
        reinterpret_cast<LPARAM>(&data));

    if (result == IDOK) {
        auto* rm = App::Instance().GetRuleManager();
        if (rm) {
            rm->AddRule(data.rule);
            App::Instance().GetSettingsManager()->GetSettings().rules = rm->GetRules();
            App::Instance().GetSettingsManager()->Save();
            PopulateRulesList();
            UpdateStatusBar();
        }
    }
}

void MainWindow::DoAddRuleFromProcess() {
    int sel = ListView_GetNextItem(m_hListProcesses, -1, LVNI_SELECTED);
    if (sel < 0 || sel >= (int)m_processEntries.size()) {
        MessageBoxW(m_hWnd, L"Select a process from the list first.", L"AppBooster", MB_OK | MB_ICONINFORMATION);
        return;
    }

    const auto& proc = m_processEntries[sel];

    RuleDialogData data;
    data.isEdit = false;
    data.rule.name = proc.exeName;
    data.rule.matchType = Constants::MATCH_EXE_NAME;
    data.rule.matchPattern = proc.exeName;
    data.rule.priorityClass = HIGH_PRIORITY_CLASS;
    data.rule.enabled = true;
    data.themeMode = m_themeMode;
    data.isDarkEffective = m_isDarkEffective;
    data.clrBg = m_clrBg;
    data.clrText = m_clrText;
    data.clrListBg = m_clrListBg;
    data.clrListText = m_clrListText;

    alignas(4) BYTE dlgBuf[2048] = {};
    DLGTEMPLATE* pDlg = reinterpret_cast<DLGTEMPLATE*>(dlgBuf);
    pDlg->style = DS_MODALFRAME | WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_CENTER;
    pDlg->cdit = 0;
    pDlg->cx = 220; pDlg->cy = 145;

    INT_PTR result = DialogBoxIndirectParamW(
        m_hInstance, pDlg, m_hWnd, RuleDialogProc,
        reinterpret_cast<LPARAM>(&data));

    if (result == IDOK) {
        auto* rm = App::Instance().GetRuleManager();
        if (rm) {
            rm->AddRule(data.rule);
            App::Instance().GetSettingsManager()->GetSettings().rules = rm->GetRules();
            App::Instance().GetSettingsManager()->Save();
            PopulateRulesList();
            UpdateStatusBar();
        }
    }
}

void MainWindow::DoEditRule() {
    int sel = SelectedRuleIndex();
    if (sel < 0) return;

    auto* rm = App::Instance().GetRuleManager();
    if (!rm || sel >= (int)rm->GetRules().size()) return;

    RuleDialogData data;
    data.isEdit = true;
    data.rule = rm->GetRules()[sel];
    data.themeMode = m_themeMode;
    data.isDarkEffective = m_isDarkEffective;
    data.clrBg = m_clrBg;
    data.clrText = m_clrText;
    data.clrListBg = m_clrListBg;
    data.clrListText = m_clrListText;

    alignas(4) BYTE dlgBuf[2048] = {};
    DLGTEMPLATE* pDlg = reinterpret_cast<DLGTEMPLATE*>(dlgBuf);
    pDlg->style = DS_MODALFRAME | WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_CENTER;
    pDlg->dwExtendedStyle = 0;
    pDlg->cdit = 0;
    pDlg->x = 0; pDlg->y = 0;
    pDlg->cx = 220; pDlg->cy = 145;

    INT_PTR result = DialogBoxIndirectParamW(
        m_hInstance, pDlg, m_hWnd, RuleDialogProc,
        reinterpret_cast<LPARAM>(&data));

    if (result == IDOK) {
        rm->UpdateRule(sel, data.rule);
        App::Instance().GetSettingsManager()->GetSettings().rules = rm->GetRules();
        App::Instance().GetSettingsManager()->Save();
        PopulateRulesList();
        UpdateStatusBar();
    }
}

void MainWindow::DoRemoveRule() {
    int sel = SelectedRuleIndex();
    if (sel < 0) return;

    auto* rm = App::Instance().GetRuleManager();
    if (!rm || sel >= (int)rm->GetRules().size()) return;

    wchar_t msg[256];
    _snwprintf_s(msg, _countof(msg), _TRUNCATE,
        L"Remove rule \"%s\"?", rm->GetRules()[sel].name.c_str());
    if (MessageBoxW(m_hWnd, msg, L"AppBooster", MB_YESNO | MB_ICONQUESTION) == IDYES) {
        rm->RemoveRule(sel);
        App::Instance().GetSettingsManager()->GetSettings().rules = rm->GetRules();
        App::Instance().GetSettingsManager()->Save();
        PopulateRulesList();
        UpdateStatusBar();
    }
}

void MainWindow::DoMoveRuleUp() {
    if (!IsRulesNaturalOrder()) return;   // buttons are disabled in sorted views
    int sel = SelectedRuleIndex();
    if (sel <= 0) return;

    auto* rm = App::Instance().GetRuleManager();
    if (!rm) return;

    rm->MoveRule(sel, sel - 1);
    App::Instance().GetSettingsManager()->GetSettings().rules = rm->GetRules();
    App::Instance().GetSettingsManager()->Save();
    PopulateRulesList();
    ListView_SetItemState(m_hListRules, sel - 1, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
}

void MainWindow::DoMoveRuleDown() {
    if (!IsRulesNaturalOrder()) return;   // buttons are disabled in sorted views
    int sel = SelectedRuleIndex();
    auto* rm = App::Instance().GetRuleManager();
    if (!rm || sel < 0 || sel >= (int)rm->GetRules().size() - 1) return;

    rm->MoveRule(sel, sel + 1);
    App::Instance().GetSettingsManager()->GetSettings().rules = rm->GetRules();
    App::Instance().GetSettingsManager()->Save();
    PopulateRulesList();
    ListView_SetItemState(m_hListRules, sel + 1, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
}

// ---- Export / Import ----

void MainWindow::DoExportProfile() {
    wchar_t filePath[MAX_PATH] = L"AppBooster_profile.json";

    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = m_hWnd;
    ofn.lpstrFilter = L"JSON Files (*.json)\0*.json\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = filePath;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = L"json";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    ofn.lpstrTitle = L"Export AppBooster Profile";

    if (GetSaveFileNameW(&ofn)) {
        auto* sm = App::Instance().GetSettingsManager();
        if (sm && sm->ExportProfile(filePath)) {
            MessageBoxW(m_hWnd, L"Profile exported successfully.", L"AppBooster", MB_OK | MB_ICONINFORMATION);
        } else {
            MessageBoxW(m_hWnd, L"Failed to export profile.", L"AppBooster", MB_OK | MB_ICONERROR);
        }
    }
}

void MainWindow::DoImportProfile() {
    wchar_t filePath[MAX_PATH] = {};

    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = m_hWnd;
    ofn.lpstrFilter = L"JSON Files (*.json)\0*.json\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = filePath;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    ofn.lpstrTitle = L"Import AppBooster Profile";

    if (GetOpenFileNameW(&ofn)) {
        auto* sm = App::Instance().GetSettingsManager();
        if (sm && sm->ImportProfile(filePath)) {
            // Sync UI to imported settings
            auto& s = sm->GetSettings();
            SendMessageW(m_hChkStartMin, BM_SETCHECK, s.startMinimized ? BST_CHECKED : BST_UNCHECKED, 0);
            SendMessageW(m_hChkNotifications, BM_SETCHECK, s.showNotifications ? BST_CHECKED : BST_UNCHECKED, 0);
            SendMessageW(m_hChkCloseToTray, BM_SETCHECK, s.closeToTray ? BST_CHECKED : BST_UNCHECKED, 0);
            SendMessageW(m_hChkSkipElevation, BM_SETCHECK, s.skipElevationCheck ? BST_CHECKED : BST_UNCHECKED, 0);
            SendMessageW(m_hSpinPollSec, UDM_SETPOS32, 0, s.pollIntervalSeconds);
            SendMessageW(m_hComboTheme, CB_SETCURSEL, s.themeMode, 0);
            m_themeMode = static_cast<ThemeMode>(s.themeMode);

            // Reload rules into RuleManager
            auto* rm = App::Instance().GetRuleManager();
            if (rm) rm->SetRules(s.rules);

            ApplyTheme();
            PopulateRulesList();
            UpdateStatusBar();

            MessageBoxW(m_hWnd, L"Profile imported successfully.", L"AppBooster", MB_OK | MB_ICONINFORMATION);
        } else {
            MessageBoxW(m_hWnd, L"Failed to import profile. Make sure it's a valid AppBooster settings file.",
                L"AppBooster", MB_OK | MB_ICONERROR);
        }
    }
}

// ---- Rule Dialog ----

static constexpr int DLG_EDIT_NAME = 3001;
static constexpr int DLG_COMBO_MATCH = 3002;
static constexpr int DLG_EDIT_PATTERN = 3003;
static constexpr int DLG_COMBO_PRIORITY = 3004;
static constexpr int DLG_CHK_ENABLED = 3005;
static constexpr int DLG_BTN_OK = IDOK;
static constexpr int DLG_BTN_CANCEL = IDCANCEL;

INT_PTR CALLBACK MainWindow::RuleDialogProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam) {
    RuleDialogData* data = reinterpret_cast<RuleDialogData*>(GetWindowLongPtrW(hDlg, GWLP_USERDATA));

    switch (msg) {
        case WM_INITDIALOG: {
            data = reinterpret_cast<RuleDialogData*>(lParam);
            SetWindowLongPtrW(hDlg, GWLP_USERDATA, (LONG_PTR)data);

            SetWindowTextW(hDlg, data->isEdit ? L"Edit Rule" : L"Add Rule");

            // Apply dark title bar
            if (data->isDarkEffective) {
                BOOL useDark = TRUE;
                DwmSetWindowAttribute(hDlg, DWMWA_USE_IMMERSIVE_DARK_MODE, &useDark, sizeof(useDark));
                data->hBrBg = CreateSolidBrush(data->clrBg);
            }

            HFONT hFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);

            int margin = 10;
            int labelW = 70;
            int ctrlX = margin + labelW;
            int ctrlW = 130;
            int rowH = 22;
            int y = margin;

            // Rule Name
            CreateWindowExW(0, L"STATIC", L"Name:", WS_CHILD | WS_VISIBLE,
                margin, y + 2, labelW, 16, hDlg, nullptr, nullptr, nullptr);
            HWND hName = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", data->rule.name.c_str(),
                WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                ctrlX, y, ctrlW, 20, hDlg, (HMENU)(UINT_PTR)DLG_EDIT_NAME, nullptr, nullptr);
            SendMessageW(hName, WM_SETFONT, (WPARAM)hFont, TRUE);
            y += rowH + 4;

            // Match Type
            CreateWindowExW(0, L"STATIC", L"Match Type:", WS_CHILD | WS_VISIBLE,
                margin, y + 2, labelW, 16, hDlg, nullptr, nullptr, nullptr);
            HWND hMatch = CreateWindowExW(0, L"COMBOBOX", nullptr,
                WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
                ctrlX, y, ctrlW, 200, hDlg, (HMENU)(UINT_PTR)DLG_COMBO_MATCH, nullptr, nullptr);
            SendMessageW(hMatch, WM_SETFONT, (WPARAM)hFont, TRUE);
            SendMessageW(hMatch, CB_ADDSTRING, 0, (LPARAM)L"Exe Name");
            SendMessageW(hMatch, CB_ADDSTRING, 0, (LPARAM)L"Window Title");
            SendMessageW(hMatch, CB_ADDSTRING, 0, (LPARAM)L"File Path");
            SendMessageW(hMatch, CB_SETCURSEL, data->rule.matchType, 0);
            y += rowH + 4;

            // Pattern
            CreateWindowExW(0, L"STATIC", L"Pattern:", WS_CHILD | WS_VISIBLE,
                margin, y + 2, labelW, 16, hDlg, nullptr, nullptr, nullptr);
            HWND hPattern = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", data->rule.matchPattern.c_str(),
                WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                ctrlX, y, ctrlW, 20, hDlg, (HMENU)(UINT_PTR)DLG_EDIT_PATTERN, nullptr, nullptr);
            SendMessageW(hPattern, WM_SETFONT, (WPARAM)hFont, TRUE);
            y += rowH + 4;

            // Priority
            CreateWindowExW(0, L"STATIC", L"Priority:", WS_CHILD | WS_VISIBLE,
                margin, y + 2, labelW, 16, hDlg, nullptr, nullptr, nullptr);
            HWND hPrio = CreateWindowExW(0, L"COMBOBOX", nullptr,
                WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
                ctrlX, y, ctrlW, 200, hDlg, (HMENU)(UINT_PTR)DLG_COMBO_PRIORITY, nullptr, nullptr);
            SendMessageW(hPrio, WM_SETFONT, (WPARAM)hFont, TRUE);

            const wchar_t* priorities[] = { L"Realtime", L"High", L"Above Normal", L"Normal", L"Below Normal", L"Low (Idle)" };
            DWORD prioValues[] = { REALTIME_PRIORITY_CLASS, HIGH_PRIORITY_CLASS, ABOVE_NORMAL_PRIORITY_CLASS,
                                   NORMAL_PRIORITY_CLASS, BELOW_NORMAL_PRIORITY_CLASS, IDLE_PRIORITY_CLASS };
            int selPrio = 3; // Default to Normal
            for (int i = 0; i < 6; ++i) {
                SendMessageW(hPrio, CB_ADDSTRING, 0, (LPARAM)priorities[i]);
                if (prioValues[i] == data->rule.priorityClass) selPrio = i;
            }
            SendMessageW(hPrio, CB_SETCURSEL, selPrio, 0);
            y += rowH + 4;

            // Enabled checkbox
            HWND hEnabled = CreateWindowExW(0, L"BUTTON", L"Enabled",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                ctrlX, y, ctrlW, 18, hDlg, (HMENU)(UINT_PTR)DLG_CHK_ENABLED, nullptr, nullptr);
            SendMessageW(hEnabled, WM_SETFONT, (WPARAM)hFont, TRUE);
            SendMessageW(hEnabled, BM_SETCHECK, data->rule.enabled ? BST_CHECKED : BST_UNCHECKED, 0);
            y += rowH + 8;

            // OK / Cancel buttons
            int btnW = 70;
            int btnH = 24;
            HWND hOk = CreateWindowExW(0, L"BUTTON", L"OK",
                WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                ctrlX - btnW - 6, y, btnW, btnH, hDlg, (HMENU)(UINT_PTR)IDOK, nullptr, nullptr);
            HWND hCancel = CreateWindowExW(0, L"BUTTON", L"Cancel",
                WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                ctrlX, y, btnW, btnH, hDlg, (HMENU)(UINT_PTR)IDCANCEL, nullptr, nullptr);
            SendMessageW(hOk, WM_SETFONT, (WPARAM)hFont, TRUE);
            SendMessageW(hCancel, WM_SETFONT, (WPARAM)hFont, TRUE);

            // Apply dark theme to dialog controls
            if (data->isDarkEffective) {
                EnumChildWindows(hDlg, [](HWND hChild, LPARAM lp) -> BOOL {
                    (void)lp;
                    wchar_t cls[64] = {};
                    GetClassNameW(hChild, cls, 64);
                    if (_wcsicmp(cls, L"COMBOBOX") == 0) {
                        SetWindowTheme(hChild, L"DarkMode_CFD", nullptr);
                    } else {
                        SetWindowTheme(hChild, L"DarkMode_Explorer", nullptr);
                    }
                    return TRUE;
                }, (LPARAM)data);
            }

            return TRUE;
        }

        case WM_CTLCOLORDLG:
            if (data && data->isDarkEffective && data->hBrBg) {
                return (INT_PTR)data->hBrBg;
            }
            break;

        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORBTN:
            if (data && data->isDarkEffective) {
                HDC hdc = (HDC)wParam;
                HWND hCtl = (HWND)lParam;
                wchar_t cls[64] = {};
                GetClassNameW(hCtl, cls, 64);

                if (_wcsicmp(cls, L"EDIT") == 0) {
                    SetTextColor(hdc, data->clrListText);
                    SetBkColor(hdc, data->clrListBg);
                    static HBRUSH s_dlgEditBrush = nullptr;
                    if (s_dlgEditBrush) DeleteObject(s_dlgEditBrush);
                    s_dlgEditBrush = CreateSolidBrush(data->clrListBg);
                    return (INT_PTR)s_dlgEditBrush;
                } else {
                    SetTextColor(hdc, data->clrText);
                    SetBkColor(hdc, data->clrBg);
                    return (INT_PTR)data->hBrBg;
                }
            }
            break;

        case WM_COMMAND:
            if (LOWORD(wParam) == IDOK) {
                if (data) {
                    wchar_t buf[256];
                    GetDlgItemTextW(hDlg, DLG_EDIT_NAME, buf, 256);
                    data->rule.name = buf;

                    data->rule.matchType = (int)SendDlgItemMessageW(hDlg, DLG_COMBO_MATCH, CB_GETCURSEL, 0, 0);

                    GetDlgItemTextW(hDlg, DLG_EDIT_PATTERN, buf, 256);
                    data->rule.matchPattern = buf;

                    int prioSel = (int)SendDlgItemMessageW(hDlg, DLG_COMBO_PRIORITY, CB_GETCURSEL, 0, 0);
                    DWORD prioValues[] = { REALTIME_PRIORITY_CLASS, HIGH_PRIORITY_CLASS, ABOVE_NORMAL_PRIORITY_CLASS,
                                           NORMAL_PRIORITY_CLASS, BELOW_NORMAL_PRIORITY_CLASS, IDLE_PRIORITY_CLASS };
                    data->rule.priorityClass = (prioSel >= 0 && prioSel < 6) ? prioValues[prioSel] : NORMAL_PRIORITY_CLASS;

                    data->rule.enabled = (SendDlgItemMessageW(hDlg, DLG_CHK_ENABLED, BM_GETCHECK, 0, 0) == BST_CHECKED);

                    if (data->rule.name.empty()) {
                        MessageBoxW(hDlg, L"Please enter a rule name.", L"AppBooster", MB_OK | MB_ICONWARNING);
                        return TRUE;
                    }
                    if (data->rule.matchPattern.empty()) {
                        MessageBoxW(hDlg, L"Please enter a match pattern.", L"AppBooster", MB_OK | MB_ICONWARNING);
                        return TRUE;
                    }
                }
                if (data && data->hBrBg) { DeleteObject(data->hBrBg); data->hBrBg = nullptr; }
                EndDialog(hDlg, IDOK);
                return TRUE;
            }
            if (LOWORD(wParam) == IDCANCEL) {
                if (data && data->hBrBg) { DeleteObject(data->hBrBg); data->hBrBg = nullptr; }
                EndDialog(hDlg, IDCANCEL);
                return TRUE;
            }
            break;

        case WM_DESTROY:
            if (data && data->hBrBg) { DeleteObject(data->hBrBg); data->hBrBg = nullptr; }
            break;
    }
    return FALSE;
}

// ---- Helpers ----

int MainWindow::DpiScale(int value) const {
    return MulDiv(value, m_currentDpi, 96);
}

HFONT MainWindow::CreateScaledFont(int pointSize, bool bold) {
    int height = -MulDiv(pointSize, m_currentDpi, 72);
    return CreateFontW(height, 0, 0, 0,
        bold ? FW_BOLD : FW_NORMAL,
        FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
        L"Segoe UI");
}

void MainWindow::SetSortArrow(HWND hLV, int col, bool ascending) {
    HWND hHeader = ListView_GetHeader(hLV);
    if (!hHeader) return;

    // Clear all columns first
    int colCount = Header_GetItemCount(hHeader);
    for (int i = 0; i < colCount; ++i) {
        HDITEMW hdi = {};
        hdi.mask = HDI_FORMAT;
        Header_GetItem(hHeader, i, &hdi);
        hdi.fmt &= ~(HDF_SORTDOWN | HDF_SORTUP);
        Header_SetItem(hHeader, i, &hdi);
    }

    // Set arrow on active column
    HDITEMW hdi = {};
    hdi.mask = HDI_FORMAT;
    Header_GetItem(hHeader, col, &hdi);
    hdi.fmt |= ascending ? HDF_SORTUP : HDF_SORTDOWN;
    Header_SetItem(hHeader, col, &hdi);
}

void MainWindow::SortProcessList(int col) {
    if (col == m_procSortCol) {
        m_procSortAsc = !m_procSortAsc;
    } else {
        m_procSortCol = col;
        m_procSortAsc = true;
    }

    bool asc = m_procSortAsc;
    std::sort(m_processEntries.begin(), m_processEntries.end(),
        [col, asc](const ProcessEntry& a, const ProcessEntry& b) {
            int cmp = ListSort::CompareProcess(a, b, col);
            return asc ? cmp < 0 : cmp > 0;
        });

    // Repopulate ListView
    ListView_DeleteAllItems(m_hListProcesses);
    for (int i = 0; i < (int)m_processEntries.size(); ++i) {
        const auto& e = m_processEntries[i];

        LVITEMW item = {};
        item.mask = LVIF_TEXT;
        item.iItem = i;
        item.pszText = (LPWSTR)e.exeName.c_str();
        ListView_InsertItem(m_hListProcesses, &item);

        wchar_t pidStr[16];
        _snwprintf_s(pidStr, _countof(pidStr), _TRUNCATE, L"%u", e.pid);
        ListView_SetItemText(m_hListProcesses, i, 1, pidStr);

        wchar_t memStr[32];
        _snwprintf_s(memStr, _countof(memStr), _TRUNCATE, L"%llu MB", (unsigned long long)e.memoryMB);
        ListView_SetItemText(m_hListProcesses, i, 2, memStr);

        std::wstring prioStr = ListSort::PriorityString(e.currentPriority);
        ListView_SetItemText(m_hListProcesses, i, 3, (LPWSTR)prioStr.c_str());

        ListView_SetItemText(m_hListProcesses, i, 4, (LPWSTR)e.windowTitle.c_str());
    }

    SetSortArrow(m_hListProcesses, col, m_procSortAsc);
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

void MainWindow::OnMeasureItem(MEASUREITEMSTRUCT* mis) {
    if (!mis || mis->CtlType != ODT_MENU) return;
    if (m_activeSubMenu && m_activeSubMenu->OnMeasureItem(mis)) return;
    if (m_activeMenu) m_activeMenu->OnMeasureItem(mis);
}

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

void MainWindow::DoSetProcessPriority(DWORD priorityClass) {
    int sel = ListView_GetNextItem(m_hListProcesses, -1, LVNI_SELECTED);
    if (sel < 0 || sel >= (int)m_processEntries.size()) return;

    // Copy what we need: PopulateProcessList() below rebuilds m_processEntries.
    DWORD pid = m_processEntries[sel].pid;
    std::wstring exeName = m_processEntries[sel].exeName;
    std::wstring exePath = m_processEntries[sel].exePath;
    std::wstring windowTitle = m_processEntries[sel].windowTitle;

    HANDLE hProc = OpenProcess(
        PROCESS_SET_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) {
        wchar_t msg[256];
        _snwprintf_s(msg, _countof(msg), _TRUNCATE,
            L"Cannot open %s (PID %u): error %u.",
            exeName.c_str(), pid, GetLastError());
        MessageBoxW(m_hWnd, msg, L"AppBooster", MB_OK | MB_ICONERROR);
        return;
    }

    BOOL ok = SetPriorityClass(hProc, priorityClass);
    DWORD err = GetLastError();
    // Realtime is silently downgraded without SeIncreaseBasePriorityPrivilege,
    // so report what Windows actually applied rather than what we asked for.
    DWORD actual = GetPriorityClass(hProc);
    CloseHandle(hProc);

    if (!ok) {
        wchar_t msg[256];
        _snwprintf_s(msg, _countof(msg), _TRUNCATE,
            L"Failed to set priority for %s (PID %u): error %u.",
            exeName.c_str(), pid, err);
        MessageBoxW(m_hWnd, msg, L"AppBooster", MB_OK | MB_ICONERROR);
        return;
    }

    LOG_INFO(L"Manually set %s (PID %u) priority to %s (actual: %s)",
        exeName.c_str(), pid,
        ListSort::PriorityString(priorityClass), ListSort::PriorityString(actual));

    wchar_t status[256];
    if (actual != priorityClass) {
        _snwprintf_s(status, _countof(status), _TRUNCATE,
            L" %s (PID %u): Windows applied %s instead of %s",
            exeName.c_str(), pid,
            ListSort::PriorityString(actual), ListSort::PriorityString(priorityClass));
    } else {
        auto* rm = App::Instance().GetRuleManager();
        bool ruled = rm && rm->EvaluateProcess(exeName, windowTitle, exePath) != 0;
        if (ruled) {
            _snwprintf_s(status, _countof(status), _TRUNCATE,
                L" %s (PID %u) set to %s - a rule matches and may override it",
                exeName.c_str(), pid, ListSort::PriorityString(actual));
        } else {
            _snwprintf_s(status, _countof(status), _TRUNCATE,
                L" %s (PID %u) set to %s",
                exeName.c_str(), pid, ListSort::PriorityString(actual));
        }
    }
    SendMessageW(m_hStatusBar, SB_SETTEXTW, 0, (LPARAM)status);

    // Update the row directly: re-enumeration can race the change, and the row
    // the user just acted on must reflect it immediately.
    if (sel < (int)m_processEntries.size() && m_processEntries[sel].pid == pid) {
        m_processEntries[sel].currentPriority = actual;
        ListView_SetItemText(m_hListProcesses, sel, 3,
            (LPWSTR)ListSort::PriorityString(actual));
    }

    PopulateProcessList();
}

void MainWindow::DoEndProcess() {
    int sel = ListView_GetNextItem(m_hListProcesses, -1, LVNI_SELECTED);
    if (sel < 0 || sel >= (int)m_processEntries.size()) return;

    DWORD pid = m_processEntries[sel].pid;
    std::wstring name = m_processEntries[sel].exeName;

    wchar_t prompt[512];
    _snwprintf_s(prompt, _countof(prompt), _TRUNCATE,
        L"End %s (PID %u)?\n\nUnsaved work in this process will be lost.",
        name.c_str(), pid);
    if (MessageBoxW(m_hWnd, prompt, L"AppBooster - End Process",
                    MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
        return;
    }

    HANDLE hProc = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
    if (!hProc || !TerminateProcess(hProc, 1)) {
        DWORD err = GetLastError();
        if (hProc) CloseHandle(hProc);
        wchar_t msg[320];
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
        L" Ended %s (PID %u)", name.c_str(), pid);
    SendMessageW(m_hStatusBar, SB_SETTEXTW, 0, (LPARAM)status);

    PopulateProcessList();
}

void MainWindow::LayoutControls() {
    if (!m_hWnd) return;

    RECT clientRect;
    GetClientRect(m_hWnd, &clientRect);
    int cw = clientRect.right;
    int ch = clientRect.bottom;

    // Get status bar height
    RECT sbRect;
    GetWindowRect(m_hStatusBar, &sbRect);
    int sbH = sbRect.bottom - sbRect.top;

    int margin = DpiScale(8);
    int btnH = DpiScale(28);
    int btnW = DpiScale(80);
    int comboH = DpiScale(24);
    int chkH = DpiScale(18);
    int labelH = DpiScale(16);

    int usableH = ch - sbH;
    int usableW = cw - margin * 2;

    // Two-panel layout: Processes (left 45%) | Rules (right 55%)
    int leftPanelW = (usableW - margin) * 45 / 100;
    int rightPanelW = usableW - leftPanelW - margin;

    // Calculate vertical layout
    int settingsRowH = comboH + margin / 2 + chkH + margin;
    int procBtnRowH = btnH + margin;
    int logH = DpiScale(120);

    // Top panels take remaining space
    int panelH = usableH - margin * 2 - procBtnRowH - settingsRowH - logH - margin * 2;
    if (panelH < DpiScale(150)) panelH = DpiScale(150);

    int y = margin;

    // ---- Left panel: Process list ----
    MoveWindow(m_hListProcesses, margin, y, leftPanelW, panelH, TRUE);

    // Process buttons below process list
    int procBtnY = y + panelH + margin / 2;
    int pbx = margin;
    MoveWindow(m_hBtnRefreshProcs, pbx, procBtnY, btnW, btnH, TRUE);
    pbx += btnW + margin / 2;
    MoveWindow(m_hBtnCreateRule, pbx, procBtnY, DpiScale(100), btnH, TRUE);

    // ---- Right panel: Rules list ----
    int rightX = margin + leftPanelW + margin;
    MoveWindow(m_hListRules, rightX, y, rightPanelW, panelH, TRUE);
    SizeRulesColumns(rightPanelW);

    // Rule buttons below rules list - dynamically sized to fit panel
    int ruleBtnY = y + panelH + margin / 2;
    int gap = DpiScale(4);
    int groupGap = DpiScale(8);
    // 5 main + 2 toggle buttons, 4 small gaps + 2 group gaps
    int totalGapW = 4 * gap + 2 * groupGap;
    int rBtnW = (rightPanelW - totalGapW) * 15 / 100;       // ~15% each for 5 main
    int tBtnW = (rightPanelW - totalGapW - 5 * rBtnW) / 2;  // remainder split for 2 toggle

    int rbx = rightX;
    MoveWindow(m_hBtnAdd, rbx, ruleBtnY, rBtnW, btnH, TRUE);
    rbx += rBtnW + gap;
    MoveWindow(m_hBtnEdit, rbx, ruleBtnY, rBtnW, btnH, TRUE);
    rbx += rBtnW + gap;
    MoveWindow(m_hBtnRemove, rbx, ruleBtnY, rBtnW, btnH, TRUE);
    rbx += rBtnW + groupGap;
    MoveWindow(m_hBtnMoveUp, rbx, ruleBtnY, rBtnW, btnH, TRUE);
    rbx += rBtnW + gap;
    MoveWindow(m_hBtnMoveDown, rbx, ruleBtnY, rBtnW, btnH, TRUE);
    rbx += rBtnW + groupGap;
    MoveWindow(m_hBtnSelectAll, rbx, ruleBtnY, tBtnW, btnH, TRUE);
    rbx += tBtnW + gap;
    MoveWindow(m_hBtnDeselectAll, rbx, ruleBtnY, tBtnW, btnH, TRUE);

    y = procBtnY + btnH + margin;

    // Settings row 1: Theme + Start minimized + Notifications
    int themeX = margin;
    MoveWindow(m_hLabelTheme, themeX, y + DpiScale(2), DpiScale(45), labelH, TRUE);
    themeX += DpiScale(45);
    MoveWindow(m_hComboTheme, themeX, y, DpiScale(120), comboH, TRUE);
    themeX += DpiScale(120) + margin;
    MoveWindow(m_hChkStartMin, themeX, y + DpiScale(2), DpiScale(120), chkH, TRUE);
    themeX += DpiScale(120) + margin / 2;
    MoveWindow(m_hChkNotifications, themeX, y + DpiScale(2), DpiScale(100), chkH, TRUE);
    themeX += DpiScale(100) + margin / 2;
    MoveWindow(m_hChkRunAtStartup, themeX, y + DpiScale(2), DpiScale(120), chkH, TRUE);
    y += comboH + margin / 2;

    // Settings row 2: Close to tray + Skip elevation + Poll interval
    int rx = margin;
    MoveWindow(m_hChkCloseToTray, rx, y + DpiScale(2), DpiScale(100), chkH, TRUE);
    rx += DpiScale(100) + margin;
    MoveWindow(m_hChkSkipElevation, rx, y + DpiScale(2), DpiScale(150), chkH, TRUE);
    rx += DpiScale(150) + margin;
    MoveWindow(m_hLabelPollSec, rx, y + DpiScale(2), DpiScale(30), labelH, TRUE);
    rx += DpiScale(30);
    int editW = DpiScale(40);
    MoveWindow(m_hEditPollSec, rx, y, editW, DpiScale(20), TRUE);
    rx += editW + margin * 2;
    int expBtnW = DpiScale(65);
    MoveWindow(m_hBtnExport, rx, y - DpiScale(2), expBtnW, DpiScale(22), TRUE);
    rx += expBtnW + margin / 2;
    MoveWindow(m_hBtnImport, rx, y - DpiScale(2), expBtnW, DpiScale(22), TRUE);
    y += chkH + margin;

    // Log ListView
    MoveWindow(m_hListLog, margin, y, usableW, usableH - y - margin, TRUE);
}

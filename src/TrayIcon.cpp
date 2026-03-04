#include "appbooster/TrayIcon.h"
#include "appbooster/Constants.h"
#include "appbooster/Log.h"
#include "appbooster/App.h"
#include "../resources/resource.h"

TrayIcon::TrayIcon(HWND hWndParent, HINSTANCE hInstance)
    : m_hWndParent(hWndParent)
    , m_hInstance(hInstance) {
    ZeroMemory(&m_nid, sizeof(m_nid));
    m_nid.cbSize = sizeof(NOTIFYICONDATAW);
    m_nid.hWnd = m_hWndParent;
    m_nid.uID = IDI_APPBOOSTER;
    m_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    m_nid.uCallbackMessage = Constants::WM_TRAYICON;
    m_nid.hIcon = LoadIconW(m_hInstance, MAKEINTRESOURCEW(IDI_APPBOOSTER));
    wcscpy_s(m_nid.szTip, Constants::APP_NAME);
}

TrayIcon::~TrayIcon() {
    Hide();
    if (m_nid.hIcon) {
        DestroyIcon(m_nid.hIcon);
    }
}

void TrayIcon::Show() {
    if (!m_visible) {
        Shell_NotifyIconW(NIM_ADD, &m_nid);
        m_visible = true;
        LOG_INFO(L"Tray icon shown");
    }
}

void TrayIcon::Hide() {
    if (m_visible) {
        Shell_NotifyIconW(NIM_DELETE, &m_nid);
        m_visible = false;
    }
}

void TrayIcon::UpdateTooltip(const std::wstring& text) {
    wcsncpy_s(m_nid.szTip, text.c_str(), _TRUNCATE);
    if (m_visible) {
        Shell_NotifyIconW(NIM_MODIFY, &m_nid);
    }
}

void TrayIcon::ShowBalloonNotification(const std::wstring& title, const std::wstring& msg) {
    m_nid.uFlags |= NIF_INFO;
    wcsncpy_s(m_nid.szInfoTitle, title.c_str(), _TRUNCATE);
    wcsncpy_s(m_nid.szInfo, msg.c_str(), _TRUNCATE);
    m_nid.dwInfoFlags = NIIF_INFO;
    Shell_NotifyIconW(NIM_MODIFY, &m_nid);
    m_nid.uFlags &= ~NIF_INFO;
}

void TrayIcon::HandleTrayMessage(WPARAM /*wParam*/, LPARAM lParam) {
    switch (LOWORD(lParam)) {
        case WM_RBUTTONUP:
            ShowContextMenu();
            break;
        case WM_LBUTTONDBLCLK:
            PostMessageW(m_hWndParent, WM_COMMAND, Constants::IDM_OPEN, 0);
            break;
    }
}

void TrayIcon::ShowContextMenu() {
    HMENU hMenu = CreatePopupMenu();
    if (!hMenu) return;

    AppendMenuW(hMenu, MF_STRING, Constants::IDM_OPEN, L"Open AppBooster");
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);

    bool monitoring = App::Instance().IsMonitoringEnabled();
    AppendMenuW(hMenu, MF_STRING | (monitoring ? MF_CHECKED : 0),
        Constants::IDM_ENABLE_MONITORING, L"Enable Monitoring");

    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING, Constants::IDM_EXIT, L"Exit");

    // Required to make the menu disappear when clicking elsewhere
    SetForegroundWindow(m_hWndParent);

    POINT pt;
    GetCursorPos(&pt);
    TrackPopupMenu(hMenu, TPM_RIGHTALIGN | TPM_BOTTOMALIGN, pt.x, pt.y, 0, m_hWndParent, nullptr);

    PostMessageW(m_hWndParent, WM_NULL, 0, 0);
    DestroyMenu(hMenu);
}

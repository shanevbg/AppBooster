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
        mis->itemWidth = (UINT)Scale(60);
        mis->itemHeight = (UINT)Scale(7);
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
        DrawTextW(dis->hDC, L"•", 1, &rcMark,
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

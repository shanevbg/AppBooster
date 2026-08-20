#pragma once

#include <Windows.h>
#include <memory>
#include <string>
#include <vector>

struct ThemedMenuColors {
    COLORREF bg = 0;
    COLORREF text = 0;
    COLORREF disabledText = 0;
    COLORREF selBg = 0;
    COLORREF selText = 0;
    COLORREF separator = 0;
};

// A popup menu drawn in the application's palette instead of the system's.
// Items are MF_OWNERDRAW; the host window forwards WM_MEASUREITEM and
// WM_DRAWITEM to OnMeasureItem/OnDrawItem while the menu is up.
class ThemedMenu {
public:
    ThemedMenu(const ThemedMenuColors& colors, HFONT font, UINT dpi);
    ~ThemedMenu();

    ThemedMenu(const ThemedMenu&) = delete;
    ThemedMenu& operator=(const ThemedMenu&) = delete;

    void AddItem(UINT id, const std::wstring& text, bool enabled = true,
                 bool radioChecked = false);
    void AddSeparator();
    void AddSubMenu(const std::wstring& text, ThemedMenu& submenu);

    // Returns the selected command id, or 0 if dismissed.
    int Track(HWND owner, POINT screenPt);

    bool OnMeasureItem(MEASUREITEMSTRUCT* mis) const;
    bool OnDrawItem(const DRAWITEMSTRUCT* dis) const;

    HMENU Handle() const { return m_hMenu; }

private:
    struct Item {
        std::wstring text;
        bool separator = false;
        bool radioChecked = false;
        bool enabled = true;
    };

    const Item* FindItem(ULONG_PTR itemData) const;
    int Scale(int value) const;

    ThemedMenuColors m_colors;
    HFONT m_font = nullptr;
    UINT m_dpi = 96;
    HMENU m_hMenu = nullptr;
    HBRUSH m_hBrBack = nullptr;
    std::vector<std::unique_ptr<Item>> m_items;
};

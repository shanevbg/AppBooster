#pragma once

#include <Windows.h>

namespace Constants {
    // Application
    constexpr wchar_t APP_NAME[] = L"AppBooster";
    constexpr wchar_t APP_MUTEX[] = L"Global\\AppBooster_SingleInstance";
    constexpr wchar_t APP_VERSION[] = L"1.0.0";
    constexpr wchar_t APP_WINDOW_CLASS[] = L"AppBoosterHiddenWnd";

    // Custom window messages
    constexpr UINT WM_TRAYICON = WM_APP + 1;
    constexpr UINT WM_PROCESS_EVENT = WM_APP + 2;

    // Timer IDs
    constexpr UINT_PTR TIMER_POLL_ENFORCE = 1;

    // Default polling interval (milliseconds)
    constexpr DWORD DEFAULT_POLL_INTERVAL_MS = 5000;

    // Tray menu IDs
    constexpr UINT IDM_OPEN = 40001;
    constexpr UINT IDM_ENABLE_MONITORING = 40002;
    constexpr UINT IDM_EXIT = 40003;

    // File system
    constexpr wchar_t SETTINGS_FILENAME[] = L"settings.json";

    // Match types
    constexpr int MATCH_EXE_NAME = 0;
    constexpr int MATCH_WINDOW_TITLE = 1;
    constexpr int MATCH_FILE_PATH = 2;
}

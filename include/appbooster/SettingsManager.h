#pragma once

#include "RuleManager.h"

#include <Windows.h>
#include <string>
#include <vector>
#include <filesystem>

struct AppSettings {
    bool startMinimized = false;
    bool showNotifications = true;
    bool runAtStartup = false;
    bool closeToTray = false;
    bool skipElevationCheck = false;
    int themeMode = 0;              // 0=Dark, 1=Light, 2=System
    int pollIntervalSeconds = 5;    // 2-60 range
    bool monitoringEnabled = true;
    std::vector<Rule> rules;
};

class SettingsManager {
public:
    SettingsManager();

    void Load();
    void Save();

    bool ExportProfile(const std::filesystem::path& path);
    bool ImportProfile(const std::filesystem::path& path);

    AppSettings& GetSettings();
    const AppSettings& GetSettings() const;

    void SetRunAtStartup(bool enable);
    bool GetRunAtStartup() const;

private:
    AppSettings m_settings;
    std::filesystem::path m_settingsPath;

    static constexpr wchar_t STARTUP_REG_KEY[] =
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
    static constexpr wchar_t STARTUP_REG_VALUE[] = L"AppBooster";
};

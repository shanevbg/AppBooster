#include "appbooster/SettingsManager.h"
#include "appbooster/Constants.h"
#include "appbooster/Json.h"
#include "appbooster/Log.h"

#include <ShlObj.h>

SettingsManager::SettingsManager() {
    wchar_t* appDataPath = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &appDataPath))) {
        m_settingsPath = std::filesystem::path(appDataPath) / L"AppBooster" / Constants::SETTINGS_FILENAME;
        CoTaskMemFree(appDataPath);
    } else {
        m_settingsPath = Constants::SETTINGS_FILENAME;
    }

    Load();
}

void SettingsManager::Load() {
    auto jOpt = JsonUtil::ReadJsonFromFile(m_settingsPath);
    if (!jOpt) {
        LOG_INFO(L"No settings file found, using defaults");
        return;
    }

    try {
        const auto& j = *jOpt;
        m_settings.startMinimized = j.value("startMinimized", true);
        m_settings.showNotifications = j.value("showNotifications", true);
        m_settings.runAtStartup = j.value("runAtStartup", false);
        m_settings.themeMode = j.value("themeMode", 0);
        m_settings.pollIntervalSeconds = j.value("pollIntervalSeconds", 5);
        if (m_settings.pollIntervalSeconds < 2) m_settings.pollIntervalSeconds = 2;
        if (m_settings.pollIntervalSeconds > 60) m_settings.pollIntervalSeconds = 60;
        m_settings.monitoringEnabled = j.value("monitoringEnabled", true);
        m_settings.closeToTray = j.value("closeToTray", false);
        m_settings.skipElevationCheck = j.value("skipElevationCheck", false);

        if (j.contains("rules") && j["rules"].is_array()) {
            m_settings.rules.clear();
            for (const auto& rj : j["rules"]) {
                Rule rule;
                rule.name = JsonUtil::Utf8ToWide(rj.value("name", ""));
                rule.matchType = rj.value("matchType", 0);
                rule.matchPattern = JsonUtil::Utf8ToWide(rj.value("matchPattern", ""));
                rule.priorityClass = rj.value("priorityClass", (int)NORMAL_PRIORITY_CLASS);
                rule.enabled = rj.value("enabled", true);
                rule.lastTriggered = JsonUtil::Utf8ToWide(rj.value("lastTriggered", ""));
                m_settings.rules.push_back(std::move(rule));
            }
        }

        LOG_INFO(L"Settings loaded from %s", m_settingsPath.c_str());
    } catch (const std::exception& e) {
        LOG_ERROR(L"Failed to parse settings: %S", e.what());
    }
}

void SettingsManager::Save() {
    nlohmann::json j;
    j["version"] = 1;
    j["startMinimized"] = m_settings.startMinimized;
    j["showNotifications"] = m_settings.showNotifications;
    j["runAtStartup"] = m_settings.runAtStartup;
    j["themeMode"] = m_settings.themeMode;
    j["pollIntervalSeconds"] = m_settings.pollIntervalSeconds;
    j["monitoringEnabled"] = m_settings.monitoringEnabled;
    j["closeToTray"] = m_settings.closeToTray;
    j["skipElevationCheck"] = m_settings.skipElevationCheck;

    j["rules"] = nlohmann::json::array();
    for (const auto& rule : m_settings.rules) {
        nlohmann::json rj;
        rj["name"] = JsonUtil::WideToUtf8(rule.name);
        rj["matchType"] = rule.matchType;
        rj["matchPattern"] = JsonUtil::WideToUtf8(rule.matchPattern);
        rj["priorityClass"] = (int)rule.priorityClass;
        rj["enabled"] = rule.enabled;
        rj["lastTriggered"] = JsonUtil::WideToUtf8(rule.lastTriggered);
        j["rules"].push_back(std::move(rj));
    }

    // Ensure directory exists
    std::error_code ec;
    std::filesystem::create_directories(m_settingsPath.parent_path(), ec);

    if (JsonUtil::WriteJsonToFile(m_settingsPath, j)) {
        LOG_INFO(L"Settings saved to %s", m_settingsPath.c_str());
    }
}

bool SettingsManager::ExportProfile(const std::filesystem::path& path) {
    // Save current state first
    Save();

    // Copy settings file to export path
    std::error_code ec;
    std::filesystem::copy_file(m_settingsPath, path,
        std::filesystem::copy_options::overwrite_existing, ec);
    if (ec) {
        LOG_ERROR(L"Failed to export profile: %S", ec.message().c_str());
        return false;
    }
    LOG_INFO(L"Profile exported to %s", path.c_str());
    return true;
}

bool SettingsManager::ImportProfile(const std::filesystem::path& path) {
    auto jOpt = JsonUtil::ReadJsonFromFile(path);
    if (!jOpt) {
        LOG_ERROR(L"Failed to read profile from %s", path.c_str());
        return false;
    }

    // Validate it looks like an AppBooster settings file
    const auto& j = *jOpt;
    if (!j.contains("rules") || !j["rules"].is_array()) {
        LOG_ERROR(L"Invalid profile file (missing rules array)");
        return false;
    }

    // Copy to settings location and reload
    std::error_code ec;
    std::filesystem::create_directories(m_settingsPath.parent_path(), ec);
    std::filesystem::copy_file(path, m_settingsPath,
        std::filesystem::copy_options::overwrite_existing, ec);
    if (ec) {
        LOG_ERROR(L"Failed to copy profile: %S", ec.message().c_str());
        return false;
    }

    Load();
    LOG_INFO(L"Profile imported from %s", path.c_str());
    return true;
}

AppSettings& SettingsManager::GetSettings() {
    return m_settings;
}

const AppSettings& SettingsManager::GetSettings() const {
    return m_settings;
}

void SettingsManager::SetRunAtStartup(bool enable) {
    m_settings.runAtStartup = enable;

    HKEY hKey = nullptr;
    LONG result = RegOpenKeyExW(HKEY_CURRENT_USER, STARTUP_REG_KEY, 0, KEY_WRITE, &hKey);
    if (result != ERROR_SUCCESS) {
        LOG_ERROR(L"Failed to open startup registry key: %ld", result);
        return;
    }

    if (enable) {
        wchar_t exePath[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        DWORD size = (DWORD)((wcslen(exePath) + 1) * sizeof(wchar_t));
        result = RegSetValueExW(hKey, STARTUP_REG_VALUE, 0, REG_SZ,
                                (const BYTE*)exePath, size);
        if (result == ERROR_SUCCESS) {
            LOG_INFO(L"Added to Windows startup");
        } else {
            LOG_ERROR(L"Failed to set startup registry value: %ld", result);
        }
    } else {
        result = RegDeleteValueW(hKey, STARTUP_REG_VALUE);
        if (result == ERROR_SUCCESS) {
            LOG_INFO(L"Removed from Windows startup");
        }
    }

    RegCloseKey(hKey);
    Save();
}

bool SettingsManager::GetRunAtStartup() const {
    HKEY hKey = nullptr;
    LONG result = RegOpenKeyExW(HKEY_CURRENT_USER, STARTUP_REG_KEY, 0, KEY_READ, &hKey);
    if (result != ERROR_SUCCESS) return false;

    result = RegQueryValueExW(hKey, STARTUP_REG_VALUE, nullptr, nullptr, nullptr, nullptr);
    RegCloseKey(hKey);
    return result == ERROR_SUCCESS;
}

#include "appbooster/Json.h"
#include "appbooster/Log.h"

#include <fstream>

namespace JsonUtil {

std::string WideToUtf8(const std::wstring& wide) {
    if (wide.empty()) return "";
    int size = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), (int)wide.size(), nullptr, 0, nullptr, nullptr);
    std::string utf8(size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), (int)wide.size(), utf8.data(), size, nullptr, nullptr);
    return utf8;
}

std::wstring Utf8ToWide(const std::string& utf8) {
    if (utf8.empty()) return L"";
    int size = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), (int)utf8.size(), nullptr, 0);
    std::wstring wide(size, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), (int)utf8.size(), wide.data(), size);
    return wide;
}

bool WriteJsonToFile(const std::filesystem::path& path, const nlohmann::json& j) {
    try {
        std::ofstream file(path);
        if (!file.is_open()) {
            LOG_ERROR(L"Failed to open file for writing: %s", path.c_str());
            return false;
        }
        file << j.dump(2);
        return true;
    } catch (const std::exception& e) {
        LOG_ERROR(L"Failed to write JSON: %S", e.what());
        return false;
    }
}

std::optional<nlohmann::json> ReadJsonFromFile(const std::filesystem::path& path) {
    try {
        std::ifstream file(path);
        if (!file.is_open()) {
            LOG_ERROR(L"Failed to open file for reading: %s", path.c_str());
            return std::nullopt;
        }
        return nlohmann::json::parse(file);
    } catch (const std::exception& e) {
        LOG_ERROR(L"Failed to parse JSON: %S", e.what());
        return std::nullopt;
    }
}

} // namespace JsonUtil

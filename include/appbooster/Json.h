#pragma once

#include <nlohmann/json.hpp>
#include <filesystem>
#include <optional>
#include <string>

namespace JsonUtil {
    std::string WideToUtf8(const std::wstring& wide);
    std::wstring Utf8ToWide(const std::string& utf8);
    bool WriteJsonToFile(const std::filesystem::path& path, const nlohmann::json& j);
    std::optional<nlohmann::json> ReadJsonFromFile(const std::filesystem::path& path);
}

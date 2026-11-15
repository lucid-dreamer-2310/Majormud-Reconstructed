#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace wccmmud::runtime
{
    struct SettingDescription
    {
            std::string section, key, type, defaultValue, description, evidence;
            std::int64_t minimum, maximum;
    };

    // One schema owns field types, defaults, ranges, documentation and parsing.
    // Extending it does not require adding a second hand-written parser branch.
    struct RuntimeSettings
    {
#define WCC_SETTING(type, section, key, member, initial, minimum, maximum, description, evidence) type member = initial;
#include "runtime_settings.def"
#undef WCC_SETTING
            static RuntimeSettings load(const std::filesystem::path &path = {});
            static std::vector<SettingDescription> describe();
    };
} // namespace wccmmud::runtime

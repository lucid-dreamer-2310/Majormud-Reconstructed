#include "runtime_settings.hpp"
#include <algorithm>
#include <cctype>
#include <charconv>
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <stdexcept>
#include <type_traits>

namespace wccmmud::runtime
{
    namespace
    {
        std::string trim(std::string s)
        {
            auto space = [](unsigned char c) { return std::isspace(c) != 0; };
            s.erase(s.begin(), std::find_if_not(s.begin(), s.end(), space));
            s.erase(std::find_if_not(s.rbegin(), s.rend(), space).base(), s.end());
            return s;
        }

        std::string lower(std::string s)
        {
            for (auto &c : s)
            {
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            return s;
        }

        template <class T> void assign(T &target, const std::string &text, std::int64_t minimum, std::int64_t maximum)
        {
            if constexpr (std::is_same_v<T, std::string>)
            {
                target = text; // The host's existing single-line/comment syntax applies.
            }
            else
            {
                std::int64_t value = 0;
                if constexpr (std::is_same_v<T, bool>)
                {
                    const auto s = lower(text);
                    if (s == "true" || s == "1")
                    {
                        value = 1;
                    }
                    else if (s == "false" || s == "0")
                    {
                        value = 0;
                    }
                    else
                    {
                        throw std::invalid_argument("expected true or false");
                    }
                }
                else
                {
                    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
                    if (result.ec != std::errc{} || result.ptr != text.data() + text.size())
                    {
                        throw std::invalid_argument("expected an integer");
                    }
                }
                if (value < minimum || value > maximum)
                {
                    throw std::invalid_argument("outside the supported range");
                }
                target = static_cast<T>(value);
            }
        }
    } // namespace

    RuntimeSettings RuntimeSettings::load(const std::filesystem::path &path)
    {
        RuntimeSettings settings;
        if (path.empty())
        {
            return settings;
        }
        std::ifstream file(path);
        if (!file)
        {
            throw std::runtime_error("Cannot open runtime settings: " + path.u8string());
        }
        std::map<std::string, std::function<void(const std::string &)>> setters;
        std::set<std::string> sections;
#define WCC_SETTING(type, section, key, member, initial, minimum, maximum, description, evidence)                      \
    setters[std::string(section) + "." + key] = [&](const std::string &text)                                           \
    { assign(settings.member, text, minimum, maximum); };                                                              \
    sections.insert(section);
#include "runtime_settings.def"
#undef WCC_SETTING
        std::string line, section;
        std::size_t number = 0;
        std::set<std::string> seen;
        while (std::getline(file, line))
        {
            ++number;
            if (number == 1 && line.compare(0, 3, "\xef\xbb\xbf") == 0)
            {
                line.erase(0, 3);
            }
            const auto comment = line.find_first_of("#;");
            if (comment != std::string::npos)
            {
                line.erase(comment);
            }
            line = trim(line);
            if (line.empty())
            {
                continue;
            }
            try
            {
                if (line.front() == '[' && line.back() == ']')
                {
                    section = lower(trim(line.substr(1, line.size() - 2)));
                    if (!sections.count(section))
                    {
                        throw std::invalid_argument("unknown section");
                    }
                    continue;
                }
                const auto equals = line.find('=');
                if (equals == std::string::npos)
                {
                    throw std::invalid_argument("expected key=value");
                }
                const auto key = section + "." + lower(trim(line.substr(0, equals)));
                auto setter = setters.find(key);
                if (setter == setters.end())
                {
                    throw std::invalid_argument("unknown setting: " + key);
                }
                if (!seen.insert(key).second)
                {
                    throw std::invalid_argument("duplicate setting: " + key);
                }
                setter->second(trim(line.substr(equals + 1)));
            }
            catch (const std::exception &error)
            {
                throw std::runtime_error(path.u8string() + ":" + std::to_string(number) + ": " + error.what());
            }
        }
        return settings;
    }

    std::vector<SettingDescription> RuntimeSettings::describe()
    {
        std::vector<SettingDescription> result;
#define WCC_SETTING(type, section, key, member, initial, minimum, maximum, description, evidence)                      \
    result.push_back({section, key, #type, #initial, description, evidence, minimum, maximum});
#include "runtime_settings.def"
#undef WCC_SETTING
        return result;
    }
} // namespace wccmmud::runtime

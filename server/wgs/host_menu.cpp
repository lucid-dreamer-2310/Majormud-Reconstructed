#include "host_menu.hpp"

#include <cctype>
#include <fstream>
#include <iterator>
#include <map>
#include <stdexcept>
#include <variant>

namespace wccmmud::host
{
    namespace
    {
        // A minimal JSON reader: objects, arrays, strings, numbers, booleans and null. Strings are bytes; \u escapes
        // above 0xFF are rejected because screens and labels are CP437 terminal text.
        struct JsonValue;
        using JsonObject = std::map<std::string, JsonValue>;
        using JsonArray = std::vector<JsonValue>;

        struct JsonValue
        {
                std::variant<std::nullptr_t, bool, double, std::string, JsonArray, JsonObject> value;
        };

        class JsonReader
        {
            public:
                explicit JsonReader(const std::string &text) : text_(text)
                {
                }

                JsonValue document()
                {
                    JsonValue result = value();
                    skipSpace();
                    if (at_ != text_.size())
                    {
                        fail("unexpected text after the top-level object");
                    }
                    return result;
                }

            private:
                const std::string &text_;
                std::size_t at_ = 0;

                [[noreturn]] void fail(const std::string &message) const
                {
                    std::size_t line = 1;
                    for (std::size_t i = 0; i < at_ && i < text_.size(); ++i)
                    {
                        if (text_[i] == '\n')
                        {
                            ++line;
                        }
                    }
                    throw std::runtime_error("line " + std::to_string(line) + ": " + message);
                }

                void skipSpace()
                {
                    while (at_ < text_.size() && std::isspace(static_cast<unsigned char>(text_[at_])))
                    {
                        ++at_;
                    }
                }

                bool consume(const char *word)
                {
                    const std::string expected(word);
                    if (text_.compare(at_, expected.size(), expected) == 0)
                    {
                        at_ += expected.size();
                        return true;
                    }
                    return false;
                }

                JsonValue value()
                {
                    skipSpace();
                    if (at_ >= text_.size())
                    {
                        fail("unexpected end of file");
                    }
                    const char c = text_[at_];
                    if (c == '{')
                    {
                        return JsonValue{object()};
                    }
                    if (c == '[')
                    {
                        return JsonValue{array()};
                    }
                    if (c == '"')
                    {
                        return JsonValue{string()};
                    }
                    if (consume("true"))
                    {
                        return JsonValue{true};
                    }
                    if (consume("false"))
                    {
                        return JsonValue{false};
                    }
                    if (consume("null"))
                    {
                        return JsonValue{nullptr};
                    }
                    if (c == '-' || std::isdigit(static_cast<unsigned char>(c)))
                    {
                        const std::size_t start = at_;
                        while (at_ < text_.size() &&
                               (std::isdigit(static_cast<unsigned char>(text_[at_])) || text_[at_] == '-' ||
                                text_[at_] == '+' || text_[at_] == '.' || text_[at_] == 'e' || text_[at_] == 'E'))
                        {
                            ++at_;
                        }
                        return JsonValue{std::stod(text_.substr(start, at_ - start))};
                    }
                    fail(std::string("unexpected character '") + c + "'");
                }

                JsonObject object()
                {
                    JsonObject result;
                    ++at_;
                    skipSpace();
                    if (at_ < text_.size() && text_[at_] == '}')
                    {
                        ++at_;
                        return result;
                    }
                    for (;;)
                    {
                        skipSpace();
                        if (at_ >= text_.size() || text_[at_] != '"')
                        {
                            fail("expected a quoted name");
                        }
                        std::string name = string();
                        skipSpace();
                        if (at_ >= text_.size() || text_[at_] != ':')
                        {
                            fail("expected ':' after \"" + name + "\"");
                        }
                        ++at_;
                        if (result.count(name) != 0)
                        {
                            fail("duplicate name \"" + name + "\"");
                        }
                        result[name] = value();
                        skipSpace();
                        if (at_ < text_.size() && text_[at_] == ',')
                        {
                            ++at_;
                            continue;
                        }
                        if (at_ < text_.size() && text_[at_] == '}')
                        {
                            ++at_;
                            return result;
                        }
                        fail("expected ',' or '}'");
                    }
                }

                JsonArray array()
                {
                    JsonArray result;
                    ++at_;
                    skipSpace();
                    if (at_ < text_.size() && text_[at_] == ']')
                    {
                        ++at_;
                        return result;
                    }
                    for (;;)
                    {
                        result.push_back(value());
                        skipSpace();
                        if (at_ < text_.size() && text_[at_] == ',')
                        {
                            ++at_;
                            continue;
                        }
                        if (at_ < text_.size() && text_[at_] == ']')
                        {
                            ++at_;
                            return result;
                        }
                        fail("expected ',' or ']'");
                    }
                }

                std::string string()
                {
                    std::string result;
                    ++at_;
                    while (at_ < text_.size())
                    {
                        const char c = text_[at_++];
                        if (c == '"')
                        {
                            return result;
                        }
                        if (c != '\\')
                        {
                            result.push_back(c);
                            continue;
                        }
                        if (at_ >= text_.size())
                        {
                            break;
                        }
                        const char escape = text_[at_++];
                        switch (escape)
                        {
                        case '"':
                        case '\\':
                        case '/':
                            result.push_back(escape);
                            break;
                        case 'b':
                            result.push_back('\b');
                            break;
                        case 'f':
                            result.push_back('\f');
                            break;
                        case 'n':
                            result.push_back('\n');
                            break;
                        case 'r':
                            result.push_back('\r');
                            break;
                        case 't':
                            result.push_back('\t');
                            break;
                        case 'u':
                        {
                            if (at_ + 4 > text_.size())
                            {
                                fail("short \\u escape");
                            }
                            const unsigned long code = std::stoul(text_.substr(at_, 4), nullptr, 16);
                            at_ += 4;
                            if (code > 0xff)
                            {
                                fail("\\u escapes above \\u00ff are not CP437 bytes");
                            }
                            result.push_back(static_cast<char>(code));
                            break;
                        }
                        default:
                            fail(std::string("unknown escape \\") + escape);
                        }
                    }
                    fail("unterminated string");
                }
        };

        std::string lowerAscii(std::string text)
        {
            for (char &c : text)
            {
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            return text;
        }

        std::string trim(const std::string &text)
        {
            const auto first = text.find_first_not_of(" \t");
            if (first == std::string::npos)
            {
                return {};
            }
            const auto last = text.find_last_not_of(" \t");
            return text.substr(first, last - first + 1);
        }

        const std::string *optionalString(const JsonObject &object, const char *name, const std::string &where)
        {
            const auto found = object.find(name);
            if (found == object.end())
            {
                return nullptr;
            }
            const auto *text = std::get_if<std::string>(&found->second.value);
            if (!text)
            {
                throw std::runtime_error(where + ": \"" + name + "\" must be a string");
            }
            return text;
        }

        void rejectUnknown(const JsonObject &object, std::initializer_list<const char *> known,
                           const std::string &where)
        {
            for (const auto &[name, value] : object)
            {
                bool listed = false;
                for (const char *k : known)
                {
                    listed = listed || name == k;
                }
                if (!listed)
                {
                    throw std::runtime_error(where + ": unknown name \"" + name + "\"");
                }
            }
        }

        std::unique_ptr<MenuNode> buildMenu(const JsonValue &value, const std::filesystem::path &directory,
                                            const std::string &where, int depth)
        {
            if (depth > 16)
            {
                throw std::runtime_error(where + ": menus nest more than 16 deep");
            }
            const auto *object = std::get_if<JsonObject>(&value.value);
            if (!object)
            {
                throw std::runtime_error(where + ": a menu must be an object");
            }
            rejectUnknown(*object, {"title", "screen", "prompt", "items"}, where);
            auto menu = std::make_unique<MenuNode>();
            if (const auto *title = optionalString(*object, "title", where))
            {
                menu->title = *title;
            }
            if (const auto *screen = optionalString(*object, "screen", where))
            {
                menu->screen = loadScreenFile(directory / std::filesystem::u8path(*screen));
            }
            if (const auto *prompt = optionalString(*object, "prompt", where))
            {
                menu->prompt = *prompt;
            }
            const auto items = object->find("items");
            const auto *array = items == object->end() ? nullptr : std::get_if<JsonArray>(&items->second.value);
            if (!array || array->empty())
            {
                throw std::runtime_error(where + ": \"items\" must be a non-empty array");
            }
            for (std::size_t index = 0; index < array->size(); ++index)
            {
                const std::string itemWhere = where + ".items[" + std::to_string(index) + "]";
                const auto *itemObject = std::get_if<JsonObject>(&(*array)[index].value);
                if (!itemObject)
                {
                    throw std::runtime_error(itemWhere + ": an item must be an object");
                }
                rejectUnknown(*itemObject, {"key", "label", "action", "message", "menu"}, itemWhere);
                MenuItem item;
                const auto *key = optionalString(*itemObject, "key", itemWhere);
                if (!key || trim(*key).empty())
                {
                    throw std::runtime_error(itemWhere + ": \"key\" is required");
                }
                item.key = trim(*key);
                for (const auto &other : menu->items)
                {
                    if (lowerAscii(other.key) == lowerAscii(item.key))
                    {
                        throw std::runtime_error(itemWhere + ": key \"" + item.key + "\" is used twice");
                    }
                }
                if (const auto *label = optionalString(*itemObject, "label", itemWhere))
                {
                    item.label = *label;
                }
                if (const auto *message = optionalString(*itemObject, "message", itemWhere))
                {
                    item.message = *message;
                }
                const auto *action = optionalString(*itemObject, "action", itemWhere);
                const auto submenu = itemObject->find("menu");
                const std::string actionName =
                    action ? lowerAscii(*action) : (submenu != itemObject->end() ? "menu" : "");
                if (actionName == "majormud")
                {
                    item.action = MenuItem::Action::majormud;
                }
                else if (actionName == "exit")
                {
                    item.action = MenuItem::Action::exit;
                }
                else if (actionName == "back")
                {
                    if (depth == 0)
                    {
                        throw std::runtime_error(itemWhere + ": \"back\" is only valid in a submenu");
                    }
                    item.action = MenuItem::Action::back;
                }
                else if (actionName == "menu")
                {
                    if (submenu == itemObject->end())
                    {
                        throw std::runtime_error(itemWhere + ": action \"menu\" needs a \"menu\" object");
                    }
                    item.action = MenuItem::Action::submenu;
                    item.submenu = buildMenu(submenu->second, directory, itemWhere + ".menu", depth + 1);
                }
                else
                {
                    throw std::runtime_error(itemWhere + ": \"action\" must be majormud, exit, menu or back");
                }
                if (item.action != MenuItem::Action::submenu && submenu != itemObject->end())
                {
                    throw std::runtime_error(itemWhere + ": \"menu\" is only valid with action \"menu\"");
                }
                menu->items.push_back(std::move(item));
            }
            return menu;
        }

        const JsonObject *optionalObject(const JsonObject &object, const char *name, const std::string &where)
        {
            const auto found = object.find(name);
            if (found == object.end())
            {
                return nullptr;
            }
            const auto *child = std::get_if<JsonObject>(&found->second.value);
            if (!child)
            {
                throw std::runtime_error(where + ": \"" + name + "\" must be an object");
            }
            return child;
        }

        void readCount(const JsonObject &object, const char *name, const std::string &where, std::size_t minimum,
                       std::size_t maximum, std::size_t &target)
        {
            const auto found = object.find(name);
            if (found == object.end())
            {
                return;
            }
            const auto *number = std::get_if<double>(&found->second.value);
            if (!number || *number != static_cast<double>(static_cast<long long>(*number)) ||
                *number < static_cast<double>(minimum) || *number > static_cast<double>(maximum))
            {
                throw std::runtime_error(where + ": \"" + name + "\" must be a whole number from " +
                                         std::to_string(minimum) + " to " + std::to_string(maximum));
            }
            target = static_cast<std::size_t>(*number);
        }

        void readFlag(const JsonObject &object, const char *name, const std::string &where, bool &target)
        {
            const auto found = object.find(name);
            if (found == object.end())
            {
                return;
            }
            const auto *flag = std::get_if<bool>(&found->second.value);
            if (!flag)
            {
                throw std::runtime_error(where + ": \"" + name + "\" must be true or false");
            }
            target = *flag;
        }

        void readUsernameRules(const JsonObject &username, ServerConfig &config)
        {
            const std::string where = "server.username";
            rejectUnknown(
                username,
                {"min_length", "max_length", "digits", "punctuation", "letters", "extra", "first_must_be_letter"},
                where);
            readCount(username, "min_length", where, 3, kMaximumUsernameLength, config.usernameMinimum);
            readCount(username, "max_length", where, 3, kMaximumUsernameLength, config.usernameMaximum);
            readFlag(username, "digits", where, config.usernameDigits);
            readFlag(username, "punctuation", where, config.usernamePunctuation);
            // v0.4.0 settings: Worldgroup has no equivalent, so they are accepted and ignored.
            for (const char *old : {"letters", "extra", "first_must_be_letter"})
            {
                if (username.find(old) != username.end())
                {
                    config.ignored.push_back(where + "." + old);
                }
            }
        }

        GenderOption readGender(const JsonValue &value, const std::string &where)
        {
            const auto *object = std::get_if<JsonObject>(&value.value);
            if (!object)
            {
                throw std::runtime_error(where + ": a gender must be an object");
            }
            rejectUnknown(*object, {"key", "label", "game_sex"}, where);
            GenderOption option;
            const auto *key = optionalString(*object, "key", where);
            const auto *label = optionalString(*object, "label", where);
            if (!key || trim(*key).empty() || !label || trim(*label).empty())
            {
                throw std::runtime_error(where + ": \"key\" and \"label\" are required");
            }
            option.key = trim(*key);
            option.label = trim(*label);
            const auto *sex = optionalString(*object, "game_sex", where);
            const std::string sexName = sex ? lowerAscii(*sex) : "ask";
            if (sexName == "m")
            {
                option.gameSex = 'M';
            }
            else if (sexName == "f")
            {
                option.gameSex = 'F';
            }
            else if (sexName != "ask")
            {
                throw std::runtime_error(where + ": \"game_sex\" must be M, F or ask");
            }
            return option;
        }

        ServerConfig buildServerConfig(const JsonValue &document)
        {
            const auto *root = std::get_if<JsonObject>(&document.value);
            if (!root)
            {
                throw std::runtime_error("the server configuration must be an object");
            }
            rejectUnknown(*root, {"name", "username", "password", "max_login_attempts", "ask_gender", "genders"},
                          "server");
            ServerConfig config;
            const auto *name = optionalString(*root, "name", "server");
            if (!name || trim(*name).empty())
            {
                throw std::runtime_error("server: \"name\" is required");
            }
            config.name = trim(*name);
            if (const auto *username = optionalObject(*root, "username", "server"))
            {
                readUsernameRules(*username, config);
            }
            if (config.usernameMinimum > config.usernameMaximum)
            {
                throw std::runtime_error("server.username: \"min_length\" is greater than \"max_length\"");
            }
            if (const auto *password = optionalObject(*root, "password", "server"))
            {
                rejectUnknown(*password, {"min_length", "max_length", "allow_easy"}, "server.password");
                readCount(*password, "min_length", "server.password", 1, 64, config.passwordMinimum);
                readCount(*password, "max_length", "server.password", 1, 64, config.passwordMaximum);
                readFlag(*password, "allow_easy", "server.password", config.passwordAllowEasy);
            }
            if (config.passwordMinimum > config.passwordMaximum)
            {
                throw std::runtime_error("server.password: \"min_length\" is greater than \"max_length\"");
            }
            auto attempts = static_cast<std::size_t>(config.maximumLoginAttempts);
            readCount(*root, "max_login_attempts", "server", 1, 20, attempts);
            config.maximumLoginAttempts = static_cast<int>(attempts);
            readFlag(*root, "ask_gender", "server", config.askGender);
            const auto genders = root->find("genders");
            if (genders == root->end())
            {
                config.genders = {{"M", "Male", 'M'}, {"F", "Female", 'F'}, {"O", "Other", 0}};
                return config;
            }
            const auto *array = std::get_if<JsonArray>(&genders->second.value);
            if (!array || array->empty())
            {
                throw std::runtime_error("server: \"genders\" must be a non-empty array");
            }
            for (std::size_t index = 0; index < array->size(); ++index)
            {
                const std::string where = "server.genders[" + std::to_string(index) + "]";
                auto option = readGender((*array)[index], where);
                for (const auto &other : config.genders)
                {
                    if (lowerAscii(other.key) == lowerAscii(option.key))
                    {
                        throw std::runtime_error(where + ": key \"" + option.key + "\" is used twice");
                    }
                }
                config.genders.push_back(std::move(option));
            }
            return config;
        }
    } // namespace

    std::string loadScreenFile(const std::filesystem::path &path)
    {
        std::ifstream file(path, std::ios::binary);
        if (!file)
        {
            throw std::runtime_error("cannot open screen file " + path.u8string());
        }
        std::string bytes{std::istreambuf_iterator<char>(file), {}};
        const auto sauce = bytes.find('\x1a');
        if (sauce != std::string::npos)
        {
            bytes.erase(sauce);
        }
        std::string result;
        result.reserve(bytes.size() + bytes.size() / 32);
        for (std::size_t i = 0; i < bytes.size(); ++i)
        {
            if (bytes[i] == '\n' && (i == 0 || bytes[i - 1] != '\r'))
            {
                result.push_back('\r');
            }
            result.push_back(bytes[i]);
        }
        return result;
    }

    std::unique_ptr<MenuNode> loadMenuFile(const std::filesystem::path &path)
    {
        std::ifstream file(path, std::ios::binary);
        if (!file)
        {
            throw std::runtime_error("cannot open menu file " + path.u8string());
        }
        std::string text{std::istreambuf_iterator<char>(file), {}};
        if (text.compare(0, 3, "\xef\xbb\xbf") == 0)
        {
            text.erase(0, 3);
        }
        try
        {
            const JsonValue document = JsonReader(text).document();
            auto menu = buildMenu(document, path.parent_path(), "menu", 0);
            bool reachesGame = false;
            for (const auto &item : menu->items)
            {
                reachesGame = reachesGame || item.action == MenuItem::Action::majormud;
            }
            if (!reachesGame)
            {
                throw std::runtime_error("the top menu needs an item with action \"majormud\"");
            }
            return menu;
        }
        catch (const std::exception &error)
        {
            throw std::runtime_error(path.u8string() + ": " + error.what());
        }
    }

    std::string renderMenu(const MenuNode &menu)
    {
        std::string text = "\r\n";
        if (!menu.screen.empty())
        {
            text += menu.screen;
        }
        else
        {
            if (!menu.title.empty())
            {
                text += menu.title + "\r\n\r\n";
            }
            for (const auto &item : menu.items)
            {
                text += "[" + item.key + "] . " + item.label + "\r\n";
            }
            text += "\r\n";
        }
        text += menu.prompt.empty() ? std::string("Make your selection: ") : menu.prompt;
        return text;
    }

    const MenuItem *findMenuItem(const MenuNode &menu, const std::string &line)
    {
        const std::string choice = lowerAscii(trim(line));
        if (choice.empty())
        {
            return nullptr;
        }
        for (const auto &item : menu.items)
        {
            if (lowerAscii(item.key) == choice)
            {
                return &item;
            }
        }
        return nullptr;
    }

    ServerConfig loadServerConfig(const std::filesystem::path &path)
    {
        std::ifstream file(path, std::ios::binary);
        if (!file)
        {
            throw std::runtime_error("cannot open server configuration " + path.u8string());
        }
        std::string text{std::istreambuf_iterator<char>(file), {}};
        if (text.compare(0, 3, "\xef\xbb\xbf") == 0)
        {
            text.erase(0, 3);
        }
        try
        {
            return buildServerConfig(JsonReader(text).document());
        }
        catch (const std::exception &error)
        {
            throw std::runtime_error(path.u8string() + ": " + error.what());
        }
    }
} // namespace wccmmud::host

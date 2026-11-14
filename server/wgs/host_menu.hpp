#pragma once

// Host branding for the standalone WGS host: an optional splash screen sent on connect and an optional menu tree
// read from JSON. The menu stands where Worldgroup's own top-level menu stood; selecting the MajorMUD item connects
// the game module. Neither file is part of the original game.

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace wccmmud::host
{
struct MenuNode;

struct MenuItem
{
        enum class Action
        {
            majormud,
            exit,
            submenu,
            back,
        };

        std::string key;
        std::string label;
        Action action = Action::exit;
        // Text sent before the action runs (for example a goodbye line on exit).
        std::string message;
        std::unique_ptr<MenuNode> submenu;
};

struct MenuNode
{
        std::string title;
        // Optional ANSI screen shown in place of the generated title and item list.
        std::string screen;
        std::string prompt;
        std::vector<MenuItem> items;
};

// Reads a splash or menu screen file: bare LF becomes CRLF and a SAUCE record (from the first 0x1A) is dropped.
std::string loadScreenFile(const std::filesystem::path &path);

// Parses the menu JSON. Screen paths inside it resolve against the menu file's directory. Throws
// std::runtime_error naming the file and the problem.
std::unique_ptr<MenuNode> loadMenuFile(const std::filesystem::path &path);

// The menu's screen, or its title and items, followed by its prompt.
std::string renderMenu(const MenuNode &menu);

// The item whose key equals the trimmed line, ignoring ASCII case, or nullptr.
const MenuItem *findMenuItem(const MenuNode &menu, const std::string &line);

struct GenderOption
{
        std::string key;
        std::string label;
        // The sex the game records for the account: 'M', 'F', or 0 to ask during character creation.
        char gameSex = 0;
};

// server.json: the board's name and its account rules. Like Worldgroup, the host owns accounts; the game module
// receives an authenticated account.
struct ServerConfig
{
        std::string name;
        std::size_t usernameMinimum = 3;
        std::size_t usernameMaximum = 20;
        bool usernameLetters = true;
        bool usernameDigits = true;
        std::string usernameExtra = " -'.";
        bool usernameFirstLetter = true;
        std::size_t passwordMinimum = 4;
        std::size_t passwordMaximum = 20;
        int maximumLoginAttempts = 3;
        std::vector<GenderOption> genders;
};

// The longest User-ID the game module keeps (its account key is the first 29 bytes).
constexpr std::size_t kMaximumUsernameLength = 29;

// Parses server.json. Throws std::runtime_error naming the file and the problem.
ServerConfig loadServerConfig(const std::filesystem::path &path);
} // namespace wccmmud::host

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <csignal>
#include <dlfcn.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

using SOCKET = int;
constexpr SOCKET INVALID_SOCKET = -1;
constexpr int SOCKET_ERROR = -1;
constexpr int WSAEWOULDBLOCK = EWOULDBLOCK;

int WSAGetLastError()
{
    return errno;
}

int closesocket(SOCKET socket)
{
    return close(socket);
}
#endif

#include "wccmmud_api.h"
#include "terminal_control.hpp"
#include "mail_capture.hpp"
#include "host_menu.hpp"
#include "host_accounts.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <charconv>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace
{

std::atomic<bool> gRunning{true};

#ifdef _WIN32
BOOL WINAPI consoleHandler(DWORD event)
{
    if (event == CTRL_C_EVENT || event == CTRL_BREAK_EVENT || event == CTRL_CLOSE_EVENT)
    {
        gRunning = false;
        return TRUE;
    }
    return FALSE;
}
#else
void signalHandler(int)
{
    gRunning = false;
}
#endif

struct Options
{
        std::filesystem::path dll;
        std::filesystem::path datDirectory;
        std::string bindAddress = "127.0.0.1";
        std::uint16_t port = 2323;
        std::uint32_t seed = 0x4d4d5544u;
        // Zero leaves the DLL's DAT-backed energy interval in control. A supplied
        // --combat-tick-ms is an explicit test-clock override.
        std::uint32_t combatTickMilliseconds = 0;
        bool once = false;
        bool testCommands = false;
        std::filesystem::path mailDirectory;
        std::string serverNumber = "STANDALONE";
        std::string mailCopy;
        bool hasMailCopy = false;
        // Host branding: a splash screen sent on connect and a menu tree that stands before the game.
        std::filesystem::path splash;
        std::filesystem::path menu;
        // gameplay.ini for the module (sets WCCMMUD_WORLD_SETTINGS).
        std::filesystem::path settings;
        // server.json: board name and host accounts. With it, callers log in to the host as on Worldgroup.
        std::filesystem::path server;
};

struct Api
{
#ifdef _WIN32
        HMODULE module = nullptr;
#else
        void *module = nullptr;
#endif
        wccmmud_abi_version_fn abiVersion = nullptr;
        wccmmud_initialize_fn initialize = nullptr;
        wccmmud_shutdown_fn shutdown = nullptr;
        wccmmud_last_error_fn lastError = nullptr;
        wccmmud_data_stats_fn dataStats = nullptr;
        wccmmud_connect_fn connect = nullptr;
        wccmmud_disconnect_fn disconnect = nullptr;
        wccmmud_submit_line_fn submitLine = nullptr;
        wccmmud_submit_bytes_fn submitBytes = nullptr;
        wccmmud_update_fn update = nullptr;
        wccmmud_read_output_fn readOutput = nullptr;
        wccmmud_session_state_fn sessionState = nullptr;
        wccmmud_input_mode_fn inputMode = nullptr;
        wccmmud_set_terminal_control_handler_fn setTerminalControlHandler = nullptr;
        wccmmud_set_mail_service_fn setMailService = nullptr;
        wccmmud_connect_account_fn connectAccount = nullptr;

        template <typename T> T symbol(const char *name)
        {
#ifdef _WIN32
            const auto address = GetProcAddress(module, name);
#else
            const auto address = dlsym(module, name);
#endif
            if (!address)
            {
                throw std::runtime_error(std::string("missing DLL entry point: ") + name);
            }
            return reinterpret_cast<T>(address);
        }

        void load(const std::filesystem::path &path)
        {
#ifdef _WIN32
            module = LoadLibraryW(path.c_str());
            if (!module)
            {
                throw std::runtime_error("LoadLibraryW failed for " + path.string() + " (error " +
                                         std::to_string(GetLastError()) + ")");
            }
#else
            module = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
            if (!module)
            {
                throw std::runtime_error("dlopen failed for " + path.string() + ": " + dlerror());
            }
#endif
            abiVersion = symbol<wccmmud_abi_version_fn>("wccmmud_abi_version");
            initialize = symbol<wccmmud_initialize_fn>("wccmmud_initialize");
            shutdown = symbol<wccmmud_shutdown_fn>("wccmmud_shutdown");
            lastError = symbol<wccmmud_last_error_fn>("wccmmud_last_error");
            dataStats = symbol<wccmmud_data_stats_fn>("wccmmud_data_stats");
            connect = symbol<wccmmud_connect_fn>("wccmmud_connect");
            disconnect = symbol<wccmmud_disconnect_fn>("wccmmud_disconnect");
            submitLine = symbol<wccmmud_submit_line_fn>("wccmmud_submit_line");
            submitBytes = symbol<wccmmud_submit_bytes_fn>("wccmmud_submit_bytes");
            update = symbol<wccmmud_update_fn>("wccmmud_update");
            readOutput = symbol<wccmmud_read_output_fn>("wccmmud_read_output");
            sessionState = symbol<wccmmud_session_state_fn>("wccmmud_session_state");
            inputMode = symbol<wccmmud_input_mode_fn>("wccmmud_input_mode");
            setTerminalControlHandler =
                symbol<wccmmud_set_terminal_control_handler_fn>("wccmmud_set_terminal_control_handler");
            // Optional additive service: older v1 DLLs retain their explicit gap.
#ifdef _WIN32
            setMailService =
                reinterpret_cast<wccmmud_set_mail_service_fn>(GetProcAddress(module, "wccmmud_set_mail_service"));
#else
            setMailService = reinterpret_cast<wccmmud_set_mail_service_fn>(dlsym(module, "wccmmud_set_mail_service"));
#endif
#ifdef _WIN32
            connectAccount =
                reinterpret_cast<wccmmud_connect_account_fn>(GetProcAddress(module, "wccmmud_connect_account"));
#else
            connectAccount = reinterpret_cast<wccmmud_connect_account_fn>(dlsym(module, "wccmmud_connect_account"));
#endif
        }

        ~Api()
        {
            if (module)
            {
#ifdef _WIN32
                FreeLibrary(module);
#else
                dlclose(module);
#endif
            }
        }
};

struct Client : wccmmud::host::TerminalBuffers
{
        enum class TelnetState : std::uint8_t
        {
            data,
            command,
            option,
            subnegotiation,
            subnegotiationCommand,
        };

        SOCKET socket = INVALID_SOCKET;
        // Zero while the caller is in the host menu; the game module session otherwise.
        std::uint32_t sessionId = 0;
        TelnetState telnetState = TelnetState::data;
        // Host-menu position (top menu first) and lines entered there, handled by the main loop.
        std::vector<const wccmmud::host::MenuNode *> menuStack;
        std::vector<std::string> menuLines;
        bool closeAfterFlush = false;

        // Host login (with --server). None once the caller has logged in, or when there is no host login.
        enum class LoginStep : std::uint8_t
        {
            none,
            userId,
            password,
            newUserId,
            newPassword,
            gender,
        };
        LoginStep loginStep = LoginStep::none;
        // Typed input is not echoed (password prompts).
        bool hideInput = false;
        int failedLogins = 0;
        std::string typedUserId;
        std::string newPassword;
        // The authenticated account, handed to the game module.
        std::string account;
        char accountSex = 0;
};

// The callback changes queues only; status dispatch must wait for the native
// call to finish (and in this path for btucli to clear the interrupted line).
int WCCMMUD_CALL controlTerminal(void *context, std::uint32_t sessionId, std::uint32_t operation, std::int32_t value)
{
    auto &clients = *static_cast<std::unordered_map<SOCKET, Client> *>(context);
    for (auto &[socket, client] : clients)
    {
        if (client.sessionId == sessionId)
        {
            return wccmmud::host::applyTerminalControl(client, operation, value) ? 1 : 0;
        }
    }
    return 0;
}

struct TerminalRegistration
{
        Api &api;
        TerminalRegistration(Api &api, std::unordered_map<SOCKET, Client> &clients) : api(api)
        {
            if (!api.setTerminalControlHandler(controlTerminal, &clients))
            {
                throw std::runtime_error(api.lastError());
            }
        }
        ~TerminalRegistration()
        {
            api.setTerminalControlHandler(nullptr, nullptr);
        }
};

struct MailRegistration
{
        Api &api;
        wccmmud::host::MailCapture capture;
        static std::int32_t WCCMMUD_CALL send(void *context, std::uint8_t *header, std::uint32_t size, const char *body,
                                              const char *attachment)
        {
            return static_cast<wccmmud::host::MailCapture *>(context)->send(header, size, body, attachment);
        }
        MailRegistration(Api &api, const Options &options) : api(api), capture(options.mailDirectory)
        {
            if (!api.setMailService)
            {
                std::cerr << "DLL has no mail service registration entry point\n";
                return;
            }
            WccmmudMailService service{};
            service.structure_size = sizeof(service);
            service.send = send;
            service.context = &capture;
            service.server_number = options.serverNumber.c_str();
            service.copy_recipient = options.hasMailCopy ? options.mailCopy.c_str() : nullptr;
            if (!api.setMailService(&service))
            {
                throw std::runtime_error(api.lastError());
            }
            std::cout << "Mail: local capture only at " << options.mailDirectory.string()
                      << "; server identity=" << options.serverNumber << "; no external delivery\n";
        }
        ~MailRegistration()
        {
            if (api.setMailService)
            {
                api.setMailService(nullptr);
            }
        }
};

Options parseOptions(int argc, char **argv)
{
    Options options{};
    const auto executable = std::filesystem::absolute(argv[0]);
#ifdef _WIN32
    options.dll = executable.parent_path() / "wccmmud.dll";
#else
    options.dll = executable.parent_path() / "wccmmud.so";
#endif
    for (int index = 1; index < argc; ++index)
    {
        const std::string argument = argv[index];
        const auto next = [&](const char *name) -> std::string
        {
            if (index + 1 >= argc)
            {
                throw std::runtime_error(std::string("missing value for ") + name);
            }
            return argv[++index];
        };
        if (argument == "--dll")
        {
            options.dll = next("--dll");
        }
        else if (argument == "--dat-dir")
        {
            options.datDirectory = next("--dat-dir");
        }
        else if (argument == "--bind")
        {
            options.bindAddress = next("--bind");
        }
        else if (argument == "--mail-dir")
        {
            options.mailDirectory = next("--mail-dir");
        }
        else if (argument == "--server-id")
        {
            options.serverNumber = next("--server-id");
        }
        else if (argument == "--mail-copy")
        {
            options.mailCopy = next("--mail-copy");
            options.hasMailCopy = true;
        }
        else if (argument == "--port")
        {
            const auto value = std::stoul(next("--port"));
            if (value > 65535)
            {
                throw std::runtime_error("port is outside 0..65535");
            }
            options.port = static_cast<std::uint16_t>(value);
        }
        else if (argument == "--seed")
        {
            options.seed = static_cast<std::uint32_t>(std::stoul(next("--seed")));
        }
        else if (argument == "--combat-tick-ms")
        {
            options.combatTickMilliseconds = static_cast<std::uint32_t>(std::stoul(next("--combat-tick-ms")));
        }
        else if (argument == "--splash")
        {
            options.splash = next("--splash");
        }
        else if (argument == "--menu")
        {
            options.menu = next("--menu");
        }
        else if (argument == "--settings")
        {
            options.settings = next("--settings");
        }
        else if (argument == "--server")
        {
            options.server = next("--server");
        }
        else if (argument == "--once")
        {
            options.once = true;
        }
        else if (argument == "--test-commands")
        {
            options.testCommands = true;
        }
        else if (argument == "--help" || argument == "-h")
        {
            std::cout << "wgserver --dat-dir <SQLite directory> [--dll <game module>]\n"
                         "         [--bind 127.0.0.1] [--port 2323] [--once]\n"
                         "         [--test-commands] (loopback only)\n"
                         "         [--mail-dir <local capture directory>] [--server-id STANDALONE]\n"
                         "         [--mail-copy <recipient>] (captured locally, no external mail)\n"
                         "         [--settings <gameplay.ini>]\n"
                         "         [--splash <screen.ans>] [--menu <menu.json>] (host branding)\n"
                         "         [--server <server.json>] (board name and host accounts)\n";
            std::exit(0);
        }
        else
        {
            throw std::runtime_error("unknown argument: " + argument);
        }
    }
    if (options.datDirectory.empty())
    {
        throw std::runtime_error("--dat-dir is required");
    }
    if (options.testCommands && options.bindAddress != "127.0.0.1")
    {
        throw std::runtime_error("--test-commands requires --bind 127.0.0.1");
    }
    if (options.mailDirectory.empty())
    {
        const auto *state = std::getenv("WCCMMUD_PLAYER_STATE_DIR");
        options.mailDirectory =
            (state && *state ? std::filesystem::u8path(state) : std::filesystem::current_path() / "state") / "mail";
    }
    options.mailDirectory = std::filesystem::absolute(options.mailDirectory);
    options.dll = std::filesystem::absolute(options.dll);
    options.datDirectory = std::filesystem::absolute(options.datDirectory);
    if (!options.settings.empty())
    {
        options.settings = std::filesystem::absolute(options.settings);
    }
    return options;
}

void setNonBlocking(SOCKET socket)
{
#ifdef _WIN32
    u_long enabled = 1;
    if (ioctlsocket(socket, FIONBIO, &enabled) == SOCKET_ERROR)
    {
        throw std::runtime_error("ioctlsocket(FIONBIO) failed");
    }
#else
    const auto flags = fcntl(socket, F_GETFL, 0);
    if (flags < 0 || fcntl(socket, F_SETFL, flags | O_NONBLOCK) < 0)
    {
        throw std::runtime_error("fcntl(O_NONBLOCK) failed");
    }
#endif
}

constexpr std::size_t kMaximumPendingOutput = 1024 * 1024;

bool drainOutput(Api &api, Client &client)
{
    if (client.pendingOffset != 0)
    {
        client.pendingOutput.erase(0, client.pendingOffset);
        client.pendingOffset = 0;
    }
    std::array<char, 4096> buffer{};
    for (;;)
    {
        const auto count = api.readOutput(client.sessionId, buffer.data(), buffer.size());
        if (count == 0)
        {
            return true;
        }
        std::string telnetOutput;
        telnetOutput.reserve(count);
        for (std::size_t index = 0; index < count; ++index)
        {
            telnetOutput.push_back(buffer[index]);
            if (static_cast<std::uint8_t>(buffer[index]) == 255)
            {
                telnetOutput.push_back(buffer[index]); // IAC data byte.
            }
        }
        if (telnetOutput.size() > kMaximumPendingOutput - client.pendingOutput.size())
        {
            return false;
        }
        client.pendingOutput += telnetOutput;
        if (count < buffer.size())
        {
            return true;
        }
    }
}

bool flushOutput(Client &client)
{
    while (client.pendingOffset < client.pendingOutput.size())
    {
        const auto remaining = client.pendingOutput.size() - client.pendingOffset;
        const auto chunk = static_cast<int>(
            std::min<std::size_t>(remaining, static_cast<std::size_t>(std::numeric_limits<int>::max())));
#ifdef _WIN32
        const auto sent = send(client.socket, client.pendingOutput.data() + client.pendingOffset, chunk, 0);
#else
        const auto sent = send(client.socket, client.pendingOutput.data() + client.pendingOffset, chunk, MSG_NOSIGNAL);
#endif
        if (sent == SOCKET_ERROR)
        {
            if (WSAGetLastError() == WSAEWOULDBLOCK)
            {
                return true;
            }
            return false;
        }
        if (sent == 0)
        {
            return false;
        }
        client.pendingOffset += static_cast<std::size_t>(sent);
    }
    client.pendingOutput.clear();
    client.pendingOffset = 0;
    return true;
}

void submitCurrentLine(Api &api, Client &client)
{
    if (client.sessionId == 0)
    {
        // Host lines run after the whole receive is read. A password typed ahead in the same receive as its User-ID
        // must not be echoed meanwhile, so hide input as soon as the User-ID line ends.
        if ((client.loginStep == Client::LoginStep::userId || client.loginStep == Client::LoginStep::newUserId) &&
            client.menuLines.empty() && client.line.find_first_not_of(" \t") != std::string::npos)
        {
            const auto first = client.line.find_first_not_of(" \t");
            const auto last = client.line.find_last_not_of(" \t");
            std::string typed = client.line.substr(first, last - first + 1);
            for (char &c : typed)
            {
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            client.hideInput = client.loginStep == Client::LoginStep::newUserId || typed != "new";
        }
        client.menuLines.push_back(client.line);
    }
    else
    {
        api.submitLine(client.sessionId, client.line.c_str());
    }
    client.line.clear();
    client.lineCursor = 0;
}

void eraseInputLeft(Client &client)
{
    if (client.line.empty())
    {
        return;
    }
    client.line.pop_back();
    client.lineCursor = client.line.size();
}

void dispatchTerminalStatuses(Api &api, Client &client)
{
    while (!client.pendingStatuses.empty())
    {
        // applyTerminalControl currently accepts only CRSTG (3).
        client.pendingStatuses.pop_front();
        submitCurrentLine(api, client);
    }
}

// The game's input mode, or the host's own while the caller is outside the game (1 hides a password).
int inputModeFor(Api &api, const Client &client)
{
    if (client.sessionId == 0)
    {
        return client.hideInput ? 1 : 0;
    }
    return api.inputMode(client.sessionId);
}

void consumeInput(Api &api, Client &client, const char *bytes, int count)
{
    // Raw-mode bytes (the character editor and fullscreen character input) go to the game as one run per recv, as
    // WGSERVER hands a channel's received characters to its input handler before the echo buffer drains.
    std::string raw;
    const auto submitRaw = [&]
    {
        if (!raw.empty())
        {
            // A CR that closed the editor may be followed by its LF in the next receive: do not submit that LF
            // as an empty line.
            client.previousWasCarriageReturn = raw.back() == '\r';
            api.submitBytes(client.sessionId, reinterpret_cast<const std::uint8_t *>(raw.data()),
                            static_cast<std::uint32_t>(raw.size()));
            raw.clear();
        }
    };
    for (int index = 0; index < count; ++index)
    {
        const auto byte = static_cast<std::uint8_t>(bytes[index]);
        // Telnet command state persists across recv boundaries. SB payloads
        // can contain escaped IAC bytes and must not enter the command line.
        if (client.telnetState == Client::TelnetState::option)
        {
            client.telnetState = Client::TelnetState::data;
            continue;
        }
        if (client.telnetState == Client::TelnetState::subnegotiation)
        {
            if (byte == 255)
            {
                client.telnetState = Client::TelnetState::subnegotiationCommand;
            }
            continue;
        }
        if (client.telnetState == Client::TelnetState::subnegotiationCommand)
        {
            client.telnetState = byte == 240 ? Client::TelnetState::data : Client::TelnetState::subnegotiation;
            continue;
        }
        if (client.telnetState == Client::TelnetState::command)
        {
            client.telnetState = Client::TelnetState::data;
            if (byte == 255)
            {
                if (inputModeFor(api, client) == 4)
                {
                    raw.push_back(static_cast<char>(byte));
                }
                else if (client.line.size() < 1024)
                {
                    client.line.insert(client.lineCursor, 1, static_cast<char>(byte));
                    ++client.lineCursor;
                }
            }
            else if (byte >= 251 && byte <= 254)
            {
                client.telnetState = Client::TelnetState::option;
            }
            else if (byte == 250)
            {
                client.telnetState = Client::TelnetState::subnegotiation;
            }
            else if (byte == 247)
            { // EC: erase one input character.
                eraseInputLeft(client);
            }
            else if (byte == 248)
            { // EL: erase the current input line.
                client.line.clear();
                client.lineCursor = 0;
            }
            continue;
        }
        if (byte == 255)
        {
            client.telnetState = Client::TelnetState::command;
            continue;
        }
        const auto inputMode = inputModeFor(api, client);
        if (inputMode == 4)
        {
            // The game reads every available byte, including control keys and NUL; the host does no line editing.
            raw.push_back(static_cast<char>(byte));
            continue;
        }
        submitRaw();
        if (inputMode == 3)
        {
            // The WG HELP pager consumes one bare key without line editing.
            if (byte == 0 || (byte == '\n' && client.previousWasCarriageReturn))
            {
                client.previousWasCarriageReturn = false;
                continue;
            }
            const char key[] = {static_cast<char>(byte), '\0'};
            api.submitLine(client.sessionId, key);
            client.previousWasCarriageReturn = byte == '\r';
            continue;
        }
        if (byte == '\r')
        {
            client.pendingOutput += "\r\n";
            submitCurrentLine(api, client);
            client.previousWasCarriageReturn = true;
        }
        else if (byte == '\n')
        {
            if (!client.previousWasCarriageReturn)
            {
                client.pendingOutput += "\r\n";
                submitCurrentLine(api, client);
            }
            client.previousWasCarriageReturn = false;
        }
        else if (byte == 0)
        {
            continue;
        }
        else if (byte == 8 || byte == 127)
        {
            if (!client.line.empty())
            {
                eraseInputLeft(client);
                if (inputMode != 1)
                {
                    client.pendingOutput += "\b \b";
                }
            }
            client.previousWasCarriageReturn = false;
        }
        else
        {
            if (client.line.size() < 1024)
            {
                client.line.push_back(static_cast<char>(byte));
                client.lineCursor = client.line.size();
                if (inputMode != 1 && byte >= 32)
                {
                    client.pendingOutput.push_back(static_cast<char>(byte));
                }
            }
            client.previousWasCarriageReturn = false;
        }
    }
    submitRaw();
}

// Escapes IAC bytes in host-generated text for the Telnet stream.
std::string telnetText(const std::string &text)
{
    std::string result;
    result.reserve(text.size());
    for (const char c : text)
    {
        result.push_back(c);
        if (static_cast<std::uint8_t>(c) == 255)
        {
            result.push_back(c);
        }
    }
    return result;
}

// The module's player-state directory (WCCMMUD_PLAYER_STATE_DIR, or state under the working directory).
std::filesystem::path playerStateDirectory()
{
    const auto *state = std::getenv("WCCMMUD_PLAYER_STATE_DIR");
    return std::filesystem::absolute(state && *state ? std::filesystem::u8path(state)
                                                     : std::filesystem::current_path() / "state");
}

void showMenu(Client &client)
{
    client.pendingOutput += telnetText(wccmmud::host::renderMenu(*client.menuStack.back()));
}

// What the host's line handlers need besides the caller.
struct Host
{
        Api &api;
        const wccmmud::host::ServerConfig *server;
        wccmmud::host::AccountStore *accounts;
        const std::string &splash;
        const wccmmud::host::MenuNode *menu;
        std::unordered_map<SOCKET, Client> &clients;
        std::uint32_t &nextSessionId;
};

// A small banner with the board's name, shown on connect before the User-ID prompt.
std::string serverBanner(const wccmmud::host::ServerConfig &server)
{
    const std::string rule(server.name.size() + 4, '=');
    return "\x1b[2J\x1b[H\x1b[1;36m" + rule + "\r\n  \x1b[1;37m" + server.name + "\x1b[1;36m\r\n" + rule +
           "\x1b[0m\r\n\r\n";
}

void promptLogin(Client &client)
{
    client.loginStep = Client::LoginStep::userId;
    client.hideInput = false;
    client.pendingOutput += "If you already have a User-ID on this system, type it in and press ENTER.\r\n"
                            "Otherwise type \"NEW\": ";
}

void promptNewUserId(const Host &host, Client &client)
{
    client.loginStep = Client::LoginStep::newUserId;
    client.hideInput = false;
    client.pendingOutput +=
        telnetText("\r\nChoose a User-ID (" + describeUsernameRules(*host.server) + "), or press ENTER to go back: ");
}

void promptNewPassword(const Host &host, Client &client)
{
    client.loginStep = Client::LoginStep::newPassword;
    client.hideInput = true;
    client.pendingOutput += "Choose a password (" + std::to_string(host.server->passwordMinimum) + "-" +
                            std::to_string(host.server->passwordMaximum) + " characters): ";
}

void promptGender(const Host &host, Client &client)
{
    client.loginStep = Client::LoginStep::gender;
    client.hideInput = false;
    std::string text = "\r\nGender:\r\n";
    std::string keys;
    for (const auto &option : host.server->genders)
    {
        text += "  [" + option.key + "] " + option.label + "\r\n";
        keys += (keys.empty() ? "" : ",") + option.key;
    }
    client.pendingOutput += telnetText(text + "Choose one (" + keys + "): ");
}

bool accountOnline(const Host &host, const Client &self, const std::string &userId)
{
    const auto key = wccmmud::host::accountKey(userId);
    for (const auto &[socket, other] : host.clients)
    {
        if (&other != &self && !other.account.empty() && wccmmud::host::accountKey(other.account) == key)
        {
            return true;
        }
    }
    return false;
}

// Connects the game module for the caller: as the authenticated account when there is one.
bool enterGame(Host &host, Client &client)
{
    const auto sessionId = host.nextSessionId++;
    const bool connected = client.account.empty()
                               ? host.api.connect(sessionId) != 0
                               : host.api.connectAccount(sessionId, client.account.c_str(),
                                                         static_cast<std::uint8_t>(client.accountSex)) != 0;
    if (!connected)
    {
        client.pendingOutput += "\r\nThe game is not available right now.\r\n";
        return false;
    }
    client.sessionId = sessionId;
    client.line.clear();
    client.lineCursor = 0;
    std::cout << "session " << sessionId << " entered the game\n";
    return true;
}

// Logged in: the board's splash, then its menu (or the game when there is no menu).
void finishLogin(Host &host, Client &client, const wccmmud::host::Account &account)
{
    client.loginStep = Client::LoginStep::none;
    client.hideInput = false;
    client.account = account.userId;
    client.accountSex = 0;
    for (const auto &option : host.server->genders)
    {
        if (option.key == account.gender)
        {
            client.accountSex = option.gameSex;
        }
    }
    std::cout << "caller logged in as " << account.userId << "\n";
    client.pendingOutput += telnetText(host.splash);
    if (host.menu)
    {
        client.menuStack.push_back(host.menu);
        showMenu(client);
    }
    else if (!enterGame(host, client))
    {
        client.closeAfterFlush = true;
    }
}

void handleLoginLine(Host &host, Client &client, const std::string &typed)
{
    using Step = Client::LoginStep;
    const auto line = [&]
    {
        const auto first = typed.find_first_not_of(" \t");
        const auto last = typed.find_last_not_of(" \t");
        return first == std::string::npos ? std::string() : typed.substr(first, last - first + 1);
    }();
    switch (client.loginStep)
    {
    case Step::none:
        return;
    case Step::userId:
        if (line.empty())
        {
            promptLogin(client);
            return;
        }
        if (wccmmud::host::accountKey(line) == "new")
        {
            promptNewUserId(host, client);
            return;
        }
        client.typedUserId = line;
        client.loginStep = Step::password;
        client.hideInput = true;
        client.pendingOutput += "Enter your password: ";
        return;
    case Step::password:
    {
        client.hideInput = false;
        const auto *account = host.accounts->find(client.typedUserId);
        if (!host.accounts->verify(client.typedUserId, typed))
        {
            std::cout << "failed login\n";
            if (++client.failedLogins >= host.server->maximumLoginAttempts)
            {
                client.pendingOutput += "Incorrect User-ID or password. Goodbye!\r\n";
                client.closeAfterFlush = true;
                return;
            }
            client.pendingOutput += "Incorrect User-ID or password.\r\n\r\n";
            promptLogin(client);
            return;
        }
        if (accountOnline(host, client, account->userId))
        {
            client.pendingOutput += "That User-ID is already online.\r\n\r\n";
            promptLogin(client);
            return;
        }
        finishLogin(host, client, *account);
        return;
    }
    case Step::newUserId:
    {
        if (line.empty())
        {
            client.pendingOutput += "\r\n";
            promptLogin(client);
            return;
        }
        const auto problem = wccmmud::host::checkUsername(*host.server, line);
        if (!problem.empty())
        {
            client.pendingOutput += telnetText(problem + "\r\n");
            promptNewUserId(host, client);
            return;
        }
        if (host.accounts->find(line))
        {
            client.pendingOutput += telnetText("The User-ID \"" + line + "\" is already taken.\r\n");
            promptNewUserId(host, client);
            return;
        }
        client.typedUserId = line;
        promptNewPassword(host, client);
        return;
    }
    case Step::newPassword:
        client.hideInput = false;
        if (typed.size() < host.server->passwordMinimum || typed.size() > host.server->passwordMaximum)
        {
            client.pendingOutput += "A password must be " + std::to_string(host.server->passwordMinimum) + " to " +
                                    std::to_string(host.server->passwordMaximum) + " characters long.\r\n";
            promptNewPassword(host, client);
            return;
        }
        client.newPassword = typed;
        promptGender(host, client);
        return;
    case Step::gender:
    {
        const wccmmud::host::GenderOption *chosen = nullptr;
        for (const auto &option : host.server->genders)
        {
            if (wccmmud::host::accountKey(option.key) == wccmmud::host::accountKey(line) ||
                wccmmud::host::accountKey(option.label) == wccmmud::host::accountKey(line))
            {
                chosen = &option;
            }
        }
        if (!chosen)
        {
            promptGender(host, client);
            return;
        }
        // Another caller may have taken the User-ID while this one typed a password.
        if (!host.accounts->create(client.typedUserId, client.newPassword, chosen->key))
        {
            client.newPassword.clear();
            client.pendingOutput += telnetText("The User-ID \"" + client.typedUserId + "\" is already taken.\r\n");
            promptNewUserId(host, client);
            return;
        }
        client.newPassword.clear();
        std::cout << "new account " << client.typedUserId << "\n";
        client.pendingOutput += telnetText("\r\nWelcome, " + client.typedUserId + "! Your account is ready.\r\n");
        finishLogin(host, client, *host.accounts->find(client.typedUserId));
        return;
    }
    }
}

// Runs the lines a caller entered outside the game: host login, then the host menu. Choosing the game connects a
// module session; any later lines in the same batch go to the game.
void handleHostLines(Host &host, Client &client)
{
    using wccmmud::host::MenuItem;
    const auto lines = std::move(client.menuLines);
    client.menuLines.clear();
    for (const auto &line : lines)
    {
        if (client.sessionId != 0)
        {
            host.api.submitLine(client.sessionId, line.c_str());
            continue;
        }
        if (client.closeAfterFlush)
        {
            return;
        }
        if (client.loginStep != Client::LoginStep::none)
        {
            handleLoginLine(host, client, line);
            continue;
        }
        if (client.menuStack.empty())
        {
            continue;
        }
        const auto *item = wccmmud::host::findMenuItem(*client.menuStack.back(), line);
        if (!item)
        {
            showMenu(client);
            continue;
        }
        if (!item->message.empty())
        {
            client.pendingOutput += telnetText(item->message + "\r\n");
        }
        switch (item->action)
        {
        case MenuItem::Action::majormud:
            if (!enterGame(host, client))
            {
                showMenu(client);
            }
            break;
        case MenuItem::Action::exit:
            client.closeAfterFlush = true;
            return;
        case MenuItem::Action::submenu:
            client.menuStack.push_back(item->submenu.get());
            showMenu(client);
            break;
        case MenuItem::Action::back:
            if (client.menuStack.size() > 1)
            {
                client.menuStack.pop_back();
            }
            showMenu(client);
            break;
        }
    }
}

void selectSettingsFile(const std::filesystem::path &settings)
{
    if (settings.empty())
    {
        return;
    }
    if (!std::filesystem::is_regular_file(settings))
    {
        throw std::runtime_error("settings file not found: " + settings.u8string());
    }
#ifdef _WIN32
    if (_wputenv_s(L"WCCMMUD_WORLD_SETTINGS", settings.wstring().c_str()) != 0)
#else
    if (setenv("WCCMMUD_WORLD_SETTINGS", settings.c_str(), 1) != 0)
#endif
    {
        throw std::runtime_error("could not select the settings file");
    }
}

int run(const Options &options)
{
    selectSettingsFile(options.settings);
    const std::string splash = options.splash.empty() ? std::string() : wccmmud::host::loadScreenFile(options.splash);
    const auto menu = options.menu.empty() ? nullptr : wccmmud::host::loadMenuFile(options.menu);
    std::optional<wccmmud::host::ServerConfig> server;
    std::optional<wccmmud::host::AccountStore> accounts;
    if (!options.server.empty())
    {
        server = wccmmud::host::loadServerConfig(options.server);
        accounts.emplace(playerStateDirectory() / "accounts.tsv");
    }
    Api api;
    api.load(options.dll);
    if (server && !api.connectAccount)
    {
        throw std::runtime_error("--server needs a game module with wccmmud_connect_account");
    }
    if (api.abiVersion() != WCCMMUD_ABI_VERSION)
    {
        throw std::runtime_error("DLL ABI version does not match the host");
    }

    const auto datUtf8 = options.datDirectory.u8string();
    WccmmudConfig config{};
    config.structure_size = sizeof(config);
    config.abi_version = WCCMMUD_ABI_VERSION;
    config.dat_directory_utf8 = datUtf8.c_str();
    config.random_seed = options.seed;
    config.combat_tick_milliseconds = options.combatTickMilliseconds;
    config.local_test_commands = options.testCommands ? 1u : 0u;
    if (!api.initialize(&config))
    {
        throw std::runtime_error(std::string("DLL initialization failed: ") + api.lastError());
    }

    MailRegistration mailRegistration(api, options);
    WccmmudDataStats stats{};
    stats.structure_size = sizeof(stats);
    if (!api.dataStats(&stats))
    {
        throw std::runtime_error(std::string("could not read game-data stats: ") + api.lastError());
    }
    std::cout << "Loaded DLL " << options.dll.string() << "\n"
              << "Game data: tables=" << stats.files_loaded << " rooms=" << stats.rooms << " shops=" << stats.shops
              << " items=" << stats.items << " monsters=" << stats.monsters << " races=" << stats.races
              << " classes=" << stats.classes << "\n";

#ifdef _WIN32
    WSADATA winsock{};
    if (WSAStartup(MAKEWORD(2, 2), &winsock) != 0)
    {
        throw std::runtime_error("WSAStartup failed");
    }
#endif
    SOCKET listener = INVALID_SOCKET;
    try
    {
        listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (listener == INVALID_SOCKET)
        {
            throw std::runtime_error("socket failed");
        }
        int reuse = 1;
        setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char *>(&reuse), sizeof(reuse));
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(options.port);
        if (inet_pton(AF_INET, options.bindAddress.c_str(), &address.sin_addr) != 1)
        {
            throw std::runtime_error("invalid --bind IPv4 address");
        }
        if (bind(listener, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) == SOCKET_ERROR)
        {
            throw std::runtime_error("bind failed (WSA " + std::to_string(WSAGetLastError()) + ")");
        }
        if (listen(listener, SOMAXCONN) == SOCKET_ERROR)
        {
            throw std::runtime_error("listen failed");
        }
        setNonBlocking(listener);
#ifndef _WIN32
        if (listener >= FD_SETSIZE)
        {
            throw std::runtime_error("listener descriptor exceeds FD_SETSIZE");
        }
#endif

        std::cout << "READY address=" << options.bindAddress << " port=" << options.port << std::endl;
        std::unordered_map<SOCKET, Client> clients;
        TerminalRegistration terminalRegistration(api, clients);
        std::uint32_t nextSessionId = 1;
        const auto *serverConfig = server ? &*server : nullptr;
        auto *accountStore = accounts ? &*accounts : nullptr;
        Host host{api, serverConfig, accountStore, splash, menu.get(), clients, nextSessionId};
        if (accounts)
        {
            std::cout << "Accounts: " << accounts->path().u8string() << "\n";
        }
        bool hadClient = false;
        auto previousTick = std::chrono::steady_clock::now();

        while (gRunning)
        {
            fd_set readSet;
            FD_ZERO(&readSet);
            FD_SET(listener, &readSet);
            for (const auto &[socketHandle, client] : clients)
            {
                FD_SET(socketHandle, &readSet);
            }
            timeval timeout{};
            timeout.tv_sec = 0;
            timeout.tv_usec = 50000;
#ifdef _WIN32
            const auto selected = select(0, &readSet, nullptr, nullptr, &timeout);
#else
            SOCKET maximumSocket = listener;
            for (const auto &[socketHandle, client] : clients)
            {
                maximumSocket = std::max(maximumSocket, socketHandle);
            }
            const auto selected = select(maximumSocket + 1, &readSet, nullptr, nullptr, &timeout);
#endif
            if (selected == SOCKET_ERROR)
            {
                throw std::runtime_error("select failed");
            }

            if (FD_ISSET(listener, &readSet))
            {
                for (;;)
                {
                    const auto accepted = accept(listener, nullptr, nullptr);
                    if (accepted == INVALID_SOCKET)
                    {
                        if (WSAGetLastError() == WSAEWOULDBLOCK)
                        {
                            break;
                        }
                        throw std::runtime_error("accept failed");
                    }
                    // select() also monitors the listener, so reserve one
                    // FD_SET entry instead of overflowing WinSock's array.
                    if (clients.size() >= FD_SETSIZE - 1
#ifndef _WIN32
                        || accepted >= FD_SETSIZE
#endif
                    )
                    {
                        closesocket(accepted);
                        continue;
                    }
                    setNonBlocking(accepted);
                    std::uint32_t sessionId = 0;
                    if (!menu && !server)
                    {
                        sessionId = nextSessionId++;
                        if (!api.connect(sessionId))
                        {
                            closesocket(accepted);
                            continue;
                        }
                    }
                    Client client{};
                    client.socket = accepted;
                    client.sessionId = sessionId;
                    // WILL SUPPRESS-GO-AHEAD keeps standard Telnet clients in
                    // character-at-a-time display mode while lines remain the
                    // DLL input unit.
                    const char negotiation[] = {static_cast<char>(255), static_cast<char>(251), 3,
                                                static_cast<char>(255), static_cast<char>(251), 1};
                    client.pendingOutput.assign(negotiation, sizeof negotiation);
                    if (server)
                    {
                        // As on Worldgroup: the board's name, then the User-ID prompt; the splash follows login.
                        client.pendingOutput += telnetText(serverBanner(*server));
                        promptLogin(client);
                    }
                    else
                    {
                        client.pendingOutput += telnetText(splash);
                        if (menu)
                        {
                            client.menuStack.push_back(menu.get());
                            showMenu(client);
                        }
                    }
                    clients.emplace(accepted, std::move(client));
                    hadClient = true;
                    if (sessionId != 0)
                    {
                        std::cout << "session " << sessionId << " connected\n";
                    }
                    else
                    {
                        std::cout << "caller connected to the host\n";
                    }
                }
            }

            std::vector<SOCKET> closed;
            std::array<char, 4096> input{};
            for (auto &[socketHandle, client] : clients)
            {
                dispatchTerminalStatuses(api, client);
                if (FD_ISSET(socketHandle, &readSet))
                {
                    const auto count = recv(socketHandle, input.data(), static_cast<int>(input.size()), 0);
                    if (count <= 0)
                    {
                        const auto error = count == 0 ? 0 : WSAGetLastError();
                        if (count == 0 || error != WSAEWOULDBLOCK)
                        {
                            closed.push_back(socketHandle);
                        }
                    }
                    else
                    {
                        consumeInput(api, client, input.data(), count);
                    }
                }
            }

            for (auto &[socketHandle, client] : clients)
            {
                if (!client.menuLines.empty())
                {
                    handleHostLines(host, client);
                }
                dispatchTerminalStatuses(api, client);
            }

            const auto now = std::chrono::steady_clock::now();
            const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - previousTick).count();
            if (elapsed > 0)
            {
                api.update(static_cast<std::uint32_t>(
                    std::min<std::int64_t>(elapsed, std::numeric_limits<std::uint32_t>::max())));
                previousTick = now;
            }

            for (auto &[socketHandle, client] : clients)
            {
                if ((client.sessionId != 0 && !drainOutput(api, client)) || !flushOutput(client))
                {
                    closed.push_back(socketHandle);
                }
                else if (client.closeAfterFlush && client.pendingOutput.empty())
                {
                    closed.push_back(socketHandle);
                }
                else if (client.sessionId != 0 && api.sessionState(client.sessionId) == 2 &&
                         client.pendingOutput.empty())
                {
                    if (client.menuStack.empty())
                    {
                        // No host menu: leaving the game ends the call.
                        closed.push_back(socketHandle);
                        continue;
                    }
                    // Leaving the game returns the caller to the host menu.
                    api.disconnect(client.sessionId);
                    std::cout << "session " << client.sessionId << " left the game\n";
                    client.sessionId = 0;
                    client.line.clear();
                    client.lineCursor = 0;
                    client.pendingStatuses.clear();
                    showMenu(client);
                }
            }
            std::sort(closed.begin(), closed.end());
            closed.erase(std::unique(closed.begin(), closed.end()), closed.end());
            for (const auto socketHandle : closed)
            {
                const auto found = clients.find(socketHandle);
                if (found == clients.end())
                {
                    continue;
                }
                if (found->second.sessionId != 0)
                {
                    api.disconnect(found->second.sessionId);
                    std::cout << "session " << found->second.sessionId << " disconnected\n";
                }
                else
                {
                    std::cout << "caller left the host\n";
                }
                closesocket(socketHandle);
                clients.erase(found);
            }
            if (options.once && hadClient && clients.empty())
            {
                break;
            }
        }

        for (auto &[socketHandle, client] : clients)
        {
            if (client.sessionId != 0)
            {
                api.disconnect(client.sessionId);
            }
            closesocket(socketHandle);
        }
        closesocket(listener);
        listener = INVALID_SOCKET;
#ifdef _WIN32
        WSACleanup();
#endif
        api.shutdown();
        return 0;
    }
    catch (...)
    {
        if (listener != INVALID_SOCKET)
        {
            closesocket(listener);
        }
#ifdef _WIN32
        WSACleanup();
#endif
        api.shutdown();
        throw;
    }
}

} // namespace

int main(int argc, char **argv)
{
#ifdef _WIN32
    SetConsoleCtrlHandler(consoleHandler, TRUE);
#else
    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);
#endif
    try
    {
        return run(parseOptions(argc, argv));
    }
    catch (const std::exception &error)
    {
        std::cerr << "wgserver: " << error.what() << "\n";
        return 1;
    }
}

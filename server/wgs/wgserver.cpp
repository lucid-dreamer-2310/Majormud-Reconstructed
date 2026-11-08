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

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <charconv>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <limits>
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
        std::uint32_t sessionId = 0;
        TelnetState telnetState = TelnetState::data;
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
#elif defined(__APPLE__)
    options.dll = executable.parent_path() / "wccmmud.dylib";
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
                         "         [--mail-copy <recipient>] (captured locally, no external mail)\n";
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
#if defined(_WIN32) || defined(__APPLE__)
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
    api.submitLine(client.sessionId, client.line.c_str());
    client.line.clear();
    client.lineCursor = 0;
}

void moveInputCursor(Client &client, std::size_t destination)
{
    destination = std::min(destination, client.line.size());
    if (destination == client.lineCursor)
    {
        return;
    }
    const auto distance =
        destination > client.lineCursor ? destination - client.lineCursor : client.lineCursor - destination;
    client.pendingOutput += "\x1b[" + std::to_string(distance) + (destination > client.lineCursor ? "C" : "D");
    client.lineCursor = destination;
}

void repaintInputTail(Client &client, std::size_t cursor)
{
    const auto tail = client.line.substr(cursor);
    client.pendingOutput += tail;
    client.pendingOutput += "\x1b[K";
    if (!tail.empty())
    {
        client.pendingOutput += "\x1b[" + std::to_string(tail.size()) + "D";
    }
}

void eraseInputLeft(Client &client, bool echo)
{
    if (client.lineCursor == 0 || client.line.empty())
    {
        return;
    }
    --client.lineCursor;
    client.line.erase(client.lineCursor, 1);
    if (echo)
    {
        client.pendingOutput += "\x1b[D";
        repaintInputTail(client, client.lineCursor);
    }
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

void consumeInput(Api &api, Client &client, const char *bytes, int count)
{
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
                if (api.inputMode(client.sessionId) == 4)
                {
                    api.submitBytes(client.sessionId, &byte, 1);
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
                eraseInputLeft(client, false);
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
        const auto inputMode = api.inputMode(client.sessionId);
        if (inputMode == 4)
        {
            // The original polling path reads every available byte, including
            // control keys and NUL; the host does no line editing in this mode.
            api.submitBytes(client.sessionId, &byte, 1);
            continue;
        }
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
        if (client.escapeState == Client::EscapeState::escape)
        {
            client.escapeState = byte == '[' || byte == 'O' ? Client::EscapeState::cursor : Client::EscapeState::data;
            client.escapeParameters.clear();
            continue;
        }
        if (client.escapeState == Client::EscapeState::cursor)
        {
            if ((byte >= '0' && byte <= '9') || byte == ';')
            {
                if (client.escapeParameters.size() < 8)
                {
                    client.escapeParameters.push_back(static_cast<char>(byte));
                }
                continue;
            }
            client.escapeState = Client::EscapeState::data;
            const auto parameters = std::move(client.escapeParameters);
            client.escapeParameters.clear();
            if (!client.line.empty() && (byte == 'C' || byte == 'D'))
            {
                std::size_t count = 1;
                if (!parameters.empty())
                {
                    std::size_t parsed = 0;
                    const auto result =
                        std::from_chars(parameters.data(), parameters.data() + parameters.size(), parsed);
                    if (result.ec == std::errc{} && result.ptr == parameters.data() + parameters.size() && parsed > 0)
                    {
                        count = std::min(parsed, client.line.size());
                    }
                }
                moveInputCursor(client, byte == 'C' ? client.lineCursor + count
                                                    : client.lineCursor - std::min(count, client.lineCursor));
                continue;
            }
            if (byte == 'H' || (byte == '~' && (parameters == "1" || parameters == "7")))
            {
                moveInputCursor(client, 0);
                continue;
            }
            if (byte == 'F' || (byte == '~' && (parameters == "4" || parameters == "8")))
            {
                moveInputCursor(client, client.line.size());
                continue;
            }
            if (byte == '~' && parameters == "3")
            {
                if (client.lineCursor < client.line.size())
                {
                    client.line.erase(client.lineCursor, 1);
                    repaintInputTail(client, client.lineCursor);
                }
                continue;
            }
            if (byte == '~' && parameters == "2")
            {
                // Modern Insert key uses the original FSD Ctrl-F action:
                // open a blank position, then overwrite that blank.
                if (client.line.size() < 1024)
                {
                    client.line.insert(client.lineCursor, 1, ' ');
                    repaintInputTail(client, client.lineCursor);
                }
                continue;
            }
            if (client.line.empty())
            {
                if (byte == 'A' || byte == 'D' || byte == 'Z')
                {
                    api.submitLine(client.sessionId, "PREV");
                }
                else if (byte == 'B' || byte == 'C')
                {
                    api.submitLine(client.sessionId, "NEXT");
                }
            }
            else if (byte == 'A' || byte == 'B' || byte == 'Z')
            {
                client.pendingOutput += "\r\n";
                if (byte == 'A' || byte == 'D' || byte == 'Z')
                {
                    client.line.insert(0, "\x1b[A");
                }
                submitCurrentLine(api, client);
            }
            continue;
        }
        if (inputMode == 2 && byte == 27)
        {
            client.escapeState = Client::EscapeState::escape;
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
        else if (byte == 127 && inputMode == 2)
        {
            // FSD.C treats 0x7f as forward Delete, distinct from ^H.
            if (client.lineCursor < client.line.size())
            {
                client.line.erase(client.lineCursor, 1);
                repaintInputTail(client, client.lineCursor);
            }
            client.previousWasCarriageReturn = false;
        }
        else if (byte == 8 || byte == 127)
        {
            if (inputMode == 2)
            {
                eraseInputLeft(client, true);
            }
            else if (!client.line.empty())
            {
                client.line.pop_back();
                client.lineCursor = client.line.size();
                if (inputMode != 1)
                {
                    client.pendingOutput += "\b \b";
                }
            }
            client.previousWasCarriageReturn = false;
        }
        else if (byte == 6 && inputMode == 2)
        {
            // Supplied WGServer FSD.C inserts a blank at the field cursor.
            if (client.line.size() < 1024)
            {
                client.line.insert(client.lineCursor, 1, ' ');
                repaintInputTail(client, client.lineCursor);
            }
            client.previousWasCarriageReturn = false;
        }
        else if (byte == '\t' && inputMode == 2)
        {
            if (client.line.empty())
            {
                api.submitLine(client.sessionId, "NEXT");
            }
            else
            {
                client.pendingOutput += "\r\n";
                submitCurrentLine(api, client);
            }
            client.previousWasCarriageReturn = false;
        }
        else if (byte == ' ' && inputMode == 2 && client.line.empty())
        {
            api.submitLine(client.sessionId, "SPACE");
            client.previousWasCarriageReturn = false;
        }
        else
        {
            if (inputMode != 2)
            {
                client.lineCursor = client.line.size();
            }
            const bool replace = inputMode == 2 && client.lineCursor < client.line.size();
            if (client.line.size() < 1024 || replace)
            {
                if (replace)
                {
                    client.line[client.lineCursor] = static_cast<char>(byte);
                }
                else
                {
                    client.line.insert(client.lineCursor, 1, static_cast<char>(byte));
                }
                ++client.lineCursor;
                if (inputMode != 1 && byte >= 32)
                {
                    client.pendingOutput.push_back(static_cast<char>(byte));
                    if (!replace && client.lineCursor < client.line.size())
                    {
                        const auto tail = client.line.substr(client.lineCursor);
                        client.pendingOutput += tail;
                        client.pendingOutput += "\x1b[" + std::to_string(tail.size()) + "D";
                    }
                }
            }
            client.previousWasCarriageReturn = false;
        }
    }
}

int run(const Options &options)
{
    Api api;
    api.load(options.dll);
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
#ifdef SO_NOSIGPIPE
                    const int noSigPipe = 1;
                    if (setsockopt(accepted, SOL_SOCKET, SO_NOSIGPIPE, &noSigPipe, sizeof noSigPipe) != 0)
                    {
                        closesocket(accepted);
                        continue;
                    }
#endif
                    const auto sessionId = nextSessionId++;
                    if (!api.connect(sessionId))
                    {
                        closesocket(accepted);
                        continue;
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
                    clients.emplace(accepted, std::move(client));
                    hadClient = true;
                    std::cout << "session " << sessionId << " connected\n";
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
                if (!drainOutput(api, client) || !flushOutput(client))
                {
                    closed.push_back(socketHandle);
                }
                else if (api.sessionState(client.sessionId) == 2 && client.pendingOutput.empty())
                {
                    closed.push_back(socketHandle);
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
                api.disconnect(found->second.sessionId);
                std::cout << "session " << found->second.sessionId << " disconnected\n";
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
            api.disconnect(client.sessionId);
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

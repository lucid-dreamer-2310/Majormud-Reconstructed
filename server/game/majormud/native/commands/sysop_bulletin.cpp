#include "sysop_bulletin.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>

namespace wccmmud
{
namespace
{

constexpr auto bulletinWhite = "\x1b[[\x1b[0;37m| \b \b \b \b]";
constexpr auto sysopPrompt = "\r\x1b[1;30m[\x1b[0mMAJORMUD Sysop\x1b[1;30m]\x1b[0m: ";
constexpr auto promptWhite = "\x1b[[\x1b[0;37;40m| \b \b \b \b \b]";

std::FILE *open_file(const std::filesystem::path &path, const char *mode)
{
    const auto narrow = path.string();
    return std::fopen(narrow.c_str(), mode);
}

void read_bulletin(std::FILE *file, SysopBulletinBuffer &buffer)
{
    std::fgets(buffer.subject.data(), static_cast<int>(buffer.subject.size()), file);
    const auto subjectLength = std::strlen(buffer.subject.data());
    if (subjectLength != 0)
    {
        // fgets retains the newline.  The DLL always discards the final byte,
        // even when a malformed file's subject has no line ending.
        buffer.subject[subjectLength - 1] = '\0';
    }

    std::fread(buffer.body.data(), 1, sysopBulletinBodyBytes, file);
}

} // namespace

// 0046bfb9 (FUN_0046bfb9).
void send_host_control_0x91(int user, HostControlOutput &runtime)
{
    if (!runtime.hostControlMarkersEnabled())
    {
        return;
    }
    constexpr char marker[] = {static_cast<char>(0x91), '\0'};
    runtime.append(std::string_view(marker, 1));
    runtime.tell_user(user);
}

// 0046bfdb (FUN_0046bfdb).
void send_host_control_0x90(int user, HostControlOutput &runtime)
{
    if (!runtime.hostControlMarkersEnabled())
    {
        return;
    }
    constexpr char marker[] = {static_cast<char>(0x90), '\0'};
    runtime.append(std::string_view(marker, 1));
    runtime.tell_user(user);
}

// 00472818.
void display_sysop_bulletin(SysopBulletinBuffer &buffer, SysopBulletinRuntime &runtime,
                            const std::filesystem::path &path)
{
    auto *file = open_file(path, "rt");
    if (!file)
    {
        return;
    }

    std::fill(buffer.body.begin(), buffer.body.end(), '\0');
    std::fill(buffer.subject.begin(), buffer.subject.end(), '\0');
    read_bulletin(file, buffer);
    std::fclose(file);

    runtime.append(bulletinWhite);
    runtime.append(buffer.subject.data());
    runtime.append("\r");
    runtime.append(buffer.body.data());
    runtime.append("\r");
    runtime.tell_user(runtime.currentUser());
}

// 0047290b.
bool sysop_bulletin_done(std::int16_t cancelled, SysopBulletinBuffer &buffer, SysopBulletinRuntime &runtime,
                         const std::filesystem::path &path)
{
    send_host_control_0x90(runtime.currentUser(), runtime);
    runtime.currentUserView().moduleAt18 = runtime.gameModule();

    if (cancelled == 0)
    {
        if (auto *file = open_file(path, "wt"))
        {
            auto *end = buffer.body.data() + std::strlen(buffer.body.data());
            std::replace(buffer.body.data(), end, '\r', '\n');

            std::fprintf(file, "%s\n", buffer.subject.data());
            const bool alreadyEndsInNewline = end != buffer.body.data() && end[-1] == '\n';
            std::fprintf(file, "%s%s\n", buffer.body.data(), alreadyEndsInNewline ? "" : "\n");
            std::fclose(file);
        }
    }

    runtime.append(sysopPrompt);
    runtime.append(promptWhite);
    runtime.tell_user(runtime.currentUser());
    return true;
}

// 004729f4.
void edit_sysop_bulletin(SysopBulletinBuffer &buffer, SysopBulletinRuntime &runtime, const std::filesystem::path &path)
{
    send_host_control_0x91(runtime.currentUser(), runtime);

    if (auto *file = open_file(path, "rt"))
    {
        read_bulletin(file, buffer);
        std::fclose(file);
    }
    else
    {
        buffer.body[0] = '\0';
        std::strcpy(buffer.subject.data(), "Attention!");
    }

    runtime.beginTextEditor(buffer.body.data(), sysopBulletinBodyBytes, buffer.subject.data(),
                            sysopBulletinSubjectBytes,
                            [&buffer, &runtime, path](std::int16_t cancelled)
                            { return sysop_bulletin_done(cancelled, buffer, runtime, path); });
}

// 00476be9. The file is rewritten only when the editor reports cancellation
// code zero. Every carriage return in the VDA buffer becomes a line feed.
bool sysop_ini_editor_done(std::int16_t cancelled, SysopIniEditorRuntime &runtime, const std::filesystem::path &path)
{
    send_host_control_0x90(runtime.currentUser(), runtime);
    runtime.currentUserView().moduleAt18 = runtime.gameModule();

    if (cancelled == 0)
    {
        if (auto *file = open_file(path, "wt"))
        {
            auto *body = runtime.editorBuffer();
            auto *end = body + std::strlen(body);
            std::replace(body, end, '\r', '\n');
            // TODO: fix after compatibility validation: the DLL reads
            // body[-1] when the editor buffer is empty. The empty case here
            // uses the apparent intended extra blank line.
            const bool alreadyEndsInNewline = end != body && end[-1] == '\n';
            std::fprintf(file, "%s%s\n", body, alreadyEndsInNewline ? "" : "\n");
            std::fclose(file);
        }
    }

    runtime.append(sysopPrompt);
    runtime.append(promptWhite);
    runtime.tell_user(runtime.currentUser());
    return true;
}

// 00476cab. The native writes one byte beyond the VDA allocation when fread
// fills it exactly; the in-range final-byte terminator produces the same text
// presented to the editor without retaining that memory overwrite.
void edit_sysop_ini(SysopIniEditorRuntime &runtime, const std::filesystem::path &path)
{
    send_host_control_0x91(runtime.currentUser(), runtime);
    auto *body = runtime.editorBuffer();
    const auto bodyBytes = runtime.editorBufferSize();
    if (auto *file = open_file(path, "rt"))
    {
        std::memset(body, 0, bodyBytes);
        const auto read = std::fread(body, 1, bodyBytes, file);
        if (read < bodyBytes)
        {
            body[read] = '\0';
        }
        if (bodyBytes != 0)
        {
            body[bodyBytes - 1] = '\0';
        }
        std::fclose(file);
    }
    else if (bodyBytes != 0)
    {
        body[0] = '\0';
    }

    const auto displayName = path.string();
    runtime.beginFileEditor(body, bodyBytes, 0x28, displayName.c_str(),
                            [&runtime, path](std::int16_t cancelled)
                            { return sysop_ini_editor_done(cancelled, runtime, path); });
}

} // namespace wccmmud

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

        // The DLL keeps the body (0x781 bytes) directly before the subject with no terminator between them, so a body
        // that fills its 0x781 bytes runs on into the subject wherever it is read as a string.
        bool bodyIsFull(const SysopBulletinBuffer &buffer)
        {
            return std::strlen(buffer.body.data()) == sysopBulletinBodyBytes;
        }

        std::string nativeBodyText(const SysopBulletinBuffer &buffer)
        {
            std::string text(buffer.body.data());
            if (bodyIsFull(buffer))
            {
                text += buffer.subject.data();
            }
            return text;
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

        // Three prf calls: the colour marker, "%s\r" with the subject and "%s\r" with the body.
        runtime.append(bulletinWhite);
        runtime.append(std::string(buffer.subject.data()) + "\r");
        runtime.append(nativeBodyText(buffer) + "\r");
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
                // The carriage-return scan runs to the first NUL, so a full body converts the subject too.
                const bool full = bodyIsFull(buffer);
                auto *end = buffer.body.data() + std::strlen(buffer.body.data());
                std::replace(buffer.body.data(), end, '\r', '\n');
                if (full)
                {
                    auto *subject = buffer.subject.data();
                    std::replace(subject, subject + std::strlen(subject), '\r', '\n');
                }
                const auto text = nativeBodyText(buffer);

                std::fprintf(file, "%s\n", buffer.subject.data());
                // An empty body makes the DLL test the host byte before the VDA buffer; it is treated as not a newline.
                const bool alreadyEndsInNewline = !text.empty() && text.back() == '\n';
                std::fprintf(file, "%s%s\n", text.c_str(), alreadyEndsInNewline ? "" : "\n");
                std::fclose(file);
            }
        }

        runtime.append(sysopPrompt);
        runtime.append(promptWhite);
        runtime.tell_user(runtime.currentUser());
        return true;
    }

    // 004729f4.
    void edit_sysop_bulletin(SysopBulletinBuffer &buffer, SysopBulletinRuntime &runtime,
                             const std::filesystem::path &path)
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
    bool sysop_ini_editor_done(std::int16_t cancelled, SysopIniEditorRuntime &runtime,
                               const std::filesystem::path &path)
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
                // An empty buffer makes the DLL test the host byte before it; it is treated as not a newline.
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

        // The DLL copies the literal file name to 0049c821 for the editor title, whatever file it opened.
        static constexpr char displayName[] = "wccmmud.ini";
        runtime.beginFileEditor(body, bodyBytes, 0x28, displayName,
                                [&runtime, path](std::int16_t cancelled)
                                { return sysop_ini_editor_done(cancelled, runtime, path); });
    }

} // namespace wccmmud

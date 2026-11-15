#pragma once

#include "command_methods.hpp"
#include "game_methods.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>

namespace wccmmud
{

    constexpr std::size_t sysopBulletinBodyBytes = 0x781;
    constexpr std::size_t sysopBulletinSubjectBytes = 0x28;

    // The DLL stores these two fields consecutively in the host's shared VDA
    // buffer.  The extra body byte gives the readable version a guaranteed NUL.
    struct SysopBulletinBuffer
    {
            std::array<char, sysopBulletinBodyBytes + 1> body{};
            std::array<char, sysopBulletinSubjectBytes> subject{};
    };

    class HostControlOutput : public BufferedGameOutput
    {
        public:
            virtual bool hostControlMarkersEnabled() const = 0;
    };

    class SysopBulletinRuntime : public HostControlOutput
    {
        public:
            using EditorDone = std::function<bool(std::int16_t cancelled)>;

            virtual HostUserView &currentUserView() = 0;
            virtual std::int32_t gameModule() const = 0;
            virtual void beginTextEditor(char *body, std::size_t bodyBytes, char *subject, std::size_t subjectBytes,
                                         EditorDone done) = 0;
    };

    // Recovered names for FUN_0046bfb9 and FUN_0046bfdb.  The paired bytes are
    // emitted by the host around full-screen/editor operations.
    void send_host_control_0x91(int user, HostControlOutput &runtime);
    void send_host_control_0x90(int user, HostControlOutput &runtime);

    void display_sysop_bulletin(SysopBulletinBuffer &buffer, SysopBulletinRuntime &runtime,
                                const std::filesystem::path &path = "WCCSYSOP.BUL");
    bool sysop_bulletin_done(std::int16_t cancelled, SysopBulletinBuffer &buffer, SysopBulletinRuntime &runtime,
                             const std::filesystem::path &path = "WCCSYSOP.BUL");
    void edit_sysop_bulletin(SysopBulletinBuffer &buffer, SysopBulletinRuntime &runtime,
                             const std::filesystem::path &path = "WCCSYSOP.BUL");

    class SysopIniEditorRuntime : public HostControlOutput
    {
        public:
            using EditorDone = std::function<bool(std::int16_t cancelled)>;

            virtual HostUserView &currentUserView() = 0;
            virtual std::int32_t gameModule() const = 0;
            virtual char *editorBuffer() = 0;
            virtual std::size_t editorBufferSize() const = 0;
            virtual void beginFileEditor(char *body, std::size_t bodyBytes, std::int32_t columns,
                                         const char *displayName, EditorDone done) = 0;
    };

    // Recovered semantic names for FUN_00476be9 and FUN_00476cab.
    bool sysop_ini_editor_done(std::int16_t cancelled, SysopIniEditorRuntime &runtime,
                               const std::filesystem::path &path = "wccmmud.ini");
    void edit_sysop_ini(SysopIniEditorRuntime &runtime, const std::filesystem::path &path = "wccmmud.ini");

} // namespace wccmmud

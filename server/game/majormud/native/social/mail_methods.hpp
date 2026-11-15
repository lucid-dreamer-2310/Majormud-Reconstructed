#pragma once

#include "game_methods.hpp"
#include "command_methods.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace wccmmud
{

#pragma pack(push, 1)

    struct SimpleMailMessage
    {
            std::uint8_t unknown000[0x12];
            char senderAt012[0x100];
            char recipientAt112[0x100];
            char subjectAt212[0x7a];
            std::uint16_t dateAt28C;
            std::uint16_t timeAt28E;
            std::uint8_t unknown290[0x0c];
            std::uint32_t flagsAt29C;
    };

#pragma pack(pop)

    static_assert(sizeof(SimpleMailMessage) == 0x2a0);
    static_assert(offsetof(SimpleMailMessage, senderAt012) == 0x12);
    static_assert(offsetof(SimpleMailMessage, recipientAt112) == 0x112);
    static_assert(offsetof(SimpleMailMessage, subjectAt212) == 0x212);
    static_assert(offsetof(SimpleMailMessage, dateAt28C) == 0x28c);
    static_assert(offsetof(SimpleMailMessage, flagsAt29C) == 0x29c);

    class MailRuntime : public TextPrimitives
    {
        public:
            virtual std::uint16_t today() = 0;
            virtual std::uint16_t now() = 0;
            virtual const char *copyRecipient() const = 0;
            virtual bool copySuppressed() const = 0;
            // Shared DAT_004790f8 allocation, with DAT_0049153c extension bytes.
            virtual std::uint8_t *mailBuffer() = 0;
            virtual std::uint32_t additionalMessageBytes() const = 0;
            // WG GME.H: mutable header, body text, optional attachment path.
            // MajorMUD ignores the returned host status.
            virtual std::int32_t sendSimpleMail(SimpleMailMessage &message, const char *body,
                                                const char *attachment) = 0;
    };

    void majormud_send_mail(const char *recipient, char *subject, const char *body, MailRuntime &runtime);

    class MailReportRuntime : public MailRuntime, public PlayerRecords, public BufferedGameOutput
    {
        public:
            virtual char *mutableInput() = 0;
            virtual std::string_view versionString() const = 0;
            virtual const char *serverNumber() const = 0;
            virtual std::int32_t gameState() const = 0;
            virtual bool demoMode() const = 0;
            // internal_error uses a persistent global composition buffer.
            virtual std::string &errorMailBuffer() = 0;
            // Native prf(error) treats the error as a format, with no explicit varargs.
            virtual void appendErrorFormat(const char *error) = 0;
    };

    void internal_error(const char *error, int user, MailReportRuntime &runtime);
    void send_feedback_mail(int user, MailReportRuntime &runtime);

} // namespace wccmmud

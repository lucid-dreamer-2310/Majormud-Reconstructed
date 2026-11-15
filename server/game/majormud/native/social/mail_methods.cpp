#include "mail_methods.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <new>

namespace wccmmud
{
    namespace
    {

        std::string bounded(const char *value, std::size_t maximum)
        {
            std::size_t size = 0;
            while (size < maximum && value[size] != '\0')
            {
                ++size;
            }
            return {value, size};
        }

        const char *supportRecipient(MailReportRuntime &runtime)
        {
            return runtime.sameas(runtime.serverNumber(), "07356801") != 0 ? "support" : "support@WCC";
        }

        void appendInputAndVersion(std::string &body, MailReportRuntime &runtime)
        {
            body.append("\nINP:");
            auto *input = runtime.mutableInput();
            const auto version = runtime.versionString();
            const std::size_t inputLength = input ? std::strlen(input) : 0;
            if (input && inputLength + body.size() + version.size() > 0x77c)
            {
                const auto available = body.size() + version.size() < 0x77c ? 0x77c - body.size() - version.size() : 0;
                input[available] = '\0';
            }
            if (input)
            {
                body.append(input);
            }
            body.append("\r\nV");
            body.append(version);
        }

        template <std::size_t Size> std::array<char, Size> mutableText(const std::string &value)
        {
            std::array<char, Size> result{};
            const auto count = std::min(Size - 1, value.size());
            std::memcpy(result.data(), value.data(), count);
            return result;
        }

    } // namespace

    // 0040aade.
    void majormud_send_mail(const char *recipient, char *subject, const char *body, MailRuntime &runtime)
    {
        // Establish C++ object lifetime in host storage without changing its bytes.
        ::new (runtime.mailBuffer()) SimpleMailMessage;
        const auto message = [&]() -> SimpleMailMessage &
        { return *reinterpret_cast<SimpleMailMessage *>(runtime.mailBuffer()); };
        std::memset(runtime.mailBuffer(), 0, static_cast<std::uint32_t>(0x2a0u + runtime.additionalMessageBytes()));
        // TODO: native behavior: these strcpy calls assume valid fitting strings;
        // oversized recipients can overwrite later header/allocation bytes.
        std::strcpy(message().senderAt012, "Sysop");
        if (std::strlen(subject) > 50)
        {
            subject[50] = '\0';
        }
        message().dateAt28C = runtime.today();
        message().timeAt28E = runtime.now();
        message().flagsAt29C = 0;
        std::strcpy(message().recipientAt112, recipient);
        std::strcpy(message().subjectAt212, subject);
        runtime.sendSimpleMail(message(), body, nullptr);

        if (runtime.copyRecipient() && !runtime.copySuppressed() &&
            runtime.sameas(runtime.copyRecipient(), recipient) == 0)
        {
            message().dateAt28C = runtime.today();
            message().timeAt28E = runtime.now();
            std::strcpy(message().recipientAt112, runtime.copyRecipient());
            runtime.sendSimpleMail(message(), body, nullptr);
        }
    }

    // 0040abed.
    void internal_error(const char *error, int user, MailReportRuntime &runtime)
    {
        auto &body = runtime.errorMailBuffer();
        if (user == -1)
        {
            body = "\n";
        }
        else
        {
            const auto *player = runtime.get_player(user);
            runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                           "\x1b[[\x1b[1;31m| \b \b \b \b]");
            runtime.append("MUD Internal Error - Please tell your sysop\r");
            if (error)
            {
                runtime.appendErrorFormat(error);
            }
            runtime.tell_user(user);
            if (player)
            {
                body = bounded(player->bbsName, sizeof player->bbsName);
                body.append(" -- ");
                body.append(bounded(player->name, sizeof player->name));
                body.push_back('\n');
            }
        }
        body.append("GS: ");
        body.append(std::to_string(runtime.gameState()));
        body.push_back('\n');
        const auto *recipient = supportRecipient(runtime);
        if (error)
        {
            body.append(error);
        }
        appendInputAndVersion(body, runtime);

        const std::string subject =
            std::string("Internal Error - ") + runtime.serverNumber() + (runtime.demoMode() ? "-Demo" : "");
        auto mutableSubject = mutableText<128>(subject);
        majormud_send_mail(recipient, mutableSubject.data(), body.c_str(), runtime);
    }

    // 0040add5.
    void send_feedback_mail(int user, MailReportRuntime &runtime)
    {
        std::string body;
        if (user == -1)
        {
            body = "\n";
        }
        else if (const auto *player = runtime.get_player(user))
        {
            body = bounded(player->bbsName, sizeof player->bbsName);
            body.append(" -- ");
            body.append(bounded(player->name, sizeof player->name));
            body.append(" (");
            body.append(std::to_string(static_cast<std::int32_t>(player->mapNumber)));
            body.push_back('/');
            body.append(std::to_string(static_cast<std::int32_t>(player->roomNumber)));
            body.append(")\n");
        }
        const auto *recipient = supportRecipient(runtime);
        appendInputAndVersion(body, runtime);
        const std::string subject =
            std::string("Feedback - ") + runtime.serverNumber() + (runtime.demoMode() ? "-Demo" : "");
        auto mutableSubject = mutableText<128>(subject);
        majormud_send_mail(recipient, mutableSubject.data(), body.c_str(), runtime);
    }

} // namespace wccmmud

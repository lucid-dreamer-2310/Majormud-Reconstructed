#include "mail_runtime.hpp"
#include "mail_methods.hpp"
#include "native_dependency.hpp"
#include "session_callbacks.hpp"

namespace wccmmud::runtime
{
    namespace
    {
        class ReportAdapter final : public MailReportRuntime
        {
            public:
                ReportAdapter(WorldRuntime &world, char *input, PlayerCommandHost &host, std::string &output)
                    : world_(world), input_(input), host_(host), output_(output)
                {
                }

                int currentUser() const override
                {
                    return host_.currentUser;
                }

                PlayerRecord *get_player(int user) override
                {
                    return lookupNativePlayerSlot(host_, user,
                                                  [this](std::string_view text, int recipient)
                                                  { world_.internal_error(text, recipient); });
                }

                void append(std::string_view bytes) override
                {
                    output_.append(bytes);
                }

                void tell_user(int user) override
                {
                    host_.emit(user, output_);
                    output_.clear();
                }

                void clrprf() override
                {
                    output_.clear();
                }

                std::int16_t sameto(const char *a, const char *b) override
                {
                    return world_.sameto(a, b);
                }

                std::int16_t sameas(const char *a, const char *b) override
                {
                    return world_.sameas(a, b);
                }

                const char *skpwrd(const char *text) override
                {
                    return world_.skpwrd(text);
                }

                const char *skpwht(const char *text) override
                {
                    return world_.skpwht(text);
                }

                char *mutableInput() override
                {
                    if (!input_)
                    {
                        throw NativeDependencyError("Diagnostic mail requires the active mutable WG input");
                    }
                    return input_;
                }

                std::string_view versionString() const override
                {
                    return "1.11p-WG3NT (Dec 30 2005 14:20:26)";
                }

                const char *serverNumber() const override
                {
                    if (host_.mailServerNumber.empty())
                    {
                        throw NativeDependencyError("Mail requires a configured host server identity");
                    }
                    return host_.mailServerNumber.c_str();
                }

                std::int32_t gameState() const override
                {
                    return world_.diagnosticDisplay.previousValue;
                }

                bool demoMode() const override
                {
                    return world_.sysop.demoMode != 0;
                }

                std::string &errorMailBuffer() override
                {
                    return world_.mail.error;
                }

                void appendErrorFormat(const char *text) override
                {
                    // Original prf(error) supplies no varargs. Literal text and %% have
                    // defined inputs; other conversions require the original stack context.
                    std::string formatted;
                    for (const char *p = text; *p; ++p)
                    {
                        if (*p == '%')
                        {
                            if (p[1] != '%')
                            {
                                throw NativeDependencyError(
                                    "Diagnostic prf conversion requires unspecified native stack arguments");
                            }
                            ++p;
                        }
                        formatted += *p;
                    }
                    append(formatted);
                }

                std::uint8_t *mailBuffer() override
                {
                    return world_.mail.message.data();
                }

                std::uint32_t additionalMessageBytes() const override
                {
                    return 0x780;
                }

                std::uint16_t today() override
                {
                    if (!host_.today)
                    {
                        throw NativeDependencyError("Mail requires the WG packed date");
                    }
                    return host_.today();
                }

                std::uint16_t now() override
                {
                    if (!host_.now)
                    {
                        throw NativeDependencyError("Mail requires the WG packed time");
                    }
                    return host_.now();
                }

                const char *copyRecipient() const override
                {
                    return host_.mailCopyRecipient ? host_.mailCopyRecipient->c_str() : nullptr;
                }

                bool copySuppressed() const override
                {
                    return host_.mailCopySuppressed;
                }

                std::int32_t sendSimpleMail(SimpleMailMessage &message, const char *body,
                                            const char *attachment) override
                {
                    if (!host_.sendSimpleMail)
                    {
                        throw NativeDependencyError("Mail requires a host simple-mail service");
                    }
                    return host_.sendSimpleMail(message, body, attachment);
                }

            private:
                WorldRuntime &world_;
                char *input_;
                PlayerCommandHost &host_;
                std::string &output_;
        };

        class HeadlessDiagnosticDisplay final : public DiagnosticDisplayRuntime
        {
            public:
                explicit HeadlessDiagnosticDisplay(int user) : user_(user)
                {
                }

                int currentUser() const override
                {
                    return user_;
                }

                bool diagnosticDisplayEnabled() const override
                {
                    return false;
                }

                std::pair<int, int> cursorPosition() const override
                {
                    throw NativeDependencyError("No operator console cursor");
                }

                void writeAt(int, int, std::string_view) override
                {
                    throw NativeDependencyError("No operator diagnostic console");
                }

                void locate(int, int) override
                {
                    throw NativeDependencyError("No operator console cursor");
                }

            private:
                int user_;
        };
    } // namespace

    void updateNativeDiagnosticPhase(WorldRuntime &world, int value, int user)
    {
        HeadlessDiagnosticDisplay display(user);
        update_diagnostic_display(value, world.diagnosticDisplay, display);
    }

    void sendNativeFeedback(WorldRuntime &world, int user, char *input, PlayerCommandHost &host)
    {
        std::string output;
        ReportAdapter report(world, input, host, output);
        send_feedback_mail(user, report);
    }

    void reportNativeInternalError(WorldRuntime &world, int user, const char *error, PlayerCommandHost &host,
                                   std::string &output)
    {
        ReportAdapter report(world, host.mailInput ? host.mailInput->mutableInput() : nullptr, host, output);
        internal_error(error, user, report);
    }

    void reportNativeInternalErrorOrThrow(WorldRuntime &world, int user, std::string_view error,
                                          PlayerCommandHost &host, std::string &output)
    {
        const std::string terminated(error);
        reportNativeInternalError(world, user, terminated.c_str(), host, output);
    }
} // namespace wccmmud::runtime

#include "help_runtime.hpp"
#include "help_methods.hpp"
#include "help_catalog_data.hpp"
#include "action_table_adapter.hpp"
#include "command_input.hpp"
#include "player_command_runtime.hpp"
#include "logging_methods.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace wccmmud::runtime
{
    namespace
    {

        struct OriginalHelpCatalog
        {
                struct Entry
                {
                        std::string options, text;
                };

                std::string initial;
                std::vector<Entry> entries;
        };

        OriginalHelpCatalog readOriginalHelpCatalog(const std::filesystem::path &path)
        {
            std::ifstream file(path, std::ios::binary);
            if (!file)
            {
                throw std::runtime_error("Cannot open original HELP MCV: " + path.string());
            }
            const std::string bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
            std::size_t offset = 0;
            const auto next = [&]()
            {
                const auto end = bytes.find('\0', offset);
                if (end == std::string::npos)
                {
                    throw std::runtime_error("Truncated original HELP MCV: " + path.string());
                }
                auto result = bytes.substr(offset, end - offset);
                offset = end + 1;
                return result;
            };
            if (next() != "English/ANSI" || next() != "MajorMUD Help")
            {
                throw std::runtime_error("Unexpected original HELP MCV header: " + path.string());
            }
            OriginalHelpCatalog catalog;
            catalog.initial = next();
            for (int pair = 0; pair < 1000; ++pair)
            {
                auto options = next();
                auto text = next();
                const bool sentinel = options == "Help ?";
                catalog.entries.push_back({std::move(options), std::move(text)});
                if (sentinel)
                {
                    return catalog;
                }
            }
            throw std::runtime_error("Original HELP MCV has no Help ? sentinel: " + path.string());
        }

        // _help_text calls WG _prfmsg with TALKCHAR then YELLCHAR for indexed pages.
        // The target MCV contains only %c and %% conversions. WG also renders an MCV
        // CR/LF pair as two line breaks; the ordinary PRF transport folds such pairs.
        std::string renderOriginalHelpMessage(std::string_view source, unsigned char talk, unsigned char yell)
        {
            std::string rendered;
            rendered.reserve(source.size());
            int characterArgument = 0;
            for (std::size_t index = 0; index < source.size(); ++index)
            {
                if (source[index] == '\r' && index + 1 < source.size() && source[index + 1] == '\n')
                {
                    rendered.append("\r\r");
                    ++index;
                }
                else if (source[index] == '%' && index + 1 < source.size() && source[index + 1] == '%')
                {
                    rendered.push_back('%');
                    ++index;
                }
                else if (source[index] == '%' && index + 1 < source.size() && source[index + 1] == 'c' &&
                         characterArgument < 2)
                {
                    rendered.push_back(static_cast<char>(characterArgument++ == 0 ? talk : yell));
                    ++index;
                }
                else
                {
                    rendered.push_back(source[index]);
                }
            }
            return rendered;
        }

        class HelpAdapter final : public HelpRuntime, public ExperienceTrace
        {
            public:
                HelpAdapter(WorldRuntime &world, const std::string &line, PlayerCommandHost &host,
                            std::string_view prefix)
                    : world_(world), input_(line), host_(host), buffer_(prefix)
                {
                    if (const auto *path = std::getenv("WCCMMUD_HELP_MCV"); path && *path)
                    {
                        originalCatalog_ = readOriginalHelpCatalog(std::filesystem::u8path(path));
                    }
                }

                int currentUser() const override
                {
                    return host_.currentUser;
                }

                void append(std::string_view text) override
                {
                    buffer_.append(text);
                }

                void tell_user(int user) override
                {
                    host_.emit(user, buffer_);
                    buffer_.clear();
                }

                void clrprf() override
                {
                    buffer_.clear();
                }

                PlayerRecord *get_player(int user) override
                {
                    return lookupNativePlayerSlot(host_, user,
                                                  [this](std::string_view text, int recipient)
                                                  { world_.internal_error(text, recipient); });
                }

                const ClassRecord *get_class_data(std::uint32_t number) override
                {
                    return world_.content.get_class_data(number);
                }

                const RaceRecord *get_race_data(std::uint32_t number) override
                {
                    return world_.content.get_race_data(number);
                }

                std::int16_t sameas(const char *a, const char *b) override
                {
                    return world_.sameas(a, b);
                }

                std::int16_t sameto(const char *a, const char *b) override
                {
                    return world_.sameto(a, b);
                }

                const char *skpwrd(const char *text) override
                {
                    return world_.skpwrd(text);
                }

                const char *skpwht(const char *text) override
                {
                    return world_.skpwht(text);
                }

                std::int32_t argumentCount() const override
                {
                    return input_.count();
                }

                const char *argument(std::int32_t index) const override
                {
                    return index < 0 ? "" : input_.argument(static_cast<std::size_t>(index));
                }

                std::int32_t atol(const char *text) const override
                {
                    return std::strtol(text, nullptr, 10);
                }

                bool diagnosticsEnabled(int user) const override
                {
                    return host_.peers.at(user).state->access.diagnosticAt00 != 0;
                }

                ExperienceTrace *experienceTrace() override
                {
                    return this;
                }

                void begin() override
                {
                    open_mm_log(world_.nativeLog, world_.nativeLogRuntime);
                }

                void end() override
                {
                    close_mm_log(world_.nativeLog, world_.nativeLogRuntime);
                }

                std::optional<std::string> stringOption(std::int32_t index) override
                {
                    if (index < 2 || index % 2 != 0)
                    {
                        return std::nullopt;
                    }
                    const auto entry = static_cast<std::size_t>((index - 2) / 2);
                    if (originalCatalog_)
                    {
                        return entry < originalCatalog_->entries.size()
                                   ? std::optional<std::string>(originalCatalog_->entries[entry].options)
                                   : std::nullopt;
                    }
                    if (entry >= std::size(localHelpCatalog))
                    {
                        return std::nullopt;
                    }
                    return std::string(localHelpCatalog[entry].options);
                }

                void appendInitialHelpMessage() override
                {
                    if (originalCatalog_)
                    {
                        append(renderOriginalHelpMessage(originalCatalog_->initial, 0, 0));
                    }
                    else
                    {
                        append(localInitialHelp);
                    }
                }

                void appendIndexedHelpMessage(std::int32_t number) override
                {
                    if (number < 3 || number % 2 == 0)
                    {
                        return;
                    }
                    const auto entry = static_cast<std::size_t>((number - 3) / 2);
                    if (originalCatalog_)
                    {
                        if (entry < originalCatalog_->entries.size())
                        {
                            append(renderOriginalHelpMessage(originalCatalog_->entries[entry].text,
                                                             world_.settings.talkCharacterByte,
                                                             world_.settings.yellCharacterByte));
                        }
                        return;
                    }
                    if (entry < std::size(localHelpCatalog))
                    {
                        append(renderOriginalHelpMessage(localHelpCatalog[entry].text,
                                                         world_.settings.talkCharacterByte,
                                                         world_.settings.yellCharacterByte));
                    }
                }

                void configureHelpPaging(int user) override
                {
                    auto &state = *host_.peers.at(user).state;
                    state.pagination = {0, -19, 0x17, "Hit any key to continue..."};
                    ++state.helpPagingSequence;
                }

                void setTerminalMode(int user, std::uint32_t mode) override
                {
                    host_.peers.at(user).state->terminalTextSwitch = static_cast<int>(mode);
                }

                void dfaSetBlk(RecordTable table) override
                {
                    world_.dfaSetBlk(table);
                }

                void dfaRstBlk() override
                {
                    world_.dfaRstBlk();
                }

                bool dfaQuery(const void *key, std::size_t n, int number, int op) override
                {
                    return world_.dfaQuery(key, n, number, op);
                }

                bool dfaQueryNextPosition(int op) override
                {
                    return world_.dfaQueryNextPosition(op);
                }

                bool dfaStepLock(void *record, std::size_t n, int op, int lock) override
                {
                    return world_.dfaStepLock(record, n, op, lock);
                }

                bool dfaAcqLock(void *record, std::size_t n, const void *key, std::size_t kn, int number, int op,
                                int lock) override
                {
                    return world_.dfaAcqLock(record, n, key, kn, number, op, lock);
                }

                std::uint32_t dfaAbs() override
                {
                    return world_.dfaAbs();
                }

                bool dfaAcqAbsLock(void *record, std::size_t n, std::uint32_t pos, int key, int lock) override
                {
                    return world_.dfaAcqAbsLock(record, n, pos, key, lock);
                }

                void dfaGetAbsLock(void *record, std::uint32_t pos, int key, int lock) override
                {
                    world_.dfaGetAbsLock(record, pos, key, lock);
                }

                bool dfaUpdateDup(const void *record, std::size_t n) override
                {
                    return world_.dfaUpdateDup(record, n);
                }

                bool dfaInsertDup(const void *record, std::size_t n) override
                {
                    return world_.dfaInsertDup(record, n);
                }

                bool dfaInsertVariable(const void *record, std::size_t n) override
                {
                    return world_.dfaInsertVariable(record, n);
                }

                void dfaDelete() override
                {
                    world_.dfaDelete();
                }

                void internal_error(std::string_view message, int user) override
                {
                    world_.internal_error(message, user);
                }

                void shocst(std::string_view title, std::string_view message) override
                {
                    world_.shocst(title, message);
                }

            private:
                WorldRuntime &world_;
                CommandInput input_;
                PlayerCommandHost &host_;
                std::string buffer_;
                std::optional<OriginalHelpCatalog> originalCatalog_;
        };

    } // namespace

    void displayPlayerHelp(WorldRuntime &world, const std::string &line, const char *topic, PlayerCommandHost &host,
                           std::string_view prefix)
    {
        HelpAdapter adapter(world, line, host, prefix);
        ActionTableAdapter table(world);
        ActionNameIndex actions;
        initialize_ljngame_actions(actions, table);
        help_text(topic, adapter, actions, {}, world.currencyNames());
    }

} // namespace wccmmud::runtime

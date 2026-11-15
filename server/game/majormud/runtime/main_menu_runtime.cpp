#include "main_menu_runtime.hpp"
#include "compiled_text_messages.hpp"
#include "menu_methods.hpp"
#include "utility_methods.hpp"
#include "native_dependency.hpp"
#include "session_entry_adapter_base.hpp"
#include "command_input.hpp"
#include "character_methods.hpp"
#include "player_methods.hpp"
#include "diagnostic_methods.hpp"
#include "runtime_helpers.hpp"
#include "misc_methods.hpp"
#include "host_text.hpp"
#include "room_command_runtime.hpp"
#include "lifecycle_command_runtime.hpp"
#include "help_runtime.hpp"
#include "host_date.hpp"
#include "support_methods.hpp"
#include "session_callbacks.hpp"
#include "user_xref_methods.hpp"
#include "addon_methods.hpp"
#include <cctype>
#include <algorithm>
#include <cstring>
#include <cstdio>
#include <fstream>
#include <cstdlib>
#include <iterator>
#include <array>
#include <filesystem>

namespace wccmmud::runtime
{
    struct HostFileListing
    {
            std::ifstream file;
            std::string pending;
            std::string pausePrompt;
            int rows = 0;
            bool eof = false;
    };

    namespace
    {
        class ListingReturn final : public ReleaseNoteRuntime
        {
            public:
                ListingReturn(PlayerCommandHost &host, std::string &output)
                    : host_(host), output_(output),
                      view_{0, 1, host.peers.at(host.currentUser).state->host.substateAt1C}
                {
                }

                int currentUser() const override
                {
                    return host_.currentUser;
                }

                HostUserView &currentUserView() override
                {
                    return view_;
                }

                std::int32_t gameModule() const override
                {
                    return 1;
                } // Standalone module mapping.

                void setInputHandler(int user, int parameter, int handler) override
                {
                    host_.peers.at(user).state->pagination = {parameter, handler, 0, {}};
                }

                void append(std::string_view text) override
                {
                    output_.append(text);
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

                void finish()
                {
                    end_release_note_listing(*this);
                    host_.peers.at(currentUser()).state->host.substateAt1C = view_.substateAt1C;
                }

            private:
                PlayerCommandHost &host_;
                std::string &output_;
                HostUserView view_;
        };

        void finishListing(PlayerCommandHost &host, std::string &output)
        {
            auto &listing = host.peers.at(host.currentUser).state->fileListing;
            if (listing)
            {
                listing->file.close();
            }
            listing.reset();
            ListingReturn callback(host, output);
            callback.finish();
            host.emit(host.currentUser, output);
            output.clear(); // WG transfer caller owns outprf.
        }

        bool readListingChunk(HostFileListing &listing)
        {
            if (!listing.pending.empty())
            {
                return true;
            }
            if (listing.eof)
            {
                return false;
            }
            std::string chunk;
            // FILEXFER ftfxrl uses text-mode fgets(...,257): CR/LF translation and
            // Ctrl-Z EOF precede the 256-character chunk bound.
            while (chunk.size() < 256)
            {
                const auto next = listing.file.get();
                if (next == std::char_traits<char>::eof() || next == 0x1a)
                {
                    listing.eof = true;
                    break;
                }
                auto byte = static_cast<char>(next);
                if (byte == '\r' && listing.file.peek() == '\n')
                {
                    listing.file.get();
                    byte = '\n';
                }
                chunk.push_back(byte);
                if (byte == '\n')
                {
                    break;
                }
            }
            chunk.resize(std::strlen(chunk.c_str())); // ftfxrl returns strlen, not bytes read.
            if (chunk.empty())
            {
                listing.eof = true;
                return false;
            }
            const bool newline = chunk.back() == '\n';
            if (newline)
            {
                chunk.pop_back();
                depadText(chunk);
            }
            for (std::size_t i = 0; i < chunk.size(); ++i)
            {
                // WG BBS escapes; ~} is also observed in the native file capture.
                if (chunk[i] == '~' && i + 1 < chunk.size() &&
                    std::string_view("~}|]").find(chunk[i + 1]) != std::string_view::npos)
                {
                    ++i;
                }
                listing.pending.push_back(chunk[i]);
            }
            if (newline)
            {
                listing.pending.push_back('\r');
            }
            return !listing.pending.empty() || readListingChunk(listing);
        }

        void sendListingPage(PlayerCommandHost &host, std::string &output, bool nonstop = false)
        {
            const auto listing = host.peers.at(host.currentUser).state->fileListing;
            std::string body;
            int rows = 0;
            while (readListingChunk(*listing))
            {
                const auto byte = listing->pending.front();
                listing->pending.erase(0, 1);
                body.push_back(byte);
                if (byte == '\r' && !nonstop && ++rows >= listing->rows && readListingChunk(*listing))
                {
                    host.transmitBbs(host.currentUser, body);
                    host.transmitBbs(host.currentUser, listing->pausePrompt);
                    return;
                }
            }
            host.transmitBbs(host.currentUser, body);
            finishListing(host, output);
        }

        void startReleaseListing(WorldRuntime &world, const char *filename, PlayerCommandHost &host,
                                 std::string &output)
        {
            auto &state = *host.peers.at(host.currentUser).state;
            auto listing = std::make_shared<HostFileListing>();
            const auto *configured = std::getenv("WCCMMUD_LISTING_ROOT");
            const auto root = configured && *configured ? std::filesystem::u8path(configured) : world.data.directory();
            listing->file.open(root / filename, std::ios::binary);
            if (!listing->file)
            {
                output += "\x1b[0m\r\x1b[1;35m***  NO FILES DOWNLOADED  ***\r\rCannot find the ASCII file ";
                output += filename;
                output += ".\r";
                finishListing(host, output);
                return;
            }
            listing->rows = state.pagination.third;
            listing->pausePrompt = state.pagination.prompt;
            if (listing->rows <= 0 || listing->pausePrompt.empty())
            {
                throw NativeDependencyError("File listing requires its native btuxnf pause setup");
            }
            state.fileListing = listing;
            output += '\r';
            host.emit(host.currentUser, output);
            output.clear();
            sendListingPage(host, output);
        }

        using TextMessages = std::array<std::string, 10>;

        TextMessages textMessages()
        {
            TextMessages result;
            const auto *configured = std::getenv("WCCMMUD_TEXT_MCV");
            if (!configured || !*configured)
            {
                for (unsigned i = 0; i < result.size(); ++i)
                {
                    result[i] = compiled_text::messages[i];
                }
                return result;
            }
            std::ifstream input(std::filesystem::u8path(configured), std::ios::binary);
            if (!input)
            {
                throw NativeDependencyError("Cannot open the configured WCCTEXT message bank");
            }
            const std::string bytes{std::istreambuf_iterator<char>(input), {}};
            const auto word = [&](std::size_t offset, unsigned size)
            {
                std::uint32_t value = 0;
                for (unsigned i = 0; i < size; ++i)
                {
                    value |= static_cast<std::uint32_t>(static_cast<unsigned char>(bytes.at(offset + i))) << (i * 8);
                }
                return value;
            };
            if (bytes.size() < 8 || word(bytes.size() - 4, 2) != 1 || word(bytes.size() - 2, 2) != 10)
            {
                throw NativeDependencyError("WCCTEXT requires one language and ten messages");
            }
            const auto table = word(bytes.size() - 8, 4);
            if (table > bytes.size() - 8 || bytes.size() - 8 - table < 44)
            {
                throw NativeDependencyError("Invalid WCCTEXT offset table");
            }
            const auto end = bytes.find('\0');
            if (end == std::string::npos || bytes.substr(0, end) != "English/ANSI")
            {
                throw NativeDependencyError("WCCTEXT requires the target English/ANSI bank");
            }
            auto cursor = end + 1;
            unsigned index = 0;
            for (auto &text : result)
            {
                if (word(table + 4 * index++, 4) != cursor)
                {
                    throw NativeDependencyError("WCCTEXT message offset mismatch");
                }
                const auto last = bytes.find('\0', cursor);
                if (last == std::string::npos || last >= table)
                {
                    throw NativeDependencyError("Truncated WCCTEXT message bank");
                }
                text.assign(bytes, cursor, last - cursor);
                cursor = last + 1;
            }
            if (cursor != table || word(table + 40, 4) != cursor)
            {
                throw NativeDependencyError("WCCTEXT message terminator mismatch");
            }
            return result;
        }

        void appendMessage(std::string &output, const TextMessages &messages, int number, std::string_view substitution)
        {
            if (number < 0 || number >= static_cast<int>(messages.size()))
            {
                throw NativeDependencyError("Unbound WCCTEXT message number");
            }
            const auto &text = messages[number];
            for (std::size_t i = 0; i < text.size(); ++i)
            {
                // WG MCV keeps CR/LF as two line breaks, unlike ordinary PRF folding.
                if (text[i] == '~' && i + 1 < text.size() &&
                    std::string_view("~}|]").find(text[i + 1]) != std::string_view::npos)
                {
                    // Target message8 contains "~}". Original WGS emits just "}";
                    // the supplied MSGRDR getvalbuf also defines these escaped bytes.
                    output.push_back(text[++i]);
                }
                else if (text[i] == '\r' && i + 1 < text.size() && text[i + 1] == '\n')
                {
                    output.append("\r\r");
                    ++i;
                }
                else if (text[i] == '%' && i + 1 < text.size())
                {
                    if (text[i + 1] == '%')
                    {
                        output.push_back('%');
                        ++i;
                    }
                    else if (text[i + 1] == 's' && number == 8)
                    {
                        output.append(substitution);
                        ++i;
                    }
                    else
                    {
                        throw NativeDependencyError("Unsupported WCCTEXT format conversion");
                    }
                }
                else
                {
                    output.push_back(text[i]);
                }
            }
        }

        class MenuStoredPlayers final : public StoredPlayerRecords
        {
            public:
                explicit MenuStoredPlayers(PlayerCommandHost &host) : host_(host)
                {
                }

                bool loadByAccount(const char *account, PlayerRecord &player) override
                {
                    if (!host_.store)
                    {
                        throw NativeDependencyError("Menu eligibility requires the player store");
                    }
                    const auto *stored = account ? host_.store->find(account) : nullptr;
                    if (!stored)
                    {
                        return false;
                    }
                    player = *stored;
                    return true;
                }

                bool update(const PlayerRecord &player) override
                {
                    if (!host_.store)
                    {
                        throw NativeDependencyError("Menu race change requires the player store");
                    }
                    if (!host_.store->replaceNative(player))
                    {
                        return false;
                    }
                    if (host_.mirrorStoredPlayer)
                    {
                        host_.mirrorStoredPlayer(player);
                    }
                    return true;
                }

            private:
                PlayerCommandHost &host_;
        };

        class MenuRenderer final : public MainMenuRuntime
        {
            public:
                MenuRenderer(WorldRuntime &world, PlayerCommandHost &host, std::string &output)
                    : world_(world), host_(host), output_(output), messages_(textMessages()), players_(host)
                {
                }

                int currentUser() const override
                {
                    return host_.currentUser;
                }

                void append(std::string_view text) override
                {
                    output_.append(text);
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

                void selectGameMessageBlock() override
                {
                }

                void resetMessageBlock() override
                {
                }

                void appendMessage(std::int32_t n, std::string_view substitution) override
                {
                    runtime::appendMessage(output_, messages_, n, substitution);
                }

                std::string_view userAccount(int user) const override
                {
                    const auto account = host_.peers.at(user).account;
                    if (account.empty())
                    {
                        throw NativeDependencyError("Menu requires stable WG account identity");
                    }
                    return account;
                }

                bool canUserChangeRace(std::string_view account, std::int32_t &minutes) override
                {
                    const std::string terminated(account);
                    std::uint32_t remaining = 0;
                    const bool result =
                        can_user_change_race(terminated.c_str(), &remaining,
                                             static_cast<std::uint32_t>(world_.ini.raceChangeDuration), players_);
                    std::memcpy(&minutes, &remaining, sizeof minutes);
                    return result;
                }

                bool raceAndClassChangeEnabled() const override
                {
                    return world_.ini.enableClassChange != 0;
                }

                bool userIsSysop(int user) const override
                {
                    return host_.peers.at(user).state->access.sysopAt01 != 0;
                }

                std::uint8_t tournamentMode() const override
                {
                    return world_.settings.combatRoomPolicy;
                }

            private:
                WorldRuntime &world_;
                PlayerCommandHost &host_;
                std::string &output_;
                TextMessages messages_;
                MenuStoredPlayers players_;
        };
    } // namespace

    void appendOriginalTextMessage(std::string &output, int number, std::string_view substitution)
    {
        appendMessage(output, textMessages(), number, substitution);
    }

    void displaySharedMainMenu(WorldRuntime &world, int user, PlayerCommandHost &host, std::string &output)
    {
        MenuRenderer renderer(world, host, output);
        prf_menu(user, world.addonRegistry, renderer);
    }

    namespace
    {
        // Reuse ljngame_sttrou's branch order. Unbound maintenance/import paths remain
        // explicit dependencies, rather than substitutes for recovered native calls.
        class MenuInput final : public UnsupportedSessionEntryAdapter,
                                public CreatePlayerRuntime,
                                public DynamicPlayerStats,
                                public CharacterRuntime,
                                public TopTenRuntime
        {
            public:
                MenuInput(WorldRuntime &world, const std::string &line, RandomSource &random, PlayerCommandHost &host)
                    : world_(world), host_(host), random_(random), input_(world.hostInput), players_(host)
                {
                    input_.assign(line);
                }

                int currentUser() const override
                {
                    return host_.currentUser;
                }

                void append(std::string_view text) override
                {
                    output_.append(text);
                }

                void tell_user(int user) override
                {
                    if (helpBodyReturned_ && host_.rememberHelpReturnText)
                    {
                        host_.rememberHelpReturnText(user, output_);
                    }
                    host_.emit(user, output_);
                    output_.clear();
                }

                void clrprf() override
                {
                    output_.clear();
                }

                void flush()
                {
                    if (!output_.empty())
                    {
                        tell_user(currentUser());
                    }
                }

                SessionEntryHostUser &currentHostUser() override
                {
                    return hostUser(currentUser());
                }

                SessionEntryHostUser &hostUser(int user) override
                {
                    return host_.peers.at(user).state->host;
                }

                SessionEntryAccess &access(int user) override
                {
                    return host_.peers.at(user).state->access;
                }

                SessionEntryScratch &scratch(int user) override
                {
                    return host_.peers.at(user).state->scratch;
                }

                int argumentCount() const override
                {
                    return input_.count();
                }

                char *argument(int index) override
                {
                    return input_.argument(static_cast<std::size_t>(index));
                }

                const char *argument(int index) const override
                {
                    return input_.argument(static_cast<std::size_t>(index));
                }

                const char *input() const override
                {
                    return input_.input();
                }

                const char *currentAccount() const override
                {
                    return host_.peers.at(currentUser()).account.data();
                }

                const char *accountName(int user) override
                {
                    return host_.peers.at(user).account.data();
                }

                std::uint8_t accountFlagsAtD0() const override
                {
                    return 1;
                } // Standalone ANSI account policy.

                int upperByte(std::uint8_t byte) override
                {
                    return std::toupper(byte);
                }

                std::int32_t decimalLong(const char *text) override
                {
                    return static_cast<std::int32_t>(std::strtol(text, nullptr, 10));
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

                void restoreInput() override
                {
                    input_.restore();
                }

                void restoreInputTransfer() override
                {
                } // No WG transferred-input buffer in TCP host.

                void diagnosticDisplay(std::int32_t) override
                {
                }

                bool invalidGlobal() override
                {
                    return false;
                }

                int globalHandlerCount() const override
                {
                    return 0;
                }

                void beginPolling(int user, SessionEntryPolling) override
                {
                    hostUser(user).pollingCallbackAt48 = 1;
                }

                void stopPolling(int user) override
                {
                    hostUser(user).pollingCallbackAt48 = 0;
                }

                void clearUserItemXrefStatus() override
                {
                    clear_user_item_cross_reference_status(world_.userItemXrefStatus.status.data());
                }

                void beginUserXref() override
                {
                    startXref(UserXrefKind::deletedUsers);
                }

                void beginUserItemXref() override
                {
                    startXref(UserXrefKind::limitedItems);
                }

                void selectMessageBank(std::uintptr_t bank) override
                {
                    gameBank_ = bank == 2;
                }

                void resetMessageBank() override
                {
                    gameBank_ = false;
                }

                void appendMessage(std::int32_t number) override
                {
                    if (gameBank_)
                    {
                        appendOriginalTextMessage(output_, number);
                    }
                    else if (number == 79)
                    {
                        append(" \r"); // Original LEAVEMNU in WCCMMUD.MCV.
                    }
                    else
                    {
                        throw NativeDependencyError("Unbound module menu message");
                    }
                }

                bool hasKey(const char *key) override
                {
                    // Authentication and persistence are explicit standalone policies.
                    // Other WG class keys are still supplied by the host's key service.
                    const std::string_view name = key ? key : "";
                    if (name == "standalone.play")
                    {
                        return true;
                    }
                    if (name == "standalone.save")
                    {
                        return host_.persistentCharacterKey;
                    }
                    if (name == "standalone.sysop")
                    {
                        return access(currentUser()).sysopAt01 != 0;
                    }
                    return host_.hasKey && host_.hasKey(currentUser(), name);
                }

                void btuxnf(int user, int second, int handler) override
                {
                    btuxnf(user, second, handler, 0, "");
                }

                void btuxnf(int user, int second, int handler, int fourth, const char *prompt) override
                {
                    host_.peers.at(user).state->pagination = {second, handler, fourth, prompt ? prompt : ""};
                }

                PlayerRecord *getPlayer(int user) override
                {
                    return get_player(user);
                }

                PlayerRecord *get_player(int user) override
                {
                    return lookupNativePlayerSlot(host_, user,
                                                  [this](std::string_view text, int recipient)
                                                  { world_.internal_error(text, recipient); });
                }

                void clearPlayer(int user) override
                {
                    if (auto *p = get_player(user))
                    {
                        std::memset(p, 0, sizeof *p);
                    }
                }

                void mainMenu(int user) override
                {
                    displaySharedMainMenu(world_, user, host_, output_);
                }

                void cleanupWhenUserLeaves(int user) override
                {
                    cleanupSharedUser(world_, user, random_, host_);
                }

                void restoreFullscreenHost(int) override
                {
                } // Standalone terminal never enters WG fullscreen mode.

                char *acquireTextBuffer() override
                {
                    return reinterpret_cast<char *>(acquire_fixed_buffer_256(world_.sessionTextBuffers));
                }

                void releaseTextBuffer(char *buffer) override
                {
                    release_fixed_buffer_256(reinterpret_cast<FixedBuffer256 *>(buffer), world_.sessionTextBuffers);
                }

                int terminalCount() const override
                {
                    return static_cast<int>(host_.peers.size());
                }

                bool isActiveGameUser(int user) override
                {
                    const auto *state = host_.peers.at(user).state;
                    return state && state->host.substateAt1C >= 0x82;
                }

                std::int32_t loadPlayer(int user) override
                {
                    if (!host_.prepareMenuPlayer)
                    {
                        throw NativeDependencyError("Menu entry requires a live player slot");
                    }
                    host_.peers.at(user).player = host_.prepareMenuPlayer(user);
                    return loadSharedPlayer(world_, user, random_, host_);
                }

                void createPlayer(int user) override
                {
                    if (!host_.store)
                    {
                        throw NativeDependencyError("Character creation requires generic records");
                    }
                    create_player(user, *host_.store, *this);
                }

                PlayerCreationScratch &creationScratch(int user) override
                {
                    return host_.peers.at(user).state->creation;
                }

                std::uint16_t today() override
                {
                    return host_.today();
                }

                void setCurrentUserAlias(std::string_view alias) override
                {
                    host_.peers.at(currentUser()).state->userAlias = alias;
                }

                void setCurrentUserDailyValue(std::uint8_t value) override
                {
                    host_.peers.at(currentUser()).state->userDailyValue = value;
                }

                std::uint8_t accountSex(int user) override
                {
                    return host_.peers.at(user).state->accountSex;
                }

                void depad(std::string &text) override
                {
                    depadText(text);
                }

                void update_dynamic_stats(PlayerRecord *player) override
                {
                    wccmmud::update_dynamic_stats(player, world_.content, world_.content, world_.content,
                                                  world_.content);
                }

                void rollStats(int user) override
                {
                    roll_stats(user, *this, world_.content, world_.content, world_.content, world_.content, *this,
                               world_.content, *this);
                }

                void editCharacterStats(bool creation) override
                {
                    host_.editCharacterStats(currentUser(), creation);
                }

                bool setPlayerRaceIfValid(int user, std::uint16_t race) override
                {
                    return set_player_race_if_valid(user, race, *this, world_);
                }

                bool setPlayerClassIfValid(int user, std::uint16_t profession) override
                {
                    return set_player_class_if_valid(user, profession, *this, world_);
                }

                void displayRaceList(bool filtered) override
                {
                    display_race_list(filtered, world_, static_cast<SessionEntryRuntime &>(*this));
                }

                void displayClassList(bool filtered) override
                {
                    display_class_list(filtered, world_, static_cast<SessionEntryRuntime &>(*this));
                }

                void displayOnlyTopTen() override
                {
                    if (!host_.rankings)
                    {
                        throw NativeDependencyError("Menu T requires the shared native top-list cache");
                    }
                    display_only_topten(*host_.rankings, static_cast<TopTenRuntime &>(*this));
                }

                void displayTopGangs(int count) override
                {
                    display_top_gangs(count, world_.gangs, static_cast<GangDisplayRuntime &>(*this));
                }

                void displayScanOfUsers(bool extended) override
                {
                    displaySharedPlayerReport(world_, currentUser(),
                                              extended ? PlayerReport::users : PlayerReport::ordinaryUsers, random_,
                                              host_, output_);
                }

                void listFileWithReleaseNoteCallback(const char *filename) override
                {
                    startReleaseListing(world_, filename, host_, output_);
                }

                void listAddonCodes() override
                {
                    struct Adapter final : AddonCodesRuntime
                    {
                            MenuInput &menu;

                            explicit Adapter(MenuInput &value) : menu(value)
                            {
                            }

                            int currentUser() const override
                            {
                                return menu.currentUser();
                            }

                            void append(std::string_view value) override
                            {
                                menu.append(value);
                            }

                            void tell_user(int user) override
                            {
                                menu.tell_user(user);
                            }

                            void clrprf() override
                            {
                                menu.clrprf();
                            }

                            void setCurrentUserSubstate(std::int32_t value) override
                            {
                                menu.currentHostUser().substateAt1C = value;
                            }
                    } adapter(*this);

                    display_addon_codes(adapter);
                }

                std::uintptr_t openFile(const char *filename, const char *mode) override
                {
                    return reinterpret_cast<std::uintptr_t>(std::fopen(filename, mode));
                }

                void writeAddonFileLine(std::uintptr_t file, const char *format, std::int32_t addon,
                                        const char *code) override
                {
                    std::fprintf(reinterpret_cast<std::FILE *>(file), format, static_cast<long>(addon), code);
                }

                void closeFile(std::uintptr_t file) override
                {
                    std::fclose(reinterpret_cast<std::FILE *>(file));
                }

                void clearAddonCommandMap() override
                {
                    clear_addon_command_map(world_.addonCommands);
                }

                const char *getClassName(std::uint32_t number) override
                {
                    return get_class_name(number, world_);
                }

                const ClassRecord *get_class_data(std::uint32_t number) override
                {
                    return world_.content.get_class_data(number);
                }

                TopTenReportState &topTenState(int user) override
                {
                    return host_.peers.at(user).state->topTen;
                }

                void setHostSubstate(int user, std::int32_t substate) override
                {
                    hostUser(user).substateAt1C = substate;
                }

                void prfPrompt(int user) override
                {
                    append(host_.prompt(user));
                }

                bool experienceColumnEnabled() const override
                {
                    return world_.settings.showTopExperience;
                }

                bool currentUserIsSysop() const override
                {
                    // The gang report's native gate is the diagnostic byte at +0.
                    return host_.peers.at(currentUser()).state->access.diagnosticAt00 != 0;
                }

                bool forceExperienceColumn() const override
                {
                    return world_.ini.expInTopGang != 0;
                }

                std::string formatPackedDate(std::uint16_t date) override
                {
                    return formatEuropeanHostDate(date);
                }

                std::int32_t atol(const char *text) override
                {
                    return static_cast<std::int32_t>(std::strtol(text, nullptr, 10));
                }

                std::int32_t maximumTopCount() const override
                {
                    return world_.settings.maximumTopCount;
                }

                bool canExceedTopLimit() const override
                {
                    return host_.peers.at(currentUser()).state->access.sysopAt01 != 0;
                }

                bool canChangeRace(const char *account) override
                {
                    return can_user_change_race(account, nullptr,
                                                static_cast<std::uint32_t>(world_.ini.raceChangeDuration), players_);
                }

                bool oneTimeRaceChange(const char *account, std::int16_t race) override
                {
                    return one_time_race_change(account, static_cast<std::uint16_t>(race), players_, world_);
                }

                bool oneTimeClassChange(const char *account, std::int16_t profession) override
                {
                    return one_time_class_change(account, static_cast<std::uint16_t>(profession), players_, world_);
                }

                void helpText(const char *topic) override
                {
                    std::string prior;
                    prior.swap(output_);
                    displayPlayerHelp(world_, "", topic, host_, prior);
                    helpBodyReturned_ = true;
                }

                bool dispatchAddonCommand() override
                {
                    return addon_handles_command(world_.addonRegistry);
                }

            private:
                void startXref(UserXrefKind kind)
                {
                    struct Adapter final : UserXrefRuntime
                    {
                            MenuInput &menu;

                            explicit Adapter(MenuInput &owner) : menu(owner)
                            {
                            }

                            int currentUser() const override
                            {
                                return menu.currentUser();
                            }

                            std::int32_t &currentUserSubstate() override
                            {
                                return menu.currentHostUser().substateAt1C;
                            }

                            void append(std::string_view value) override
                            {
                                menu.append(value);
                            }

                            void tell_user(int user) override
                            {
                                menu.tell_user(user);
                            }

                            void clrprf() override
                            {
                                menu.clrprf();
                            }

                            void beginPolling(int user, UserXrefKind callback) override
                            {
                                menu.hostUser(user).pollingCallbackAt48 =
                                    callback == UserXrefKind::deletedUsers ? 0x0045f7d3u : 0x0045fb56u;
                            }
                    } adapter(*this);

                    UserXrefState state{world_.xrefDeletionPending, world_.userItemXrefStatus.status};
                    if (kind == UserXrefKind::deletedUsers)
                    {
                        begin_user_xref(state, adapter);
                    }
                    else
                    {
                        begin_user_item_xref(state, adapter);
                    }
                }

                WorldRuntime &world_;
                PlayerCommandHost &host_;
                RandomSource &random_;
                CommandInput &input_;
                MenuStoredPlayers players_;
                std::string output_;
                bool gameBank_ = false;
                bool helpBodyReturned_ = false;
        };
    } // namespace

    std::uint32_t handleSharedMainMenuInput(WorldRuntime &world, const std::string &line, RandomSource &random,
                                            PlayerCommandHost &host)
    {
        MenuInput runtime(world, line, random, host);
        SessionEntryState state;
        state.moduleMessageBank = 1;
        state.gameMessageBank = 2;
        state.maximumUsers = host.maximumConcurrentGameUsers;
        state.playKey = "standalone.play";
        state.characterSaveKey = "standalone.save";
        state.sysopKey = "standalone.sysop";
        state.restrictedKey = "standalone.restricted";
        state.unpaidLevelExemptionKey = "standalone.level-exempt";
        state.changeClassAfterRace = world.ini.enableClassChange;
        state.combatRoomPolicy = world.settings.combatRoomPolicy;
        state.askEvilAlignment = world.settings.askLawfulAlignment;
        state.deleteDefunctUser = world.xrefDeleteConfirmed;
        state.deleteItemUser = world.xrefItemRemovalConfirmed;
        try
        {
            const auto result = ljngame_sttrou(state, runtime);
            world.xrefDeleteConfirmed = state.deleteDefunctUser;
            world.xrefItemRemovalConfirmed = state.deleteItemUser;
            runtime.flush();
            return result;
        }
        catch (const std::logic_error &error)
        {
            runtime.flush();
            throw NativeDependencyError(error.what());
        }
        catch (...)
        {
            runtime.flush();
            throw;
        }
    }

    void pollSharedUserXref(WorldRuntime &world, PlayerCommandHost &host)
    {
        const int user = host.currentUser;
        auto &hostUser = host.peers.at(user).state->host;
        if (hostUser.pollingCallbackAt48 != 0x0045f7d3u)
        {
            throw NativeDependencyError("Unsupported menu polling callback");
        }

        struct Adapter final : UserCleanupScanRuntime
        {
                WorldRuntime &world;
                PlayerCommandHost &host;
                std::string output;
                int selectedBlocks = 0;
                PlayerRecord selectedPlayer{};

                Adapter(WorldRuntime &w, PlayerCommandHost &h) : world(w), host(h)
                {
                }

                int currentUser() const override
                {
                    return host.currentUser;
                }

                void append(std::string_view value) override
                {
                    output.append(value);
                }

                void tell_user(int user) override
                {
                    host.emit(user, output);
                    output.clear();
                }

                void clrprf() override
                {
                    output.clear();
                }

                int hostSubstate(int user) const override
                {
                    return host.peers.at(user).state->host.substateAt1C;
                }

                void setHostSubstate(int user, int value) override
                {
                    host.peers.at(user).state->host.substateAt1C = value;
                }

                void prfWaitCycle() override
                {
                    prf_wait_cycle(world.xrefWaitCycle, *this);
                }

                void stopPolling(int user) override
                {
                    host.peers.at(user).state->host.pollingCallbackAt48 = 0;
                }

                void deleteOfflineUser(std::string_view) override
                {
                    throw NativeDependencyError("User-xref deletion requires original WGS capture");
                }

                void selectPlayerBlock() override
                {
                    world.dfaSetBlk(RecordTable::player);
                    ++selectedBlocks;
                }

                void selectAccountBlock() override
                {
                    throw NativeDependencyError("User-xref WG account block is unbound");
                }

                void restoreBlock() override
                {
                    world.dfaRstBlk();
                    --selectedBlocks;
                }

                const PlayerRecord *nextPlayer(std::string_view accountKey) override
                {
                    if (!host.store)
                    {
                        throw NativeDependencyError("User-xref player store is unavailable");
                    }
                    const auto rows = host.store->players();
                    if (rows.empty())
                    {
                        return nullptr;
                    }
                    const auto folded = [](std::string_view text)
                    {
                        std::string result;
                        for (unsigned char byte : text)
                        {
                            if (byte >= 128)
                            {
                                throw NativeDependencyError("User-xref non-ASCII Btrieve key collation is unverified");
                            }
                            result.push_back(static_cast<char>(std::tolower(byte)));
                        }
                        return result;
                    };
                    const auto after = folded(accountKey);
                    for (const auto &row : rows)
                    {
                        const auto current = folded(row.player.bbsName);
                        if (after.empty() || current > after)
                        {
                            selectedPlayer = row.player;
                            return &selectedPlayer;
                        }
                    }
                    return nullptr;
                }

                bool accountFor(std::string_view, XrefAccountView &) override
                {
                    throw NativeDependencyError("User-xref WG account lookup is unbound");
                }

                int daysSince(std::uint16_t) override
                {
                    throw NativeDependencyError("User-xref WG date conversion is unbound");
                }

                std::string dateText(std::uint16_t) override
                {
                    throw NativeDependencyError("User-xref WG date text is unbound");
                }
        } adapter(world, host);

        UserCleanupScanState state;
        const auto statusEnd =
            std::find(world.userItemXrefStatus.status.begin(), world.userItemXrefStatus.status.end(), '\0');
        state.currentAccount.assign(world.userItemXrefStatus.status.data(),
                                    static_cast<std::size_t>(statusEnd - world.userItemXrefStatus.status.begin()));
        state.deletionPending = world.xrefDeletionPending != 0;
        state.deletionConfirmed = world.xrefDeleteConfirmed != 0;
        state.suppressWaitCycle = world.xrefSuppressWaitCycle != 0;
        const auto syncShared = [&]
        {
            world.xrefDeletionPending = state.deletionPending ? 1 : 0;
            // Original strcpy writes the terminator and leaves the remaining
            // status tail unchanged; a 29-byte name reaches adjacent 0048BE5D.
            if (state.currentAccount.size() > 29)
            {
                throw NativeDependencyError("User-xref account exceeds native status storage");
            }
            for (std::size_t i = 0; i <= state.currentAccount.size(); ++i)
            {
                const char byte = i == state.currentAccount.size() ? '\0' : state.currentAccount[i];
                if (i < world.userItemXrefStatus.status.size())
                {
                    world.userItemXrefStatus.status[i] = byte;
                }
                else
                {
                    world.userItemXrefStatus.adjacentAt5D = byte;
                }
            }
        };
        try
        {
            xref_users_polling_routine(state, adapter);
        }
        catch (...)
        {
            while (adapter.selectedBlocks > 0)
            {
                adapter.restoreBlock();
            }
            syncShared();
            throw;
        }
        syncShared();
    }

    void continueSharedReleaseListing(std::string_view key, PlayerCommandHost &host)
    {
        const auto listing = host.peers.at(host.currentUser).state->fileListing;
        if (!listing)
        {
            return;
        }
        const auto value = key.empty() ? '\r' : key.front();
        if (value == '\x13' || value == '\x11')
        {
            return; // WG hpkrou leaves the pause intact.
        }
        std::string output;
        if (value == 'q' || value == 'Q')
        {
            // hpkrou echoes Q; the FTF abort footer precedes the DLL callback.
            host.transmitBbs(host.currentUser, std::string(1, value) + "\r\r");
            finishListing(host, output);
            return;
        }
        host.transmitExact(host.currentUser, std::string(listing->pausePrompt.size(), '\b'));
        sendListingPage(host, output, value == 'n' || value == 'N');
    }
} // namespace wccmmud::runtime

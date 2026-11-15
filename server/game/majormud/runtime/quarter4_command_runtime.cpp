#include "quarter4_command_runtime.hpp"
#include "target_search_diagnostics.hpp"
#include "player_command_runtime.hpp"
#include "player_store.hpp"
#include "command_input.hpp"
#include "chat_command_methods.hpp"
#include "group_command_methods.hpp"
#include "gang_command_methods.hpp"
#include "main_command_parser.hpp"
#include "action_helpers.hpp"
#include "action_table_adapter.hpp"
#include "party_methods.hpp"
#include "share_currency_methods.hpp"
#include "simple_command_methods.hpp"
#include "forget_methods.hpp"
#include "support_methods.hpp"
#include "related_methods.hpp"
#include "equipment_methods.hpp"
#include "native_dependency.hpp"
#include "native_colour_palette.hpp"
#include "monster_substring_matcher.hpp"
#include "logging_methods.hpp"
#include "mail_runtime.hpp"
#include "stored_player_table.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace wccmmud::runtime
{
    namespace
    {
        // Recovered command bodies own all gates/mutations. These callbacks share the
        // actual terminal records, world caches and session lists across commands.
        class Quarter4Adapter final : public ChatCommandRuntime,
                                      public PrivateMessageRuntime,
                                      public GroupCommandRuntime,
                                      public InviteCommandRuntime,
                                      public UninviteCommandRuntime,
                                      public GangRankRuntime,
                                      public CreateCommandRuntime,
                                      public GangMembershipRuntime,
                                      public PartyDisplayRuntime,
                                      public ActionCommandRuntime,
                                      public ActionListOutput,
                                      public ShareCommandRuntime,
                                      public ShareCurrencyRuntime,
                                      public ForgetRuntime,
                                      public PurgeCommandRuntime,
                                      public ForgiveRuntime,
                                      public ReusableBroadcastOutput,
                                      public OnlineGangDisplayRuntime,
                                      public GangMemberReportStore,
                                      public GangMemberReportRuntime,
                                      public ExperienceTrace
        {
            public:
                Quarter4Adapter(WorldRuntime &world, const std::string &line, PlayerCommandHost &host)
                    : world_(world), host_(host), localInput_(line),
                      input_(host.mailInput ? *host.mailInput : localInput_), names_(world.currencyNames()),
                      playerTable_(world, host)
                {
                    world_.forgottenUsers.heads.resize(host_.peers.size(), nullptr);
                }

                ChatCommandRuntime &chat()
                {
                    return *this;
                }

                GroupCommandRuntime &group()
                {
                    return *this;
                }

                ActionCommandRuntime &action()
                {
                    return *this;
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

                PartyDisplayRuntime &party()
                {
                    return *this;
                }

                int currentUser() const override
                {
                    return host_.currentUser;
                }

                int terminalCount() const override
                {
                    return static_cast<int>(host_.peers.size());
                }

                PlayerRecord *get_player(int user) override
                {
                    return lookupNativePlayerSlot(host_, user,
                                                  [this](std::string_view text, int recipient)
                                                  { world_.internal_error(text, recipient); });
                }

                HostUserView usroff(int user) override
                {
                    return user >= 0 && user < terminalCount() && host_.peers[user].state
                               ? HostUserView{0, 1, host_.peers[user].state->host.substateAt1C}
                               : HostUserView{};
                }

                std::int32_t gameModule() const override
                {
                    return 1;
                }

                std::uint8_t runtimeState(int) const override
                {
                    return 0;
                }

                const ClassRecord *get_class_data(std::uint32_t number) override
                {
                    return world_.content.get_class_data(number);
                }

                const RaceRecord *get_race_data(std::uint32_t number) override
                {
                    return world_.content.get_race_data(number);
                }

                const SpellRecord *get_spell_data(std::uint32_t number) override
                {
                    return world_.content.get_spell_data(number);
                }

                const ItemRecord *get_item_data(std::uint32_t number) override
                {
                    return world_.content.get_item_data(number);
                }

                const MonsterRecord *get_monster_data(std::uint32_t number) override
                {
                    return world_.get_monster_data(number);
                }

                const KnownMonsterRecord *get_known_monster_data(std::uint32_t number) override
                {
                    return world_.get_known_monster_data(number);
                }

                RoomRecord *get_room_data(std::uint32_t room, std::uint32_t map) override
                {
                    return world_.get_room_data(room, map);
                }

                int argumentCount() const override
                {
                    return input_.count();
                }

                const char *argument(int index) const override
                {
                    return index < 0 ? "" : input_.argument(index);
                }

                char *argument(int index) override
                {
                    return input_.argument(index);
                }

                const char *argument(std::size_t index) const override
                {
                    return input_.argument(index);
                }

                char *mutableArgument(int index) override
                {
                    return input_.argument(index);
                }

                std::uint32_t parseCommand(std::int32_t &command, const char *token) override
                {
                    std::string padded(token);
                    padded.resize(std::max<std::size_t>(16, padded.size() + 1), '\0');
                    return wccmmud::parse_command(command, padded.c_str());
                }

                const char *input() const override
                {
                    return input_.input();
                }

                void rstrin() override
                {
                    input_.restore();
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

                char *lastWord(char *text) override
                {
                    char *result = text;
                    for (char *cursor = text; *cursor; ++cursor)
                    {
                        if (std::isspace(static_cast<unsigned char>(*cursor)) && cursor[1] &&
                            !std::isspace(static_cast<unsigned char>(cursor[1])))
                        {
                            result = cursor + 1;
                        }
                    }
                    return result;
                }

                std::int32_t atol(const char *text) override
                {
                    return static_cast<std::int32_t>(std::strtol(text, nullptr, 10));
                }

                void append(std::string_view text) override
                {
                    if (cursor_ + text.size() > buffer_.size())
                    {
                        buffer_.resize(cursor_ + text.size());
                    }
                    std::copy(text.begin(), text.end(), buffer_.begin() + static_cast<std::ptrdiff_t>(cursor_));
                    cursor_ += text.size();
                }

                void tell_user(int user) override
                {
                    host_.emit(user, {buffer_.data(), cursor_});
                    cursor_ = 0;
                }

                void clrprf() override
                {
                    cursor_ = 0;
                }

                void flush()
                {
                    if (cursor_)
                    {
                        tell_user(currentUser());
                    }
                }

                std::size_t markOutput() const override
                {
                    return cursor_;
                }

                std::size_t bufferPosition() const override
                {
                    return cursor_;
                }

                void rewindOutput(std::size_t mark) override
                {
                    if (mark > buffer_.size())
                    {
                        throw std::logic_error("Invalid native social output mark");
                    }
                    cursor_ = mark;
                }

                void rewindBuffer(std::size_t mark) override
                {
                    rewindOutput(mark);
                }

                void prfPrompt(int user) override
                {
                    append(host_.prompt(user));
                }

                void prf_prompt(int user) override
                {
                    prfPrompt(user);
                }

                void transmit(int user, std::string_view text) override
                {
                    host_.transmitBbs(user, text);
                }

                std::int32_t maximumColourCategory() const override
                {
                    return 14;
                }

                std::string_view colourSequence(std::uint8_t category, std::uint8_t palette) const override
                {
                    return nativeColourSequence(category, palette);
                }

                std::string_view userColourPrefix(std::uint8_t palette) const override
                {
                    // The telepath receiver prefix reads off_48f150[palette] at 00457376.
                    return nativeColourSequence(13, palette);
                }

                void tell_room(std::uint32_t map, std::uint32_t room, int excluded, int second, int visibility,
                               std::uint8_t blind, std::uint8_t prompt, std::uint8_t colour) override
                {
                    wccmmud::tell_room(map, room, excluded, second, static_cast<std::uint8_t>(visibility), blind != 0,
                                       prompt != 0, colour, chat());
                }

                void tellRoom(std::uint32_t map, std::uint32_t room, int excluded) override
                {
                    tell_room(map, room, excluded, -1, 0, 1, 1, 0xff);
                }

                void tellGroup(std::uint8_t channel, int excluded) override
                {
                    tell_group(channel, excluded, group(), group(), *this);
                }

                void tellGang(const char *name) override
                {
                    tell_gang(name, group(), group(), group(), *this);
                }

                const char *playerNameForUser(int user) override
                {
                    return wccmmud::get_player_name(user, static_cast<InviteCommandRuntime &>(*this));
                }

                void formatGangPath(const char *sender, const char *message) override
                {
                    // The original passes a null name through to WG's prf; its null-%s
                    // policy is not yet known. Keep that external boundary explicit.
                    if (!sender || !message)
                    {
                        throw NativeDependencyError("BROADGANG host prf null-string policy unknown");
                    }
                    append(sender);
                    append(" gangpaths: ");
                    append("\x1b[[\x1b[0;33m| \b \b \b \b]");
                    append(message);
                    append("\r");
                }

                int getUserNumber(const char *name, bool exact) override
                {
                    return get_user_number(name, exact, group(), group(), group(), options_, group());
                }

                bool isUserForgotten(int recipient, int sender) override
                {
                    return is_user_forgotten(recipient, sender, world_.forgottenUsers, group(), group());
                }

                std::uint32_t findActionTarget(std::uint32_t room, std::uint32_t map, const char *query,
                                               std::int32_t &type, std::uint32_t &auxiliary, std::int32_t &ordinal,
                                               std::uint32_t flags) override
                {
                    std::string writable(query ? query : "");
                    auto bits = static_cast<std::uint32_t>(type);
                    int count = ordinal;
                    const auto result = find_action_target(room, map, writable.data(), &bits, &auxiliary, &count, flags,
                                                           options_, action());
                    type = static_cast<std::int32_t>(bits);
                    ordinal = count;
                    return result;
                }

                std::uint32_t findAnyActionTarget(std::uint32_t, std::uint32_t, const char *query,
                                                  std::int32_t &type) override
                {
                    MonsterSubstringMatcher monsterNames(world_);
                    auto &users = static_cast<OnlineGangDisplayRuntime &>(*this);
                    return find_any_action_target(query, &type, static_cast<GameSessions &>(users),
                                                  static_cast<PlayerRecords &>(users), world_.monsterCache,
                                                  monsterNames, group());
                }

                std::uint32_t findAnyActionTarget(std::uint32_t room, std::uint32_t map, const char *query,
                                                  std::uint8_t &type) override
                {
                    std::int32_t fullType = type;
                    const auto result = findAnyActionTarget(room, map, query, fullType);
                    type = static_cast<std::uint8_t>(fullType);
                    return result;
                }

                void removeFromGroup(int user) override
                {
                    remove_from_group(user, group(), group());
                }

                void savePlayer(int user) override
                {
                    if (!host_.save)
                    {
                        throw NativeDependencyError("Social command requires shared player persistence");
                    }
                    host_.save(user);
                }

                void clearGroupMessageState(int user) override
                {
                    host_.peers.at(user).state->groupMessageState = 0;
                }

                void setPartyInviterName(int user, const char *name) override
                {
                    host_.peers.at(user).state->partyInviterName = name ? name : "";
                }

                void stopFollowing(int user, int follower) override
                {
                    stop_following(user, follower, group());
                }

                bool gossipRestricted(int user) const override
                {
                    return host_.peers.at(user).state->access.keyAt03 != 0;
                }

                bool auctionRestricted(int user) const override
                {
                    return host_.peers.at(user).state->access.keyAt04 != 0;
                }

                bool profanityFilterEnabled() const override
                {
                    return world_.settings.profanityFilter;
                }

                bool containsProfanity(const char *text) override
                {
                    return world_.profanity.match(text) != 0;
                }

                void setHostSubstate(int user, std::int32_t value) override
                {
                    host_.peers.at(user).state->host.substateAt1C = value;
                }

                void setCurrentHostSubstate(std::int32_t value) override
                {
                    host_.peers.at(host_.currentUser).state->host.substateAt1C = value;
                }

                void setTerminalMode(int user, std::uint32_t value) override
                {
                    host_.peers.at(user).state->terminalTextSwitch = static_cast<int>(value);
                }

                std::uint16_t today() const override
                {
                    if (!host_.today)
                    {
                        throw NativeDependencyError("Gang creation requires the host packed date");
                    }
                    return host_.today();
                }

                void internalError(std::string_view message, int user) override
                {
                    reportInternalError(user, message);
                }

                void internalError(int user, const char *method) override
                {
                    world_.internal_error(method, user);
                }

                void displayGangMembers(const char *name, int user, bool onlineOnly) override
                {
                    if (onlineOnly)
                    {
                        display_online_gang_members(name, user, world_.gangs, group(), *this);
                    }
                    else
                    {
                        if (!host_.store)
                        {
                            throw NativeDependencyError("Gang member report requires shared player storage");
                        }
                        display_gang_members(name, user, world_.gangs, group(),
                                             static_cast<GangMemberReportStore &>(*this),
                                             static_cast<GangMemberReportRuntime &>(*this));
                    }
                }

                GangMemberReportState &gangMemberReportState(int user) override
                {
                    return host_.peers.at(user).state->gangMemberReport;
                }

                bool firstByReportKey(PlayerRecord &player, std::uint32_t &absolutePosition) override
                {
                    if (!host_.store)
                    {
                        throw NativeDependencyError("Gang member report requires shared player storage");
                    }
                    return host_.store->firstByReportKey(player, absolutePosition);
                }

                bool nextAfterAbsolute(std::uint32_t previousAbsolute, PlayerRecord &player,
                                       std::uint32_t &absolutePosition) override
                {
                    if (!host_.store)
                    {
                        throw NativeDependencyError("Gang member report requires shared player storage");
                    }
                    return host_.store->nextAfterAbsolute(previousAbsolute, player, absolutePosition);
                }

                bool acquireByCharacterName(PlayerRecord &player, const char *name, std::int32_t operation) override
                {
                    if (!host_.store)
                    {
                        throw NativeDependencyError("Offline gang removal requires shared player storage");
                    }
                    const auto *stored = host_.store->findByCharacterName(name ? name : "", operation);
                    if (!stored)
                    {
                        return false;
                    }
                    player = *stored;
                    return true;
                }

                void saveOfflineGangChange(PlayerRecord &player) override
                {
                    dfaSetBlk(RecordTable::player);
                    if (dfaQuery(&player, 30, 0, 0x37))
                    {
                        const auto position = dfaAbs();
                        dfaGetAbsLock(nullptr, position, 0, 0);
                        if (!dfaUpdateDup(&player, sizeof player))
                        {
                            internal_error("Failed (offgang) save player", -1);
                        }
                    }
                    else if (!dfaInsertDup(&player, sizeof player))
                    {
                        internal_error("Duplicate user (offgang)?", -1);
                    }
                    dfaRstBlk();
                }

                void beginPromoteLog() override
                {
                    open_mm_log(world_.nativeLog, world_.nativeLogRuntime);
                }

                void endPromoteLog() override
                {
                    close_mm_log(world_.nativeLog, world_.nativeLogRuntime);
                }

                bool privilegedCurrentUser() const override
                {
                    return host_.peers.at(currentUser()).state->access.sysopAt01 != 0;
                }

                void release(EvilEntry *node) override
                {
                    world_.releaseEvilEntry(node);
                }

                void updateAllowedWornItems(PlayerRecord &player, int user) override
                {
                    update_allowed_worn_items(player, user, group(), world_.content, world_.content, world_.content,
                                              world_.content, equipment_, group());
                }

                std::int32_t matchCurrency(const char *text) override
                {
                    // cmd_share uses the same configured plural-name table at 00480248.
                    const char *words[6]{};
                    for (std::size_t i = 0; i < 5; ++i)
                    {
                        words[i] = names_.plural[i].c_str();
                    }
                    return match_string(text, words, false, group());
                }

                std::uint32_t shareCurrency(int user, std::uint32_t amount, std::int32_t currency,
                                            bool withRoom) override
                {
                    return share_currency(user, amount, currency, withRoom, names_, *this);
                }

                bool searchDiagnosticsEnabled(int user) const override
                {
                    return host_.peers.at(user).state->access.diagnosticAt00 != 0;
                }

                void reportMissingInventoryItem(int user, std::uint32_t item) override
                {
                    char message[64]{};
                    std::snprintf(message, sizeof message, "find_item: Item not found: %d",
                                  static_cast<int>(static_cast<std::int32_t>(item)));
                    reportInternalError(user, message);
                }

                void reportInventorySearch(std::string_view line) override
                {
                    append(formatInventorySearchDiagnostic(line));
                    tell_user(currentUser());
                }

                void reportFindResult(int matches, std::uint32_t type, std::uint32_t result) override
                {
                    append(formatFindResultDiagnostic(matches, type, result));
                    tell_user(currentUser());
                }

                void reportMissingRoomMonster(std::uint32_t room, std::uint32_t map, std::uint32_t monster,
                                              bool hiddenPass) override
                {
                    if (hiddenPass)
                    {
                        reportInternalError(currentUser(), "fc_nomon");
                        return;
                    }
                    char message[64]{};
                    std::snprintf(message, sizeof message, "f_nomon %d/%d (%d) ",
                                  static_cast<int>(static_cast<std::int32_t>(room)),
                                  static_cast<int>(static_cast<std::int32_t>(map)),
                                  static_cast<int>(static_cast<std::int32_t>(monster)));
                    reportInternalError(currentUser(), message);
                }

                std::string formatActionText(std::string_view format,
                                             const std::vector<std::string_view> &arguments) override
                {
                    std::string values[4];
                    if (arguments.size() > 4)
                    {
                        throw NativeDependencyError("Action formatter received an unsupported native argument count");
                    }
                    for (std::size_t i = 0; i < arguments.size(); ++i)
                    {
                        values[i] = arguments[i];
                    }
                    const std::string terminated(format);
                    const auto length = std::snprintf(nullptr, 0, terminated.c_str(), values[0].c_str(),
                                                      values[1].c_str(), values[2].c_str(), values[3].c_str());
                    if (length < 0)
                    {
                        throw NativeDependencyError("Host action format conversion failed");
                    }
                    std::vector<char> bytes(static_cast<std::size_t>(length) + 1);
                    std::snprintf(bytes.data(), bytes.size(), terminated.c_str(), values[0].c_str(), values[1].c_str(),
                                  values[2].c_str(), values[3].c_str());
                    return {bytes.data(), static_cast<std::size_t>(length)};
                }

                void dfaSetBlk(RecordTable table) override
                {
                    playerTable_.dfaSetBlk(table);
                }

                void dfaRstBlk() override
                {
                    playerTable_.dfaRstBlk();
                }

                bool dfaQuery(const void *k, std::size_t n, int key, int op) override
                {
                    return playerTable_.dfaQuery(k, n, key, op);
                }

                bool dfaQueryNextPosition(int op) override
                {
                    return playerTable_.dfaQueryNextPosition(op);
                }

                bool dfaStepLock(void *r, std::size_t n, int op, int lock) override
                {
                    return playerTable_.dfaStepLock(r, n, op, lock);
                }

                bool dfaAcqLock(void *r, std::size_t n, const void *k, std::size_t kn, int key, int op,
                                int lock) override
                {
                    return playerTable_.dfaAcqLock(r, n, k, kn, key, op, lock);
                }

                std::uint32_t dfaAbs() override
                {
                    return playerTable_.dfaAbs();
                }

                bool dfaAcqAbsLock(void *r, std::size_t n, std::uint32_t pos, int key, int lock) override
                {
                    return playerTable_.dfaAcqAbsLock(r, n, pos, key, lock);
                }

                void dfaGetAbsLock(void *r, std::uint32_t pos, int key, int lock) override
                {
                    playerTable_.dfaGetAbsLock(r, pos, key, lock);
                }

                bool dfaUpdateDup(const void *r, std::size_t n) override
                {
                    return playerTable_.dfaUpdateDup(r, n);
                }

                bool dfaInsertDup(const void *r, std::size_t n) override
                {
                    return playerTable_.dfaInsertDup(r, n);
                }

                bool dfaInsertVariable(const void *r, std::size_t n) override
                {
                    return playerTable_.dfaInsertVariable(r, n);
                }

                void dfaDelete() override
                {
                    playerTable_.dfaDelete();
                }

                void internal_error(std::string_view m, int user) override
                {
                    reportInternalError(user, m);
                }

                void shocst(std::string_view a, std::string_view b) override
                {
                    playerTable_.shocst(a, b);
                }

                GangInvitationList &invitations()
                {
                    if (!host_.gangInvitations)
                    {
                        throw NativeDependencyError("Gang commands require the shared invitation list");
                    }
                    return *host_.gangInvitations;
                }

                void displayParty(int user)
                {
                    display_party(user, party());
                }

                void removeGang(int user, const char *name)
                {
                    remove_from_gang(user, name, group(), world_.gangs, invitations(), group(), group());
                }

                void displayActions()
                {
                    ActionTableAdapter table(world_);
                    ActionNameIndex index;
                    initialize_ljngame_actions(index, table);
                    display_list_of_actions(index, *this);
                }

                std::uint32_t emote()
                {
                    input_.restore();
                    ActionTableAdapter table(world_);
                    ActionNameIndex index;
                    initialize_ljngame_actions(index, table);
                    return handle_ljn_actions(index, table, options_, action());
                }

                std::uint32_t command(PlayerRecord &player, int code)
                {
                    switch (code)
                    {
                    case 0x29:
                        return cmd_whisper(&player, group(), *this);
                    case 0x2a:
                        return cmd_join(&player, options_, world_.gangs, invitations(), *this, group());
                    case 0x2b:
                        return cmd_broadcast(&player, group());
                    case 0x30:
                        return cmd_follow(&player, options_, group());
                    case 0x38:
                        return cmd_leave(&player, world_.gangs, invitations(), group());
                    case 0x5c:
                        return cmd_invite(&player, options_, world_.gangs, invitations(), *this);
                    case 0x5d:
                        return cmd_uninvite(&player, options_, world_.gangs, invitations(), *this);
                    case 0x70:
                        return cmd_create(&player, world_.gangs, party(), *this);
                    case 0x72:
                        return cmd_broadgang(&player, *this);
                    case 0x75:
                        return cmd_disband(&player, world_.gangs, group(), *this);
                    case 0x77:
                        return cmd_forgive(&player, world_.evil.entries, options_, *this);
                    case 0x7a:
                        return cmd_share(&player, *this);
                    case 0x7d:
                        return cmd_direct_message(&player, group(), *this);
                    case 0x7e:
                        return cmd_gossip(player, chat());
                    case 0x80:
                        return cmd_auction(player, chat());
                    case 0x81:
                        return cmd_purge(&player, currentUser(), group(), action(), action(), options_, *this);
                    case 0x83:
                        return forget(currentUser());
                    case 0x84:
                        return cmd_promote(&player, world_.gangs, party(), group(), *this);
                    case 0x85:
                        return cmd_demote(&player, world_.gangs, party(), group(), *this);
                    default:
                        throw NativeDependencyError("Unknown Quarter 4 social command binding");
                    }
                }

                std::uint32_t forget(int user)
                {
                    return cmd_forget(user, world_.forgottenUsers, group(), *this);
                }

            private:
                void reportInternalError(int user, std::string_view message)
                {
                    const std::string terminated(message);
                    reportInternalError(user, terminated.c_str());
                }

                void reportInternalError(int user, const char *message)
                {
                    MailInputScope mailInput(host_, input_);
                    reportNativeInternalError(world_, user, message, host_, buffer_);
                    cursor_ = buffer_.size();
                }

                WorldRuntime &world_;
                PlayerCommandHost &host_;
                CommandInput localInput_;
                CommandInput &input_;
                MultipleOptions options_;
                EquipmentUseState equipment_;
                CurrencyNames names_;
                StoredPlayerTable playerTable_;
                std::string buffer_;
                std::size_t cursor_ = 0;
        };

        template <class Call> auto boundary(Quarter4Adapter &adapter, Call &&call) -> decltype(call())
        {
            try
            {
                auto result = call();
                adapter.flush();
                return result;
            }
            catch (const NativeDependencyError &)
            {
                adapter.flush();
                throw;
            }
        }
    } // namespace

    std::uint32_t handleQuarter4Command(WorldRuntime &world, PlayerRecord &player, int code, const std::string &line,
                                        PlayerCommandHost &host)
    {
        Quarter4Adapter adapter(world, line, host);
        return boundary(adapter, [&] { return adapter.command(player, code); });
    }

    void displayQuarter4Party(WorldRuntime &world, int user, PlayerCommandHost &host)
    {
        Quarter4Adapter adapter(world, {}, host);
        boundary(adapter,
                 [&]
                 {
                     adapter.displayParty(user);
                     return 0;
                 });
    }

    std::uint32_t handleQuarter4Forget(WorldRuntime &world, int user, const std::string &line, PlayerCommandHost &host)
    {
        Quarter4Adapter adapter(world, line, host);
        return boundary(adapter, [&] { return adapter.forget(user); });
    }

    void displayQuarter4Actions(WorldRuntime &world, PlayerCommandHost &host)
    {
        Quarter4Adapter adapter(world, {}, host);
        boundary(adapter,
                 [&]
                 {
                     adapter.displayActions();
                     return 0;
                 });
    }

    std::uint32_t handleQuarter4Emote(WorldRuntime &world, const std::string &line, PlayerCommandHost &host)
    {
        Quarter4Adapter adapter(world, line, host);
        return boundary(adapter, [&] { return adapter.emote(); });
    }

    std::uint32_t broadcastQuarter4Room(WorldRuntime &world, std::string_view bytes, std::uint32_t map,
                                        std::uint32_t room, int first, int second, int visibility, std::uint8_t blind,
                                        std::uint8_t prompt, std::uint8_t colour, PlayerCommandHost &host)
    {
        Quarter4Adapter adapter(world, {}, host);
        adapter.append(bytes);
        return static_cast<std::uint32_t>(tell_room(map, room, first, second, static_cast<std::uint8_t>(visibility),
                                                    blind != 0, prompt != 0, colour, adapter.chat()));
    }

    std::uint32_t broadcastQuarter4Game(WorldRuntime &world, std::string_view bytes, int excluded,
                                        std::uint32_t blockedFlags, std::uint8_t prompt, std::uint8_t colour,
                                        PlayerCommandHost &host)
    {
        Quarter4Adapter adapter(world, {}, host);
        adapter.append(bytes);
        return static_cast<std::uint32_t>(tell_game(excluded, blockedFlags, prompt != 0, colour, adapter.chat()));
    }

    void broadcastQuarter4Gang(WorldRuntime &world, std::string_view bytes, const char *name, PlayerCommandHost &host)
    {
        Quarter4Adapter adapter(world, {}, host);
        adapter.append(bytes);
        adapter.tellGang(name);
    }

    void removeQuarter4Gang(WorldRuntime &world, int user, const char *name, PlayerCommandHost &host)
    {
        Quarter4Adapter adapter(world, {}, host);
        adapter.removeGang(user, name);
    }
} // namespace wccmmud::runtime

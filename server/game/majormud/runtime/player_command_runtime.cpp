#include "player_command_runtime.hpp"
#include "target_search_diagnostics.hpp"
#include "economy_methods.hpp"
#include "command_dispatch_methods.hpp"
#include "combat_status_methods.hpp"
#include "currency_display_methods.hpp"
#include "inventory_runtime.hpp"
#include "inventory_display_methods.hpp"
#include "status_display_methods.hpp"
#include "player_methods.hpp"
#include "main_command_parser.hpp"
#include "misc_methods.hpp"
#include "player_listing_methods.hpp"
#include "profile_methods.hpp"
#include "simple_command_methods.hpp"
#include "status_runtime.hpp"
#include "character_tick_methods.hpp"
#include "set_command_methods.hpp"
#include "command_input.hpp"
#include "mail_runtime.hpp"
#include "session_entry_adapter_base.hpp"
#include "give_command_methods.hpp"
#include "room_command_runtime.hpp"
#include "following_methods.hpp"
#include "party_methods.hpp"
#include "support_methods.hpp"
#include "native_dependency.hpp"
#include "combat_command_runtime.hpp"
#include "progression_command_runtime.hpp"
#include "lifecycle_command_runtime.hpp"
#include "quarter4_command_runtime.hpp"
#include "global_command_methods.hpp"
#include "sysop_user_report_methods.hpp"
#include "help_runtime.hpp"
#include "host_date.hpp"
#include "monster_runtime.hpp"
#include <cctype>
#include <cstdio>
#include <cstdlib>

#include <algorithm>
#include <sstream>
#include <stdexcept>

namespace wccmmud::runtime
{

    // Supplied MAJORBBS.C findtvar: first sameas match in registration order.
    int findHostTextVariable(WorldRuntime &world, PlayerCommandHost &host, std::string_view name)
    {
        const std::string terminated(name);
        for (std::size_t index = 0; index < host.textVariables.size(); ++index)
        {
            if (world.sameas(terminated.c_str(), host.textVariables[index].name.c_str()) != 0)
            {
                return static_cast<int>(index);
            }
        }
        return -1;
    }

    std::uint32_t invokeHostTextVariable(PlayerCommandHost &host, int index)
    {
        if (index < 0 || static_cast<std::size_t>(index) >= host.textVariables.size() ||
            !host.textVariables[index].callback)
        {
            throw NativeDependencyError("Fullscreen text-variable callback is unavailable");
        }
        // WG callbacks return CHAR*. The x86 helper forwards EAX; both fullscreen
        // callers discard it. Keep the explicit low-DWORD representation here.
        return static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(host.textVariables[index].callback()));
    }

    PlayerRecord *lookupNativePlayerSlot(PlayerCommandHost &host, int requested,
                                         const std::function<void(std::string_view, int)> &internalError)
    {
        const int nterms = static_cast<int>(host.peers.size());
        if (requested >= 0 && requested <= nterms)
        {
            if (requested == nterms)
            {
                return &host.playerGuard;
            }
            const auto &peer = host.peers[requested];
            return peer.player ? peer.player : peer.allocatedSlot;
        }

        const int usrnum = host.currentUser;
        std::string name = "N/A";
        if (usrnum >= 0 && usrnum < nterms && host.peers[usrnum].account.data())
        {
            const auto account = host.peers[usrnum].account;
            name.assign(account.substr(0, account.find('\0')));
        }
        const std::string diagnostic = "get_player: " + std::to_string(requested) + "(" + std::to_string(nterms) +
                                       ") (usrnum: " + std::to_string(usrnum) + " [" + name + "])";
        internalError(diagnostic, -1);
        return nullptr;
    }

    namespace
    {

        class PlayerCommandAdapter final : public HandleCommandsRuntime,
                                           public ExperienceCommandRuntime,
                                           public ProfileRuntime,
                                           public UserScanRuntime,
                                           public QuitCommandRuntime,
                                           public CharacterTickRuntime,
                                           public GlobalCommandRuntime,
                                           public SetCommandRuntime,
                                           public TopTenRuntime,
                                           public UserPollingRuntime,
                                           public GiveCommandRuntime,
                                           public ItemOwnerRuntime,
                                           public FollowingRuntime,
                                           public UserRankRuntime,
                                           public UserOutput,
                                           public InventoryDisplayRuntime,
                                           public StatusDisplayRuntime,
                                           public PlayerListingRuntime,
                                           public EvilTimerOutput,
                                           public GangMemberReportStore,
                                           public GangMemberReportRuntime,
                                           public SysopUserReportStore,
                                           public SysopUserReportRuntime
        {
            public:
                PlayerCommandAdapter(WorldRuntime &world, PlayerRecord &player, const std::string &line,
                                     RandomSource &random, bool &fighting, AttackCommandState &attack,
                                     PlayerCommandHost &host, CommandInput *sharedInput = nullptr,
                                     bool prepareCommandQueue = true)
                    : world_(world), player_(player), line_(line), random_(random), fighting_(fighting),
                      attack_(attack), host_(host), localInput_(line), input_(sharedInput ? *sharedInput : localInput_),
                      names_(world.currencyNames()), order_(host.activeUsers ? *host.activeUsers : localOrder_)
                {
                    if (prepareCommandQueue)
                    {
                        state().pending.heads.resize(host_.peers.size(), nullptr);
                    }
                    // Production owns one native index. Isolated older fixtures may borrow
                    // a local index when they have no shared WG table service.
                    if (!host_.activeUsers)
                    {
                        rebuild_active_user_order(static_cast<UserScanRuntime &>(*this), dispatch(), order_);
                    }
                }

                HandleCommandsRuntime &dispatch()
                {
                    return *this;
                }

                CommandInput &commandInput()
                {
                    return input_;
                }

                int currentUser() const override
                {
                    return host_.currentUser;
                }

                void append(std::string_view bytes) override
                {
                    buffer_.append(bytes);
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

                void appendNameFormat(std::string_view format, const char *name) override
                {
                    const std::string pattern(format);
                    const int length = std::snprintf(nullptr, 0, pattern.c_str(), name);
                    if (length < 0)
                    {
                        throw NativeDependencyError("Combat-off name formatting failed");
                    }
                    std::string text(static_cast<std::size_t>(length), '\0');
                    std::snprintf(text.data(), text.size() + 1, pattern.c_str(), name);
                    append(text);
                }

                std::uint32_t *allocateExperiencePair() override
                {
                    return static_cast<std::uint32_t *>(std::calloc(2, sizeof(std::uint32_t)));
                }

                void freeExperiencePair(std::uint32_t *pair) override
                {
                    std::free(pair);
                }

                void tell(int user, std::string_view text) override
                {
                    append(text);
                    tell_user(user);
                }

                void flush()
                {
                    if (!buffer_.empty())
                    {
                        tell_user(currentUser());
                    }
                }

                PlayerRecord *get_player(int user) override
                {
                    return lookupNativePlayerSlot(host_, user,
                                                  [this](std::string_view text, int recipient)
                                                  { world_.internal_error(text, recipient); });
                }

                const RaceRecord *get_race_data(std::uint32_t number) override
                {
                    return world_.content.get_race_data(number);
                }

                const ClassRecord *get_class_data(std::uint32_t number) override
                {
                    return world_.content.get_class_data(number);
                }

                int argumentCount() const override
                {
                    return input_.count();
                }

                const char *argument(std::size_t index) const override
                {
                    return input_.argument(index);
                }

                const char *argument(int index) const override
                {
                    return index < 0 ? "" : input_.argument(static_cast<std::size_t>(index));
                }

                char *argument(int index) override
                {
                    return input_.argument(static_cast<std::size_t>(index));
                }

                void rstrin() override
                {
                    input_.restore();
                }

                void useGameMessageBlock() override
                {
                }

                void resetMessageBlock() override
                {
                }

                std::int16_t sameto(const char *a, const char *b) override
                {
                    return world_.sameto(a, b);
                }

                std::int16_t sameas(const char *a, const char *b) override
                {
                    return world_.sameas(a, b);
                }

                const char *skpwrd(const char *s) override
                {
                    return world_.skpwrd(s);
                }

                const char *skpwht(const char *s) override
                {
                    return world_.skpwht(s);
                }

                std::uint32_t parseCommand(std::int32_t &code, const char *s) override
                {
                    std::string padded(s);
                    padded.resize(std::max<std::size_t>(16, padded.size() + 1), '\0');
                    return parse_command(code, padded.c_str());
                }

                std::uint32_t appendWithResult(std::string_view s) override
                {
                    append(s);
                    return 1; // handle_commands discards the legacy prf host result.
                }

                bool diagnosticsEnabled(int user) const override
                {
                    return debugMode(user) != 0;
                }

                std::uint32_t invoke(NativeCommandHandler handler, PlayerRecord *p, std::int32_t first,
                                     std::int32_t) override
                {
                    switch (handler)
                    {
                    case NativeCommandHandler::attack:
                        return combatCommand(0x0b);
                    case NativeCommandHandler::smash:
                        return combatCommand(0x3c);
                    case NativeCommandHandler::killblow:
                        return combatCommand(0x3d);
                    case NativeCommandHandler::backstab:
                        return combatCommand(0x3e);
                    case NativeCommandHandler::guard:
                        return combatCommand(0x3f);
                    case NativeCommandHandler::kick:
                        return combatCommand(0x5a);
                    case NativeCommandHandler::punch:
                        return combatCommand(0x61);
                    case NativeCommandHandler::jumpkick:
                        return combatCommand(0x69);
                    case NativeCommandHandler::tame:
                        return combatCommand(0x1d);
                    case NativeCommandHandler::mesmerize:
                        return combatCommand(0x1e);
                    case NativeCommandHandler::track:
                        return roomCommand(0x1c);
                    case NativeCommandHandler::sneak:
                        return roomCommand(0x40);
                    case NativeCommandHandler::disarm:
                        return roomCommand(0x44);
                    case NativeCommandHandler::aid:
                        return roomCommand(0x54);
                    case NativeCommandHandler::ask:
                        return roomCommand(0x73);
                    case NativeCommandHandler::greet:
                        return roomCommand(0x74);
                    case NativeCommandHandler::whisper:
                        return quarter4Command(0x29);
                    case NativeCommandHandler::join:
                        return quarter4Command(0x2a);
                    case NativeCommandHandler::broadcast:
                        return quarter4Command(0x2b);
                    case NativeCommandHandler::follow:
                        return quarter4Command(0x30);
                    case NativeCommandHandler::leave:
                        return quarter4Command(0x38);
                    case NativeCommandHandler::sysop:
                        return handleQuarter4Sysop(world_, player_, line_, random_, host_, buffer_);
                    case NativeCommandHandler::invite:
                        return quarter4Command(0x5c);
                    case NativeCommandHandler::uninvite:
                        return quarter4Command(0x5d);
                    case NativeCommandHandler::create:
                        return quarter4Command(0x70);
                    case NativeCommandHandler::broadgang:
                        return quarter4Command(0x72);
                    case NativeCommandHandler::disband:
                        return quarter4Command(0x75);
                    case NativeCommandHandler::forgive:
                        return quarter4Command(0x77);
                    case NativeCommandHandler::share:
                        return quarter4Command(0x7a);
                    case NativeCommandHandler::directMessage:
                        return quarter4Command(0x7d);
                    case NativeCommandHandler::gossip:
                        return quarter4Command(0x7e);
                    case NativeCommandHandler::purge:
                        return quarter4Command(0x81);
                    case NativeCommandHandler::global:
                        return cmd_global(p, static_cast<GlobalCommandRuntime &>(*this));
                    case NativeCommandHandler::forget:
                        flush();
                        return handleQuarter4Forget(world_, first, line_, host_);
                    case NativeCommandHandler::promote:
                        return quarter4Command(0x84);
                    case NativeCommandHandler::demote:
                        return quarter4Command(0x85);
                    case NativeCommandHandler::light:
                        return itemCommand(first);
                    case NativeCommandHandler::use:
                        flush();
                        return handleSharedUseCommand(world_, player_, first, line_, random_, host_);
                    case NativeCommandHandler::cast:
                        flush();
                        return handleSharedCastCommand(world_, player_, first, 1, line_, random_, host_);
                    case NativeCommandHandler::train:
                        flush();
                        return handleProgressionCommand(world_, player_, 0x64, line_, random_, host_);
                    case NativeCommandHandler::suicide:
                        flush();
                        return handleLifecycleCommand(world_, player_, first, line_, random_, host_);
                    case NativeCommandHandler::move:
                        return roomCommand(first);
                    case NativeCommandHandler::look:
                        return roomCommand(0x0e);
                    case NativeCommandHandler::drag:
                        return roomCommand(0x55);
                    case NativeCommandHandler::rob:
                        return roomCommand(0x23);
                    case NativeCommandHandler::auction:
                        return quarter4Command(0x80);
                    case NativeCommandHandler::experience:
                        return cmd_experience(p, static_cast<ExperienceCommandRuntime &>(*this));
                    case NativeCommandHandler::identity:
                        return cmd_identity(p);
                    case NativeCommandHandler::displayCurrency:
                        return display_player_money(first, p, dispatch(), names_, dispatch());
                    case NativeCommandHandler::equip:
                        return itemCommand(first);
                    case NativeCommandHandler::get:
                        return itemCommand(0x1a);
                    case NativeCommandHandler::drop:
                        return itemCommand(0x1b);
                    case NativeCommandHandler::hide:
                        return itemCommand(first);
                    case NativeCommandHandler::eat:
                        return itemCommand(first);
                    case NativeCommandHandler::drink:
                        return itemCommand(first);
                    case NativeCommandHandler::list:
                        return itemCommand(0x24);
                    case NativeCommandHandler::buy:
                        return itemCommand(0x25);
                    case NativeCommandHandler::sell:
                        return itemCommand(0x26);
                    case NativeCommandHandler::stock:
                        return itemCommand(0x3b);
                    case NativeCommandHandler::unstock:
                        return itemCommand(0x86);
                    case NativeCommandHandler::markup:
                        return itemCommand(0x87);
                    case NativeCommandHandler::appraise:
                        return itemCommand(0x7f);
                    case NativeCommandHandler::map:
                        return itemCommand(0x10);
                    case NativeCommandHandler::deposit:
                        return itemCommand(0x4c);
                    case NativeCommandHandler::withdraw:
                        return itemCommand(0x4d);
                    case NativeCommandHandler::bankbook:
                        return itemCommand(0x50);
                    case NativeCommandHandler::borrow:
                        return cmd_borrow(p);
                    case NativeCommandHandler::repay:
                        return cmd_repay(p);
                    case NativeCommandHandler::open:
                        return itemCommand(0x51);
                    case NativeCommandHandler::close:
                        return itemCommand(0x52);
                    case NativeCommandHandler::lock:
                        return itemCommand(0x67);
                    case NativeCommandHandler::picklock:
                        return itemCommand(0x42);
                    case NativeCommandHandler::search:
                        return roomCommand(0x43);
                    case NativeCommandHandler::bash:
                        return combatCommand(0x58);
                    case NativeCommandHandler::set:
                        return cmd_set(p, *host_.store, names_, static_cast<SetCommandRuntime &>(*this),
                                       {world_.settings.genderChangeGoldCost,
                                        static_cast<char>(world_.settings.talkCharacterByte),
                                        world_.deathSettings.preserveExperienceOnReroll,
                                        {}});
                    case NativeCommandHandler::quit:
                    {
                        AutocombatState idle(terminalCount());
                        if (!host_.autocombat)
                        {
                            for (const auto &peer : host_.peers)
                            {
                                if (peer.fighting && *peer.fighting)
                                {
                                    throw NativeDependencyError("QUIT requires the shared native autocombat queue");
                                }
                            }
                        }
                        auto &combat = host_.autocombat ? *host_.autocombat : idle;
                        const auto result = cmd_quit(p, combat, state().pending, invitations(), dispatch(),
                                                     static_cast<QuitCommandRuntime &>(*this));
                        for (int user = 0; user < terminalCount(); ++user)
                        {
                            if (host_.peers[user].fighting)
                            {
                                *host_.peers[user].fighting = is_inside_autocombat(user, combat);
                            }
                        }
                        return result;
                    }
                    case NativeCommandHandler::topTen:
                        host_.rebuildRankings();
                        return cmd_topten(p, *host_.rankings, world_.gangs, world_,
                                          static_cast<TopTenRuntime &>(*this));
                    case NativeCommandHandler::give:
                        return cmd_give(p, options_, static_cast<GiveCommandRuntime &>(*this));
                    default:
                        unsupported();
                    }
                }

                std::uint32_t itemCommand(int code)
                {
                    // DROP keeps the dispatch PRF prefix pending through inventory lookup:
                    // its missing-item diagnostic sends that prefix in the same tell_user.
                    if (code != 0x1b)
                    {
                        flush();
                    }
                    std::string raw;
                    if (code == 0x1b)
                    {
                        raw.swap(buffer_);
                    }
                    std::uint32_t result = 0;
                    WorldCommandCallbacks callbacks;
                    callbacks.diagnosticMode = [this] { return debugMode(currentUser()); };
                    callbacks.specialCommand = [this](std::string &prefix, std::string &pending, std::uint32_t block)
                    {
                        if (!prefix.empty())
                        {
                            host_.emit(currentUser(), prefix);
                        }
                        prefix.clear();
                        return performSharedSpecialCommand(world_, currentUser(), block, line_, random_, host_,
                                                           pending);
                    };
                    callbacks.setEcho = [this](bool enabled)
                    {
                        auto &peer = host_.peers.at(currentUser());
                        if (peer.state)
                        {
                            peer.state->echo = enabled;
                        }
                    };
                    callbacks.reportMissingInventoryItem =
                        [this](std::string &prefix, std::uint32_t item, std::string_view input)
                    {
                        char message[64]{};
                        std::snprintf(message, sizeof message, "find_item: Item not found: %d",
                                      static_cast<int>(static_cast<std::int32_t>(item)));
                        CommandInput diagnosticInput;
                        diagnosticInput.assignRaw(input);
                        MailInputScope mailInput(host_, diagnosticInput);
                        reportNativeInternalError(world_, currentUser(), message, host_, prefix);
                    };
                    callbacks.trainLevel = [this](std::string &prefix)
                    {
                        host_.emit(currentUser(), prefix);
                        prefix.clear();
                        trainProgressionLevel(world_, random_, host_);
                    };
                    callbacks.noTargetCast = [this](std::string &prefix, const SpellRecord *spell, std::uint8_t mode)
                    {
                        if (!prefix.empty())
                        {
                            host_.emit(currentUser(), prefix);
                        }
                        prefix.clear();
                        return castSharedNoTargetSpell(world_, currentUser(), spell, mode, random_, host_);
                    };
                    callbacks.roomSpell = [this](std::string &prefix, std::uint16_t spell)
                    {
                        host_.emit(currentUser(), prefix);
                        prefix.clear();
                        castRoomSpell(world_, currentUser(), spell, random_, host_);
                    };
                    callbacks.look = [this](std::string &prefix)
                    {
                        host_.emit(currentUser(), prefix);
                        prefix.clear();
                        return handleRoomCommand(world_, player_, 0x0e, line_, random_, host_);
                    };
                    try
                    {
                        if (!world_.command(player_, code, line_, random_, fighting_, attack_, raw, &result,
                                            &callbacks))
                        {
                            unsupported();
                        }
                    }
                    catch (const NativeDependencyError &)
                    {
                        host_.emit(currentUser(), raw);
                        throw;
                    }
                    host_.emit(currentUser(), raw);
                    return result;
                }

                std::uint32_t roomCommand(int code)
                {
                    flush();
                    return handleRoomCommand(world_, player_, code, line_, random_, host_);
                }

                std::uint32_t combatCommand(int code)
                {
                    flush();
                    return handleCombatCommand(world_, player_, code, line_, random_, fighting_, attack_, host_);
                }

                std::uint32_t quarter4Command(int code)
                {
                    flush();
                    return handleQuarter4Command(world_, player_, code, line_, host_);
                }

                void helpText(const char *topic) override
                {
                    std::string prefix;
                    prefix.swap(buffer_);
                    displayPlayerHelp(world_, line_, topic, host_, prefix);
                }

                void showStatus(int user) override
                {
                    show_status(user, world_.messages, world_, static_cast<StatusDisplayRuntime &>(*this));
                }

                bool detailedSpellStatus(int user) const override
                {
                    return debugMode(user) != 0;
                }

                void setTerminalWidth(int user, std::uint8_t width) override
                {
                    host_.peers.at(user).state->terminalWidth = width;
                }

                void showHealth(int user) override
                {
                    show_health(user, dispatch(), static_cast<ExperienceCommandRuntime &>(*this), dispatch());
                }

                void displayInventoryItems(int user) override
                {
                    display_inventory_items(user, names_, {}, static_cast<InventoryDisplayRuntime &>(*this));
                }

                void displayUsersKeys(int user) override
                {
                    display_users_keys(user, dispatch(), world_.content, dispatch());
                }

                void displayUserScan(std::uint8_t mode) override
                {
                    display_scan_of_users(mode, *this);
                }

                void displayProfile(int user) override
                {
                    display_profile(user, *this);
                }

                void selectMessageBlock() override
                {
                }

                std::string_view customStatusline(int user) const override
                {
                    return host_.peers.at(user).state->customStatline;
                }

                std::uint8_t debugMode(int user) const override
                {
                    return host_.peers.at(user).state->access.diagnosticAt00;
                }

                bool sysopAccessEnabled(int user) const override
                {
                    return host_.peers.at(user).state->access.sysopAt01 != 0;
                }

                bool debugDisplayAvailable() const override
                {
                    return world_.sysop.extendedDiagnostics != 0;
                }

                bool partialExperienceRetentionEnabled() const override
                {
                    return world_.deathSettings.preserveExperienceOnReroll;
                }

                int terminalCount() const override
                {
                    return static_cast<int>(host_.peers.size());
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

                std::int32_t scanOrder(int user) const override
                {
                    return user >= 0 && static_cast<std::size_t>(user) < order_.sortedPositions.size()
                               ? order_.sortedPositions[user]
                               : -1;
                }

                bool hiddenFromOrdinaryScan(int user) const override
                {
                    return (host_.peers.at(user).state->host.flagsAt00 & 0x4000u) != 0;
                }

                bool lawfulOverrideEnabled() const override
                {
                    return world_.settings.showLawfulReputation;
                }

                std::int32_t ordinaryNameWidth() const override
                {
                    return static_cast<std::int32_t>(order_.displayNameWidth);
                }

                void displayEvilTimers(const PlayerRecord &player, int user) override
                {
                    display_evil_timers(&player, user, world_.evil.entries, dispatch(), *this);
                }

                bool isInsideAutocombat(int user) const override
                {
                    if (host_.autocombat)
                    {
                        return is_inside_autocombat(user, *host_.autocombat);
                    }
                    return user >= 0 && user < terminalCount() && host_.peers[user].fighting &&
                           *host_.peers[user].fighting;
                }

                void displayAutocombatBroken(int user, bool announce) override
                {
                    display_autocombat_broken(user, announce, dispatch(), *this);
                }

                int maximumTerminalNumber() const override
                {
                    return terminalCount();
                }

                void updateTopList(int user) override
                {
                    update_top_list(user, *host_.rankings, dispatch());
                }

                void prf_prompt(int user) override
                {
                    append(host_.prompt(user));
                }

                void killAutocombat(int user, bool clamp) override
                {
                    auto leave = makeUserLeaveServices(world_, random_, host_, currentUser(), buffer_);
                    leave->killAutocombat(user, clamp);
                }

                void tell_room(std::uint32_t map, std::uint32_t room, int excluded, int secondExcluded, int visibility,
                               std::uint8_t blind, std::uint8_t prompt, std::uint8_t colour) override
                {
                    broadcastQuarter4Room(world_, buffer_, map, room, excluded, secondExcluded, visibility, blind,
                                          prompt, colour, host_);
                    buffer_.clear();
                }

                void tellRoom(std::uint32_t map, std::uint32_t room, int excluded, int monster, int a5, std::uint8_t a6,
                              std::uint8_t a7, std::uint8_t visibility) override
                {
                    tell_room(map, room, excluded, monster, a5, a6, a7, visibility);
                }

                void clearReadiedWeapon(int) override
                {
                    itemCommand(0x2f);
                }

                void removeArmour(int user, const char *query, bool) override
                {
                    if (user != currentUser())
                    {
                        unsupported();
                    }
                    flush();
                    std::string raw;
                    world_.command(player_, 0x45, std::string("REMOVE ") + query, random_, fighting_, attack_, raw);
                    host_.emit(currentUser(), raw);
                }

                void savePlayer(int user) override
                {
                    host_.save(user);
                }

                bool userHasAbility(std::uint32_t ability, int user, const PlayerRecord *p) override
                {
                    return user_has_ability(ability, user, p, dispatch(), world_.content, world_.content,
                                            world_.content, world_.content);
                }

                void displayUsersSpells(int user, std::int32_t code) override
                {
                    display_users_spells(user, code, dispatch(), world_.content, world_.content,
                                         static_cast<PlayerListingRuntime &>(*this));
                }

                bool canSee(int user, PlayerRecord *p, std::int32_t &light, std::string_view &description) override
                {
                    auto &targets = static_cast<GiveCommandRuntime &>(*this);
                    return can_see(user, p, &light, &description, dispatch(), targets, targets, targets, *this);
                }

                void displayVisibleExits(int user, std::int32_t room, bool send) override
                {
                    flush();
                    displayRoomExits(world_, user, room, send, random_, host_);
                }

                void displayParty(int user) override
                {
                    flush();
                    displayQuarter4Party(world_, user, host_);
                }

                void displayListOfActions() override
                {
                    flush();
                    displayQuarter4Actions(world_, host_);
                }

                void changeUserRank(int user, std::int32_t rank) override
                {
                    change_user_rank(user, rank, static_cast<UserRankRuntime &>(*this));
                }

                void sendFeedbackMail(int user) override
                {
                    flush();
                    // Native dispatcher already called rstrin. Preserve its mutable buffer.
                    sendNativeFeedback(world_, user, input_.mutableInput(), host_);
                }

                const ItemRecord *get_item_data(std::uint32_t number) override
                {
                    return world_.content.get_item_data(number);
                }

                const SpellRecord *get_spell_data(std::uint32_t number) override
                {
                    return world_.content.get_spell_data(number);
                }

                const MonsterRecord *get_monster_data(std::uint32_t number) override
                {
                    return world_.get_monster_data(number);
                }

                const KnownMonsterRecord *get_known_monster_data(std::uint32_t number) override
                {
                    return world_.content.get_known_monster_data(number);
                }

                bool searchDiagnosticsEnabled(int user) const override
                {
                    return debugMode(user) != 0;
                }

                void reportMissingInventoryItem(int user, std::uint32_t item) override
                {
                    char message[64]{};
                    std::snprintf(message, sizeof message, "find_item: Item not found: %d",
                                  static_cast<int>(static_cast<std::int32_t>(item)));
                    reportNativeInternalError(world_, user, message, host_, buffer_);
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
                        reportNativeInternalError(world_, currentUser(), "fc_nomon", host_, buffer_);
                        return;
                    }
                    char message[64]{};
                    std::snprintf(message, sizeof message, "f_nomon %d/%d (%d) ",
                                  static_cast<int>(static_cast<std::int32_t>(room)),
                                  static_cast<int>(static_cast<std::int32_t>(map)),
                                  static_cast<int>(static_cast<std::int32_t>(monster)));
                    reportNativeInternalError(world_, currentUser(), message, host_, buffer_);
                }

                char *lastWord(char *text) override
                {
                    char *last = text;
                    for (char *cursor = text; *cursor; ++cursor)
                    {
                        if (std::isspace(static_cast<unsigned char>(*cursor)) && cursor[1] &&
                            !std::isspace(static_cast<unsigned char>(cursor[1])))
                        {
                            last = cursor + 1;
                        }
                    }
                    return last;
                }

                std::int32_t get_user_ability_value(std::uint32_t ability, int user, const PlayerRecord *player,
                                                    std::uint32_t secondary, std::int32_t *value) override
                {
                    return wccmmud::get_user_ability_value(ability, user, player, secondary, value, dispatch(),
                                                           world_.content, world_.content, world_.content,
                                                           world_.content);
                }

                std::int32_t parseNumber(const char *text) const override
                {
                    return static_cast<std::int32_t>(std::strtol(text, nullptr, 10));
                }

                std::int32_t matchCurrency(const char *text) const override
                {
                    for (int index = 0; index < 5; ++index)
                    {
                        if (world_.sameto(text, std::string(names_.plural[index]).c_str()))
                        {
                            return index;
                        }
                    }
                    return -1;
                }

                const CurrencyNames &currencyNames() const override
                {
                    return names_;
                }

                bool removeItemFromInventory(int user, std::uint32_t item, std::int32_t &uses) override
                {
                    return remove_item_from_inventory(user, item, &uses, nullptr, dispatch(), world_.content, world_,
                                                      static_cast<ItemOwnerRuntime &>(*this));
                }

                bool addItemToInventory(int user, std::uint32_t item, std::int32_t uses, ItemRecord *supplied) override
                {
                    return add_item_to_inventory(user, item, uses, supplied, dispatch(), world_.content,
                                                 static_cast<GiveCommandRuntime &>(*this), world_,
                                                 static_cast<ItemOwnerRuntime &>(*this), dispatch());
                }

                void internalError(const char *operation, int user) override
                {
                    world_.internal_error(operation, user);
                }

                const ItemRecord *findItemInInventory(int user, char *query, std::int32_t &uses, int &matchedWords,
                                                      std::uint8_t &slot, int &matchCount, std::uint32_t flags,
                                                      MultipleOptions &options) override
                {
                    GiveCommandRuntime &self = *this;
                    return find_item_in_inventory(user, query, &uses, &matchedWords, &slot, &matchCount, flags, options,
                                                  self);
                }

                std::uint32_t findActionTarget(std::uint32_t room, std::uint32_t map, char *query,
                                               std::uint32_t &targetType, std::uint32_t &auxiliary, int &matchCount,
                                               std::uint32_t flags, MultipleOptions &options) override
                {
                    GiveCommandRuntime &self = *this;
                    return find_action_target(room, map, query, &targetType, &auxiliary, &matchCount, flags, options,
                                              self);
                }

                bool itemOwnerLoggingEnabled() const override
                {
                    return world_.trackLimitedItemOwners();
                }

                void logItemOwner(std::string_view line) override
                {
                    world_.logLimitedItemOwner(line);
                }

                PlayerCommandState &state()
                {
                    return *host_.peers.at(currentUser()).state;
                }

                GangInvitationList &invitations()
                {
                    return host_.gangInvitations ? *host_.gangInvitations : invitations_;
                }

                const char *input() const override
                {
                    return input_.input();
                }

                void setInput(const char *text) override
                {
                    line_ = text;
                    input_.assign(line_);
                    input_.restore();
                }

                void curusr(int user) override
                {
                    if (user != currentUser())
                    {
                        unsupported();
                    }
                }

                void parsin() override
                {
                    input_.parse();
                }

                void copyArgumentToInput(std::size_t index) override
                {
                    const std::string tail(input_.argument(index));
                    line_ = tail;
                    input_.assign(tail);
                }

                const InvalidGlobalNames &invalidGlobalNames() const override
                {
                    return invalidGlobals_;
                }

                std::uint32_t &currentHostFlags() override
                {
                    return state().host.flagsAt00;
                }

                int globalHandlerCount() const override
                {
                    return 0;
                } // No WG global modules registered in this host.

                int callGlobalHandler(int) override
                {
                    throw NativeDependencyError("GLOBAL requires a registered WG global command handler");
                }

                void injectCarriageReturn() override
                {
                    throw NativeDependencyError("GLOBAL requires WG terminal input completion");
                }

                void execute_input(bool) override
                {
                    host_.execute(currentUser(), line_);
                }

                void echonu(int user) override
                {
                    host_.peers.at(user).state->echo = true;
                }

                void setEcho(int user, bool enabled) override
                {
                    host_.peers.at(user).state->echo = enabled;
                }

                void setUserLock(int, int) override
                {
                } // This single-threaded host holds no WGServer terminal locks.

                int findTextVariable(std::string_view name) override
                {
                    return findHostTextVariable(world_, host_, name);
                }

                std::uint32_t callTextVariable(int index) override
                {
                    return invokeHostTextVariable(host_, index);
                }

                RoomRecord *get_room_data(std::uint32_t room, std::uint32_t map) override
                {
                    return world_.get_room_data(room, map);
                }

                bool move_user(int user, std::int32_t direction, int mode) override
                {
                    flush();
                    return moveRoomUser(world_, user, direction, mode, random_, host_);
                }

                bool sneak_user(int user, std::int32_t direction) override
                {
                    flush();
                    return sneakRoomUser(world_, user, direction, random_, host_);
                }

                bool drag_user(int user, int dragged, std::int32_t direction) override
                {
                    flush();
                    return dragRoomUser(world_, user, dragged, direction, random_, host_);
                }

                void unlock_user(int, int) override
                {
                }

                void stop_polling(int user) override
                {
                    host_.peers.at(user).state->host.pollingCallbackAt48 = 0;
                }

                void save_player(int user) override
                {
                    savePlayer(user);
                }

                FullscreenHostRuntime &fullscreen_host() override
                {
                    return *this;
                }

                void transmit(int user, std::string_view bytes) override
                {
                    host_.transmitBbs(user, bytes);
                }

                void set_host_substate(int user, std::int32_t substate) override
                {
                    host_.peers.at(user).state->host.substateAt1C = substate;
                }

                void set_host_module(int, std::int32_t) override
                {
                } // Module 1 is the only game in this host.

                bool logout_broadcast_allowed(int user) const override
                {
                    return (host_.peers.at(user).state->host.flagsAt00 & 0x4000u) == 0;
                }

                void set_game_message_bank() override
                {
                }

                void print_game_message(std::uint16_t number) override
                {
                    if (number != 0x4e)
                    {
                        unsupported();
                    }
                    // USREXIT (78), compiled from the target V1.11p WCCMMUD.MSG into
                    // WCCMMUD.mcv. Preserve the message block's leading reset/LF and
                    // trailing CR; the recovered native caller appends another CR.
                    append("\x1b[0m\nYour character has been saved. If you have any "
                           "comments or suggestions, please\n"
                           "leave them in E-mail to Sysop. Thanks.\r");
                }

                void reset_message_bank() override
                {
                }

                void tell_game(int excluded, std::int32_t blockedFlags, std::uint8_t prompt,
                               std::uint8_t colour) override
                {
                    (void)broadcastQuarter4Game(world_, buffer_, excluded, static_cast<std::uint32_t>(blockedFlags),
                                                prompt, colour, host_);
                    buffer_.clear();
                }

                void clear_player(int user) override
                {
                    // The native host clears its terminal buffer; the persisted character
                    // object must survive closing the local transport.
                    host_.close(user);
                }

                void killAutocombatAgainst(int user) override
                {
                    auto leave = makeUserLeaveServices(world_, random_, host_, currentUser(), buffer_);
                    leave->killAutocombatAgainst(user);
                }

                void stopDraggingUser(int user) override
                {
                    stop_dragging_user(user, dispatch(), static_cast<GiveCommandRuntime &>(*this));
                }

                void stopFollowing(int user, int follower) override
                {
                    stop_following(user, follower, *this);
                }

                void removeFromGroup(int user) override
                {
                    remove_from_group(user, dispatch(), static_cast<GiveCommandRuntime &>(*this));
                }

                void clearGangInvitations(int user, int) override
                {
                    clear_gang_invitations(user, nullptr, invitations(), dispatch());
                }

                void dismissUsersAngels(int user) override
                {
                    dismissWorldUserAngels(world_, user, host_);
                }

                void cleanupPendingCommands(int user) override
                {
                    if (user != currentUser())
                    {
                        unsupported();
                    }
                    cleanup_pending_commands(currentUser(), state().pending);
                }

                bool hostControlMarkersEnabled() const override
                {
                    return false;
                }

                FullscreenHostUserState &fullscreenState(int user) override
                {
                    return host_.peers.at(user).state->fullscreen;
                }

                void setTrigger(int user, int trigger) override
                {
                    if (host_.setTrigger)
                    {
                        host_.setTrigger(user, trigger);
                    }
                }

                void closeUser(int) override
                {
                } // Closes the optional fullscreen control layer, not TCP.

                void transmitBufferedExact(int user) override
                {
                    host_.transmitExact(user, std::string_view(buffer_.c_str()));
                }

                void transmitBuffered(int user) override
                {
                    host_.transmitBbs(user, buffer_);
                }

                void transmitExact(int user, std::string_view bytes) override
                {
                    host_.transmitExact(user, bytes);
                }

                void rewindOutput() override
                {
                    clrprf();
                }

                std::string_view currentUserAlias(int user) const override
                {
                    return host_.peers.at(user).state->userAlias;
                }

                std::uint8_t currentUserDailyValue(int user) const override
                {
                    return host_.peers.at(user).state->userDailyValue;
                }

                char *mutableArgument(std::size_t index) override
                {
                    return input_.argument(index);
                }

                std::int32_t atol(const char *text) override
                {
                    return static_cast<std::int32_t>(std::strtol(text, nullptr, 10));
                }

                void setUserSubstate(int user, std::int32_t substate) override
                {
                    set_host_substate(user, substate);
                }

                void configureSecureInput(char, std::uint8_t) override
                {
                    state().echo = false;
                }

                void setCustomStatline(int user, std::string_view text) override
                {
                    host_.peers.at(user).state->customStatline = text;
                }

                GangMemberReportState &gangMemberReportState(int user) override
                {
                    return host_.peers.at(user).state->gangMemberReport;
                }

                SysopUserReportState &reportState(int user) override
                {
                    return host_.peers.at(user).state->sysopUserReport;
                }

                int getUserNumber(const char *name, bool exact) override
                {
                    auto &sessions = static_cast<GameSessions &>(static_cast<CharacterTickRuntime &>(*this));
                    auto &players = static_cast<PlayerRecords &>(dispatch());
                    auto &text = static_cast<TextPrimitives &>(dispatch());
                    auto &output = static_cast<BufferedGameOutput &>(dispatch());
                    return get_user_number(name, exact, sessions, players, text, options_, output);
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

                TopTenReportState &topTenState(int user) override
                {
                    return host_.peers.at(user).state->topTen;
                }

                void setHostSubstate(int user, std::int32_t substate) override
                {
                    set_host_substate(user, substate);
                }

                void prfPrompt(int user) override
                {
                    prf_prompt(user);
                }

                bool sameIn(std::string_view query, std::string_view value) override
                {
                    const std::string queryText(query);
                    const std::string valueText(value);
                    if (queryText.size() > valueText.size())
                    {
                        return false;
                    }
                    for (std::size_t offset = 0; offset <= valueText.size() - queryText.size(); ++offset)
                    {
                        if (world_.sameto(queryText.c_str(), valueText.c_str() + offset) != 0)
                        {
                            return true;
                        }
                    }
                    return false;
                }

                bool experienceColumnEnabled() const override
                {
                    return world_.settings.showTopExperience;
                }

                const char *getClassName(std::uint32_t number) override
                {
                    return get_class_name(number, world_);
                }

                bool currentUserIsSysop() const override
                {
                    // Native callers test the per-user SYSOP DEBUG byte at +0 of the
                    // 0x14-byte access entry, not the wider board privilege set.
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

                std::int32_t maximumTopCount() const override
                {
                    return world_.settings.maximumTopCount;
                }

                bool canExceedTopLimit() const override
                {
                    return host_.peers.at(currentUser()).state->access.sysopAt01 != 0;
                }

                UserPollingEntry &pollingEntry(int user) override
                {
                    return host_.peers.at(user).state->pollingEntry;
                }

                void serviceHost(std::int32_t mode) override
                {
                    // 00402AAA calls diagnostic display 0040AF71 twice with 13 and once
                    // with 11. The headless host still retains its previous-value DWORD.
                    updateNativeDiagnosticPhase(world_, mode, currentUser());
                }

                void handleCharInput(int user) override
                {
                    if (!host_.pollCharacterInput)
                    {
                        unsupported();
                    }
                    host_.pollCharacterInput(user);
                }

                void slowUpdateNextMonster() override
                {
                    updateWorldMonsters(world_, MonsterUpdateKind::slow, false, random_, host_, buffer_);
                }

                void fastUpdateNextMonster() override
                {
                    updateWorldMonsters(world_, MonsterUpdateKind::fast, false, random_, host_, buffer_);
                }

                void mediumUpdateNextMonster() override
                {
                    updateWorldMonsters(world_, MonsterUpdateKind::medium, false, random_, host_, buffer_);
                }

                void saveNextBuffer() override
                {
                    world_.saveNextBuffer();
                }

                void servicePeriod(std::int32_t period) override
                {
                    if (host_.pollUpdatePeriod)
                    {
                        host_.pollUpdatePeriod(period);
                    }
                }

                void displayNextTopTen() override
                {
                    display_next_topten(*host_.rankings, static_cast<TopTenRuntime &>(*this));
                }

                void displayNextGangMember() override
                {
                    if (!host_.store)
                    {
                        throw NativeDependencyError("Gang member report requires shared player storage");
                    }
                    display_next_gang_member(currentUser(), world_.gangs, dispatch(),
                                             static_cast<GangMemberReportStore &>(*this),
                                             static_cast<GangMemberReportRuntime &>(*this));
                }

                void displayNextTopTenGang() override
                {
                    // Original 00434447 is RET; it does not clear the report flag.
                    display_next_topten_gang();
                }

                void displayNextReportedUser() override
                {
                    if (!host_.store)
                    {
                        throw NativeDependencyError("Sysop user report requires shared player storage");
                    }
                    display_next_reported_user(currentUser(), static_cast<SysopUserReportStore &>(*this),
                                               static_cast<SysopUserReportRuntime &>(*this));
                }

                void displayUsersBankbooks(int user) override
                {
                    // 00433378 -> 0043b3df reads the target but sends to the current user.
                    // Its EconomyRuntime dependency is only an output boundary here.
                    class Output final : public EconomyRuntime
                    {
                        public:
                            explicit Output(PlayerCommandAdapter &parent) : parent_(parent)
                            {
                            }

                            int currentUser() const override
                            {
                                return parent_.currentUser();
                            }

                            void append(std::string_view text) override
                            {
                                parent_.append(text);
                            }

                            void tell_user(int target) override
                            {
                                parent_.tell_user(target);
                            }

                            void clrprf() override
                            {
                                parent_.clrprf();
                            }

                            void savePlayer(int) override
                            {
                                unsupported();
                            }

                            void beginCreditContext() override
                            {
                                unsupported();
                            }

                            bool borrowingEnabled() const override
                            {
                                unsupported();
                            }

                            bool hasCredits(int, std::uint32_t) override
                            {
                                unsupported();
                            }

                            void adjustCredits(int, std::int32_t) override
                            {
                                unsupported();
                            }

                            void endCreditContext() override
                            {
                                unsupported();
                            }

                            std::uint32_t creditsPerCopper() const override
                            {
                                unsupported();
                            }

                        private:
                            PlayerCommandAdapter &parent_;
                    } output(*this);

                    display_users_bankbooks(user, dispatch(), world_, world_.bankbooks, output, names_);
                }

                void displayPlayerAbilities(int user) override
                {
                    display_player_abilities(user, dispatch(), dispatch());
                }

                std::string &pendingOutput()
                {
                    return buffer_;
                }

                void completeHostInput(int user, int first, int handler) override
                {
                    // Stage three calls btuxnf(user, 0, 19) after clearing the report.
                    // The standalone host stores the active imported input function here.
                    host_.peers.at(user).state->pagination = {first, handler, 0, {}};
                }

                void poll()
                {
                    ljngame_user_polling_routine(world_.polling, static_cast<UserPollingRuntime &>(*this));
                }

                void fastTick()
                {
                    fast_update_character(currentUser(), state().pending, order_,
                                          static_cast<CharacterTickRuntime &>(*this));
                }

                void queue()
                {
                    add_delayed_command(state().pending, static_cast<CharacterTickRuntime &>(*this));
                }

                const std::string &changedInput() const
                {
                    return line_;
                }

            private:
                [[noreturn]] static void unsupported()
                {
                    throw NativeDependencyError("No runtime callback is bound for this native command handler");
                }

                WorldRuntime &world_;
                PlayerRecord &player_;
                std::string line_;
                RandomSource &random_;
                bool &fighting_;
                AttackCommandState &attack_;
                PlayerCommandHost &host_;
                CommandInput localInput_;
                CommandInput &input_;
                std::string buffer_;
                CurrencyNames names_;
                ActiveUserListState localOrder_;
                ActiveUserListState &order_;
                GangInvitationList invitations_;
                MultipleOptions options_;
                InvalidGlobalNames
                    invalidGlobals_{}; // Empty standalone host registry; WG option names remain unverified.
        };

        // All callers share the native pending-output lifetime, including exceptions.
        template <class Operation>
        auto withSharedPlayerAdapter(WorldRuntime &world, RandomSource &random, PlayerCommandHost &host,
                                     std::string &pending, Operation operation, bool prepareCommandQueue = true)
        {
            const auto &peer = host.peers.at(host.currentUser);
            if (!peer.player || !peer.state || !peer.fighting || !peer.attack)
            {
                throw NativeDependencyError("Player service requires the current terminal context");
            }
            PlayerCommandAdapter adapter(world, *peer.player, {}, random, *peer.fighting, *peer.attack, host, nullptr,
                                         prepareCommandQueue);
            adapter.pendingOutput().swap(pending);

            struct RestorePending
            {
                    PlayerCommandAdapter &adapter;
                    std::string &pending;

                    ~RestorePending()
                    {
                        adapter.pendingOutput().swap(pending);
                    }
            } restore{adapter, pending};

            return operation(adapter);
        }
    } // namespace

    void displaySharedPlayerReport(WorldRuntime &world, int target, PlayerReport report, RandomSource &random,
                                   PlayerCommandHost &host, std::string &pending)
    {
        withSharedPlayerAdapter(
            world, random, host, pending,
            [&](auto &adapter)
            {
                switch (report)
                {
                case PlayerReport::status:
                    adapter.showStatus(target);
                    break;
                case PlayerReport::inventory:
                    adapter.displayInventoryItems(target);
                    break;
                case PlayerReport::profile:
                    adapter.displayProfile(target);
                    break;
                case PlayerReport::spells:
                    adapter.displayUsersSpells(target, 0x14);
                    break;
                case PlayerReport::powers:
                    adapter.displayUsersSpells(target, 0x6b);
                    break;
                case PlayerReport::abilities:
                    adapter.displayPlayerAbilities(target);
                    break;
                case PlayerReport::users:
                    adapter.displayUserScan(1);
                    break;
                case PlayerReport::evil:
                    adapter.displayUserScan(2);
                    break;
                case PlayerReport::ordinaryUsers:
                    adapter.displayUserScan(0);
                    break;
                }
            },
            report != PlayerReport::ordinaryUsers);
    }

    bool addSharedPlayerItem(WorldRuntime &world, int user, std::uint32_t number, std::int32_t uses, ItemRecord *item,
                             RandomSource &random, PlayerCommandHost &host, std::string &pending)
    {
        return withSharedPlayerAdapter(world, random, host, pending,
                                       [&](auto &adapter)
                                       { return adapter.addItemToInventory(user, number, uses, item); });
    }

    bool hasPlayerCommandRoute(std::int32_t code)
    {
        switch (code)
        {
        case 0x0f:
        case 0x21:
        case 0x22:
        case 0x27:
        case 0x28:
        case 0x29:
        case 0x2a:
        case 0x2b:
        case 0x30:
        case 0x36:
        case 0x37:
        case 0x38:
        case 0x39:
        case 0x48:
        case 0x57:
        case 0x5c:
        case 0x5d:
        case 0x65:
        case 0x70:
        case 0x71:
        case 0x72:
        case 0x75:
        case 0x76:
        case 0x77:
        case 0x7a:
        case 0x7c:
        case 0x7d:
        case 0x7e:
        case 0x81:
        case 0x82:
        case 0x83:
        case 0x84:
        case 0x85:
        case 0x0b:
        case 0x14:
        case 0x15:
        case 0x16:
        case 0x1c:
        case 0x1d:
        case 0x1e:
        case 0x1f:
        case 0x2c:
        case 0x31:
        case 0x3c:
        case 0x3d:
        case 0x3e:
        case 0x3f:
        case 0x40:
        case 0x41:
        case 0x44:
        case 0x46:
        case 0x54:
        case 0x56:
        case 0x59:
        case 0x5a:
        case 0x5e:
        case 0x5f:
        case 0x61:
        case 0x64:
        case 0x69:
        case 0x6b:
        case 0x6c:
        case 0x6d:
        case 0x6e:
        case 0x6f:
        case 0x73:
        case 0x74:
        case 0x78:
        case 0x88:
        case 0x00:
        case 0x01:
        case 0x02:
        case 0x03:
        case 0x04:
        case 0x05:
        case 0x06:
        case 0x07:
        case 0x08:
        case 0x09:
        case 0x0e:
        case 0x23:
        case 0x49:
        case 0x55:
        case 0x80:
        case 0x10:
        case 0x24:
        case 0x25:
        case 0x26:
        case 0x3b:
        case 0x42:
        case 0x43:
        case 0x4c:
        case 0x4d:
        case 0x4e:
        case 0x4f:
        case 0x50:
        case 0x51:
        case 0x52:
        case 0x58:
        case 0x67:
        case 0x7f:
        case 0x86:
        case 0x87:
        case 0x0c:
        case 0x0d:
        case 0x11:
        case 0x12:
        case 0x13:
        case 0x17:
        case 0x18:
        case 0x19:
        case 0x1a:
        case 0x1b:
        case 0x20:
        case 0x2d:
        case 0x2e:
        case 0x2f:
        case 0x32:
        case 0x33:
        case 0x34:
        case 0x35:
        case 0x3a:
        case 0x45:
        case 0x47:
        case 0x4a:
        case 0x4b:
        case 0x53:
        case 0x5b:
        case 0x60:
        case 0x62:
        case 0x63:
        case 0x66:
        case 0x68:
        case 0x6a:
        case 0x79:
        case 0x7b:
        case 0x89:
            return true;
        default:
            return false;
        }
    }

    std::uint32_t handlePlayerCommand(WorldRuntime &world, PlayerRecord &player, const std::string &line,
                                      RandomSource &random, bool &fighting, AttackCommandState &attack,
                                      PlayerCommandHost &host, std::string *changedInput)
    {
        PlayerCommandAdapter adapter(world, player, line, random, fighting, attack, host, host.mailInput);
        MailInputScope mailInput(host, adapter.commandInput());
        std::uint32_t result;
        try
        {
            result = handle_commands(adapter.dispatch());
        }
        catch (const NativeDependencyError &)
        {
            adapter.flush();
            throw;
        }
        adapter.flush();
        if (changedInput)
        {
            *changedInput = adapter.changedInput();
        }
        return result;
    }

    std::uint32_t quitPlayerCommand(WorldRuntime &world, PlayerRecord &player, RandomSource &random, bool &fighting,
                                    AttackCommandState &attack, PlayerCommandHost &host)
    {
        PlayerCommandAdapter adapter(world, player, {}, random, fighting, attack, host, host.mailInput);
        try
        {
            const auto result = adapter.invoke(NativeCommandHandler::quit, &player, 0, 0);
            adapter.flush();
            return result;
        }
        catch (const NativeDependencyError &)
        {
            adapter.flush();
            throw;
        }
    }

    void tickPlayerCommands(WorldRuntime &world, PlayerRecord &player, RandomSource &random, bool &fighting,
                            AttackCommandState &attack, PlayerCommandHost &host)
    {
        PlayerCommandAdapter adapter(world, player, {}, random, fighting, attack, host);
        try
        {
            adapter.fastTick();
        }
        catch (const NativeDependencyError &)
        {
            adapter.flush();
            throw;
        }
        adapter.flush();
    }

    void tickSharedPlayerCommands(WorldRuntime &world, RandomSource &random, PlayerCommandHost &host,
                                  std::string &pendingOutput)
    {
        withSharedPlayerAdapter(world, random, host, pendingOutput, [](auto &adapter) { adapter.fastTick(); });
    }

    void pollSharedPlayerCommands(WorldRuntime &world, RandomSource &random, PlayerCommandHost &host,
                                  std::string &pendingOutput)
    {
        withSharedPlayerAdapter(world, random, host, pendingOutput, [](auto &adapter) { adapter.poll(); });
    }

    void queuePlayerCommand(const std::string &line, WorldRuntime &world, PlayerRecord &player, RandomSource &random,
                            bool &fighting, AttackCommandState &attack, PlayerCommandHost &host)
    {
        PlayerCommandAdapter adapter(world, player, line, random, fighting, attack, host);
        adapter.queue();
        adapter.flush();
    }

    void pollPlayerCommands(WorldRuntime &world, PlayerRecord &player, RandomSource &random, bool &fighting,
                            AttackCommandState &attack, PlayerCommandHost &host)
    {
        PlayerCommandAdapter adapter(world, player, {}, random, fighting, attack, host);
        try
        {
            adapter.poll();
        }
        catch (const NativeDependencyError &)
        {
            adapter.flush();
            throw;
        }
        adapter.flush();
    }

    namespace
    {
        class SessionInputAdapter final : public UnsupportedSessionEntryAdapter
        {
            public:
                SessionInputAdapter(WorldRuntime &world, const std::string &line, RandomSource &random,
                                    PlayerCommandHost &host)
                    : world_(world), host_(host), random_(random), input_(line)
                {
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

                SessionEntryHostUser &currentHostUser() override
                {
                    return host_.peers.at(currentUser()).state->host;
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

                const char *input() const override
                {
                    return input_.input();
                }

                int upperByte(std::uint8_t byte) override
                {
                    return std::toupper(byte);
                }

                std::int16_t sameas(const char *a, const char *b) override
                {
                    return world_.sameas(a, b);
                }

                void enableEcho() override
                {
                    auto &state = *host_.peers.at(currentUser()).state;
                    state.echo = true;
                    state.secretInputMask = '\0';
                    state.secretInputMaximumLength = 0;
                }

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

                void selectMessageBank(std::uintptr_t) override
                {
                }

                void resetMessageBank() override
                {
                }

                PlayerRecord *getPlayer(int user) override
                {
                    return host_.peers.at(user).player;
                }

                GangRecord *getGang(const char *name) override
                {
                    return world_.gangs.get_gang_data(name);
                }

                void tellGang(const char *name, int) override
                {
                    // The recovered tell_gang itself has no excluded-user argument.
                    broadcastQuarter4Gang(world_, buffer_, name, host_);
                    buffer_.clear();
                }

                void removeFromGang(int user, const char *name) override
                {
                    removeQuarter4Gang(world_, user, name, host_);
                }

                std::int32_t commitSuicide(int user) override
                {
                    return static_cast<std::int32_t>(commitLifecycleSuicide(world_, user, random_, host_));
                }

                void prompt(int user) override
                {
                    append(host_.prompt(user));
                }

                void flush()
                {
                    if (!buffer_.empty())
                    {
                        tell_user(currentUser());
                    }
                }

            private:
                WorldRuntime &world_;
                PlayerCommandHost &host_;
                RandomSource &random_;
                CommandInput input_;
                std::string buffer_;
        };
    } // namespace

    bool handlePlayerSessionInput(WorldRuntime &world, const std::string &line, RandomSource &random,
                                  PlayerCommandHost &host)
    {
        auto &state = *host.peers.at(host.currentUser).state;
        if (state.host.substateAt1C != 0x83 && state.host.substateAt1C != 0x84 && state.host.substateAt1C != 0x85 &&
            state.host.substateAt1C != 0x86 && state.host.substateAt1C != 0x87 && state.host.substateAt1C != 0x88)
        {
            return false;
        }
        SessionInputAdapter adapter(world, line, random, host);
        SessionEntryState nativeState;
        try
        {
            ljngame_sttrou(nativeState, adapter);
        }
        catch (const NativeDependencyError &)
        {
            adapter.flush();
            throw;
        }
        adapter.flush();
        if (state.host.substateAt1C == 0x82)
        {
            host.save(host.currentUser);
        }
        return true;
    }
} // namespace wccmmud::runtime

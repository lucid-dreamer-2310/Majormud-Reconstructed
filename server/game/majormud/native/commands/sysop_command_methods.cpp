#include "sysop_command_methods.hpp"
#include "sysop_command_text.hpp"

#include <cstdio>
#include <cstring>
#include <string>

namespace wccmmud
{
    namespace
    {
        namespace text = sysop_command_text;

        template <class... Args> std::string formatText(const char *format, Args... args)
        {
            const auto length = std::snprintf(nullptr, 0, format, args...);
            std::string result(static_cast<std::size_t>(length) + 1, '\0');
            std::snprintf(result.data(), result.size(), format, args...);
            result.resize(static_cast<std::size_t>(length));
            return result;
        }

        std::int16_t signedWord(std::uint32_t value)
        {
            const auto bits = static_cast<std::uint16_t>(value);
            std::int16_t result;
            std::memcpy(&result, &bits, sizeof(result));
            return result;
        }

        std::int32_t signedDword(std::uint32_t value)
        {
            std::int32_t result;
            std::memcpy(&result, &value, sizeof(result));
            return result;
        }

        class SysopDispatcher
        {
                PlayerRecord &actor;
                SysopCommandState &state;
                IniSettings &ini;
                SysopCommandRuntime &runtime;

                int user() const
                {
                    return runtime.currentUser();
                }

                int count() const
                {
                    return runtime.argumentCount();
                }

                char *arg(int index)
                {
                    return runtime.argument(index);
                }

                SessionEntryAccess &access()
                {
                    return runtime.access(user());
                }

                bool sysop()
                {
                    return access().sysopAt01 != 0;
                }

                bool matches(int index, const char *keyword)
                {
                    return runtime.sameto(arg(index), keyword) != 0;
                }

                bool equals(int index, const char *keyword)
                {
                    return runtime.sameas(arg(index), keyword) != 0;
                }

                bool allowed(const IniCommandKey &key)
                {
                    return key[0] == '\0' || runtime.hasKey(key.data());
                }

                std::int32_t number(int index)
                {
                    return runtime.decimalLong(arg(index));
                }

                void say(std::string_view bytes)
                {
                    runtime.append(bytes);
                }

                template <class... Args> void print(const char *format, Args... args)
                {
                    say(formatText(format, args...));
                }

                void tell()
                {
                    runtime.tell_user(user());
                }

                void done()
                {
                    say(text::done);
                    tell();
                }

                void missingUser()
                {
                    print(text::cannotFindUser, arg(2));
                    tell();
                }

                void registrationDiagnostic()
                { // 0046272c
                    if (state.demoMode != 0)
                    {
                        say(text::demoEnabled);
                    }
                    print(text::registrationNumber, runtime.turnNumber());
                    print(text::licensedUsers, state.maximumUsers);
                    const int variable = runtime.findTextVariable(text::tcpIpVariable);
                    if (variable != -1 && runtime.textVariableHasCallback(variable))
                    {
                        const auto *value = runtime.callTextVariable(variable);
                        print(text::ipAddress, value);
                        if (state.remoteHostEnabled != 0)
                        {
                            say(text::remoteHostActive);
                        }
                    }
                    print(text::deathSetting, state.deathSetting);
                    tell();
                }

                void help()
                { // 0046284f
                    say(text::helpHeading);
                    say(text::helpBuffers);
                    say(text::helpStatus);
                    say(text::helpMap);
                    say(text::helpGod);
                    say(text::helpList);
                    say(text::helpReport);
                    say(text::helpLightning);
                    say(text::helpGoto);
                    say(text::helpReload);
                    if (sysop())
                    {
                        say(text::helpInitialize);
                        say(text::helpConfigure);
                        say(text::helpReset);
                        say(text::helpDisband);
                        say(text::helpDisable);
                        say(text::helpEnable);
                        say(text::helpGangSize);
                        say(text::helpArena);
                    }
                    tell();
                }

                void debug()
                { // 00462999
                    if (count() == 2)
                    {
                        access().diagnosticAt00 = access().diagnosticAt00 == 0;
                    }
                    else if (count() > 2)
                    {
                        if (matches(2, text::kw_off))
                        {
                            access().diagnosticAt00 = 0;
                        }
                        else if (matches(2, text::kw_on))
                        {
                            access().diagnosticAt00 = 1;
                        }
                        else if (matches(2, text::kw_partial))
                        {
                            access().diagnosticAt00 = 2;
                        }
                        else if (matches(2, text::kw_buffers))
                        {
                            access().diagnosticAt00 = 3;
                        }
                    }
                    print(text::debugMode, static_cast<int>(access().diagnosticAt00));
                    tell();
                }

                void monster()
                { // 00462b16; preserve right-to-left numeric conversions
                    std::uint32_t maximum = 9999, minimum = 0, monsterNumber = 0, room, map;
                    switch (count())
                    {
                    case 2:
                        map = actor.mapNumber;
                        room = actor.roomNumber;
                        break;
                    case 3:
                        monsterNumber = number(2);
                        map = actor.mapNumber;
                        room = actor.roomNumber;
                        break;
                    case 4:
                        monsterNumber = number(2);
                        map = actor.mapNumber;
                        room = number(3);
                        break;
                    case 7:
                        maximum = number(6);
                        [[fallthrough]];
                    case 6:
                        minimum = number(5);
                        [[fallthrough]];
                    case 5:
                        monsterNumber = number(2);
                        map = number(4);
                        room = number(3);
                        break;
                    default:
                        say(text::monsterSyntax);
                        tell();
                        return;
                    }
                    runtime.generateMonster(room, map, -1, monsterNumber, minimum, maximum, -1, 0, true);
                }

                void reset()
                { // 00462da0
                    if (count() >= 4 && equals(2, text::kw_room))
                    {
                        const auto map = count() == 4 ? actor.mapNumber : static_cast<std::uint32_t>(number(4));
                        const auto room = static_cast<std::uint32_t>(number(3));
                        runtime.scheduleRoomRecovery(room, map, false);
                        say(text::done);
                    }
                    else if (count() == 3)
                    {
                        if (equals(2, text::kw_room))
                        {
                            runtime.scheduleRoomRecovery(actor.roomNumber, actor.mapNumber, false);
                            say(text::done);
                        }
                        else if (equals(2, text::kw_area))
                        {
                            runtime.scheduleRoomRecovery(actor.roomNumber, actor.mapNumber, true);
                            say(text::done);
                        }
                        else if (equals(2, text::kw_experience))
                        {
                            if ((actor.flagsAt7D4 & 0x2000u) != 0)
                            {
                                actor.experienceBillions = 0;
                                actor.experienceRemainder = 0;
                                say(text::experienceUnmarked);
                                actor.flagsAt7D4 &= 0xdfffu;
                            }
                            else
                            {
                                say(text::experienceMarked);
                                runtime.restructureExperience(&actor);
                                // TODO: native behavior. Reads/clears +7d4 but sets +7c8.
                                actor.flagsAt7C8 |= 0x2000u;
                            }
                        }
                        else
                        {
                            say(text::resetSyntax);
                        }
                    }
                    else
                    {
                        runtime.scheduleRoomRecovery(actor.roomNumber, actor.mapNumber, false);
                        say(text::done);
                    }
                    tell();
                }

                void buffers()
                { // 00462fde
                    if (count() == 3 && matches(2, text::kw_clear))
                    {
                        runtime.clearStatistics();
                        runtime.displayBufferStatistics();
                    }
                    else if (count() >= 3 && matches(2, text::kw_save))
                    {
                        runtime.displayBufferStatistics();
                        const auto amount = count() == 4 ? number(3) : 0;
                        runtime.saveBuffers(amount);
                    }
                    else
                    {
                        runtime.displayBufferStatistics();
                    }
                }

                void initialize()
                { // 004630e8
                    if (count() == 2)
                    {
                        runtime.reinitializeBuffers(0, 0);
                    }
                    else if (count() == 3)
                    {
                        const auto rate = number(2);
                        // The three-word form accepts negative rates, unlike four words.
                        if (rate == 0)
                        {
                            say(text::initializeSyntax);
                            tell();
                        }
                        else
                        {
                            runtime.reinitializeBuffers(rate, 0);
                        }
                    }
                    else if (count() == 4)
                    {
                        const auto rate = number(2);
                        if (rate < 1)
                        {
                            say(text::initializeSyntax);
                            tell();
                        }
                        else if (matches(3, text::kw_recover))
                        {
                            runtime.reinitializeBuffers(rate, 1);
                        }
                        else
                        {
                            runtime.reinitializeBuffers(rate, 0);
                        }
                    }
                }

                void summon()
                { // gate: 00463209
                    runtime.restoreInput();
                    std::int32_t ambiguous; // filled by native get_item_from_name
                    auto *item = runtime.itemFromName(arg(2), 0, &ambiguous);
                    if (item)
                    {
                        actor.editedAt6FC = 1;
                        print(text::conjured, item->name);
                        runtime.addItemToInventory(user(), 0, -2, item);
                    }
                    else
                    {
                        auto *spell = runtime.spellFromName(arg(2));
                        if (spell)
                        {
                            actor.editedAt6FC = 1;
                            print(text::conjured, spell->name);
                            runtime.addSpellToSpellbook(user(), spell->number);
                        }
                        else if (ambiguous == 0)
                        {
                            say(text::noItemOrSpell);
                            tell();
                        }
                    }
                }

                void expressTrain()
                { // gate: 00463321
                    const auto room = static_cast<std::uint32_t>(number(2));
                    if (room == 0)
                    {
                        return;
                    }
                    std::int32_t map;
                    if (count() > 3)
                    {
                        map = number(3);
                        if (map < 1)
                        {
                            map = signedDword(actor.mapNumber);
                        }
                    }
                    else
                    {
                        map = signedDword(actor.mapNumber);
                    }
                    actor.draggedUser = -1;
                    runtime.stopFollowing(user(), -1);
                    runtime.setPlayerRoom(user(), room, static_cast<std::uint32_t>(map), 0);
                }

                void addonDestination(std::int32_t addon, std::uint32_t room)
                {
                    if (runtime.addonEnabled(addon) != 0)
                    {
                        runtime.setPlayerRoom(user(), room, static_cast<std::uint32_t>(addon), 0);
                    }
                    else
                    {
                        say(text::clearLine);
                        const auto *name = runtime.addonName(addon);
                        print(text::addonRequired, text::normalColour, text::brightColour, name, text::normalColour);
                        tell();
                    }
                }

                void goTo()
                { // 004633f4
                    actor.draggedUser = -1;
                    runtime.stopFollowing(user(), -1);
                    if (runtime.insideAutocombat(user()) != 0 || runtime.beingAttacked(user()) != 0)
                    {
                        say(text::autocombatBlocksTeleport);
                        tell();
                    }
                    else if (runtime.inRetaliation(user()) != 0)
                    {
                        say(text::retaliationBlocksTeleport);
                        tell();
                    }
                    else if (matches(2, text::kw_newhaven))
                    {
                        runtime.setPlayerRoom(user(), 0x866, 1, 0);
                    }
                    else if (matches(2, text::kw_silvermere))
                    {
                        runtime.setPlayerRoom(user(), state.silvermereRoom, 1, 0);
                    }
                    else if (matches(2, text::kw_support) && sysop())
                    {
                        runtime.setPlayerRoom(user(), 0xa4, 1, 0);
                    }
                    else if (matches(2, text::kw_rhudaur))
                    {
                        addonDestination(2, 0x9d7);
                    }
                    else if (matches(2, text::kw_khazarad))
                    {
                        addonDestination(6, 0x4e1);
                    }
                    else if (matches(2, text::kw_lostcity))
                    {
                        addonDestination(16, 0x1aa);
                    }
                    else
                    {
                        say(text::gotoLocations1);
                        say(text::gotoLocations2);
                        tell();
                    }
                }

                void lightning()
                { // 00463772
                    if (count() < 3)
                    {
                        say(text::lightningSyntax);
                        tell();
                        return;
                    }
                    const int targetUser = runtime.userNumber(arg(2), 0);
                    if (targetUser == -2 || targetUser < 0 || targetUser >= runtime.terminalCount())
                    {
                        return;
                    }
                    auto *target = runtime.player(targetUser);
                    if (!target || (state.lightningAnyAlignment == 0 && runtime.legalLevel(target->legalScore) != 5))
                    {
                        say(text::lightningDenied);
                        tell();
                        return;
                    }
                    auto lower = static_cast<std::int32_t>(signedWord(target->maximumHitPoints)) * 25 / 100;
                    const auto upper = static_cast<std::int32_t>(signedWord(target->maximumHitPoints)) * 50 / 100;
                    if (upper < lower)
                    {
                        lower = upper;
                    }
                    const auto roll = runtime.random(0, upper - lower + 1);
                    const auto damageBits = static_cast<std::uint32_t>(roll) + static_cast<std::uint32_t>(lower);
                    const bool wasStanding = target->healthAtB0 > 0;
                    target->healthAtB0 = signedWord(static_cast<std::uint32_t>(target->healthAtB0) - damageBits);
                    say(text::lightningColour);
                    print(text::lightningDamage, signedDword(damageBits));
                    runtime.tell_user(targetUser);
                    say(text::lightningColour);
                    print(text::lightningRoom, target->name);
                    runtime.tell_room(target->mapNumber, target->roomNumber, targetUser, -1, 0, 1, 1, 0xff);
                    // Native threshold is strictly negative, not zero.
                    if (wasStanding && target->healthAtB0 < 0)
                    {
                        target->flagsAt6F4 &= 0xfbffu;
                        target->flagsAt7C8 &= 0xfeffu;
                        runtime.knockPlayerDown(-1, target);
                    }
                    runtime.hostNotice(text::noticeTitle,
                                       formatText(text::lightningNotice, target->name, actor.bbsName));
                    done();
                }

                void values()
                { // 00463a39
                    state.attackDiagnosticAt4877E4 = 5;
                    state.attackDiagnosticAt4877E0 = 5;
                    const auto candidate =
                        count() < 3 ? static_cast<std::uint32_t>(user()) : static_cast<std::uint32_t>(number(2));
                    if (candidate != 0 && candidate < static_cast<std::uint32_t>(runtime.terminalCount()))
                    {
                        runtime.displayAttackValues(signedDword(candidate));
                    }
                    else
                    {
                        // TODO: native behavior. At terminal zero with no third word the
                        // routine still passes margv[2] to get_user_number.
                        const auto target = runtime.userNumber(arg(2), 0);
                        if (target == -2)
                        {
                            return;
                        }
                        if (target < 0)
                        {
                            missingUser();
                        }
                        else
                        {
                            runtime.displayAttackValues(target);
                        }
                    }
                }

                void status()
                { // 00463b27
                    if (count() < 3)
                    {
                        runtime.displayRoomStats(0, 0, user());
                        return;
                    }
                    if (equals(2, text::kw_room) && count() >= 4)
                    {
                        const auto room = static_cast<std::uint32_t>(number(3));
                        const auto map = count() == 5 ? static_cast<std::uint32_t>(number(4)) : 1u;
                        runtime.displayRoomStats(room, map, user());
                    }
                    else
                    {
                        const auto candidate = static_cast<std::uint32_t>(number(2));
                        if (candidate != 0 && candidate < static_cast<std::uint32_t>(runtime.terminalCount()))
                        {
                            runtime.showStatus(signedDword(candidate));
                        }
                        else
                        {
                            const auto target = runtime.userNumber(arg(2), 0);
                            if (target == -2)
                            {
                                return;
                            }
                            if (target < 0)
                            {
                                missingUser();
                            }
                            else
                            {
                                runtime.showStatus(target);
                            }
                        }
                    }
                }

                enum class GangChange
                {
                    disband,
                    disable,
                    enable
                };

                void changeGang(GangChange change)
                {
                    say(text::clearLine);
                    if (count() == 2)
                    {
                        if (change == GangChange::disband)
                        {
                            say(text::disbandSyntax);
                        }
                        else if (change == GangChange::disable)
                        {
                            say(text::disableSyntax);
                        }
                        else
                        {
                            say(text::enableSyntax);
                        }
                    }
                    else
                    {
                        runtime.restoreInput();
                        auto *gang = runtime.gang(arg(2));
                        if (!gang)
                        {
                            print(text::gangNotFound, arg(2));
                        }
                        else
                        {
                            if (change == GangChange::disband)
                            {
                                gang->flagsAt50 |= 1u;
                                gang->flagsAt50 |= 2u;
                            }
                            else if (change == GangChange::disable)
                            {
                                gang->flagsAt50 |= 4u;
                            }
                            else
                            {
                                gang->flagsAt50 &= ~4u;
                            }
                            gang->dirty = 1;
                            if (change == GangChange::disband)
                            {
                                print(text::gangDisbanded, arg(2));
                            }
                            else if (change == GangChange::disable)
                            {
                                print(text::gangDisabled, arg(2));
                            }
                            else
                            {
                                print(text::gangEnabled, arg(2));
                            }
                        }
                    }
                    tell();
                }

                void speak()
                { // 00463d93
                    runtime.restoreInput();
                    say(text::clearLine);
                    // TODO: native behavior. No count >= 3 gate before using margv[2].
                    print(text::speechLine, arg(2));
                    runtime.tellGame(user(), 0, 1, static_cast<std::uint8_t>(state.maximumColourCategory + 1u));
                    say(text::spoken);
                    tell();
                }

                void arena()
                { // 00463df3
                    say(text::clearLine);
                    if (count() == 2 || (count() == 3 && matches(2, text::kw_status)))
                    {
                        if (state.arenaNormalMode == 0)
                        {
                            say(text::arenaCombat);
                        }
                        else
                        {
                            say(text::arenaNormal);
                        }
                    }
                    else if (count() == 3)
                    {
                        if (matches(2, text::kw_normal))
                        {
                            if (state.arenaNormalMode != 0)
                            {
                                say(text::arenaAlreadyNormal);
                            }
                            else if (runtime.anyUserInArena() != 0)
                            {
                                say(text::arenaOccupied);
                            }
                            else
                            {
                                state.arenaNormalMode = 1;
                                say(text::arenaNowNormal);
                            }
                        }
                        else if (matches(2, text::kw_combat))
                        {
                            if (state.arenaNormalMode == 0)
                            {
                                say(text::arenaAlreadyCombat);
                            }
                            else if (runtime.anyUserInArena() != 0)
                            {
                                say(text::arenaOccupied);
                            }
                            else
                            {
                                state.arenaNormalMode = 0;
                                say(text::arenaNowCombat);
                            }
                        }
                        else
                        {
                            say(text::arenaSyntax);
                        }
                    }
                    else
                    {
                        say(text::arenaSyntax);
                    }
                    tell();
                }

                void gangSize()
                { // gate: 0046413f
                    if (count() < 4)
                    {
                        say(text::gangSizeSyntax);
                    }
                    else
                    {
                        runtime.restoreInput();
                        auto *gang = runtime.gang(arg(3));
                        const auto size = number(2);
                        if (!gang)
                        {
                            print(text::gangNotFound, arg(3));
                        }
                        else if (size == 0)
                        {
                            say(text::gangSizeZero);
                        }
                        else
                        {
                            // Full DWORD zero check precedes the truncating word write.
                            gang->members = static_cast<std::uint16_t>(size);
                            gang->dirty = 1;
                            print(text::gangResized, arg(3), static_cast<int>(signedWord(gang->members)));
                        }
                    }
                    tell();
                }

                void god();
                void godShort(int targetUser);
                void godLong(int targetUser);
                void godChange(int targetUser);
                void godOptions(bool includeAbilities);
                void emulate(bool stop);
                std::uint32_t list();
                std::uint32_t report();
                void configure();
                void tweak();
                void clearInventory();

            public:
                SysopDispatcher(PlayerRecord &player, SysopCommandState &globals, IniSettings &settings,
                                SysopCommandRuntime &callbacks)
                    : actor(player), state(globals), ini(settings), runtime(callbacks)
                {
                }

                std::uint32_t run()
                {
                    if (count() == 2 && equals(1, text::kw_lance))
                    {
                        registrationDiagnostic();
                    }
                    if (!sysop() && access().assistantAt02 == 0)
                    {
                        return 0;
                    }
                    if (count() == 1)
                    {
                        help();
                        return 1;
                    }
                    if (ini.logSysopCommands != 0)
                    {
                        runtime.restoreInput();
                        runtime.logText(formatText(text::sysopLog, actor.bbsName, runtime.input()));
                        runtime.parseInput();
                    }

                    // Preserve the prefix-match order and each short-circuit permission
                    // test. A denied subcommand continues through the remaining tree.
                    if (sysop() && state.runtimeMode == 1 && matches(1, text::kw_debug) && state.diagnosticGate == 0x4e)
                    {
                        debug();
                    }
                    else if (state.demoMode == 0 && sysop() && matches(1, text::kw_monster) &&
                             state.diagnosticGate == 0x4e)
                    {
                        monster();
                    }
                    else if (matches(1, text::kw_dump) && sysop() && std::strstr(text::version, text::kw_beta))
                    {
                        runtime.dumpMonsterNumberUsage();
                        runtime.dumpMonsterRecords();
                    }
                    else if (matches(1, text::kw_reset) && sysop() && runtime.hasKey(ini.sysResetRooms.data()))
                    {
                        reset();
                    }
                    else if (matches(1, text::kw_buffers) && allowed(ini.sysBuffersKey))
                    {
                        buffers();
                    }
                    else if (matches(1, text::kw_reload))
                    {
                        runtime.reloadIniSettings();
                        runtime.closeMainLog();
                        runtime.reopenMainLog();
                        say(text::settingsReloaded);
                        tell();
                    }
                    else if (matches(1, text::kw_initialize) && sysop())
                    {
                        initialize();
                    }
                    else if (sysop() && matches(1, text::kw_summon) && count() >= 3 && state.diagnosticGate == 0x4e)
                    {
                        summon();
                    }
                    else if (sysop() && matches(1, text::kw_express_train) && count() >= 3 &&
                             state.diagnosticGate == 0x4e)
                    {
                        expressTrain();
                    }
                    else if (state.demoMode == 0 && matches(1, text::kw_goto) && count() > 2 && allowed(ini.sysGotoKey))
                    {
                        goTo();
                    }
                    else if (state.demoMode == 0 && matches(1, text::kw_lightning) && allowed(ini.sysLightningKey))
                    {
                        lightning();
                    }
                    else if (state.runtimeMode == 1 && sysop() && matches(1, text::kw_transfer))
                    {
                        print(text::transferInfo, runtime.scratch(user()).characterInfoAtA4);
                        tell();
                    }
                    else if (state.runtimeMode == 2 && sysop() && matches(1, text::kw_values))
                    {
                        values();
                    }
                    else if (state.demoMode == 0 && matches(1, text::kw_status) && allowed(ini.sysStatusKey))
                    {
                        status();
                    }
                    else if (state.demoMode == 0 && matches(1, text::kw_disband) &&
                             (sysop() || (ini.sysDisbandKey[0] != '\0' && runtime.hasKey(ini.sysDisbandKey.data()))))
                    {
                        changeGang(GangChange::disband);
                    }
                    else if (matches(1, text::kw_speak) && allowed(ini.sysSpeakKey))
                    {
                        speak();
                    }
                    else if (state.demoMode == 0 && matches(1, text::kw_arena) && sysop())
                    {
                        arena();
                    }
                    else if (state.demoMode == 0 && matches(1, text::kw_disable) && sysop() &&
                             runtime.hasKey(ini.sysDisableGangs.data()))
                    {
                        changeGang(GangChange::disable);
                    }
                    else if (state.demoMode == 0 && matches(1, text::kw_enable) && sysop() &&
                             runtime.hasKey(ini.sysDisableGangs.data()))
                    {
                        changeGang(GangChange::enable);
                    }
                    else if (state.demoMode == 0 && matches(1, text::kw_gangsize) && sysop())
                    {
                        gangSize();
                    }
                    else if (state.demoMode == 0 && matches(1, text::kw_god))
                    {
                        god();
                    }
                    else if (state.demoMode == 0 && state.runtimeMode == 2 && sysop() && matches(1, text::kw_emulate))
                    {
                        emulate(false);
                    }
                    else if (state.demoMode == 0 && state.runtimeMode == 2 && sysop() &&
                             matches(1, text::kw_noemulate) && count() > 2)
                    {
                        emulate(true);
                    }
                    else if (matches(1, text::kw_list))
                    {
                        return list();
                    }
                    else if (matches(1, text::kw_report) && allowed(ini.sysReportKey))
                    {
                        return report();
                    }
                    else if (matches(1, text::kw_map) && allowed(ini.sysMapKey))
                    {
                        runtime.printMap(actor.roomNumber, actor.mapNumber, text::mapFilename, 0, 0x1a, 7);
                    }
                    else if (matches(1, text::kw_configure) && sysop())
                    {
                        configure();
                    }
                    else if (sysop() && matches(1, text::kw_tweak) && state.diagnosticGate == 0x4e)
                    {
                        if (state.runtimeMode == 1)
                        {
                            tweak();
                        }
                    }
                    else
                    {
                        say(text::unrecognized);
                        tell();
                    }
                    return 1;
                }
        };

        // The bodies below follow the DLL's command-specific paths. They are local
        // structure for readability, not additional recovered native methods.

        void SysopDispatcher::godOptions(bool includeAbilities)
        {
            say(text::godOptions1);
            say(text::godOptions2);
            if (includeAbilities)
            {
                say(text::godOptionsWithAbilities);
            }
            else
            {
                say(text::godOptionsWithoutAbilities);
            }
            say(text::godOptions4);
            tell();
        }

        void SysopDispatcher::god()
        { // gate: 00464224
            if (count() == 2)
            {
                say(text::godSyntax);
                godOptions(true);
                return;
            }
            auto target = number(2);
            if (target == 0)
            {
                target = runtime.userNumber(arg(2), 0);
            }
            if (target == -2)
            {
                return;
            }
            if (target < 0 || target >= runtime.terminalCount())
            {
                missingUser();
                return;
            }
            if (runtime.userInGame(target) == 0)
            {
                return;
            }
            if (count() < 5)
            {
                godShort(target);
            }
            else
            {
                godLong(target);
            }
        }

        void SysopDispatcher::godShort(int targetUser)
        { // 0046430f
            const auto option = [&](const char *name, const IniCommandKey &key)
            { return count() == 4 && matches(3, name) && allowed(key); };
            if (option(text::kw_inventory, ini.sysUserInfoKey))
            {
                runtime.displayInventory(targetUser);
            }
            else if (option(text::kw_profile, ini.sysUserInfoKey))
            {
                runtime.displayProfile(targetUser);
            }
            else if (option(text::kw_spells, ini.sysUserInfoKey))
            {
                runtime.displayUserSpells(targetUser, 0x14);
            }
            else if (option(text::kw_powers, ini.sysUserInfoKey))
            {
                runtime.displayUserSpells(targetUser, 0x6b);
            }
            else if (option(text::kw_abilities, ini.sysUserInfoKey))
            {
                runtime.displayAbilities(targetUser);
            }
            else if (option(text::kw_status, ini.sysUserInfoKey))
            {
                runtime.showStatus(targetUser);
            }
            else if (option(text::kw_info, ini.sysUserInfoKey))
            {
                runtime.btuxnf(user(), 0, -19, 0x16, text::listingPrompt);
                runtime.showStatus(targetUser);
                const auto *target = runtime.player(targetUser);
                if (target)
                {
                    print(text::bbsUserid, target->bbsName);
                }
                runtime.displayInventory(targetUser);
                runtime.scratch(user()).flagsAt00 |= 0x40u;
                runtime.scratch(user()).reportPositionAt04 = 0;
                runtime.scratch(user()).reportTargetAt08 = targetUser;
            }
            else if (option(text::kw_retrain, ini.sysRetrainKey))
            {
                auto *target = runtime.player(targetUser);
                if (target)
                {
                    target->characterPointsAt6E2 = 0xffffu;
                    print(text::retrainNotice, target->name);
                    tell();
                }
            }
            else if (option(text::kw_good, ini.sysAlignmentKey))
            {
                if (auto *target = runtime.player(targetUser))
                {
                    target->legalScore = -51;
                    done();
                }
            }
            else if (option(text::kw_saint, ini.sysAlignmentKey))
            {
                if (auto *target = runtime.player(targetUser))
                {
                    target->legalScore = -201;
                    done();
                }
            }
            else if (option(text::kw_neutral, ini.sysAlignmentKey))
            {
                if (auto *target = runtime.player(targetUser))
                {
                    target->legalScore = 0;
                    done();
                }
            }
            else if (option(text::kw_lawful, ini.sysAlignmentKey))
            {
                if (auto *target = runtime.player(targetUser))
                {
                    target->robberyRestrictionAt544 = -10;
                    target->legalScore = -51;
                    done();
                }
            }
            else if (option(text::kw_unlawful, ini.sysAlignmentKey))
            {
                if (auto *target = runtime.player(targetUser))
                {
                    target->robberyRestrictionAt544 = 0;
                    if (target->legalScore < 40)
                    {
                        target->legalScore = 40;
                    }
                    done();
                }
            }
            else if (option(text::kw_jail, ini.sysJailKey))
            {
                runtime.executeJailText(targetUser);
                done();
            }
            else
            {
                godOptions(false);
            }
        }

        void SysopDispatcher::godChange(int targetUser)
        { // gate: 00464c3c
            if (count() == 6 && matches(4, text::kw_name))
            {
                if (std::strlen(arg(5)) >= 11)
                {
                    say(text::nameTooLong);
                    tell();
                    return;
                }
                if (runtime.findUserName(arg(5)) != 0 || number(5) != 0)
                {
                    say(text::nameDenied);
                    tell();
                    return;
                }
                auto *target = runtime.player(targetUser);
                if (target)
                {
                    for (int index = 0; index < 11; ++index)
                    {
                        target->name[index] = '\0';
                    }
                    std::strcpy(target->name, arg(5));
                }
                runtime.rebuildUserIndex();
                say(text::nameChanged1);
                say(text::nameChanged2);
                say(text::nameChanged3);
                tell();
            }
            else if (count() >= 6 && matches(4, text::kw_gang))
            {
                runtime.restoreInput();
                auto *target = runtime.player(targetUser);
                if (target)
                {
                    print(text::gangChanged, target->name, target->gangNameAt6C8);
                    std::memset(target->gangNameAt6C8, 0, 20);
                    std::strncpy(target->gangNameAt6C8, arg(5), 20);
                    // TODO: native behavior. Terminates at +6dc, one byte beyond the
                    // gang field. This zeroes the stored hair length as well.
                    target->hairLengthAt6DC = 0;
                    const auto *gangText = reinterpret_cast<const char *>(target) + 0x6c8;
                    print(text::gangNameSuffix, gangText);
                    say(text::gangCountsWarning);
                    tell();
                }
            }
            else if (count() >= 5 && matches(4, text::kw_sex))
            {
                auto *target = runtime.player(targetUser);
                if (target)
                {
                    print(text::sexChanged, target->name);
                    if (target->sex == 'F')
                    {
                        say(text::male);
                        target->sex = 'M';
                    }
                    else
                    {
                        say(text::female);
                        target->sex = 'F';
                    }
                    tell();
                }
            }
            else
            {
                say(text::noChange);
                tell();
            }
        }

        void SysopDispatcher::godLong(int targetUser)
        { // 00464972
            if (matches(3, text::kw_add))
            {
                if (matches(4, text::kw_life) && allowed(ini.sysAddLifeKey))
                {
                    auto *target = runtime.player(targetUser);
                    if (target && target->livesRemaining < 9)
                    {
                        runtime.hostNotice(text::noticeTitle,
                                           formatText(text::addLifeNotice, actor.bbsName, target->bbsName));
                        target->livesRemaining = signedWord(static_cast<std::uint32_t>(target->livesRemaining) + 1u);
                        done();
                    }
                }
                else if (matches(4, text::kw_evil) && allowed(ini.sysEditEvilKey))
                {
                    auto *target = runtime.player(targetUser);
                    if (target)
                    {
                        if (count() == 6)
                        {
                            const auto addition = number(5);
                            target->legalScore = signedWord(static_cast<std::uint32_t>(target->legalScore) +
                                                            static_cast<std::uint32_t>(addition));
                        }
                        else
                        {
                            target->legalScore = 0;
                        }
                        done();
                    }
                }
                else
                {
                    say(text::noAdd);
                    tell();
                }
            }
            else if (matches(3, text::kw_clear))
            {
                if (matches(4, text::kw_suicide) && allowed(ini.sysClearSuicideKey))
                {
                    if (auto *target = runtime.player(targetUser))
                    {
                        std::strcpy(target->suicidePasswordAt6E4, text::emptyText);
                        done();
                    }
                }
                else
                {
                    say(text::noClear);
                    tell();
                }
            }
            else if (matches(3, text::kw_speak) && allowed(ini.sysSpeakKey))
            {
                runtime.restoreInput();
                print(text::godSpeech, arg(4));
                runtime.prfPrompt(targetUser);
                runtime.tell_user(targetUser);
                say(text::spoken);
                tell();
            }
            else if (matches(3, text::kw_change) && allowed(ini.sysChangeKey))
            {
                godChange(targetUser);
            }
            else if (matches(3, text::kw_disable))
            {
                if (matches(4, text::kw_topten) && allowed(ini.sysTopTenKey))
                {
                    if (auto *target = runtime.player(targetUser))
                    {
                        target->flagsAt700 |= 0x4000u;
                    }
                    // Native successful DISABLE TOPTEN emits no completion text.
                }
                else
                {
                    say(text::noDisable);
                    tell();
                }
            }
            else if (matches(3, text::kw_enable))
            {
                if (matches(4, text::kw_topten) && allowed(ini.sysTopTenKey))
                {
                    if (auto *target = runtime.player(targetUser))
                    {
                        target->flagsAt700 &= 0xbfffu;
                        done();
                    }
                }
                else
                {
                    say(text::noEnable);
                    tell();
                }
            }
            else if (matches(3, text::kw_verify))
            {
                if (matches(4, text::kw_abilities))
                {
                    if (auto *target = runtime.player(targetUser))
                    {
                        runtime.repairLegacyAbilities(target);
                        say(text::done);
                    }
                    else
                    {
                        say(text::userNotFound);
                    }
                }
                else
                {
                    say(text::verifyOnlyAbilities);
                }
                tell();
            }
            else
            {
                say(text::noGod);
                tell();
            }
        }

        void SysopDispatcher::emulate(bool stop)
        { // 00465124 / 0046520e
            if (!stop && count() < 3)
            {
                runtime.showCurrentEmulations();
                return;
            }
            const auto candidate = number(2);
            if (candidate != 0)
            {
                // Unsigned comparison with zero accepts every nonzero bit pattern,
                // including negative decimal input, without checking terminal count.
                if (stop)
                {
                    runtime.stopEmulation(candidate);
                }
                else
                {
                    runtime.startEmulation(candidate);
                }
                return;
            }
            const auto target = runtime.userNumber(arg(2), 0);
            if (target == -2)
            {
                return;
            }
            if (stop)
            {
                // TODO: native behavior. This branch has no target >= 0 test.
                if (target < runtime.terminalCount())
                {
                    runtime.stopEmulation(target);
                }
                else
                {
                    missingUser();
                }
            }
            else
            {
                if (target < 0 || target >= runtime.terminalCount())
                {
                    missingUser();
                }
                else
                {
                    runtime.startEmulation(target);
                }
            }
        }

        std::uint32_t SysopDispatcher::list()
        { // 004652e7
            if (count() < 3)
            {
                say(text::listOptions);
                if (state.extendedDiagnostics != 0 && sysop())
                {
                    say(text::listExtraOptions);
                }
                tell();
                return 1;
            }
            if (state.extendedDiagnostics == 0 || !sysop())
            {
                if (matches(2, text::kw_users) && allowed(ini.sysListUserKey))
                {
                    runtime.scanUsers(1);
                }
                else if (matches(2, text::kw_evil) && allowed(ini.sysListUserKey))
                {
                    runtime.scanUsers(2);
                }
                else if (matches(2, text::kw_newlimited) && allowed(ini.sysListLimitKey))
                {
                    runtime.listNewLimitedItems();
                }
                else if (matches(2, text::kw_limited_items) && allowed(ini.sysListLimitKey))
                {
                    runtime.listLimitedItems();
                }
                else if (count() >= 4 && matches(2, text::kw_gang) && allowed(ini.sysListLimitKey))
                {
                    runtime.restoreInput();
                    runtime.displayGangMembers(arg(3), user());
                    return 2;
                }
                else
                {
                    say(text::noListLimited);
                    tell();
                }
                return 1;
            }
            if (matches(2, text::kw_items))
            {
                runtime.listItems();
            }
            else if (matches(2, text::kw_known_monsters))
            {
                runtime.listKnownMonsters();
            }
            else if (matches(2, text::kw_newlimited) && allowed(ini.sysListLimitKey))
            {
                runtime.listNewLimitedItems();
            }
            else if (matches(2, text::kw_limited_items) && allowed(ini.sysListLimitKey))
            {
                runtime.listLimitedItems();
            }
            else if (matches(2, text::kw_active_monsters))
            {
                const auto amount = count() < 5 ? 10u : static_cast<std::uint32_t>(number(4));
                const auto start = count() == 3 ? 1u : static_cast<std::uint32_t>(number(3));
                runtime.listActiveMonsters(start, amount);
            }
            else if (matches(2, text::kw_spells))
            {
                runtime.listSpells();
            }
            else if (matches(2, text::kw_users) && allowed(ini.sysListUserKey))
            {
                runtime.scanUsers(1);
            }
            else if (matches(2, text::kw_evil) && allowed(ini.sysListUserKey))
            {
                runtime.scanUsers(2);
            }
            else if (matches(2, text::kw_text))
            {
                if (count() == 4)
                {
                    const auto value = number(3);
                    runtime.displayLongText(value, 0);
                }
            }
            else if (matches(2, text::kw_restock))
            {
                const auto map = count() < 4 ? 0u : static_cast<std::uint32_t>(number(3));
                runtime.displayRestocking(map);
            }
            else if (matches(2, text::kw_gang) && allowed(ini.sysListLimitKey))
            {
                if (count() > 3)
                {
                    runtime.restoreInput();
                    runtime.displayGangMembers(arg(3), user());
                    return 2;
                }
            }
            else
            {
                say(text::noListFull);
                tell();
            }
            return 1;
        }

        std::uint32_t SysopDispatcher::report()
        { // gate: 004657c5
            if (count() == 2)
            {
                say(text::reportHeading);
                say(text::reportOptions);
                tell();
            }
            else if (matches(2, text::kw_users))
            {
                if (count() == 4)
                {
                    runtime.displaySysopUserReport(user(), 0, arg(3));
                }
                else
                {
                    runtime.displaySysopUserReport(user(), 0, nullptr);
                }
                return 2;
            }
            else if (matches(2, text::kw_notopten))
            {
                runtime.displaySysopUserReport(user(), 1, nullptr);
                return 2;
            }
            else
            {
                // MEMORY is compared in the original but has no body or output.
                matches(2, text::kw_memory);
            }
            return 1;
        }

        void SysopDispatcher::configure()
        { // gate: 0046594b
            if (count() == 3)
            {
                if (!matches(2, text::kw_show))
                {
                    say(text::noConfigure); // Native branch leaves text buffered.
                }
                else
                {
                    say(text::configurationHeading);
                    if (state.extendedDiagnostics != 0)
                    {
                        print(text::generationRate, state.monsterGenerationSeconds);
                        print(text::regenerationMinutes, state.regenerationMinutes);
                    }
                    print(text::normalCredits, state.normalCredits);
                    print(text::exemptCredits, state.exemptCredits);
                    print(text::exemptFreeTime, state.exemptFreeTime);
                    print(text::maximumUsers, state.maximumUsers);
                    print(text::pollRate, state.pollRate);
                    print(text::initRate, state.initRate);
                    if (ini.trackLimited != 0)
                    {
                        say(text::limitedTracking);
                    }
                    print(text::logFilename, ini.logFile.data());
                    tell();
                }
            }
            else if (count() < 4)
            {
                if (state.extendedDiagnostics == 0 || !sysop())
                {
                    say(text::configureOptionsLimited);
                }
                else
                {
                    say(text::configureOptionsFull);
                }
                tell();
            }
            else if (state.demoMode == 0 && state.extendedDiagnostics != 0 && sysop() && matches(2, text::kw_genrate))
            {
                const auto rate = number(3);
                if (rate > 0)
                {
                    state.monsterGenerationSeconds = rate;
                    print(text::newGenerationRate, rate);
                    tell();
                }
            }
            else if (state.demoMode == 0 && state.extendedDiagnostics != 0 && sysop() && matches(2, text::kw_minwait))
            {
                const auto minutes = number(3);
                if (minutes >= 0)
                {
                    state.regenerationMinutes = minutes;
                    print(text::regenerationMinutes, minutes);
                    tell();
                }
            }
            else if (state.demoMode == 0 && matches(2, text::kw_maxusers))
            {
                auto maximum = number(3);
                if (maximum > state.licensedUserLimit)
                {
                    maximum = state.licensedUserLimit;
                }
                if (maximum < 1)
                {
                    maximum = 1;
                }
                state.maximumUsers = maximum;
                print(text::newMaximumUsers, state.maximumUsers);
                tell();
            }
            else
            {
                say(text::invalidOption);
                tell();
            }
        }

        void SysopDispatcher::clearInventory()
        { // first loop: 00465d27
            for (int index = 0; index < 100; ++index)
            {
                if (actor.inventoryItems[index] != 0)
                {
                    if (auto *item = runtime.item(actor.inventoryItems[index]))
                    {
                        runtime.removeLogicalFromUser(item, &actor);
                    }
                }
                actor.inventoryItems[index] = 0;
            }
            for (int index = 0; index < 20; ++index)
            {
                if (actor.wornItems[index] != 0)
                {
                    auto *item = runtime.item(actor.wornItems[index]);
                    // The native callback receives null if this lookup fails.
                    runtime.unequipItemAbilities(user(), &actor, item);
                }
                actor.wornItems[index] = 0;
            }
            for (int index = 0; index < 50; ++index)
            {
                if (actor.keyItems[index] != 0)
                {
                    auto *item = runtime.item(actor.keyItems[index]);
                    runtime.unequipItemAbilities(user(), &actor, item);
                    if (item)
                    {
                        runtime.removeLogicalFromUser(item, &actor);
                    }
                }
                actor.keyItems[index] = 0;
                actor.keyUses[index] = -2;
            }
            actor.carriedItemWeight = 0;
            actor.runic = 0;
            actor.platinum = 0;
            actor.gold = 0;
            actor.silver = 0;
            actor.copper = 0;
            say(text::donePeriod);
            tell();
        }

        void SysopDispatcher::tweak()
        { // gate: 00465ca9
            if (count() == 3)
            {
                if (matches(2, text::kw_clear))
                {
                    clearInventory();
                }
                else
                {
                    say(text::noCommand);
                    tell();
                }
                return;
            }
            if (count() < 4)
            {
                say(text::editOptions1);
                say(text::editOptions2);
                say(text::editOptions3);
                say(text::editOptions4);
                tell();
                return;
            }
            // Every edit preserves its distinct truncation, addition, and dirty-byte
            // behavior. In particular these are not all equivalent to stat setters.
            if (matches(2, text::kw_hp))
            {
                const auto value = number(3);
                if (value > 0)
                {
                    actor.healthAtB0 = signedWord(value);
                    actor.maximumHitPoints = static_cast<std::uint16_t>(value);
                    actor.editedAt6FC = 1;
                }
            }
            else if (matches(2, text::kw_randomhp))
            {
                const auto value = number(3);
                if (value > 0)
                {
                    print(text::randomHpBefore, static_cast<int>(actor.hitPointBonusAt724));
                    tell();
                    actor.hitPointBonusAt724 = static_cast<std::uint8_t>(value);
                    actor.editedAt6FC = 1;
                }
            }
            else if (matches(2, text::kw_intellect))
            {
                const auto value = number(3);
                if (value > 0)
                {
                    actor.effectiveIntellect = static_cast<std::uint16_t>(value);
                    actor.intellect = static_cast<std::uint16_t>(value);
                    actor.editedAt6FC = 1;
                }
            }
            else if (matches(2, text::kw_wisdom))
            {
                const auto value = number(3);
                if (value > 0)
                {
                    actor.effectiveWillpower = static_cast<std::uint16_t>(value);
                    actor.willpower = static_cast<std::uint16_t>(value);
                    actor.editedAt6FC = 1;
                }
            }
            else if (matches(2, text::kw_strength))
            {
                const auto value = number(3);
                if (value > 0)
                {
                    actor.effectiveStrength = static_cast<std::uint16_t>(value);
                    actor.strength = static_cast<std::uint16_t>(value);
                    actor.editedAt6FC = 1;
                }
            }
            else if (matches(2, text::kw_health))
            {
                const auto value = number(3);
                if (value > 0)
                {
                    actor.effectiveHealth = static_cast<std::uint16_t>(value);
                    actor.health = static_cast<std::uint16_t>(value);
                    actor.editedAt6FC = 1;
                }
            }
            else if (matches(2, text::kw_agility))
            {
                const auto value = number(3);
                if (value > 0)
                {
                    actor.effectiveAgility = static_cast<std::uint16_t>(value);
                    actor.agility = static_cast<std::uint16_t>(value);
                    actor.editedAt6FC = 1;
                }
            }
            else if (matches(2, text::kw_charm))
            {
                const auto value = number(3);
                if (value > 0)
                {
                    actor.effectiveCharm = static_cast<std::uint16_t>(value);
                    actor.charm = static_cast<std::uint16_t>(value);
                    actor.editedAt6FC = 1;
                }
            }
            else if (matches(2, text::kw_experience))
            {
                const auto value = static_cast<std::uint32_t>(number(3));
                runtime.addExperience(user(), value, 1);
                actor.editedAt6FC = 1;
            }
            else if (matches(2, text::kw_light))
            {
                const auto value = number(3);
                actor.lightAtCC =
                    signedWord(static_cast<std::uint32_t>(actor.lightAtCC) + static_cast<std::uint32_t>(value));
                actor.editedAt6FC = 1;
                print(text::newLightLevel, static_cast<int>(actor.lightAtCC));
                tell();
            }
            else if (matches(2, text::kw_lives))
            {
                actor.livesRemaining = signedWord(number(3));
                actor.editedAt6FC = 1;
            }
            else if (matches(2, text::kw_level))
            {
                actor.level = static_cast<std::uint16_t>(number(3));
                actor.editedAt6FC = 1;
            }
            else if (matches(2, text::kw_class))
            {
                actor.classId = static_cast<std::uint16_t>(number(3));
                actor.editedAt6FC = 1;
            }
            else if (matches(2, text::kw_race))
            {
                const auto value = number(3);
                if (value == 0)
                {
                    actor.flagsAt7D4 &= 0xff7fu;
                    actor.raceChangeBaselineAt7DC = 0;
                }
                else
                {
                    actor.raceId = static_cast<std::uint16_t>(value);
                }
                actor.editedAt6FC = 1;
            }
            else if (matches(2, text::kw_revision))
            {
                actor.recordVersionAt720 = signedWord(number(3));
                actor.editedAt6FC = 1;
            }
            else if (matches(2, text::kw_mana))
            {
                const auto value = number(3);
                actor.maximumMana = static_cast<std::uint16_t>(value);
                actor.currentMana = signedWord(value);
                actor.editedAt6FC = 1;
            }
            else if (matches(2, text::kw_copper))
            {
                const auto value = number(3);
                actor.copper += static_cast<std::uint32_t>(value);
                actor.editedAt6FC = 1;
            }
            else if (matches(2, text::kw_gold))
            {
                const auto value = number(3);
                actor.gold += static_cast<std::uint32_t>(value);
                actor.editedAt6FC = 1;
            }
            else if (matches(2, text::kw_userdefined))
            {
                const auto value = number(3);
                actor.runic += static_cast<std::uint32_t>(value);
                actor.editedAt6FC = 1;
            }
            else if (matches(2, text::kw_evil))
            {
                const auto value = number(3);
                actor.legalScore =
                    signedWord(static_cast<std::uint32_t>(actor.legalScore) + static_cast<std::uint32_t>(value));
                actor.editedAt6FC = 1;
            }
            else
            {
                say(text::noEdit);
                tell();
            }
            // Also called after an invalid edit or a rejected nonpositive value.
            runtime.calculateSecondaryStats(user(), 1);
        }

    } // namespace

    std::uint32_t cmd_sysop(PlayerRecord *player, SysopCommandState &state, IniSettings &ini,
                            SysopCommandRuntime &runtime)
    {
        if (!player)
        {
            return 0;
        }
        return SysopDispatcher(*player, state, ini, runtime).run();
    }

} // namespace wccmmud

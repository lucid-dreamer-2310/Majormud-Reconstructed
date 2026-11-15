#include "combat_resolution_methods.hpp"
#include "combat_command_methods.hpp"
#include "economy_methods.hpp"
#include "misc_methods.hpp"
#include "player_methods.hpp"
#include "spell_effect_methods.hpp"
#include "target_filter_methods.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <utility>

namespace wccmmud
{
    namespace
    {

        constexpr auto kWhiteCombatPrefix = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]\x1b[[\x1b[1m| \b \b \b]"
                                            "\x1b[[\x1b[37m| \b \b \b]";
        constexpr auto kBrightRedCombatPrefix = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]\x1b[[\x1b[1;31m"
                                                "| \b \b \b \b]";
        constexpr auto kBoldRedCombatPrefix = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                              "\x1b[[\x1b[1m| \b \b \b]"
                                              "\x1b[[\x1b[31m| \b \b \b]";
        constexpr auto kRedCombatPrefix = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]\x1b[[\x1b[0;31m"
                                          "| \b \b \b \b]";
        constexpr auto kCyanCombatPrefix = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]\x1b[[\x1b[0;36m"
                                           "| \b \b \b \b]";
        constexpr auto kNeutralPrefix = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr auto kCombatEngagedPrefix = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                              "\x1b[[\x1b[0;33m| \b \b \b \b]";
        // The second half of kCombatEngagedPrefix; the backstab engagement prints it as its own prf.
        constexpr auto kCombatEngagedColour = "\x1b[[\x1b[0;33m| \b \b \b \b]";
        constexpr auto kBrightRedPrompt = "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";
        constexpr auto kDiagnosticAttackerStyle = "\x1b[[\x1b[1m| \b \b \b]\x1b[[\x1b[31m| \b \b \b]";
        constexpr auto kDiagnosticDefenderStyle = "\x1b[[\x1b[33m| \b \b \b]";
        constexpr auto kDiagnosticTargetStyle = "\x1b[[\x1b[1;31m| \b \b \b \b]";

        template <typename... Args> std::string formatNative(std::string_view format, Args... args)
        {
            const std::string owned(format);
            const int length = std::snprintf(nullptr, 0, owned.c_str(), args...);
            if (length <= 0)
            {
                return {};
            }
            std::string result(static_cast<std::size_t>(length), '\0');
            std::snprintf(result.data(), result.size() + 1, owned.c_str(), args...);
            return result;
        }

        std::string boundedText(const char *text, std::size_t capacity)
        {
            std::size_t length = 0;
            while (length < capacity && text[length] != '\0')
            {
                ++length;
            }
            return std::string(text, length);
        }

        std::string capitalizeFirst(std::string text)
        {
            if (!text.empty())
            {
                text[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(text[0])));
            }
            return text;
        }

        std::uint32_t playerDwordAt(const PlayerRecord &player, std::size_t offset)
        {
            const auto *bytes = reinterpret_cast<const unsigned char *>(&player) + offset;
            return static_cast<std::uint32_t>(bytes[0]) | (static_cast<std::uint32_t>(bytes[1]) << 8) |
                   (static_cast<std::uint32_t>(bytes[2]) << 16) | (static_cast<std::uint32_t>(bytes[3]) << 24);
        }

        std::int16_t wrappedWord(std::uint16_t bits)
        {
            std::int16_t result = 0;
            std::memcpy(&result, &bits, sizeof result);
            return result;
        }

        std::int16_t subtractWord(std::int16_t value, std::int32_t amount)
        {
            return wrappedWord(static_cast<std::uint16_t>(value) - static_cast<std::uint16_t>(amount));
        }

        std::int16_t addWord(std::int16_t value, std::int32_t amount)
        {
            return wrappedWord(static_cast<std::uint16_t>(value) + static_cast<std::uint16_t>(amount));
        }

        std::int8_t wrappedByte(std::uint8_t bits)
        {
            std::int8_t result = 0;
            std::memcpy(&result, &bits, sizeof result);
            return result;
        }

        std::string monsterName(const MonsterRecord &monster)
        {
            std::size_t length = 0;
            while (length < sizeof monster.name && monster.name[length] != '\0')
            {
                ++length;
            }
            return std::string(monster.name, length);
        }

        void appendRoomCombatMessage(const char *prefix, const char *format, const std::string &first,
                                     const std::string &second, std::uint32_t map, std::uint32_t room,
                                     MonsterCombatResolutionRuntime &runtime)
        {
            char text[192]{};
            std::snprintf(text, sizeof text, format, first.c_str(), second.c_str());
            if (text[0] != '\0')
            {
                text[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(text[0])));
            }
            runtime.append(prefix);
            runtime.append(text);
            runtime.tell_room(map, room, -1, -1, 0, 1, 1, 0xff);
        }

        void applyRetaliatoryDamage(MonsterRecord &attacker, const MonsterRecord &defender,
                                    MonsterCombatResolutionRuntime &runtime)
        {
            const auto ability = runtime.monsterAbilityValue(0x48, defender);
            if (ability == 0)
            {
                return;
            }

            const auto upper = std::max<std::int32_t>(ability + 1, 1);
            // 0042f827/0042f90c call RNG before reading the current HP word.
            const auto reflected = runtime.genrdn(1, upper);
            attacker.currentHealthAt18 = subtractWord(attacker.currentHealthAt18, reflected);
            // The native code only applies an upper clamp here. It does not check
            // whether the retaliation killed the attacking monster.
            if (attacker.currentHealthAt18 > attacker.maximumHealthAt104)
            {
                attacker.currentHealthAt18 = attacker.maximumHealthAt104;
            }
        }

        void appendFighterValues(const FighterView &fighter, BufferedGameOutput &runtime)
        {
            runtime.append(formatNative("AV %-5d DV %-5d ", fighter.attackRating, fighter.defenseRating));
            runtime.append(formatNative("DR %-5d DG %-4d ", fighter.armor, fighter.defensiveChanceAt20));
            runtime.append(formatNative("EU %-5d D %5d/%-5d CR %3d\r", fighter.valueAt14, fighter.minimumDamage,
                                        fighter.maximumDamage, fighter.criticalChance));
        }

        void displayFighterDiagnostics(int user, bool attackerView, const FighterView &attacker,
                                       const FighterView &defender, BufferedGameOutput &runtime)
        {
            runtime.append(kNeutralPrefix);
            runtime.append(attackerView ? kDiagnosticAttackerStyle : kDiagnosticTargetStyle);
            runtime.append(attackerView ? "Attacker (You) " : "Attacker       ");
            appendFighterValues(attacker, runtime);
            runtime.append(kDiagnosticDefenderStyle);
            runtime.append(attackerView ? "Attackee       " : "Attackee (You) ");
            appendFighterValues(defender, runtime);
            runtime.tell_user(user);
        }

        void displayMonsterAttackDiagnostics(int user, const FighterView &attacker, const FighterView &defender,
                                             BufferedGameOutput &runtime)
        {
            runtime.append(kNeutralPrefix);
            runtime.append(kDiagnosticAttackerStyle);
            runtime.append("Attacker        ");
            appendFighterValues(attacker, runtime);
            runtime.append(kDiagnosticDefenderStyle);
            runtime.append("Attackee (You) ");
            appendFighterValues(defender, runtime);
            runtime.tell_user(user);
        }

        void recoverFromDaze(PlayerRecord &player, int user, PlayerCombatResolutionRuntime &runtime)
        {
            if ((player.flagsAt7C8 & 0x0200u) == 0)
            {
                return;
            }
            const auto remaining = static_cast<std::uint8_t>(static_cast<std::uint8_t>(player.dazeCountdownAt7EA) - 1u);
            player.dazeCountdownAt7EA = wrappedByte(remaining);
            if (remaining != 0)
            {
                return;
            }

            player.flagsAt7C8 &= static_cast<std::uint16_t>(~0x0200u);
            runtime.append(kCombatEngagedPrefix);
            runtime.append("Slightly dazed you get back onto your feet.\r");
            runtime.tell_user(user);
            runtime.append(kCombatEngagedPrefix);
            runtime.append(formatNative("Slightly dazed %s rises from the floor.\r",
                                        boundedText(player.name, sizeof player.name).c_str()));
            runtime.tell_room(player.mapNumber, player.roomNumber, user, -1, 0, 1, 1, 0xff);
        }

        void appendRetaliationMessage(const MessageRecord *message, int attackerUser, int defenderUser,
                                      std::int32_t damage, const PlayerRecord &attacker,
                                      PlayerCombatResolutionRuntime &runtime)
        {
            if (!message)
            {
                runtime.append(formatNative("You took %d damage!\r", damage));
                runtime.tell_user(attackerUser);
                return;
            }

            runtime.append(formatNative(message_line(*message, 1),
                                        boundedText(attacker.name, sizeof attacker.name).c_str(), damage));
            runtime.append("\r");
            runtime.tell_user(defenderUser);
            runtime.append(formatNative(message_line(*message, 2), damage));
            runtime.append("\r");
            runtime.tell_user(attackerUser);
            runtime.append(formatNative(message_line(*message, 3),
                                        boundedText(attacker.name, sizeof attacker.name).c_str(), damage));
            runtime.append("\r");
            runtime.tell_room(attacker.mapNumber, attacker.roomNumber, attackerUser, defenderUser, 0, 1, 1, 0xff);
        }

        void appendMonsterRetaliationMessage(const MessageRecord *message, int attackerUser, std::int32_t damage,
                                             const PlayerRecord &attacker, UserMonsterCombatResolutionRuntime &runtime)
        {
            if (!message)
            {
                runtime.append(formatNative("You took %d damage.\r", damage));
                runtime.tell_user(attackerUser);
                return;
            }

            runtime.append(formatNative(message_line(*message, 2), damage));
            runtime.append("\r");
            runtime.tell_user(attackerUser);
            const auto attackerName = boundedText(attacker.name, sizeof attacker.name);
            runtime.append(formatNative(message_line(*message, 3), attackerName.c_str(), damage));
            runtime.append("\r");
            runtime.tell_room(attacker.mapNumber, attacker.roomNumber, attackerUser, -1, 0, 1, 1, 0xff);
        }

        void reflectPlayerDefenseAgainstMonster(MonsterRecord &monster, const KnownMonsterRecord &known, int targetUser,
                                                const PlayerRecord &target, std::int32_t ability, std::size_t wornSlot,
                                                MessageCache &messages, MonsterUserCombatResolutionRuntime &runtime)
        {
            const auto upper = ability + 1 < 1 ? 1 : ability + 1;
            const auto damage = runtime.genrdn(1, upper);
            monster.currentHealthAt18 = subtractWord(monster.currentHealthAt18, damage);
            // The native damage/clamp precedes ability 137's item lookup. The spell
            // path deliberately reads the same-index worn item too.
            if (monster.currentHealthAt18 > known.maximumHitPointsAt78)
            {
                monster.currentHealthAt18 = known.maximumHitPointsAt78;
            }
            const auto messageNumber =
                static_cast<std::uint32_t>(get_item_ability_value(0x89, target.wornItems[wornSlot], nullptr, runtime));
            auto *message = messageNumber == 0 ? nullptr : messages.get_message_data(messageNumber);
            if (!message)
            {
                return;
            }
            runtime.append(formatNative(message_line(*message, 1), monster.name, damage));
            runtime.append("\r");
            runtime.tell_user(targetUser);
            // Native uses line three, rereads the shared row/name after delivery and
            // broadcasts in the target player's room, even if the monster moved.
            runtime.append(formatNative(message_line(*message, 3), monster.name, damage));
            runtime.append("\r");
            runtime.tell_room(target.mapNumber, target.roomNumber, -1, targetUser, 0, 1, 1, 0xff);
        }

        void provokeMonsterAgainstPlayer(MonsterRecord &monster, const PlayerRecord &attacker,
                                         UserMonsterCombatResolutionRuntime &runtime)
        {
            if ((monster.flagsAt128 & 1u) != 0 || monster.kindAt12C == 0x25)
            {
                return;
            }
            const auto roll = runtime.genrdn(1, 100);
            if (roll >= monster.followChanceAt108 && monster.stateAt106 != 3 && monster.stateAt106 != 0 &&
                monster.stateAt106 != 4)
            {
                return;
            }
            if (monster.kindAt12C == 5 && monster.ownerName[0] != '\0')
            {
                return;
            }

            monster.dirty = 1;
            // TODO: fix (native behavior) — the DLL uses unbounded strcpy for these
            // fixed 30-byte record fields and assumes the source is terminated.
            std::strcpy(monster.ownerName, attacker.name);
            monster.attackBlockAt116 = 0;
        }

        void updateMonsterTargetAfterAttack(MonsterRecord &monster, const KnownMonsterRecord &known,
                                            const PlayerRecord &target, MonsterUserCombatResolutionRuntime &runtime)
        {
            if (known.groupAt54 == 0x25 || (known.groupAt54 == 5 && monster.ownerName[0] != '\0'))
            {
                return;
            }

            if (runtime.genrdn(1, 100) < known.followAt6E)
            {
                monster.dirty = 1;
                // TODO: fix (native behavior) — the DLL copies the player name into
                // the fixed active-monster field without a length bound.
                std::strcpy(monster.ownerName, target.name);
                monster.attackBlockAt116 = 0;
            }
            else if (monster.stateAt106 != 4 && monster.stateAt106 != 0 && monster.stateAt106 != 3)
            {
                monster.dirty = 1;
                monster.ownerName[0] = '\0';
            }
        }

        void releaseMonsterFromMatchingEnslavement(MonsterRecord &monster, UserMonsterCombatResolutionRuntime &runtime)
        {
            monster.dirty = 1;
            monster.attackBlockAt116 = 0;
            monster.flagsAt128 &= ~std::uint32_t{1};
            for (std::size_t slot = 0; slot < 5; ++slot)
            {
                const auto spellNumber = monster.activeSpells[slot];
                if (spellNumber == 0)
                {
                    continue;
                }
                const auto *spell = runtime.get_spell_data(spellNumber);
                if (!spell)
                {
                    monster.dirty = 1;
                    monster.activeSpells[slot] = 0;
                    monster.activeSpellValues[slot] = 0;
                    monster.activeSpellRounds[slot] = 0;
                    continue;
                }
                for (const auto ability : spell->abilityIds)
                {
                    if (ability != 6)
                    {
                        continue;
                    }
                    runtime.terminateMonsterSpell(monster, *spell, monster.activeSpellValues[slot]);
                    monster.dirty = 1;
                    monster.activeSpells[slot] = 0;
                    monster.activeSpellValues[slot] = 0;
                    monster.activeSpellRounds[slot] = 0;
                }
            }
        }

        void stampRoomKill(RoomRecord &room, std::uint16_t cycleStartMinutes, MonsterDeathRuntime &runtime)
        {
            room.lastKilledMinutesAt562 = packed_time_to_minutes(runtime.currentPackedTime());
            if (room.lastKilledMinutesAt562 < cycleStartMinutes)
            {
                room.lastKilledMinutesAt562 = static_cast<std::uint16_t>(room.lastKilledMinutesAt562 + 1440);
            }
            room.dirty = 1;
        }

        // One native prf per currency line. The DLL formats the amount with _l2as,
        // which prints a signed long with thousands separators.
        void appendCurrencyDrop(std::uint32_t amount, std::string_view currency, MonsterDeathRuntime &runtime)
        {
            const std::string digits = static_cast<std::int32_t>(amount) < 0
                                           ? "-" + format_unsigned_with_commas(0u - amount)
                                           : format_unsigned_with_commas(amount);
            runtime.append(digits + " " + std::string(currency) + " drop to the ground.\r");
        }

    } // namespace

    // 00424eb7. Remove a dead active monster from its room and template counts,
    // deposit carried money and items, run its death effects, then recycle its ID.
    bool check_kill_monster(MonsterRecord *monster, int killerUser, std::uint16_t cycleStartMinutes,
                            const CurrencyNames &currencyNames, MessageCache &messages, MonsterDeathRuntime &runtime)
    {
        if (!monster || monster->currentHealthAt18 > 0)
        {
            return false;
        }

        auto *spawnRoom = runtime.get_room_data(monster->generatedRoomAt120, monster->mapNumber);
        if (spawnRoom)
        {
            if (monster->templateId == spawnRoom->entryMonsterAt5C8)
            {
                spawnRoom->dirty = 1;
                spawnRoom->flagsAt564 &= ~std::uint32_t{0x08};
            }
            else
            {
                if (spawnRoom->regenerationCountAt606 != 0)
                {
                    --spawnRoom->regenerationCountAt606;
                }
                stampRoomKill(*spawnRoom, cycleStartMinutes, runtime);

                if (spawnRoom->areaRecoveryRoomAt5C4 != 0)
                {
                    RoomRecord *recoveryRoom = spawnRoom;
                    if (spawnRoom->roomNumber != spawnRoom->areaRecoveryRoomAt5C4)
                    {
                        recoveryRoom = runtime.get_room_data(spawnRoom->areaRecoveryRoomAt5C4, monster->mapNumber);
                    }
                    if (recoveryRoom && recoveryRoom->areaRecoveryStateAt5C0 > 0)
                    {
                        --recoveryRoom->areaRecoveryStateAt5C0;
                        recoveryRoom->dirty = 1;
                    }
                }
            }
        }

        auto *room = runtime.get_room_data(monster->roomNumber, monster->mapNumber);
        if (!room && killerUser >= 0)
        {
            return false;
        }
        if (room)
        {
            stampRoomKill(*room, cycleStartMinutes, runtime);
            for (auto &roomMonster : room->monsterIds)
            {
                if (roomMonster == monster->number)
                {
                    roomMonster = 0;
                }
            }

            runtime.append(kNeutralPrefix);
            if (monster->runicAtF0 != 0)
            {
                room->dirty = 1;
                room->runicAt534 += monster->runicAtF0;
                appendCurrencyDrop(monster->runicAtF0, currencyNames.plural[4], runtime);
            }
            if (monster->platinumAtF4 != 0)
            {
                room->dirty = 1;
                room->platinumAt538 += monster->platinumAtF4;
                appendCurrencyDrop(monster->platinumAtF4, "platinum", runtime);
            }
            if (monster->goldAtF8 != 0)
            {
                room->dirty = 1;
                room->goldAt53C += monster->goldAtF8;
                appendCurrencyDrop(monster->goldAtF8, "gold", runtime);
            }
            if (monster->silverAtFC != 0)
            {
                room->dirty = 1;
                room->silverAt540 += monster->silverAtFC;
                appendCurrencyDrop(monster->silverAtFC, "silver", runtime);
            }
            if (monster->copperAt100 != 0)
            {
                room->dirty = 1;
                room->copperAt544 += monster->copperAt100;
                appendCurrencyDrop(monster->copperAt100, "copper", runtime);
            }
        }

        if (killerUser < 0)
        {
            runtime.clrprf();
        }
        else
        {
            runtime.tell_user(killerUser);
        }

        if (auto *known = runtime.getKnownMonsterForUpdate(monster->templateId))
        {
            if (known->deathSpellAt1AE != 0)
            {
                runtime.performDeathSpell(known->deathSpellAt1AE, *known, *monster);
            }

            if (known->deathMessageAtBC != 0)
            {
                if (auto *message = messages.get_message_data(known->deathMessageAtBC))
                {
                    runtime.append(kNeutralPrefix);
                    runtime.append(std::string(message_line(*message, 3)) + "\r");
                    runtime.tell_room(monster->mapNumber, monster->roomNumber, -1, -1, 0, 1, 1, 0xff);
                }
            }

            for (std::size_t slot = 0; slot < 10; ++slot)
            {
                const auto itemNumber = monster->equipmentAtB4[slot];
                if (itemNumber == 0)
                {
                    continue;
                }
                auto *item = runtime.getItemForUpdate(itemNumber);
                if (item && runtime.removeLogicalFromMonster(*item, monster->number))
                {
                    runtime.disposeItemInRoom(monster->roomNumber, monster->mapNumber, itemNumber,
                                              monster->equipmentUsesAtDC[slot]);
                }
            }

            if (known->activeAtA8 != 0)
            {
                known->dirtyAt1BC = 1;
                --known->activeAtA8;
                known->dateKilledAtB4 = runtime.currentPackedDate();
                known->timeKilledAtB6 = runtime.currentPackedTime();
            }
        }

        const auto monsterNumber = monster->number;
        if (monsterNumber != 0xffff && runtime.deleteMonster(monsterNumber) == 0)
        {
            runtime.recycleMonsterNumber(monsterNumber);
        }
        return true;
    }

    bool MonsterCombatResolutionRuntime::monsterHasAbility(std::uint32_t ability, const MonsterRecord &monster,
                                                           const KnownMonsterRecord *known)
    {
        return monster_has_ability(ability, 0, monster, known, *this, *this, *this);
    }

    std::int32_t MonsterCombatResolutionRuntime::monsterAbilityValue(std::uint32_t ability,
                                                                     const MonsterRecord &monster)
    {
        return get_monster_ability_value(ability, 0, &monster, nullptr, *this, *this, *this);
    }

    bool MonsterCombatResolutionRuntime::moveMonsterToFighter(const MonsterRecord *monster, FighterView *fighter,
                                                              std::int32_t attackIndex, std::int8_t requestedMode,
                                                              const AttackCommandState &attackState,
                                                              std::int32_t ratingPenalty, MessageCache &messages)
    {
        return move_monster_to_fighter(monster, fighter, attackIndex, requestedMode, attackState, ratingPenalty, *this,
                                       *this, *this, messages);
    }

    AttackResult *MonsterCombatResolutionRuntime::calculateAttack(FighterView *attacker, const FighterView *defender,
                                                                  const AutocombatState &state, AttackResult &result)
    {
        return calculate_attack(attacker, defender, state, result, *this);
    }

    // 0042f6ae. Resolve the first attack profile of one active monster against
    // another, including energy use, damage, retaliation, death and room output.
    int attack_monster_monster(std::uint32_t attackerNumber, std::uint32_t defenderNumber,
                               AttackCommandState &attackState, AutocombatState &autocombat, std::int32_t ratingPenalty,
                               MessageCache &messages, MonsterCombatResolutionRuntime &runtime)
    {
        auto *defender = runtime.getMonsterForUpdate(defenderNumber);
        auto *attacker = runtime.getMonsterForUpdate(attackerNumber);
        if (!attacker || !defender)
        {
            return 0;
        }
        if (attacker->energyAt16 < attacker->energyAt114)
        {
            return 0;
        }

        const auto *known = runtime.get_known_monster_data(attacker->templateId);
        if (!known || runtime.monsterHasAbility(0x3c, *attacker, known))
        {
            return 0;
        }

        attackState.setBoth(5);
        autocombat.attackTypeAtE0 = 5;
        autocombat.attackTypeAtE4 = 5;

        FighterView attackingFighter{};
        FighterView defendingFighter{};
        if (!runtime.moveMonsterToFighter(attacker, &attackingFighter, 0,
                                          static_cast<std::int8_t>(monster_fighter_alignment_mode(*known)), attackState,
                                          ratingPenalty, messages) ||
            !runtime.moveMonsterToFighter(defender, &defendingFighter, 0, -1, attackState, ratingPenalty, messages))
        {
            return 0;
        }

        AttackResult result{};
        auto *resolved = runtime.calculateAttack(&attackingFighter, &defendingFighter, autocombat, result);
        if (!resolved || static_cast<std::uint32_t>(resolved->attackerValueAt14) > attacker->energyAt16)
        {
            return 0;
        }

        attacker->energyAt16 = static_cast<std::uint16_t>(attacker->energyAt16 - resolved->attackerValueAt14);
        if (resolved->damage > defender->currentHealthAt18)
        {
            resolved->damage = defender->currentHealthAt18;
        }
        defender->currentHealthAt18 = static_cast<std::int16_t>(defender->currentHealthAt18 - resolved->damage);
        if (resolved->unknown0C > defender->slowDrainAt14)
        {
            defender->slowDrainAt14 = static_cast<std::int16_t>(resolved->unknown0C);
        }
        defender->dirty = 1;
        attacker->dirty = 1;

        // Only the killed defender's name survives the death callback in native
        // local storage. Other name reads follow death processing and retaliation.
        const auto killedDefenderName = monsterName(*defender);
        if (runtime.checkKillMonster(*defender, -1))
        {
            applyRetaliatoryDamage(*attacker, *defender, runtime);
            appendRoomCombatMessage(kWhiteCombatPrefix, "%s just killed %s.\r", monsterName(*attacker),
                                    killedDefenderName, attacker->mapNumber, attacker->roomNumber, runtime);
            runtime.distributeExperience(-1, static_cast<std::uint32_t>(resolved->defenderValueAt10), -1,
                                         defenderNumber, attacker->roomNumber, attacker->mapNumber);
            runtime.killAutocombatAgainstMonster(defenderNumber);
            return resolved->outcome;
        }

        if (resolved->damage > 0)
        {
            applyRetaliatoryDamage(*attacker, *defender, runtime);
            appendRoomCombatMessage(kBrightRedCombatPrefix, "%s just attacked %s!\r", monsterName(*attacker),
                                    monsterName(*defender), defender->mapNumber, defender->roomNumber, runtime);
        }
        else if (resolved->outcome == 1)
        {
            appendRoomCombatMessage(kRedCombatPrefix, "%s's just glanced off of %s's armour.\r", monsterName(*attacker),
                                    monsterName(*defender), defender->mapNumber, defender->roomNumber, runtime);
        }
        else if (resolved->outcome == 3)
        {
            appendRoomCombatMessage(kCyanCombatPrefix, "%s just dodged an attack from %s.\r", monsterName(*defender),
                                    monsterName(*attacker), defender->mapNumber, defender->roomNumber, runtime);
        }
        else
        {
            appendRoomCombatMessage(kCyanCombatPrefix, "%s just missed an attack against %s.\r", monsterName(*attacker),
                                    monsterName(*defender), defender->mapNumber, defender->roomNumber, runtime);
        }
        return resolved->outcome;
    }

    bool PlayerCombatResolutionRuntime::hostileTargetAllowed(const PlayerRecord &attacker, const PlayerRecord &defender,
                                                             int attackerUser, int defenderUser,
                                                             const PlayerCombatResolutionSettings &settings)
    {
        return hostile_player_target_allowed(attacker, defender, attackerUser, defenderUser,
                                             settings.maximumHostileLevelDifference, settings.evilEntries);
    }

    bool PlayerCombatResolutionRuntime::isCombattingUser(int user, int target, const AutocombatState &autocombat)
    {
        return is_combatting_user(user, target, autocombat);
    }

    void PlayerCombatResolutionRuntime::engageAutocombat(int user, int targetUser, int targetMonster,
                                                         std::uint8_t casting, std::uint32_t spellId,
                                                         AutocombatState &autocombat)
    {
        engage_autocombat(user, targetUser, targetMonster, casting, spellId, autocombat);
    }

    void PlayerCombatResolutionRuntime::killAutocombat(int user, bool clampEnergy, AutocombatState &autocombat)
    {
        kill_autocombat(user, clampEnergy, autocombat, *this);
    }

    void PlayerCombatResolutionRuntime::knockPlayerDown(PlayerRecord &player)
    {
        knock_player_down(-1, &player, *this, *this);
    }

    std::int32_t PlayerCombatResolutionRuntime::itemAbilityValue(std::uint32_t ability, std::uint32_t item)
    {
        return get_item_ability_value(ability, item, nullptr, *this);
    }

    bool PlayerCombatResolutionRuntime::itemHasAbility(std::uint32_t ability, const ItemRecord &item)
    {
        return item_has_ability(ability, 0, &item, *this);
    }

    std::int32_t PlayerCombatResolutionRuntime::spellAbilityValue(std::uint32_t ability, std::uint32_t spell)
    {
        return get_spell_ability_value(ability, spell, nullptr, *this);
    }

    bool PlayerCombatResolutionRuntime::spellHasAbility(std::uint32_t ability, std::uint32_t spell)
    {
        return spell_has_ability(ability, spell, nullptr, *this);
    }

    std::int32_t PlayerCombatResolutionRuntime::encumbrancePercent(PlayerRecord &player)
    {
        return get_encumbrance_percent(-1, &player, *this, *this);
    }

    AttackResult *PlayerCombatResolutionRuntime::calculateAttack(FighterView *attacker, const FighterView *defender,
                                                                 const AutocombatState &state, AttackResult &result)
    {
        return calculate_attack(attacker, defender, state, result, *this);
    }

    // 0042bd26. Establish or advance player-versus-player combat. One processing
    // pass may resolve as many as six attacks, rebuilding both temporary fighters
    // between attacks because damage, daze, equipment procs and death handling can
    // change their ratings.
    int attack_user_user(int attackerUser, int defenderUser, bool announceEngagement, AttackCommandState &attackState,
                         AutocombatState &autocombat, const PlayerCombatResolutionSettings &settings,
                         PlayerCombatResolutionRuntime &runtime)
    {
        auto *attacker = runtime.get_player(attackerUser);
        auto *defender = runtime.get_player(defenderUser);
        if (!attacker || !defender)
        {
            return 0;
        }
        // Original output reads names at each use; only the pre-death target name
        // is copied into local storage at 0042c9a1.
        const auto attackerName = [&] { return boundedText(attacker->name, sizeof attacker->name); };
        const auto defenderName = [&] { return boundedText(defender->name, sizeof defender->name); };

        // The two structs expose the same native globals to separate recovered
        // subsystems. Manual commands supply AttackCommandState; automatic and
        // restart dispatches have already restored the values in AutocombatState.
        if (autocombat.processing || autocombat.restarting)
        {
            attackState.attackTypeAt4877E0 = autocombat.attackTypeAtE0;
            attackState.attackTypeAt4877E4 = autocombat.attackTypeAtE4;
        }
        else
        {
            autocombat.attackTypeAtE0 = attackState.attackTypeAt4877E0;
            autocombat.attackTypeAtE4 = attackState.attackTypeAt4877E4;
        }
        const auto setAttackTypeBoth = [&](std::int32_t value)
        {
            attackState.setBoth(value);
            autocombat.attackTypeAtE0 = value;
            autocombat.attackTypeAtE4 = value;
        };
        const auto setCurrentAttackType = [&](std::int32_t value)
        {
            attackState.attackTypeAt4877E4 = value;
            autocombat.attackTypeAtE4 = value;
        };
        const auto engage = [&]
        {
            autocombat.attackTypeAtE4 = attackState.attackTypeAt4877E4;
            runtime.engageAutocombat(attackerUser, defenderUser, 0xffff, 0, 0, autocombat);
        };
        const auto breakCombat = [&]
        {
            runtime.killAutocombat(attackerUser, true, autocombat);
            runtime.displayAutocombatBroken(attackerUser, false);
        };
        const auto setDefenderCombatFlags = [&]
        {
            defender->flagsAt7C8 |= 0x0008u;
            defender->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0004u);
            defender->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0400u);
            defender->flagsAt7C8 &= static_cast<std::uint16_t>(~0x0100u);
        };

        const bool defenderWasAlive = defender->healthAtB0 > 0;
        if (!autocombat.processing && defender->movementBlockAt5F6 != 0 && (attacker->flagsAt6F4 & 0x2000u) == 0)
        {
            runtime.append(kBrightRedPrompt);
            runtime.append(formatNative("You do not see %s here!\r", defenderName().c_str()));
            runtime.tell_user(attackerUser);
            return 0;
        }

        attacker->flagsAt7C8 |= 0x0008u;
        attacker->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0400u);
        attacker->flagsAt7C8 &= static_cast<std::uint16_t>(~0x0100u);

        // TODO: fix (native behavior) — the DLL compares room numbers only here;
        // it does not compare the map numbers before treating the users as colocated.
        if (defender->roomNumber != attacker->roomNumber)
        {
            if (autocombat.processing)
            {
                if ((attacker->flagsAt6F4 & 0x0200u) != 0)
                {
                    attacker->autocombatRoomChangeAt723 =
                        static_cast<std::uint8_t>(attacker->autocombatRoomChangeAt723 + 1u);
                    if (attacker->autocombatRoomChangeAt723 > 1)
                    {
                        breakCombat();
                        return 0;
                    }
                }
                engage();
            }
            return 0;
        }

        if (autocombat.processing && attacker->energyAtBA < attacker->energyAtB8)
        {
            engage();
            return 0;
        }

        attacker->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0200u);
        if (attacker->healthAtB0 < 1 || (attacker->flagsAt7C8 & 0x0080u) != 0)
        {
            if (autocombat.processing)
            {
                runtime.displayAutocombatBroken(attackerUser, false);
            }
            return 0;
        }

        auto *room = runtime.get_room_data(attacker->roomNumber, attacker->mapNumber);
        if (!room)
        {
            return 0;
        }
        if (settings.combatRoomPolicy != 2 && (room->flagsAt564 & 0x01u) != 0 &&
            runtime.diagnosticMode(attackerUser) == 0)
        {
            breakCombat();
            return 0;
        }

        if (!autocombat.processing)
        {
            if (room->roomType != 5 || !settings.arenaCombatExemption)
            {
                const bool allowed =
                    runtime.hostileTargetAllowed(*attacker, *defender, attackerUser, defenderUser, settings);
                if (!allowed && runtime.diagnosticMode(attackerUser) == 0)
                {
                    runtime.append("Such an attack would result in a very unbalanced combat round.\r");
                    runtime.tell_user(attackerUser);
                    return 0;
                }
                if (runtime.addEvilPoints(attackerUser, defenderUser, 10, 0x0b, 0) != 0)
                {
                    return 0;
                }
            }

            setDefenderCombatFlags();
            const bool backstabEngagement = attackState.attackTypeAt4877E0 == 4;
            if (backstabEngagement)
            {
                // 0042bfc0 prints the clear-line prefix and the colour as separate prfs.
                runtime.append(kNeutralPrefix);
                runtime.append(kCombatEngagedColour);
                runtime.append("*Combat Engaged*\r");
                runtime.tell_user(attackerUser);
                if (runtime.isCombattingUser(defenderUser, attackerUser, autocombat))
                {
                    setAttackTypeBoth(5);
                }
            }
            else
            {
                runtime.append(kCombatEngagedPrefix);
                runtime.append("*Combat Engaged*\r");
                runtime.tell_user(attackerUser);
            }
            if (!backstabEngagement && announceEngagement)
            {
                if ((defender->flagsAt700 & 0x0002u) == 0)
                {
                    runtime.append(kCombatEngagedPrefix);
                    runtime.append(formatNative("%s moves to attack you!\r", attackerName().c_str()));
                    runtime.prfPrompt(defenderUser);
                    runtime.tell_user(defenderUser);
                }
                else
                {
                    runtime.sendInjectedAttackNotice(defenderUser, attackerName());
                }
                runtime.append(kCombatEngagedPrefix);
                runtime.append(
                    formatNative("%s moves to attack %s!\r", attackerName().c_str(), defenderName().c_str()));
                runtime.tell_room(attacker->mapNumber, attacker->roomNumber, attackerUser, defenderUser, 0, 1, 1, 0xff);
            }

            attacker->energyAtBA = 0;
            engage();
            runtime.stopUsersExit(defenderUser);
            return 0;
        }

        setDefenderCombatFlags();
        runtime.stopUsersExit(defenderUser);
        if (runtime.checkConfusion(attackerUser, *attacker))
        {
            if (autocombat.processing)
            {
                attacker->energyAtBA = 0;
                engage();
            }
            return 0;
        }

        FighterView attackingFighter{};
        FighterView defendingFighter{};
        RandomAttackProfile randomProfile{};
        bool weaponTooFast = false;
        const auto rebuildFighters = [&]
        {
            select_random_attack_profile(randomProfile, runtime);
            if (!runtime.movePlayerToFighter(attacker, &attackingFighter, -1, attackState, weaponTooFast))
            {
                return false;
            }
            const auto alignment = static_cast<std::int8_t>(player_fighter_alignment_mode(*attacker));
            return runtime.movePlayerToFighter(defender, &defendingFighter, alignment, attackState, weaponTooFast);
        };
        if (!rebuildFighters())
        {
            runtime.internalError("attacking", attackerUser);
            return 0;
        }

        if (runtime.diagnosticMode(attackerUser) == 1)
        {
            displayFighterDiagnostics(attackerUser, true, attackingFighter, defendingFighter, runtime);
        }
        if (runtime.diagnosticMode(defenderUser) == 1)
        {
            displayFighterDiagnostics(defenderUser, false, attackingFighter, defendingFighter, runtime);
        }

        AttackResult result{};
        AttackResult *lastResult = nullptr;
        bool stopAttacking = false;
        std::uint32_t defenderKillStatus = 0;
        std::uint8_t retaliationState = 0; // 0 none, 1 damage, 2 attacker killed

        for (int swing = 0; swing < 6 && !stopAttacking && defenderKillStatus == 0; ++swing)
        {
            retaliationState = 0;
            lastResult = runtime.calculateAttack(&attackingFighter, &defendingFighter, autocombat, result);
            // Both addresses are local and non-null, so calculate_attack always
            // returns this result just as the native global helper does.
            auto &resolved = *lastResult;

            recoverFromDaze(*defender, defenderUser, runtime);
            recoverFromDaze(*attacker, attackerUser, runtime);

            if (static_cast<std::uint32_t>(resolved.attackerValueAt14) >
                static_cast<std::uint32_t>(attacker->energyAtBA))
            {
                if (!autocombat.processing)
                {
                    runtime.append(kBrightRedPrompt);
                    runtime.append("You must rest before you may attack again.\r");
                    runtime.tell_user(attackerUser);
                }
                else
                {
                    engage();
                }
                return 0;
            }

            attacker->movementBlockAt5F6 = 0;
            attacker->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0004u);
            if (attackState.attackTypeAt4877E4 == 4)
            {
                setCurrentAttackType(5);
            }
            attacker->energyAtBA = static_cast<std::uint16_t>(attacker->energyAtBA -
                                                              static_cast<std::uint16_t>(resolved.attackerValueAt14));
            if (static_cast<std::uint32_t>(resolved.attackerValueAt14) >
                static_cast<std::uint32_t>(attacker->energyAtBA))
            {
                stopAttacking = true;
            }

            defender->healthAtB0 = subtractWord(defender->healthAtB0, resolved.damage);
            if (resolved.unknown0C > defender->spellStateAtBE)
            {
                defender->spellStateAtBE = wrappedWord(static_cast<std::uint16_t>(resolved.unknown0C));
            }

            if (resolved.damage < 1)
            {
                const auto &messages = attackingFighter.detailsAt28.messages;
                const auto weapon = boundedText(messages.weaponName, sizeof messages.weaponName);
                const auto missToAttacker = boundedText(messages.missToAttacker, sizeof messages.missToAttacker);
                const auto missToDefender = boundedText(messages.missToDefender, sizeof messages.missToDefender);
                const auto missToRoom = boundedText(messages.missToRoom, sizeof messages.missToRoom);

                if (resolved.outcome == 1)
                {
                    // Original 0042cc77 uses 00496138: FighterView +0x128,
                    // the first-person miss component, for all three audiences.
                    runtime.append(kRedCombatPrefix);
                    const auto *firstPossessive = possessive_pronoun(defenderUser, runtime);
                    runtime.append(formatNative("Your %s %s hits, but glances off %s armour!\r", missToAttacker.c_str(),
                                                defenderName().c_str(), firstPossessive));
                    runtime.prfPrompt(attackerUser);
                    runtime.tell_user(attackerUser);

                    runtime.append(kRedCombatPrefix);
                    runtime.append(formatNative("%s's %s you hits, but your armour deflects!\r", attackerName().c_str(),
                                                missToAttacker.c_str()));
                    runtime.prfPrompt(defenderUser);
                    runtime.tell_user(defenderUser);

                    runtime.append(kRedCombatPrefix);
                    const auto *roomPossessive = possessive_pronoun(defenderUser, runtime);
                    runtime.append(formatNative("%s's %s %s hits, but glances off %s armour!\r", attackerName().c_str(),
                                                missToAttacker.c_str(), defenderName().c_str(), roomPossessive));
                    runtime.tell_room(attacker->mapNumber, attacker->roomNumber, attackerUser, defenderUser, 0x14, 1, 1,
                                      0xff);
                }
                else if (resolved.outcome == 3)
                {
                    AttackMessageTemplates templates{};
                    select_dodged_attack_messages(templates);
                    runtime.append(kCyanCombatPrefix);
                    runtime.append(formatNative("%s dodges your attack!\r", defenderName().c_str()));
                    runtime.prfPrompt(attackerUser);
                    runtime.tell_user(attackerUser);

                    runtime.append(kCyanCombatPrefix);
                    const auto *defenderPossessive = possessive_pronoun(attackerUser, runtime);
                    runtime.append(formatNative(templates.defender, attackerName().c_str(), missToDefender.c_str(),
                                                defenderPossessive, weapon.c_str()));
                    runtime.prfPrompt(defenderUser);
                    runtime.tell_user(defenderUser);

                    runtime.append(kCyanCombatPrefix);
                    const auto *roomPossessive = possessive_pronoun(attackerUser, runtime);
                    runtime.append(formatNative(templates.room, attackerName().c_str(), missToRoom.c_str(),
                                                defenderName().c_str(), roomPossessive, weapon.c_str(),
                                                defenderName().c_str()));
                    runtime.tell_room(attacker->mapNumber, attacker->roomNumber, attackerUser, defenderUser, 0x14, 1, 1,
                                      0xff);
                }
                else
                {
                    AttackMessageTemplates templates{};
                    select_plain_attack_messages(templates);
                    runtime.append(kCyanCombatPrefix);
                    runtime.append(formatNative(templates.attacker, missToAttacker.c_str(), defenderName().c_str()));
                    runtime.prfPrompt(attackerUser);
                    runtime.tell_user(attackerUser);

                    runtime.append(kCyanCombatPrefix);
                    runtime.append(formatNative(templates.defender, attackerName().c_str(), missToDefender.c_str()));
                    runtime.prfPrompt(defenderUser);
                    runtime.tell_user(defenderUser);

                    runtime.append(kCyanCombatPrefix);
                    runtime.append(formatNative(templates.room, attackerName().c_str(), missToRoom.c_str(),
                                                defenderName().c_str()));
                    runtime.tell_room(attacker->mapNumber, attacker->roomNumber, attackerUser, defenderUser, 0x14, 1, 1,
                                      0xff);
                }
            }
            else
            {
                const auto reflectDamage = [&](std::int32_t ability, std::size_t slot)
                {
                    const auto upper = ability < 0 ? 1 : ability + 1;
                    const auto reflected = runtime.genrdn(1, upper);
                    attacker->healthAtB0 = subtractWord(attacker->healthAtB0, reflected);
                    retaliationState = 1;
                    // 0042c66a/0042c7d9 reload the current worn slot after RNG and
                    // HP loss, including the native spell-to-worn-item quirk.
                    const auto messageNumber =
                        static_cast<std::uint32_t>(runtime.itemAbilityValue(0x89, defender->wornItems[slot]));
                    auto *message = messageNumber == 0 ? nullptr : runtime.getMessageData(messageNumber);
                    appendRetaliationMessage(message, attackerUser, defenderUser, reflected, *attacker, runtime);
                };

                for (std::size_t slot = 0; slot < 20; ++slot)
                {
                    const auto itemNumber = defender->wornItems[slot];
                    if (itemNumber == 0)
                    {
                        continue;
                    }
                    const auto ability = runtime.itemAbilityValue(0x48, itemNumber);
                    if (ability == 0)
                    {
                        continue;
                    }
                    reflectDamage(ability, slot);
                }
                for (std::size_t slot = 0; slot < 10; ++slot)
                {
                    const auto spellNumber = defender->activeSpells[slot];
                    if (spellNumber == 0)
                    {
                        continue;
                    }
                    auto ability = runtime.spellAbilityValue(0x48, spellNumber);
                    if (ability == 0 && runtime.spellHasAbility(0x48, spellNumber))
                    {
                        ability = defender->activeSpellValues[slot];
                    }
                    if (ability == 0)
                    {
                        continue;
                    }
                    // TODO: fix (native behavior) — the active-spell retaliation
                    // path fetches message ability 0x89 from wornItems[slot]
                    // instead of from the spell that supplied ability 0x48.
                    reflectDamage(ability, slot);
                }

                AttackMessageTemplates templates{};
                select_damage_attack_messages(static_cast<std::uint32_t>(randomProfile.attackType), templates);
                const auto &messages = attackingFighter.detailsAt28.messages;
                auto hitToAttacker = boundedText(messages.hitToAttacker, sizeof messages.hitToAttacker);
                auto hitToDefender = boundedText(messages.hitToDefender, sizeof messages.hitToDefender);
                auto hitToRoom = boundedText(messages.hitToRoom, sizeof messages.hitToRoom);
                if (resolved.outcome == 4)
                {
                    hitToAttacker = "critically " + hitToAttacker;
                    hitToDefender = "critically " + hitToDefender;
                    hitToRoom = "critically " + hitToRoom;
                }

                runtime.append(kBrightRedCombatPrefix);
                runtime.append(formatNative(templates.attacker, hitToAttacker.c_str(), defenderName().c_str(),
                                            resolved.damageCopy));
                runtime.prfPrompt(attackerUser);
                runtime.tell_user(attackerUser);

                runtime.append(kBrightRedCombatPrefix);
                runtime.append(formatNative(templates.defender, attackerName().c_str(), hitToDefender.c_str(),
                                            resolved.damageCopy));
                runtime.prfPrompt(defenderUser);
                runtime.tell_user(defenderUser);

                const auto savedDefenderName = defenderName();
                defenderKillStatus = runtime.checkKillUser(*defender, defenderUser);

                runtime.append(kBrightRedCombatPrefix);
                const std::string descriptor = get_damage_descriptor(resolved.damageCopy);
                runtime.append(formatNative(templates.room, attackerName().c_str(), hitToRoom.c_str(),
                                            savedDefenderName.c_str(), descriptor.c_str()));
                runtime.tell_room(attacker->mapNumber, attacker->roomNumber, attackerUser, defenderUser, 10, 1, 1,
                                  0xff);

                if (defenderKillStatus == 0)
                {
                    if (defender->healthAtB0 < 1 && defenderWasAlive)
                    {
                        runtime.knockPlayerDown(*defender);
                    }
                }
                else
                {
                    stopAttacking = true;
                    if (resolved.defenderValueAt10 != 0)
                    {
                        runtime.distributeExperience(attackerUser,
                                                     static_cast<std::uint32_t>(resolved.defenderValueAt10),
                                                     defenderUser, 0xffff, attacker->roomNumber, attacker->mapNumber);
                    }
                }

                if (attacker->weaponHand != 0 && attackState.attackTypeAt4877E4 != 1 &&
                    attackState.attackTypeAt4877E4 != 2 && attackState.attackTypeAt4877E4 != 3)
                {
                    const auto *weapon = runtime.get_item_data(attacker->weaponHand);
                    if (weapon)
                    {
                        if (runtime.itemHasAbility(8, *weapon))
                        {
                            attacker->healthAtB0 = addWord(attacker->healthAtB0, resolved.damage);
                            if (attacker->healthAtB0 > wrappedWord(attacker->maximumHitPoints))
                            {
                                attacker->healthAtB0 = wrappedWord(attacker->maximumHitPoints);
                            }
                        }
                        if (defenderKillStatus == 0 && runtime.itemHasAbility(0x72, *weapon) &&
                            runtime.usePlayerTarget(*weapon, attackerUser, defenderUser, 0x0b) == 2)
                        {
                            stopAttacking = true;
                            defenderKillStatus = 1;
                        }
                    }
                }

                if (retaliationState != 0)
                {
                    if (attacker->healthAtB0 < 0)
                    {
                        stopAttacking = true;
                    }
                    if (runtime.checkKillUser(*attacker, attackerUser) != 0)
                    {
                        retaliationState = 2;
                        stopAttacking = true;
                    }
                }

                if (attackState.attackTypeAt4877E4 == 7)
                {
                    // 0042cba5/0042cbc5 add strength WORD +0xa6 on both sides.
                    const auto attackerEncumbrance = runtime.encumbrancePercent(*attacker);
                    const auto attackerMetric =
                        static_cast<std::uint16_t>(static_cast<std::uint16_t>(attackerEncumbrance) + attacker->level +
                                                   attacker->effectiveStrength);
                    const auto defenderEncumbrance = runtime.encumbrancePercent(*defender);
                    const auto defenderMetric =
                        static_cast<std::uint16_t>(static_cast<std::uint16_t>(defenderEncumbrance) + defender->level +
                                                   defender->effectiveStrength);
                    if (defenderMetric < attackerMetric)
                    {
                        defender->flagsAt7C8 |= 0x0200u;
                        defender->dazeCountdownAt7EA = wrappedByte(settings.dazeRounds);
                        runtime.append(kBrightRedCombatPrefix);
                        runtime.append(formatNative("You smashed %s to the ground!\r", defenderName().c_str()));
                        runtime.tell_user(attackerUser);
                        runtime.append(kBrightRedCombatPrefix);
                        runtime.append("You are smashed to the ground!\r");
                        runtime.tell_user(defenderUser);
                        runtime.append(kBrightRedCombatPrefix);
                        runtime.append(
                            formatNative("%s is smashed to the ground defenseless!\r", defenderName().c_str()));
                        runtime.tell_room(attacker->mapNumber, attacker->roomNumber, attackerUser, defenderUser, 0, 1,
                                          1, 0xff);
                    }
                }
            }

            // 0042cee4 rebuilds before the death and six-swing loop-limit tests.
            if (!stopAttacking && !rebuildFighters())
            {
                runtime.internalError("attacking", attackerUser);
                return 0;
            }
        }

        if (defenderKillStatus == 0 && retaliationState != 2 && attacker->autoCombatGateAt6A4 != 0)
        {
            engage();
        }
        else if (retaliationState != 2 && attacker->autoCombatGateAt6A4 != 0)
        {
            breakCombat();
        }
        return lastResult ? lastResult->outcome : 0;
    }

    bool UserMonsterCombatResolutionRuntime::monsterAcceptsWeaponAttack(const PlayerRecord &attacker,
                                                                        const MonsterRecord *monster,
                                                                        const KnownMonsterRecord *known)
    {
        return monster_accepts_weapon_attack(attacker, monster, known, *this, *this, *this);
    }

    bool UserMonsterCombatResolutionRuntime::moveMonsterToFighter(const MonsterRecord *monster, FighterView *fighter,
                                                                  std::int32_t attackIndex, std::int8_t requestedMode,
                                                                  const AttackCommandState &attackState,
                                                                  std::int32_t ratingPenalty, MessageCache &messages)
    {
        return move_monster_to_fighter(monster, fighter, attackIndex, requestedMode, attackState, ratingPenalty, *this,
                                       *this, *this, messages);
    }

    void UserMonsterCombatResolutionRuntime::engageAutocombat(int user, int targetUser, int targetMonster,
                                                              std::uint8_t casting, std::uint32_t spellId,
                                                              AutocombatState &autocombat)
    {
        engage_autocombat(user, targetUser, targetMonster, casting, spellId, autocombat);
    }

    std::int32_t UserMonsterCombatResolutionRuntime::itemAbilityValue(std::uint32_t ability, std::uint32_t item)
    {
        return get_item_ability_value(ability, item, nullptr, *this);
    }

    bool UserMonsterCombatResolutionRuntime::itemHasAbility(std::uint32_t ability, const ItemRecord &item)
    {
        return item_has_ability(ability, 0, &item, *this);
    }

    std::int32_t UserMonsterCombatResolutionRuntime::spellAbilityValue(std::uint32_t ability, std::uint32_t spell)
    {
        return get_spell_ability_value(ability, spell, nullptr, *this);
    }

    bool UserMonsterCombatResolutionRuntime::spellHasAbility(std::uint32_t ability, std::uint32_t spell)
    {
        return spell_has_ability(ability, spell, nullptr, *this);
    }

    void UserMonsterCombatResolutionRuntime::terminateMonsterSpell(MonsterRecord &monster, const SpellRecord &spell,
                                                                   std::int16_t value)
    {
        perform_spell_termination_monster_upkeep(&monster, &spell, value);
    }

    AttackResult *UserMonsterCombatResolutionRuntime::calculateAttack(FighterView *attacker,
                                                                      const FighterView *defender,
                                                                      const AutocombatState &state,
                                                                      AttackResult &result)
    {
        return calculate_attack(attacker, defender, state, result, *this);
    }

    // 0042cfab. Establish or advance a player attack against an active monster,
    // including protector substitution, weapon-immunity gates, retaliation,
    // monster hostility/enslavement transitions and up to six attacks per pass.
    int attack_user_monster(int attackerUser, std::uint32_t monsterNumber, AttackCommandState &attackState,
                            AutocombatState &autocombat, const UserMonsterCombatResolutionSettings &settings,
                            MessageCache &messages, UserMonsterCombatResolutionRuntime &runtime)
    {
        auto *attacker = runtime.get_player(attackerUser);
        auto *monster = runtime.getMonsterForUpdate(monsterNumber);

        if (autocombat.processing || autocombat.restarting)
        {
            attackState.attackTypeAt4877E0 = autocombat.attackTypeAtE0;
            attackState.attackTypeAt4877E4 = autocombat.attackTypeAtE4;
        }
        else
        {
            autocombat.attackTypeAtE0 = attackState.attackTypeAt4877E0;
            autocombat.attackTypeAtE4 = attackState.attackTypeAt4877E4;
        }
        const auto setCurrentAttackType = [&](std::int32_t value)
        {
            attackState.attackTypeAt4877E4 = value;
            autocombat.attackTypeAtE4 = value;
        };
        const auto engage = [&]
        {
            autocombat.attackTypeAtE4 = attackState.attackTypeAt4877E4;
            runtime.engageAutocombat(attackerUser, -1, static_cast<int>(monsterNumber), 0, 0, autocombat);
        };
        const auto diagnostic = [&] { return runtime.diagnosticMode(attackerUser) != 0; };

        if (!attacker || !monster)
        {
            if (diagnostic())
            {
                runtime.append("DEBUG : Missing User / Monster data.\r");
                runtime.tell_user(attackerUser);
            }
            return 0;
        }

        // TODO: fix (native behavior) — as in player-versus-player combat, this
        // colocation gate ignores the map number.
        if (attacker->roomNumber != monster->roomNumber)
        {
            if (diagnostic())
            {
                runtime.append("DEBUG : User Room != Monster Room.\r");
                runtime.tell_user(attackerUser);
            }
            return 0;
        }

        if (autocombat.processing && attacker->energyAtBA < attacker->energyAtB8)
        {
            engage();
            if (diagnostic())
            {
                runtime.append("DEBUG : Restarting Auto-Combat. Energy below max.\r");
                runtime.tell_user(attackerUser);
            }
            return 0;
        }

        if (attacker->healthAtB0 < 1 || (attacker->flagsAt7C8 & 0x0080u) != 0)
        {
            if (autocombat.processing)
            {
                runtime.displayAutocombatBroken(attackerUser, false);
            }
            return 0;
        }

        auto *room = runtime.get_room_data(attacker->roomNumber, attacker->mapNumber);
        if (!room)
        {
            return 0;
        }
        if (settings.combatRoomPolicy != 2 && (room->flagsAt564 & 0x01u) != 0 && !diagnostic())
        {
            return 0;
        }

        monster->flagsAt128 |= 2u;
        attacker->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0400u);
        attacker->flagsAt7C8 &= static_cast<std::uint16_t>(~0x0100u);
        attacker->flagsAt7C8 |= 0x0008u;
        runtime.slowUpdateMonster(*monster);

        if (!autocombat.processing)
        {
            if ((monster->stateAt106 == 0 || monster->stateAt106 == 4) &&
                runtime.sameText(monster->ownerName, attacker->name) == 0 &&
                static_cast<std::int16_t>(monster->lastAttackerUserAt12E) != attackerUser &&
                runtime.addEvilPoints(attackerUser, -1, 10, 0x0b, 0) != 0)
            {
                return 0;
            }

            std::int32_t immunity = 0;
            std::int16_t protectorTemplate = 0;
            const auto *known = runtime.get_known_monster_data(monster->templateId);

            // These two native calls are made even though their temporary fighter
            // values are not consumed on the engagement-only path.
            FighterView unusedPlayerFighter{};
            FighterView unusedMonsterFighter{};
            bool weaponTooFast = false;
            const auto alignment = static_cast<std::int8_t>(player_fighter_alignment_mode(*attacker));
            (void)runtime.movePlayerToFighter(attacker, &unusedPlayerFighter, alignment, attackState, weaponTooFast);
            (void)runtime.moveMonsterToFighter(monster, &unusedMonsterFighter, 0, alignment, attackState,
                                               runtime.combatRatingPenalty(), messages);

            if (known)
            {
                if (!runtime.monsterAcceptsWeaponAttack(*attacker, monster, known))
                {
                    runtime.append("You are not using the required weapon to hit this monster!\r");
                    runtime.tell_user(attackerUser);
                    return 0;
                }
                for (std::size_t slot = 0; slot < 10; ++slot)
                {
                    if (known->abilityIds[slot] == 0x1c)
                    {
                        immunity += known->abilityValues[slot];
                    }
                    else if (known->abilityIds[slot] == 0x92)
                    {
                        protectorTemplate = known->abilityValues[slot];
                    }
                }
            }

            if (protectorTemplate != 0)
            {
                const auto protectedName = boundedText(monster->name, sizeof monster->name);
                // TODO: fix (native behavior) — these owner copies are unbounded
                // and do not set either active monster's dirty flag.
                std::strcpy(monster->ownerName, attacker->name);
                std::uint32_t protectorNumber = 0;
                for (const auto candidateNumber : room->monsterIds)
                {
                    if (candidateNumber == 0)
                    {
                        continue;
                    }
                    auto *candidate = runtime.getMonsterForUpdate(candidateNumber);
                    if (!candidate ||
                        candidate->templateId !=
                            static_cast<std::uint32_t>(static_cast<std::int32_t>(protectorTemplate)) ||
                        candidate->number == monsterNumber)
                    {
                        continue;
                    }
                    protectorNumber = candidate->number;
                    std::strcpy(candidate->ownerName, attacker->name);
                }
                if (protectorNumber != 0)
                {
                    monsterNumber = protectorNumber;
                    monster = runtime.getMonsterForUpdate(monsterNumber);
                    if (!monster)
                    {
                        return 0;
                    }
                    runtime.append(formatNative("%s moves to protect %s\r",
                                                boundedText(monster->name, sizeof monster->name).c_str(),
                                                protectedName.c_str()));
                    runtime.tell_user(attackerUser);

                    immunity = 0;
                    known = runtime.get_known_monster_data(monster->templateId);
                    if (known)
                    {
                        for (std::size_t slot = 0; slot < 10; ++slot)
                        {
                            if (known->abilityIds[slot] == 0x1c)
                            {
                                immunity += known->abilityValues[slot];
                            }
                        }
                    }
                }
            }

            monster = runtime.getMonsterForUpdate(monsterNumber);
            if (!monster)
            {
                return 0;
            }
            if (immunity != 0)
            {
                const auto bypass = runtime.get_user_ability_value(0x8e, attackerUser, nullptr, 0, nullptr);
                immunity = bypass < immunity ? immunity - bypass : 0;
                if (immunity != 0)
                {
                    if (attacker->weaponHand == 0 || attackState.attackTypeAt4877E4 == 1 ||
                        attackState.attackTypeAt4877E4 == 2 || attackState.attackTypeAt4877E4 == 3)
                    {
                        const char *attackName =
                            attackState.attackTypeAt4877E4 == 2 || attackState.attackTypeAt4877E4 == 3 ? "feet"
                                                                                                       : "fists";
                        runtime.append(formatNative("Your %s have no effect against this monster!\r", attackName));
                        runtime.tell_user(attackerUser);
                        return 0;
                    }
                    if (runtime.itemAbilityValue(0x1c, attacker->weaponHand) < immunity)
                    {
                        runtime.append("Your weapon has no effect against this monster!\r");
                        runtime.tell_user(attackerUser);
                        return 0;
                    }
                }
            }

            if (attackState.attackTypeAt4877E4 == 4)
            {
                // 0042d451 prints the clear-line prefix and the colour as separate prfs.
                runtime.append(kNeutralPrefix);
                runtime.append(kCombatEngagedColour);
                runtime.append("*Combat Engaged*\r");
                runtime.tell_user(attackerUser);
            }
            else
            {
                runtime.append(kCombatEngagedPrefix);
                runtime.append("*Combat Engaged*\r");
                runtime.tell_user(attackerUser);
                runtime.append(kCombatEngagedPrefix);
                runtime.append(formatNative("%s moves to attack %s.\r",
                                            boundedText(attacker->name, sizeof attacker->name).c_str(),
                                            boundedText(monster->name, sizeof monster->name).c_str()));
                runtime.tell_room(attacker->mapNumber, attacker->roomNumber, attackerUser, -1, 0, 1, 1, 0xff);
            }

            attacker->energyAtBA = 0;
            if (monster->energyAt16 == monster->energyAt114)
            {
                monster->dirty = 1;
                monster->energyAt16 = 0;
            }
            engage();
            provokeMonsterAgainstPlayer(*monster, *attacker, runtime);
            return 0;
        }

        if (runtime.checkConfusion(attackerUser, *attacker))
        {
            if (autocombat.processing)
            {
                attacker->energyAtBA = 0;
                engage();
            }
            return 0;
        }

        FighterView attackingFighter{};
        FighterView defendingFighter{};
        RandomAttackProfile randomProfile{};
        bool weaponTooFast = false;
        const auto rebuildFighters = [&]
        {
            select_random_attack_profile(randomProfile, runtime);
            if (!runtime.movePlayerToFighter(attacker, &attackingFighter, -1, attackState, weaponTooFast))
            {
                return false;
            }
            const auto alignment = static_cast<std::int8_t>(player_fighter_alignment_mode(*attacker));
            return runtime.moveMonsterToFighter(monster, &defendingFighter, 0, alignment, attackState,
                                                runtime.combatRatingPenalty(), messages);
        };
        if (!rebuildFighters())
        {
            return 0;
        }

        if ((monster->flagsAt128 & 8u) != 0)
        {
            monster->dazeRoundsAt168 = subtractWord(monster->dazeRoundsAt168, 1);
            if (monster->dazeRoundsAt168 < 1)
            {
                monster->flagsAt128 &= ~std::uint32_t{8};
                const auto risen = formatNative("Slightly dazed the %s rises from the floor.\r",
                                                boundedText(monster->name, sizeof monster->name).c_str());
                runtime.append(kCombatEngagedPrefix);
                runtime.append(risen);
                runtime.tell_user(attackerUser);
                runtime.append(kCombatEngagedPrefix);
                runtime.append(risen);
                runtime.tell_room(attacker->mapNumber, attacker->roomNumber, attackerUser, -1, 0, 1, 1, 0xff);
            }
            else
            {
                const auto penalty = runtime.combatRatingPenalty();
                defendingFighter.attackRating =
                    defendingFighter.attackRating < penalty ? 0 : defendingFighter.attackRating - penalty;
                defendingFighter.defenseRating =
                    defendingFighter.defenseRating < penalty ? 0 : defendingFighter.defenseRating - penalty;
            }
        }

        attacker->movementBlockAt5F6 = 0;
        attacker->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0004u);

        AttackResult result{};
        AttackResult *lastResult = nullptr;
        bool stopAttacking = false;
        bool monsterKilled = false;
        std::uint8_t retaliationState = 0;

        for (int swing = 0; swing < 6 && !stopAttacking && !monsterKilled; ++swing)
        {
            retaliationState = 0;
            monster = runtime.getMonsterForUpdate(monsterNumber);
            if (!monster)
            {
                if (diagnostic())
                {
                    runtime.append("\x1b[[\x1b[0;37;40m| \b \b \b \b \b]");
                    runtime.append("DEBUG : LOST MONSTER DURING COMBAT.\r");
                    runtime.tell_user(attackerUser);
                }
                return 0;
            }

            lastResult = runtime.calculateAttack(&attackingFighter, &defendingFighter, autocombat, result);
            auto &resolved = *lastResult;
            if (diagnostic())
            {
                displayFighterDiagnostics(attackerUser, true, attackingFighter, defendingFighter, runtime);
            }

            if (attackState.attackTypeAt4877E4 == 4)
            {
                setCurrentAttackType(5);
            }
            if (static_cast<std::uint32_t>(resolved.attackerValueAt14) >
                static_cast<std::uint32_t>(attacker->energyAtBA))
            {
                if (!autocombat.processing)
                {
                    runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                   "\x1b[[\x1b[1m| \b \b \b]"
                                   "\x1b[[\x1b[31m| \b \b \b]");
                    runtime.append("You must rest before you may attack again.");
                    runtime.tell_user(attackerUser);
                }
                else
                {
                    engage();
                }
                return 0;
            }

            // The DLL immediately repeats the inverse energy comparison before
            // subtraction. Its negative-energy diagnostic branch is unreachable
            // without asynchronous mutation between two adjacent instructions.
            attacker->energyAtBA = static_cast<std::uint16_t>(attacker->energyAtBA -
                                                              static_cast<std::uint16_t>(resolved.attackerValueAt14));
            if (diagnostic())
            {
                runtime.append(formatNative("DEBUG : SUBTRACT ENERGY %u : REMAINING %u.\r",
                                            static_cast<unsigned>(resolved.attackerValueAt14),
                                            static_cast<unsigned>(attacker->energyAtBA)));
                runtime.tell_user(attackerUser);
            }

            monster->dirty = 1;
            if (resolved.damage > monster->currentHealthAt18)
            {
                resolved.damage = monster->currentHealthAt18;
            }
            monster->currentHealthAt18 = subtractWord(monster->currentHealthAt18, resolved.damage);
            if (resolved.unknown0C > monster->slowDrainAt14)
            {
                monster->slowDrainAt14 = wrappedWord(static_cast<std::uint16_t>(resolved.unknown0C));
            }

            const auto &fighterMessages = attackingFighter.detailsAt28.messages;
            const auto missToAttacker =
                boundedText(fighterMessages.missToAttacker, sizeof fighterMessages.missToAttacker);
            const auto missToRoom = boundedText(fighterMessages.missToRoom, sizeof fighterMessages.missToRoom);

            if (resolved.damage < 1)
            {
                if (resolved.outcome == 1)
                {
                    // Original 0042e0d4 uses the same 00496138 miss component
                    // for private and room glancing output, not the weapon name.
                    runtime.append(kRedCombatPrefix);
                    runtime.append(formatNative("Your %s %s hits, but glances off its armour.\r",
                                                missToAttacker.c_str(),
                                                boundedText(monster->name, sizeof monster->name).c_str()));
                    runtime.prfPrompt(attackerUser);
                    runtime.tell_user(attackerUser);
                    runtime.append(kRedCombatPrefix);
                    runtime.append(formatNative("%s's %s %s hits, but glances off its armour.\r",
                                                boundedText(attacker->name, sizeof attacker->name).c_str(),
                                                missToAttacker.c_str(),
                                                boundedText(monster->name, sizeof monster->name).c_str()));
                    runtime.tell_room(attacker->mapNumber, attacker->roomNumber, attackerUser, -1, 0x14, 1, 1, 0xff);
                }
                else if (resolved.outcome == 3)
                {
                    AttackMessageTemplates templates{};
                    select_dodged_attack_messages(templates);
                    runtime.append(kCyanCombatPrefix);
                    runtime.append(formatNative(templates.attacker, missToAttacker.c_str(),
                                                boundedText(monster->name, sizeof monster->name).c_str()));
                    // The native dodge branch omits prf_prompt for the attacker.
                    runtime.tell_user(attackerUser);
                    runtime.append(kCyanCombatPrefix);
                    runtime.append(formatNative(
                        "%s %s %s but it dodges.\r", boundedText(attacker->name, sizeof attacker->name).c_str(),
                        missToRoom.c_str(), boundedText(monster->name, sizeof monster->name).c_str()));
                    runtime.tell_room(attacker->mapNumber, attacker->roomNumber, attackerUser, -1, 0x14, 1, 1, 0xff);
                }
                else
                {
                    AttackMessageTemplates templates{};
                    select_plain_attack_messages(templates);
                    runtime.append(kCyanCombatPrefix);
                    runtime.append(formatNative(templates.attacker, missToAttacker.c_str(),
                                                boundedText(monster->name, sizeof monster->name).c_str()));
                    runtime.prfPrompt(attackerUser);
                    runtime.tell_user(attackerUser);
                    runtime.append(kCyanCombatPrefix);
                    runtime.append(
                        formatNative(templates.room, boundedText(attacker->name, sizeof attacker->name).c_str(),
                                     missToRoom.c_str(), boundedText(monster->name, sizeof monster->name).c_str()));
                    runtime.tell_room(attacker->mapNumber, attacker->roomNumber, attackerUser, -1, 0x14, 1, 1, 0xff);
                }
            }
            else
            {
                const auto reflectDamage = [&](std::int32_t ability, std::size_t slot, bool spell)
                {
                    const auto upper = ability < 0 ? 1 : ability + 1;
                    const auto reflected = runtime.genrdn(1, upper);
                    attacker->healthAtB0 = subtractWord(attacker->healthAtB0, reflected);
                    if (attacker->healthAtB0 < 0)
                    {
                        stopAttacking = true;
                    }
                    retaliationState = 1;
                    // 0042da3b/0042db97 re-read this slot after RNG and HP loss.
                    const auto messageNumber = static_cast<std::uint32_t>(
                        spell ? runtime.spellAbilityValue(0x89, monster->activeSpells[slot])
                              : runtime.itemAbilityValue(0x89, monster->equipmentAtB4[slot]));
                    auto *message = messageNumber == 0 ? nullptr : messages.get_message_data(messageNumber);
                    appendMonsterRetaliationMessage(message, attackerUser, reflected, *attacker, runtime);
                };

                for (std::size_t slot = 0; slot < 10; ++slot)
                {
                    const auto itemNumber = monster->equipmentAtB4[slot];
                    if (itemNumber == 0)
                    {
                        continue;
                    }
                    const auto ability = runtime.itemAbilityValue(0x48, itemNumber);
                    if (ability == 0)
                    {
                        continue;
                    }
                    reflectDamage(ability, slot, false);
                }
                for (std::size_t slot = 0; slot < 5; ++slot)
                {
                    const auto spellNumber = monster->activeSpells[slot];
                    if (spellNumber == 0)
                    {
                        continue;
                    }
                    auto ability = runtime.spellAbilityValue(0x48, spellNumber);
                    if (ability == 0 && runtime.spellHasAbility(0x48, spellNumber))
                    {
                        ability = monster->activeSpellValues[slot];
                    }
                    if (ability == 0)
                    {
                        continue;
                    }
                    reflectDamage(ability, slot, true);
                }

                AttackMessageTemplates templates{};
                select_damage_attack_messages(static_cast<std::uint32_t>(randomProfile.attackType), templates);
                auto hitToAttacker = boundedText(fighterMessages.hitToAttacker, sizeof fighterMessages.hitToAttacker);
                auto hitToRoom = boundedText(fighterMessages.hitToRoom, sizeof fighterMessages.hitToRoom);
                if (resolved.outcome == 4)
                {
                    hitToAttacker = "critically " + hitToAttacker;
                    hitToRoom = "critically " + hitToRoom;
                }

                runtime.append(kBrightRedCombatPrefix);
                runtime.append(formatNative(templates.attacker, hitToAttacker.c_str(),
                                            boundedText(monster->name, sizeof monster->name).c_str(),
                                            resolved.damageCopy));
                runtime.prfPrompt(attackerUser);
                runtime.tell_user(attackerUser);
                runtime.append(kBrightRedCombatPrefix);
                const std::string descriptor = get_damage_descriptor(resolved.damageCopy);
                runtime.append(formatNative(templates.room, boundedText(attacker->name, sizeof attacker->name).c_str(),
                                            hitToRoom.c_str(), boundedText(monster->name, sizeof monster->name).c_str(),
                                            descriptor.c_str()));
                runtime.tell_room(attacker->mapNumber, attacker->roomNumber, attackerUser, -1, 0, 1, 1, 0xff);

                monsterKilled = runtime.checkKillMonster(*monster, attackerUser);
                if (monsterKilled)
                {
                    stopAttacking = true;
                    runtime.distributeExperience(attackerUser, static_cast<std::uint32_t>(resolved.defenderValueAt10),
                                                 -1, monsterNumber, attacker->roomNumber, attacker->mapNumber);
                    runtime.killAutocombatAgainstMonster(monsterNumber);
                }
                else if ((monster->flagsAt128 & 1u) == 0)
                {
                    provokeMonsterAgainstPlayer(*monster, *attacker, runtime);
                }
                else if (runtime.sameText(monster->ownerName, attacker->name) != 0)
                {
                    releaseMonsterFromMatchingEnslavement(*monster, runtime);
                }

                if (attacker->weaponHand != 0 && attackState.attackTypeAt4877E4 != 1 &&
                    attackState.attackTypeAt4877E4 != 2 && attackState.attackTypeAt4877E4 != 3 && !monsterKilled)
                {
                    const auto *weapon = runtime.get_item_data(attacker->weaponHand);
                    if (weapon)
                    {
                        if (runtime.itemHasAbility(8, *weapon))
                        {
                            attacker->healthAtB0 = addWord(attacker->healthAtB0, resolved.damage);
                            if (attacker->healthAtB0 > wrappedWord(attacker->maximumHitPoints))
                            {
                                attacker->healthAtB0 = wrappedWord(attacker->maximumHitPoints);
                            }
                        }
                        if (runtime.itemHasAbility(0x72, *weapon))
                        {
                            (void)runtime.useMonsterTarget(*weapon, attackerUser, monsterNumber, 0x0b);
                            monsterKilled = runtime.checkKillMonster(*monster, attackerUser);
                            if (monsterKilled)
                            {
                                stopAttacking = true;
                            }
                        }
                    }
                }

                if (retaliationState != 0 && runtime.checkKillUser(*attacker, attackerUser) != 0)
                {
                    retaliationState = 2;
                    stopAttacking = true;
                }

                const auto *currentKnown = runtime.get_known_monster_data(monster->templateId);
                if (currentKnown && attackState.attackTypeAt4877E4 == 7 && !monsterKilled)
                {
                    // 0042e02c reads strength WORD +0xa6, not agility +0xaa.
                    const auto attackerMetric =
                        static_cast<std::uint16_t>(attacker->effectiveStrength + attacker->level);
                    const auto monsterMetric =
                        static_cast<std::uint16_t>(static_cast<std::uint16_t>(currentKnown->magicResistanceAt70) +
                                                   static_cast<std::uint16_t>(monster->levelAt08) + 30u);
                    if (monsterMetric < attackerMetric)
                    {
                        monster->flagsAt128 |= 8u;
                        monster->dazeRoundsAt168 = wrappedWord(settings.dazeRounds);
                        const auto smashed = formatNative("The %s is smashed to the floor defenseless!\r",
                                                          boundedText(monster->name, sizeof monster->name).c_str());
                        runtime.append(kBrightRedCombatPrefix);
                        runtime.append(smashed);
                        runtime.tell_room(attacker->mapNumber, attacker->roomNumber, attackerUser, -1, 0, 1, 1, 0xff);
                        runtime.append(kBrightRedCombatPrefix);
                        runtime.append(smashed);
                        runtime.tell_user(attackerUser);
                    }
                }
            }

            if (!stopAttacking)
            {
                // 0042e2b4 rebuilds even after swing six, before the loop limit.
                // Preserve the RNG consumption and a possible failed-build return.
                // TODO: fix (native behavior) — a dazed monster's extra rating
                // penalty is applied only before the first swing. Rebuilt fighters
                // in the same pass do not receive it again.
                if (!rebuildFighters())
                {
                    return 0;
                }
            }
        }

        if (!monsterKilled && retaliationState != 2)
        {
            if (attackState.attackTypeAt4877E0 == 4)
            {
                setCurrentAttackType(5);
            }
            engage();
        }
        return lastResult ? lastResult->outcome : 0;
    }

    // 0042e34b. Let one active monster spend up to six attack profiles against a
    // player, including protection items, spell/robbery profiles, combat text,
    // player retaliation, hit spells, player death and post-attack hostility.
    int attack_monster_user(std::uint32_t monsterNumber, int targetUser, AttackCommandState &attackState,
                            AutocombatState &autocombat, MessageCache &messages,
                            MonsterUserCombatResolutionRuntime &runtime)
    {
        auto *target = runtime.get_player(targetUser);
        auto *monster = runtime.getMonsterForUpdate(monsterNumber);
        if (!monster || !target || monster->energyAt16 < monster->energyAt114)
        {
            return 0;
        }

        // The DLL assumes every active monster has a valid room and dereferences
        // this lookup before any null check. A missing room is an invalid adapter
        // state; returning here keeps the source-level boundary explicit.
        auto *monsterRoom = runtime.get_room_data(monster->roomNumber, monster->mapNumber);
        if (!monsterRoom || (monsterRoom->flagsAt564 & 1u) != 0)
        {
            return 0;
        }
        const auto *known = runtime.get_known_monster_data(monster->templateId);
        if (!known)
        {
            return 0;
        }

        if (monster_has_ability(0xb9, 0, *monster, known, runtime, runtime, runtime))
        {
            const auto protectionItem = static_cast<std::uint32_t>(
                get_monster_ability_value(0xb9, 0, monster, known, runtime, runtime, runtime));
            std::int32_t targetType = 2;
            if (is_inside_autocombat(targetUser, autocombat) &&
                match_combat_target(targetUser, known->name, &targetType, autocombat, runtime, runtime, runtime) != 0)
            {
                if (target->protectionItemAt7E4 == protectionItem)
                {
                    --target->protectionUsesAt7E8;
                }
                else
                {
                    target->protectionUsesAt7E8 = 100;
                    target->protectionItemAt7E4 = protectionItem;
                }
            }

            if (target->protectionItemAt7E4 == protectionItem)
            {
                if (target->protectionUsesAt7E8 == 0)
                {
                    target->protectionItemAt7E4 = 0;
                    target->protectionUsesAt7E8 = 0;
                }
                else
                {
                    --target->protectionUsesAt7E8;
                }
            }
            else
            {
                for (std::size_t slot = 0; slot < 100; ++slot)
                {
                    if (target->inventoryItems[slot] == protectionItem ||
                        playerDwordAt(*target, offsetof(PlayerRecord, keyItems) + slot * 4) == protectionItem)
                    {
                        // TODO: fix (native behavior) — the second 100-entry scan
                        // starts at the 50-entry key array and continues through
                        // later player fields up to offset +0x4c3.
                        kill_autocombat(targetUser, true, autocombat, runtime);
                        kill_autocombat_against_monster(static_cast<int>(monsterNumber), autocombat, runtime, runtime);
                        return 0;
                    }
                }
            }
        }

        if (target->healthAtB0 < 1)
        {
            const auto alignment = known->alignmentAtAE;
            if (static_cast<std::uint16_t>(alignment - 1u) > 1u && static_cast<std::uint16_t>(alignment - 4u) > 2u)
            {
                return 0;
            }
            if (static_cast<std::int16_t>(monster->kindAt12C) == 5 && target->legalScore < 0x50)
            {
                return 0;
            }
        }

        if (confirm_monster_in_room(monster->roomNumber, monster->mapNumber, monster->number, runtime) == -1)
        {
            // One prf: prf("%s appears!\r", name).
            runtime.append(formatNative("%s appears!\r", boundedText(monster->name, sizeof monster->name).c_str()));
            runtime.tell_room(monster->mapNumber, monster->roomNumber, -1, -1, 0, 1, 1, 0xff);
            (void)add_monster_to_room(nullptr, monster->roomNumber, monster->mapNumber, monster->number, runtime);
        }

        if (monster->roomNumber != target->roomNumber || monster->mapNumber != target->mapNumber ||
            monster_has_ability(0x3c, 0, *monster, known, runtime, runtime, runtime) ||
            runtime.checkMonsterConfusion(*monster))
        {
            return 0;
        }

        target->flagsAt7C8 |= 0x0008u;
        target->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0004u);
        target->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0400u);
        target->flagsAt7C8 &= static_cast<std::uint16_t>(~0x0100u);
        runtime.stopUsersExit(targetUser);
        monster->lastAttackerUserAt12E = static_cast<std::uint16_t>(targetUser);
        monster->dirty = 1;
        monster->lostOwnerTicksAt124 = 0;
        attackState.setBoth(5);
        autocombat.attackTypeAtE0 = 5;
        autocombat.attackTypeAtE4 = 5;

        std::size_t attackProfile = 0;
        bool stopAttacking = false;
        bool targetPathEnded = false;
        AttackResult result{};
        AttackResult *lastResult = nullptr;
        // Original EBP locals retain these pointers across all six attempts.
        MessageRecord *glanceMessage = nullptr;
        MessageRecord *missMessage = nullptr;
        const auto cachedLine = [](const MessageRecord *message, unsigned line)
        {
            if (!message)
            {
                throw std::out_of_range("attack_monster_user: missing cached message");
            }
            return message_line(*message, line);
        };

        for (int attempt = 0; attempt < 6 && !stopAttacking; ++attempt)
        {
            const bool targetWasAlive = target->healthAtB0 > 0;
            const auto roll = runtime.genrdn(0, 100);
            auto selectedProfile = attackProfile;
            for (std::size_t slot = 0; slot < 5; ++slot)
            {
                if (roll < known->attackPercentAt138[slot])
                {
                    selectedProfile = slot;
                    break;
                }
            }
            attackProfile = selectedProfile;
            auto attackKind = known->attackTypesAt128[attackProfile];
            if (attackKind == 0)
            {
                continue;
            }

            if (attackKind == 2)
            {
                const auto castStatus = runtime.castMonsterAttack(*monster, *known, static_cast<int>(attackProfile),
                                                                  targetUser, *target, 0);
                if (castStatus != 0)
                {
                    if (castStatus == 2)
                    {
                        targetPathEnded = true;
                        stopAttacking = true;
                    }
                    continue;
                }
                attackProfile = 0;
                attackKind = known->attackTypesAt128[0];
                if (attackKind != 1)
                {
                    continue;
                }
            }
            else if (attackKind == 3)
            {
                if (monster_rob_user(monster, known, static_cast<int>(attackProfile), targetUser, target))
                {
                    continue;
                }
                attackProfile = 0;
                attackKind = known->attackTypesAt128[0];
                if (attackKind != 1)
                {
                    continue;
                }
            }
            else if (attackKind != 1)
            {
                continue;
            }

            monster->flagsAt128 |= 2u;
            FighterView attackingFighter{};
            FighterView defendingFighter{};
            if (!move_monster_to_fighter(monster, &attackingFighter, static_cast<std::int32_t>(attackProfile), -1,
                                         attackState, runtime.combatRatingPenalty(), runtime, runtime, runtime,
                                         messages))
            {
                return 0;
            }
            bool weaponTooFast = false;
            // Through the runtime seam, as the other attack resolutions reach it, so a check can supply the fighter.
            if (!runtime.movePlayerToFighter(target, &defendingFighter,
                                             static_cast<std::int8_t>(monster_fighter_alignment_mode(*known)),
                                             attackState, weaponTooFast))
            {
                return 0;
            }

            if ((monster->flagsAt128 & 8u) != 0)
            {
                monster->dazeRoundsAt168 = subtractWord(monster->dazeRoundsAt168, 1);
                if (monster->dazeRoundsAt168 < 1)
                {
                    monster->flagsAt128 &= ~std::uint32_t{8};
                    // Each line is one prf after its prefix.
                    const auto risen = formatNative("Slightly dazed the %s rises from the floor.\r",
                                                    boundedText(monster->name, sizeof monster->name).c_str());
                    runtime.append(kCombatEngagedPrefix);
                    runtime.append(risen);
                    runtime.tell_user(targetUser);
                    runtime.append(kCombatEngagedPrefix);
                    runtime.append(risen);
                    runtime.tell_room(target->mapNumber, target->roomNumber, targetUser, -1, 0, 1, 1, 0xff);
                }
                else
                {
                    // 0042e7f6 and 0042e819 compare the penalty signed (jge); the subtraction wraps.
                    const auto penalty = runtime.combatRatingPenalty();
                    const auto applyPenalty = [penalty](std::int32_t value)
                    {
                        return penalty > value ? 0
                                               : static_cast<std::int32_t>(static_cast<std::uint32_t>(value) -
                                                                           static_cast<std::uint32_t>(penalty));
                    };
                    attackingFighter.attackRating = applyPenalty(attackingFighter.attackRating);
                    attackingFighter.defenseRating = applyPenalty(attackingFighter.defenseRating);
                }
            }

            lastResult = calculate_attack(&attackingFighter, &defendingFighter, autocombat, result, runtime);
            auto &resolved = *lastResult;
            if (runtime.diagnosticMode(targetUser) == 1)
            {
                displayMonsterAttackDiagnostics(targetUser, attackingFighter, defendingFighter, runtime);
            }

            const auto energyUse = static_cast<std::uint32_t>(resolved.attackerValueAt14);
            if (static_cast<std::uint32_t>(monster->energyAt16) < energyUse)
            {
                resolved.outcome = 0;
                break;
            }

            monster->dirty = 1;
            monster->energyAt16 = static_cast<std::uint16_t>(monster->energyAt16 -
                                                             static_cast<std::uint16_t>(resolved.attackerValueAt14));
            if (static_cast<std::uint32_t>(monster->energyAt16) < energyUse)
            {
                stopAttacking = true;
            }

            target->healthAtB0 = subtractWord(target->healthAtB0, resolved.damage);
            if (static_cast<std::int32_t>(target->spellStateAtBE) < resolved.unknown0C)
            {
                target->spellStateAtBE = wrappedWord(static_cast<std::uint16_t>(resolved.unknown0C));
            }

            const auto &fighterMessages = attackingFighter.detailsAt28.messages;
            if (resolved.damage < 1)
            {
                if (resolved.outcome == 1)
                {
                    if (known->attackDodgeMessagesAt168[attackProfile] != 0)
                    {
                        glanceMessage = messages.get_message_data(known->attackDodgeMessagesAt168[attackProfile]);
                    }
                    runtime.append(kRedCombatPrefix);
                    const auto userText = !glanceMessage ? formatNative("%s's %s hits you, but your armour deflects.\r",
                                                                        monster->name, fighterMessages.missToDefender)
                                                         : formatNative(message_line(*glanceMessage, 1), monster->name,
                                                                        fighterMessages.missToDefender, "*", "*") +
                                                               "\r";
                    runtime.append(capitalizeFirst(userText));
                    runtime.prfPrompt(targetUser);
                    runtime.tell_user(targetUser);
                    runtime.append(kRedCombatPrefix);
                    const auto pronoun = possessive_pronoun(targetUser, runtime);
                    const auto roomText =
                        !glanceMessage ? formatNative("%s's %s hits %s, but glances off %s armour.\r", monster->name,
                                                      fighterMessages.missToDefender, target->name, pronoun)
                                       : formatNative(message_line(*glanceMessage, 2), monster->name,
                                                      fighterMessages.missToDefender, target->name, pronoun, "*", "*") +
                                             "\r";
                    runtime.append(capitalizeFirst(roomText));
                    runtime.tell_room(target->mapNumber, target->roomNumber, targetUser, -1, 0x14, 1, 1, 0xff);
                }
                else if (resolved.outcome == 3)
                {
                    if (known->attackDodgeMessagesAt168[attackProfile] != 0)
                    {
                        glanceMessage = messages.get_message_data(known->attackDodgeMessagesAt168[attackProfile]);
                    }
                    if (known->attackMissMessagesAt17C[attackProfile] != 0)
                    {
                        missMessage = messages.get_message_data(known->attackMissMessagesAt17C[attackProfile]);
                    }
                    const bool useMessages = glanceMessage && missMessage;
                    if (useMessages && glanceMessage->number != known->attackDodgeMessagesAt168[attackProfile])
                    {
                        glanceMessage = messages.get_message_data(known->attackDodgeMessagesAt168[attackProfile]);
                    }
                    runtime.append(kCyanCombatPrefix);
                    // A retained pointer can force a reload of ID zero. The DLL
                    // then dereferences NULL+0xa8. Report that model boundary at
                    // the format read, preserving its prior calls and prefix.
                    const auto userText =
                        !useMessages
                            ? formatNative("%s %s you with %s, but you dodge!\r", monster->name,
                                           fighterMessages.missToDefender, fighterMessages.weaponName)
                            : formatNative(cachedLine(glanceMessage, 3), monster->name, fighterMessages.missToDefender,
                                           fighterMessages.weaponName, "*", "*") +
                                  "\r";
                    runtime.append(capitalizeFirst(userText));
                    runtime.prfPrompt(targetUser);
                    runtime.tell_user(targetUser);
                    if (useMessages && missMessage->number != known->attackMissMessagesAt17C[attackProfile])
                    {
                        missMessage = messages.get_message_data(known->attackMissMessagesAt17C[attackProfile]);
                    }
                    runtime.append(kCyanCombatPrefix);
                    const auto pronoun = subject_pronoun(targetUser, runtime);
                    const auto roomText = !useMessages ? formatNative("%s %s %s with its %s, but %s dodges.\r",
                                                                      monster->name, fighterMessages.missToRoom,
                                                                      target->name, fighterMessages.weaponName, pronoun)
                                                       : formatNative(cachedLine(missMessage, 1), monster->name,
                                                                      fighterMessages.missToRoom, target->name,
                                                                      fighterMessages.weaponName, pronoun, "*", "*") +
                                                             "\r";
                    runtime.append(capitalizeFirst(roomText));
                    runtime.tell_room(target->mapNumber, target->roomNumber, targetUser, -1, 0x14, 1, 1, 0xff);
                }
                else
                {
                    if (known->attackMissMessagesAt17C[attackProfile] != 0)
                    {
                        missMessage = messages.get_message_data(known->attackMissMessagesAt17C[attackProfile]);
                    }
                    runtime.append(kCyanCombatPrefix);
                    const auto userText =
                        !missMessage
                            ? formatNative("%s %s you with %s.\r", monster->name, fighterMessages.missToDefender,
                                           fighterMessages.weaponName)
                            : formatNative(message_line(*missMessage, 2), monster->name, fighterMessages.missToDefender,
                                           fighterMessages.weaponName, "*", "*") +
                                  "\r";
                    runtime.append(capitalizeFirst(userText));
                    runtime.prfPrompt(targetUser);
                    runtime.tell_user(targetUser);
                    runtime.append(kCyanCombatPrefix);
                    const auto roomText =
                        !missMessage
                            ? formatNative("%s %s %s with its %s.\r", monster->name, fighterMessages.missToRoom,
                                           target->name, fighterMessages.weaponName)
                            : formatNative(message_line(*missMessage, 3), monster->name, fighterMessages.missToRoom,
                                           target->name, fighterMessages.weaponName, "*", "*") +
                                  "\r";
                    runtime.append(capitalizeFirst(roomText));
                    runtime.tell_room(target->mapNumber, target->roomNumber, targetUser, -1, 0x14, 1, 1, 0xff);
                }
                continue;
            }

            for (std::size_t slot = 0; slot < 20; ++slot)
            {
                const auto itemNumber = target->wornItems[slot];
                if (itemNumber == 0)
                {
                    continue;
                }
                const auto ability = get_item_ability_value(0x48, itemNumber, nullptr, runtime);
                if (ability == 0)
                {
                    continue;
                }
                reflectPlayerDefenseAgainstMonster(*monster, *known, targetUser, *target, ability, slot, messages,
                                                   runtime);
            }
            for (std::size_t slot = 0; slot < 10; ++slot)
            {
                const auto spellNumber = target->activeSpells[slot];
                if (spellNumber == 0)
                {
                    continue;
                }
                auto ability = get_spell_ability_value(0x48, spellNumber, nullptr, runtime);
                if (ability == 0 && spell_has_ability(0x48, spellNumber, nullptr, runtime))
                {
                    ability = target->activeSpellValues[slot];
                }
                if (ability == 0)
                {
                    continue;
                }
                // TODO: fix (native behavior) — the active-spell retaliation
                // branch obtains message ability 137 from the same-index worn
                // item instead of from the spell.
                reflectPlayerDefenseAgainstMonster(*monster, *known, targetUser, *target, ability, slot, messages,
                                                   runtime);
            }

            runtime.append(kBoldRedCombatPrefix);
            const auto hitMessageNumber = known->attackHitMessagesAt154[attackProfile];
            auto *hitMessage = hitMessageNumber == 0 ? nullptr : messages.get_message_data(hitMessageNumber);
            const auto hitToTarget = resolved.outcome == 4 ? "critically " + std::string(fighterMessages.hitToDefender)
                                                           : std::string(fighterMessages.hitToDefender);
            const auto userText =
                !hitMessage
                    ? formatNative("%s %s you for %d damage!\r", monster->name, hitToTarget.c_str(),
                                   resolved.damageCopy)
                    : formatNative(message_line(*hitMessage, 1), monster->name, resolved.damageCopy, "*", "*") + "\r";
            runtime.append(capitalizeFirst(userText));
            runtime.prfPrompt(targetUser);
            runtime.tell_user(targetUser);
            runtime.append(kBrightRedCombatPrefix);
            const auto hitToRoom = resolved.outcome == 4 ? "critically " + std::string(fighterMessages.hitToRoom)
                                                         : std::string(fighterMessages.hitToRoom);
            const auto descriptor = get_damage_descriptor(resolved.damageCopy);
            const auto roomText = !hitMessage ? formatNative("%s %s %s for %s damage!\r", monster->name,
                                                             hitToRoom.c_str(), target->name, descriptor)
                                              : formatNative(message_line(*hitMessage, 2), monster->name, target->name,
                                                             descriptor, "*", "*") +
                                                    "\r";
            runtime.append(capitalizeFirst(roomText));
            runtime.tell_room(target->mapNumber, target->roomNumber, targetUser, -1, 0, 1, 1, 0xff);

            const auto hitSpell = known->attackHitSpellsAt1A4[attackProfile];
            if (hitSpell != 0 && runtime.castMonsterAttack(*monster, *known, -1, targetUser, *target, hitSpell) == 2)
            {
                stopAttacking = true;
                targetPathEnded = true;
                monster->ownerName[0] = '\0';
            }
            if (!targetPathEnded)
            {
                if (target->healthAtB0 < 1 && targetWasAlive)
                {
                    knock_player_down(-1, target, runtime, runtime);
                    monster->ownerName[0] = '\0';
                }
                if (runtime.checkKillUser(*target, targetUser) != 0)
                {
                    stopAttacking = true;
                    targetPathEnded = true;
                    monster->ownerName[0] = '\0';
                    if (resolved.defenderValueAt10 != 0)
                    {
                        runtime.distributeExperience(-1, static_cast<std::uint32_t>(resolved.defenderValueAt10),
                                                     targetUser, 0xffff, monster->roomNumber, monster->mapNumber);
                    }
                }
            }
        }

        if (!targetPathEnded)
        {
            runtime.selectRandomMonsterSpell(*known, *monster, targetUser, *target);
            updateMonsterTargetAfterAttack(*monster, *known, *target, runtime);
        }
        return lastResult ? lastResult->outcome : 0;
    }

} // namespace wccmmud

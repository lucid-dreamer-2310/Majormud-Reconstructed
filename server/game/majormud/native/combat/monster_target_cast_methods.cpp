#include "monster_target_cast_methods.hpp"

#include "spell_effect_methods.hpp"
#include "target_filter_methods.hpp"
#include "utility_methods.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr std::string_view kErasePrompt = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr std::string_view kRed = "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";
        constexpr std::string_view kResourceRed = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                                  "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";
        constexpr std::string_view kFailureCyan = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                                  "\x1b[[\x1b[0;36m| \b \b \b \b]";
        constexpr std::string_view kCombatYellow = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                                   "\x1b[[\x1b[0;33m| \b \b \b \b]";

        template <typename... Args> std::string formatText(const char *format, Args... args)
        {
            std::array<char, 512> buffer{};
            std::snprintf(buffer.data(), buffer.size(), format, args...);
            return buffer.data();
        }

        std::int16_t add16(std::int16_t left, std::int32_t right)
        {
            return static_cast<std::int16_t>(static_cast<std::uint16_t>(left) + static_cast<std::uint16_t>(right));
        }

        std::int16_t subtract16(std::int16_t left, std::int32_t right)
        {
            return static_cast<std::int16_t>(static_cast<std::uint16_t>(left) - static_cast<std::uint16_t>(right));
        }

        std::int32_t add32(std::int32_t left, std::int32_t right)
        {
            const auto bits = static_cast<std::uint32_t>(left) + static_cast<std::uint32_t>(right);
            std::int32_t result = 0;
            std::memcpy(&result, &bits, sizeof(result));
            return result;
        }

        std::int32_t subtract32(std::int32_t left, std::int32_t right)
        {
            const auto bits = static_cast<std::uint32_t>(left) - static_cast<std::uint32_t>(right);
            std::int32_t result = 0;
            std::memcpy(&result, &bits, sizeof(result));
            return result;
        }

        std::int32_t multiplyDivide100(std::int32_t left, std::int32_t right)
        {
            // Native IMUL keeps the low 32 bits before its signed IDIV by 100.
            const auto bits = static_cast<std::uint32_t>(left) * static_cast<std::uint32_t>(right);
            std::int32_t product = 0;
            std::memcpy(&product, &bits, sizeof(product));
            return product / 100;
        }

        void subtractEnergy(PlayerRecord &player, std::uint16_t amount)
        {
            player.energyAtBA = static_cast<std::uint16_t>(player.energyAtBA - amount);
        }

        void subtractMana(PlayerRecord &player, std::int32_t amount)
        {
            player.currentMana = static_cast<std::int16_t>(static_cast<std::uint16_t>(player.currentMana) -
                                                           static_cast<std::uint16_t>(amount));
        }

        bool isMonsterTarget(const SpellRecord &spell)
        {
            return spell.targetTypeAtCC == 4 || spell.targetTypeAtCC == 6 || spell.targetTypeAtCC == 8;
        }

        bool isHostileSpell(const SpellRecord &spell)
        {
            return spell.typeAtC4 < 3;
        }

        class ForwardCastRuntime final : public CastSpellApplicationRuntime
        {
            public:
                explicit ForwardCastRuntime(PlayerMonsterCastRuntime &runtime) : runtime_(runtime)
                {
                }

                std::int32_t genrdn(std::int32_t first, std::int32_t second) override
                {
                    return runtime_.genrdn(first, second);
                }

                std::int32_t get_user_ability_value(std::uint32_t ability, int user, const PlayerRecord *player,
                                                    std::uint32_t secondaryAbility,
                                                    std::int32_t *secondaryValue) override
                {
                    return runtime_.get_user_ability_value(ability, user, player, secondaryAbility, secondaryValue);
                }

                int currentUser() const override
                {
                    return runtime_.currentUser();
                }

                void append(std::string_view text) override
                {
                    runtime_.append(text);
                }

                void tell_user(int user) override
                {
                    runtime_.tell_user(user);
                }

                void clrprf() override
                {
                    runtime_.clrprf();
                }

                bool failureMessageAlreadyTold() const override
                {
                    return runtime_.failureMessageAlreadyTold();
                }

                void prfPrompt(int user) override
                {
                    runtime_.prfPrompt(user);
                }

                void displaySpellSuccess(int casterUser, int targetUser, const SpellRecord &spell,
                                         const PlayerRecord *caster, const char *targetName,
                                         std::int32_t value) override
                {
                    runtime_.displaySpellSuccess(casterUser, targetUser, spell, caster, targetName, value);
                }

            private:
                PlayerMonsterCastRuntime &runtime_;
        };

        class ForwardSillySpellRuntime final : public SillySpellRuntime
        {
            public:
                explicit ForwardSillySpellRuntime(PlayerMonsterCastRuntime &runtime) : runtime_(runtime)
                {
                }

                int currentUser() const override
                {
                    return runtime_.currentUser();
                }

                void append(std::string_view text) override
                {
                    runtime_.append(text);
                }

                void tell_user(int user) override
                {
                    runtime_.tell_user(user);
                }

                void clrprf() override
                {
                    runtime_.clrprf();
                }

                void internalError(std::string_view message, int user) override
                {
                    runtime_.internalError(message, user);
                }

            private:
                PlayerMonsterCastRuntime &runtime_;
        };

        bool hasUserAbility(std::uint32_t ability, int user, const PlayerRecord &player,
                            PlayerMonsterCastRuntime &runtime)
        {
            return user_has_ability(ability, user, &player, runtime, runtime, runtime, runtime, runtime);
        }

        bool hasMonsterAbility(std::uint32_t ability, const MonsterRecord &monster, const KnownMonsterRecord *known,
                               PlayerMonsterCastRuntime &runtime)
        {
            return monster_has_ability(ability, 0, monster, known, runtime, runtime, runtime);
        }

        std::int32_t monsterAbility(std::uint32_t ability, const MonsterRecord &monster,
                                    const KnownMonsterRecord *known, PlayerMonsterCastRuntime &runtime)
        {
            return get_monster_ability_value(ability, 0, &monster, known, runtime, runtime, runtime);
        }

        void copyOwnerName(MonsterRecord &monster, const PlayerRecord &player)
        {
            monster.dirty = 1;
            // TODO: fix (native behavior): the DLL uses unbounded strcpy into the
            // 30-byte owner field. Keep that overflow behavior visible for parity.
            std::strcpy(monster.ownerName, player.name);
        }

        bool ownerMatches(const MonsterRecord &monster, const PlayerRecord &player, PlayerMonsterCastRuntime &runtime)
        {
            return runtime.sameas(monster.ownerName, player.name) != 0;
        }

        void claimHostileMonster(MonsterRecord &monster, const PlayerRecord &player, PlayerMonsterCastRuntime &runtime)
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

            copyOwnerName(monster, player);
            monster.attackBlockAt116 = 0;
        }

        bool penalizeAndClaimHostileTarget(int user, PlayerRecord &player, MonsterRecord &monster,
                                           const RoomRecord &room, const MonsterTargetCastSettings &settings,
                                           PlayerMonsterCastRuntime &runtime)
        {
            if (room.roomType == 5 && settings.arenaCombatExemption)
            {
                return true;
            }
            if (monster.stateAt106 != 0 && monster.stateAt106 != 4)
            {
                return true;
            }
            if (ownerMatches(monster, player, runtime))
            {
                return true;
            }

            if (runtime.addEvilPoints(user, -1, 10, 0x0b, false))
            {
                return false;
            }
            claimHostileMonster(monster, player, runtime);
            return true;
        }

        void reactAfterDamage(MonsterRecord &monster, const KnownMonsterRecord *known, const PlayerRecord &player,
                              PlayerMonsterCastRuntime &runtime)
        {
            if (!known || known->groupAt54 == 0x25)
            {
                if (ownerMatches(monster, player, runtime))
                {
                    monster.attackBlockAt116 = 0;
                }
                return;
            }
            if (runtime.genrdn(1, 100) < known->followAt6E)
            {
                copyOwnerName(monster, player);
                monster.attackBlockAt116 = 0;
            }
        }

        void reactAfterAid(MonsterRecord &monster, const KnownMonsterRecord *known, const PlayerRecord &player,
                           PlayerMonsterCastRuntime &runtime)
        {
            if (!known || known->groupAt54 == 0x25)
            {
                return;
            }
            if (runtime.genrdn(1, 100) > known->followAt6E)
            {
                copyOwnerName(monster, player);
                monster.attackBlockAt116 = 1;
            }
        }

        void reportNoEffect(int user, const MonsterRecord &monster, PlayerMonsterCastRuntime &runtime)
        {
            runtime.append(formatText("Your spell has no effect on %s.\r", monster.name));
            runtime.tell_user(user);
        }

        void reportSillySpell(int user, const SpellRecord &spell, PlayerMonsterCastRuntime &runtime)
        {
            ForwardSillySpellRuntime adapter(runtime);
            silly_spell(user, &spell, 2, adapter);
        }

        void displaySuccessOnce(int user, const SpellRecord &spell, const PlayerRecord &player, const char *targetName,
                                std::int32_t value, bool &displayed, PlayerMonsterCastRuntime &runtime)
        {
            if (!displayed)
            {
                runtime.displaySpellSuccess(user, -1, spell, &player, targetName, value);
            }
            displayed = true;
        }

        void addDurationOnce(std::uint32_t monsterNumber, int user, const SpellRecord &spell, PlayerRecord &player,
                             std::int32_t value, bool &displayed, PlayerMonsterCastRuntime &runtime)
        {
            if (!displayed)
            {
                ForwardCastRuntime adapter(runtime);
                add_cast_spell_to_monster(monsterNumber, spell.number, spell.durationAtCE, value, &spell, user, &player,
                                          runtime, adapter);
            }
            displayed = true;
        }

        struct EffectState
        {
                bool displayed = false;
                bool targetDied = false;
                std::int32_t chainedSpell = 0;
                std::int32_t chainChance = 100;
        };

        void finishMonsterKill(int user, std::uint32_t monsterNumber, const KnownMonsterRecord &known,
                               const PlayerRecord &player, EffectState &state, PlayerMonsterCastRuntime &runtime)
        {
            state.targetDied = true;
            const std::uint32_t reward = known.experienceAt74 * known.levelAt58;
            runtime.distributeExperience(user, reward, -1, monsterNumber, player.roomNumber, player.mapNumber);
            runtime.killAutocombatAgainstMonster(monsterNumber);
        }

        bool isNoEffectLoopAbility(std::uint16_t ability)
        {
            switch (ability)
            {
            case 0:
            case 13:
            case 14:
            case 15:
            case 16:
            case 23:
            case 26:
            case 52:
            case 53:
            case 80:
            case 86:
            case 97:
            case 98:
            case 101:
            case 108:
            case 109:
            case 110:
            case 111:
            case 112:
            case 113:
            case 114:
            case 115:
            case 120:
            case 122:
            case 144:
            case 148:
            case 150:
            case 153:
                return true;
            default:
                return false;
            }
        }

        void applyMonsterSpellAbility(int user, std::uint32_t monsterNumber, PlayerRecord &player,
                                      MonsterRecord &monster, const KnownMonsterRecord &known, const SpellRecord &spell,
                                      std::uint16_t ability, std::int32_t value, std::int32_t charmResistance,
                                      const char *targetName, EffectState &state, RecordDatabase &database,
                                      PlayerMonsterCastRuntime &runtime)
        {
            if (!isMonsterTarget(spell))
            {
                return;
            }

            if (isNoEffectLoopAbility(ability))
            {
                return;
            }

            switch (ability)
            {
            case 1:
            { // direct damage
                monster.dirty = 1;
                const auto damage = apply_casting_cost_modifier(value, &player, runtime);
                monster.currentHealthAt18 = subtract16(monster.currentHealthAt18, damage);
                displaySuccessOnce(user, spell, player, targetName, damage, state.displayed, runtime);
                if (runtime.checkKillMonster(monster, user))
                {
                    finishMonsterKill(user, monsterNumber, known, player, state, runtime);
                }
                else
                {
                    reactAfterDamage(monster, &known, player, runtime);
                }
                return;
            }

            case 6: // enslave creature
                if (static_cast<std::int32_t>(player.level) < static_cast<std::int32_t>(known.charmLevelAt120))
                {
                    return;
                }
                if (spell.durationAtCE != 0)
                {
                    addDurationOnce(monsterNumber, user, spell, player, value, state.displayed, runtime);
                }
                copyOwnerName(monster, player);
                monster.attackBlockAt116 = 1;
                monster.flagsAt128 |= 1u;
                return;

            case 8: // drain health into the caster
                if (spell.durationAtCE != 0)
                {
                    addDurationOnce(monsterNumber, user, spell, player, value, state.displayed, runtime);
                    return;
                }
                monster.dirty = 1;
                monster.currentHealthAt18 = subtract16(monster.currentHealthAt18, value);
                player.healthAtB0 = add16(player.healthAtB0, value);
                if (player.healthAtB0 > static_cast<std::int16_t>(player.maximumHitPoints))
                {
                    player.healthAtB0 = static_cast<std::int16_t>(player.maximumHitPoints);
                }
                displaySuccessOnce(user, spell, player, targetName, value, state.displayed, runtime);
                if (runtime.checkKillMonster(monster, user))
                {
                    finishMonsterKill(user, monsterNumber, known, player, state, runtime);
                }
                else
                {
                    reactAfterDamage(monster, &known, player, runtime);
                }
                return;

            case 11: // monster energy
                if (spell.durationAtCE == 0)
                {
                    monster.dirty = 1;
                    monster.energyAt16 =
                        static_cast<std::uint16_t>(monster.energyAt16 + static_cast<std::uint16_t>(value));
                }
                else
                {
                    addDurationOnce(monsterNumber, user, spell, player, value, state.displayed, runtime);
                }
                return;

            case 12:
            { // summon follower
                if (spell.durationAtCE != 0)
                {
                    reportSillySpell(user, spell, runtime);
                    return;
                }
                if (!state.displayed)
                {
                    // Native does not set the shared displayed flag after this call.
                    runtime.displaySpellSuccess(user, -1, spell, &player, targetName, value);
                }
                const auto generated =
                    runtime.generateMonster(player.roomNumber, player.mapNumber, -1, value, 0, 65000, -1, 0, true);
                if (generated == 0)
                {
                    return;
                }
                auto *child = runtime.getMonsterForUpdate(generated);
                if (!child)
                {
                    return;
                }
                child->dirty = 1;
                child->travelDestinationAt88 = monster.number;
                for (auto &follower : monster.followerMonsterIdsAt60)
                {
                    if (follower == 0)
                    {
                        // TODO: fix (native behavior): there is intentionally no
                        // break, so every empty slot receives this same child ID.
                        follower = child->number;
                        monster.dirty = 1;
                    }
                }
                child->attackBlockAt116 = 0;
                return;
            }

            case 17:
            { // resistance-sensitive damage
                const auto percent = runtime.get_user_ability_value(0xa5, -1, &player, 0, nullptr);
                // This case is inlined in the DLL and rounds differently from
                // apply_casting_cost_modifier for negative percentages.
                value = add32(value, multiplyDivide100(percent, value));

                std::int32_t reduction = 0;
                const bool resistanceAbility = hasMonsterAbility(0x33, monster, &known, runtime);
                if (resistanceAbility)
                {
                    reduction = charmResistance / 2;
                    reduction = std::clamp(reduction, 0, 75);
                }
                else if (charmResistance > 50)
                {
                    reduction = (charmResistance - 50) / 2;
                    reduction = std::min(reduction, 50);
                }

                std::int32_t damage = 0;
                if (reduction == 0)
                {
                    // Native repeats the lookup when the reduction is zero.
                    damage = hasMonsterAbility(0x33, monster, &known, runtime)
                                 ? value
                                 : add32(value, multiplyDivide100(value, 50 - charmResistance));
                }
                else
                {
                    damage = subtract32(value, multiplyDivide100(value, reduction));
                }

                monster.dirty = 1;
                monster.currentHealthAt18 = subtract16(monster.currentHealthAt18, damage);
                displaySuccessOnce(user, spell, player, targetName, damage, state.displayed, runtime);
                if (runtime.checkKillMonster(monster, user))
                {
                    finishMonsterKill(user, monsterNumber, known, player, state, runtime);
                }
                else
                {
                    reactAfterDamage(monster, &known, player, runtime);
                }
                return;
            }

            case 18:
            { // heal monster
                if (spell.durationAtCE != 0)
                {
                    addDurationOnce(monsterNumber, user, spell, player, value, state.displayed, runtime);
                    return;
                }
                const auto maximum = static_cast<std::int32_t>(known.maximumHitPointsAt78);
                const auto current = static_cast<std::int32_t>(monster.currentHealthAt18);
                const auto actual = current + value > maximum ? maximum - current : value;
                if (actual == 0)
                {
                    return;
                }
                monster.dirty = 1;
                monster.currentHealthAt18 = add16(monster.currentHealthAt18, actual);
                displaySuccessOnce(user, spell, player, targetName, value, state.displayed, runtime);
                reactAfterAid(monster, &known, player, runtime);
                return;
            }

            case 19: // poison / slow drain
                if (hasMonsterAbility(0x15, monster, &known, runtime))
                {
                    return;
                }
                monster.dirty = 1;
                if (monster.slowDrainAt14 < value)
                {
                    monster.slowDrainAt14 = static_cast<std::int16_t>(value);
                }
                if (spell.durationAtCE == 0)
                {
                    displaySuccessOnce(user, spell, player, targetName, value, state.displayed, runtime);
                    reactAfterDamage(monster, &known, player, runtime);
                }
                else
                {
                    reactAfterDamage(monster, &known, player, runtime);
                    addDurationOnce(monsterNumber, user, spell, player, value, state.displayed, runtime);
                }
                return;

            case 20: // reduce poison / slow drain
                if (spell.durationAtCE != 0)
                {
                    addDurationOnce(monsterNumber, user, spell, player, value, state.displayed, runtime);
                    return;
                }
                monster.dirty = 1;
                monster.slowDrainAt14 = subtract16(monster.slowDrainAt14, value);
                if (monster.slowDrainAt14 < 0)
                {
                    monster.slowDrainAt14 = 0;
                }
                displaySuccessOnce(user, spell, player, targetName, value, state.displayed, runtime);
                reactAfterAid(monster, &known, player, runtime);
                return;

            case 95: // unconditional lethal damage
                if (spell.durationAtCE != 0)
                {
                    reportSillySpell(user, spell, runtime);
                    return;
                }
                monster.dirty = 1;
                value = static_cast<std::int32_t>(monster.currentHealthAt18) + 2;
                monster.currentHealthAt18 = subtract16(monster.currentHealthAt18, value);
                displaySuccessOnce(user, spell, player, targetName, value, state.displayed, runtime);
                if (runtime.checkKillMonster(monster, user))
                {
                    finishMonsterKill(user, monsterNumber, known, player, state, runtime);
                }
                return;

            case 143:
                remove_item_from_room_slots(player.roomNumber, player.mapNumber, static_cast<std::uint32_t>(value),
                                            runtime, database, runtime);
                return;

            case 151:
                if (spell.durationAtCE == 0)
                {
                    state.chainedSpell = value;
                }
                return;

            case 164:
                state.chainChance = value;
                return;

            default:
                if (spell.durationAtCE == 0)
                {
                    reportSillySpell(user, spell, runtime);
                }
                else
                {
                    addDurationOnce(monsterNumber, user, spell, player, value, state.displayed, runtime);
                }
                return;
            }
        }

        void reportCastFailure(int user, const SpellRecord &spell, const PlayerRecord &player,
                               PlayerMonsterCastRuntime &runtime)
        {
            runtime.append(kFailureCyan);
            runtime.append(formatText("You attempt to cast %s, but fail.\r", spell.name));
            runtime.prfPrompt(user);
            runtime.tell_user(user);
            runtime.append(kFailureCyan);
            runtime.append(formatText("%s attempted to cast %s, but failed.\r", player.name, spell.name));
            runtime.tell_room(player.mapNumber, player.roomNumber, user, -1, 10, 1, 1, 0xff);
        }

        void reportResistance(int user, const SpellRecord &spell, const PlayerRecord &player,
                              const MonsterRecord &monster, PlayerMonsterCastRuntime &runtime)
        {
            runtime.append(kFailureCyan);
            runtime.append(
                formatText("You attempt to cast %s at %s, but the spell is resisted.\r", spell.name, monster.name));
            runtime.prfPrompt(user);
            runtime.tell_user(user);
            runtime.append(kFailureCyan);
            runtime.append(formatText("%s resisted %s's %s.\r", monster.name, player.name, spell.name));
            runtime.tell_room(player.mapNumber, player.roomNumber, user, -1, 10, 1, 1, 0xff);
        }

        std::int16_t protectorTemplate(const KnownMonsterRecord &known)
        {
            std::int16_t result = 0;
            for (int slot = 0; slot < 10; ++slot)
            {
                if (known.abilityIds[slot] == 0x92)
                {
                    result = known.abilityValues[slot];
                }
            }
            return result;
        }

        bool engageDeferredMonsterCast(int user, std::uint32_t &monsterNumber, PlayerRecord &player,
                                       MonsterRecord *&monster, const KnownMonsterRecord &known,
                                       const SpellRecord &spell, RoomRecord &room, AutocombatState &autocombat,
                                       PlayerMonsterCastRuntime &runtime)
        {
            runtime.append(kCombatYellow);
            runtime.append("*Combat Engaged*\r");
            runtime.tell_user(user);

            const auto protector = protectorTemplate(known);
            if (protector != 0)
            {
                // This is shared DLL storage, including across reentrant calls.
                auto *protectedName = runtime.protectedMonsterNameBuffer();
                // TODO: native behavior: unbounded copies, with no dirty-byte write.
                std::strcpy(protectedName, monster->name);
                std::strcpy(monster->ownerName, player.name);

                std::uint32_t redirected = 0;
                for (const auto candidateNumber : room.monsterIds)
                {
                    if (candidateNumber == 0)
                    {
                        continue;
                    }
                    auto *candidate = runtime.getMonsterForUpdate(candidateNumber);
                    if (!candidate ||
                        candidate->templateId != static_cast<std::uint32_t>(static_cast<std::int32_t>(protector)) ||
                        candidate->number == monsterNumber)
                    {
                        continue;
                    }
                    redirected = candidate->number; // native retains the last match
                    std::strcpy(candidate->ownerName, player.name);
                }
                if (redirected != 0)
                {
                    monsterNumber = redirected;
                    monster = runtime.getMonsterForUpdate(monsterNumber);
                    if (monster)
                    {
                        runtime.append(formatText("%s moves to protect %s\r", monster->name, protectedName));
                        runtime.tell_user(user);
                    }
                }
                else
                {
                    monster = runtime.getMonsterForUpdate(monsterNumber);
                }
                if (!monster)
                {
                    return false;
                }
            }

            runtime.append(kCombatYellow);
            runtime.append(formatText("%s moves to cast %s upon %s.\r", player.name, spell.name, monster->name));
            runtime.tell_room(player.mapNumber, player.roomNumber, user, -1, 0, 1, 1, 0xff);
            player.energyAtBA = 0;
            engage_autocombat(user, -1, static_cast<int>(monsterNumber), 1, spell.number, autocombat);
            claimHostileMonster(*monster, player, runtime);
            return true;
        }

    } // namespace

    bool cast_monster_target(const SpellRecord *spell, int user, std::uint32_t monsterNumber, bool fromItem,
                             AutocombatState &autocombat, const MonsterTargetCastSettings &settings,
                             MessageCache &messages, RecordDatabase &database, PlayerMonsterCastRuntime &runtime)
    {
        auto *player = runtime.get_player(user);
        auto *monster = runtime.getMonsterForUpdate(monsterNumber);
        if (!spell || !player)
        {
            return false;
        }

        if (runtime.checkConfusion(user, *player))
        {
            if (autocombat.processing)
            {
                player->energyAtBA = 0;
                engage_autocombat(user, -1, static_cast<int>(monsterNumber), 1, spell->number, autocombat);
            }
            return false;
        }
        if (player->healthAtB0 < 1 || (player->flagsAt7C8 & 0x0080u) != 0)
        {
            if (autocombat.processing)
            {
                runtime.displayAutocombatBroken(user, false);
            }
            return false;
        }

        clear_spell_told_flags(runtime.spellToldFlags());
        if (hasUserAbility(0x4f, -1, *player, runtime))
        {
            runtime.append(kRed);
            runtime.append("Your spell fails!\r");
            runtime.tell_user(user);
            return false;
        }

        const auto *profession = runtime.get_class_data(player->classId);
        if (!profession)
        {
            return false;
        }
        if (profession->magicType == 5 && !fromItem && hasUserAbility(0x9f, -1, *player, runtime))
        {
            runtime.append(kRed);
            runtime.append("Your power fails!\r");
            runtime.tell_user(user);
            return false;
        }
        if (!isMonsterTarget(*spell))
        {
            runtime.append(kRed);
            runtime.append("You may not cast that spell on a monster!\r");
            runtime.tell_user(user);
            return false;
        }
        if (!monster)
        {
            if (runtime.diagnosticMode(user) != 0)
            {
                runtime.append("DEBUG : LOST MONSTER TARGET.\r");
                runtime.tell_user(user);
            }
            return false;
        }

        const auto *known = runtime.get_known_monster_data(monster->templateId);
        if (!known)
        {
            return false;
        }
        if (monster->roomNumber != player->roomNumber || monster->mapNumber != player->mapNumber)
        {
            if (!autocombat.processing)
            {
                runtime.append(formatText("%s is not in this room!\r", monster->name));
                runtime.tell_user(user);
            }
            return false;
        }
        if (player->level < spell->requiredLevel)
        {
            runtime.append("You are not of a high enough level to cast that spell.\r");
            runtime.tell_user(user);
            return false;
        }

        auto *room = runtime.get_room_data(player->roomNumber, player->mapNumber);
        if (!room)
        {
            return false;
        }
        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0200u);
        if (settings.combatRoomPolicy != 2 && (room->flagsAt564 & 1u) != 0 && runtime.diagnosticMode(user) == 0)
        {
            runtime.append(kErasePrompt);
            if (!display_protected_reason(player, runtime, runtime))
            {
                runtime.append("You are overcome with a feeling of guilt and break off your attack.\r");
                runtime.tell_user(user);
            }
            return false;
        }

        if (!monster_accepts_spell_attack(monster, known, spell, runtime, runtime, runtime))
        {
            runtime.append("You are not using the required spell to hit this monster!\r");
            runtime.tell_user(user);
            return false;
        }

        bool castSucceeded = false;
        if (fromItem)
        {
            if (spell->requiredMagicType != 0)
            {
                if ((profession->magicType != spell->requiredMagicType ||
                     profession->magicLevel < spell->requiredMagicLevel) &&
                    runtime.diagnosticMode(user) != 0)
                {
                    runtime.append("DEBUG : INCORRECT MAGERY GROUP/LEVEL. FAIL CAST.\r");
                    runtime.tell_user(user);
                }
                // TODO: fix (native behavior): even a matching class returns here;
                // item-origin casts accept only spells with requiredMagicType zero.
                return false;
            }
            castSucceeded = true;
            if (isHostileSpell(*spell) &&
                !penalizeAndClaimHostileTarget(user, *player, *monster, *room, settings, runtime))
            {
                return false;
            }
        }

        player->flagsAt6F4 &= static_cast<std::uint16_t>(0xfbfbu);
        player->movementBlockAt5F6 = 0;

        // The DLL rereads +0xbc at each gate and deduction (00447e60,
        // 00447f7c, 00447fd2, 00448fda). Preflight, RNG and output callbacks can
        // change the backing record; retain the unsigned WORD interpretation.
        const auto energyCost = [&] { return static_cast<std::uint16_t>(spell->energyAtBC); };
        const bool initiallyHasResources = player->energyAtBA >= energyCost() && player->currentMana >= spell->manaAtF0;
        bool stop = false;
        bool bypassLevelResistance = false;
        std::int32_t charmResistance = 0;

        if (initiallyHasResources)
        {
            for (int slot = 0; slot < 10; ++slot)
            {
                const auto ability = spell->abilityIds[slot];
                switch (ability)
                {
                case 6:
                    charmResistance = known->charmResistanceAt1A0;
                    break;
                case 23:
                    if (known->undeadAtAD == 0)
                    {
                        reportNoEffect(user, *monster, runtime);
                        return false;
                    }
                    break;
                case 52:
                    if (!penalizeAndClaimHostileTarget(user, *player, *monster, *room, settings, runtime))
                    {
                        return false;
                    }
                    break;
                case 80:
                    if (!hasMonsterAbility(0x4e, *monster, known, runtime))
                    {
                        reportNoEffect(user, *monster, runtime);
                        return false;
                    }
                    break;
                case 108:
                    if (hasMonsterAbility(0x6d, *monster, known, runtime))
                    {
                        reportNoEffect(user, *monster, runtime);
                        return false;
                    }
                    break;
                case 144:
                    bypassLevelResistance = true;
                    break;
                case 163:
                    if (!consume_spell_material_component(*player, user, *spell,
                                                          static_cast<std::uint32_t>(spell->abilityValues[slot]),
                                                          runtime, messages, database, runtime))
                    {
                        if (runtime.diagnosticMode(user) != 0)
                        {
                            runtime.append("SPELL COMPONENTS NOT CONFIRMED.\r FAIL CAST.\r");
                            runtime.tell_user(user);
                        }
                        return false;
                    }
                    break;
                default:
                    break;
                }
            }
        }
        else if (autocombat.processing)
        {
            if (player->energyAtBA >= energyCost())
            {
                subtractEnergy(*player, energyCost());
            }
            stop = true;
        }

        if (!autocombat.processing && !bypassLevelResistance &&
            monsterAbility(0x8b, *monster, known, runtime) > spell->requiredLevel)
        {
            reportNoEffect(user, *monster, runtime);
            return false;
        }

        if (charmResistance == 0)
        {
            charmResistance = monsterAbility(0x24, *monster, known, runtime) + known->magicResistanceAt70;
            if (charmResistance < 1)
            {
                charmResistance = 1;
            }
        }

        std::array<char, 32> targetName{};
        // TODO: fix (native behavior): the DLL uses unbounded strcpy here.
        std::strcpy(targetName.data(), monster->name);

        bool result = true;
        int attempts = 0;
        bool targetDied = false;
        std::int32_t chainedSpell = 0;
        std::int32_t chainChance = 100;
        // Native local [ebp-0x2c] is initialized once at 0044713c. A later
        // attempt with an unmapped modifier type keeps the previous resistance.
        std::int32_t modifierResistance = 0;
        while (!stop && attempts < 20)
        {
            EffectState effect{false, false, chainedSpell, chainChance};
            if (fromItem)
            {
                stop = true;
            }
            else
            {
                castSucceeded = false;
            }
            if (profession->magicType == 5)
            {
                castSucceeded = true;
            }

            ++attempts;
            clear_spell_told_flags(runtime.spellToldFlags());
            const auto castingRoll = runtime.genrdn(0, 100);

            if (!fromItem)
            {
                if (!isHostileSpell(*spell))
                {
                    stop = true;
                    if ((player->flagsAt700 & 0x0004u) == 0)
                    {
                        runtime.append(formatText("You have already %s this round!\r",
                                                  profession->magicType == 5 ? "invoked a power" : "cast a spell"));
                        runtime.tell_user(user);
                        return false;
                    }
                    player->flagsAt700 &= static_cast<std::uint16_t>(~0x0004u);
                }
                else
                {
                    // Normal hostile casts have no arena exemption or early claim.
                    if (!autocombat.processing && (monster->stateAt106 == 0 || monster->stateAt106 == 4) &&
                        !ownerMatches(*monster, *player, runtime) && runtime.addEvilPoints(user, -1, 10, 0x0b, false))
                    {
                        return false;
                    }
                    if (!autocombat.processing && spell->durationAtCE == 0)
                    {
                        if (!engageDeferredMonsterCast(user, monsterNumber, *player, monster, *known, *spell, *room,
                                                       autocombat, runtime))
                        {
                            return false;
                        }
                        return true;
                    }
                }

                if (spell->difficultyAtC8 >= 200)
                {
                    castSucceeded = true;
                }
                else
                {
                    const auto threshold = std::min<std::int32_t>(
                        static_cast<std::int16_t>(player->spellCasting) + spell->difficultyAtC8, 98);
                    if (threshold > castingRoll)
                    {
                        castSucceeded = true;
                    }
                }
            }

            if (castSucceeded && isHostileSpell(*spell))
            {
                std::uint32_t resistanceAbility = 0;
                switch (spell->modifierTypeAtD0)
                {
                case 0:
                    resistanceAbility = 3;
                    break;
                case 1:
                    resistanceAbility = 5;
                    break;
                case 2:
                    resistanceAbility = 0x41;
                    break;
                case 3:
                    resistanceAbility = 0x42;
                    break;
                case 5:
                    resistanceAbility = 0x93;
                    break;
                case 6:
                    resistanceAbility = 0x15;
                    break;
                default:
                    break;
                }
                if (resistanceAbility != 0)
                {
                    modifierResistance = monsterAbility(resistanceAbility, *monster, known, runtime);
                }
            }

            const bool hasResources = player->energyAtBA >= energyCost() && player->currentMana >= spell->manaAtF0;
            if (!hasResources)
            {
                if (!autocombat.processing)
                {
                    runtime.append(kResourceRed);
                    if (player->energyAtBA < energyCost())
                    {
                        runtime.append(formatText("You have already %s this round!\r",
                                                  profession->magicType == 5 ? "invoked a power" : "cast a spell"));
                        // Native flushes this branch here and at the common tail.
                        runtime.tell_user(user);
                    }
                    else if (player->currentMana < spell->manaAtF0)
                    {
                        profession = runtime.get_class_data(player->classId);
                        if (!profession)
                        {
                            return false;
                        }
                        runtime.append(formatText("You do not have enough %s.\r", profession->magicType == 5
                                                                                      ? "kai to invoke that power"
                                                                                      : "mana to cast that spell"));
                    }
                    runtime.tell_user(user);
                }
                else
                {
                    if (player->energyAtBA >= energyCost())
                    {
                        subtractEnergy(*player, energyCost());
                    }
                    stop = true;
                }
                if (attempts == 1)
                {
                    result = false;
                }
            }
            else
            {
                bool resisted = false;
                // The low-byte gate and ability lookup precede cast success.
                if ((static_cast<std::uint8_t>(spell->resistanceTypeAtC6) == 2 ||
                     (hasMonsterAbility(0x33, *monster, known, runtime) &&
                      static_cast<std::uint8_t>(spell->resistanceTypeAtC6) == 1)) &&
                    castSucceeded)
                {
                    const auto resistanceRoll = runtime.genrdn(1, 100);
                    const auto threshold = std::min(charmResistance / 2, 98);
                    resisted = resistanceRoll <= threshold;
                }

                if (resisted)
                {
                    reportResistance(user, *spell, *player, *monster, runtime);
                    subtractEnergy(*player, energyCost());
                    subtractMana(*player, std::max<std::int32_t>(spell->manaAtF0 / 2, 0));
                }
                else if (!castSucceeded)
                {
                    subtractEnergy(*player, energyCost());
                    subtractMana(*player, std::max<std::int32_t>(spell->manaAtF0 / 2, 0));
                    reportCastFailure(user, *spell, *player, runtime);
                }
                else
                {
                    subtractEnergy(*player, energyCost());
                    if (player->currentMana > 0)
                    {
                        subtractMana(*player, std::max<std::int32_t>(spell->manaAtF0, 0));
                    }

                    const auto level = spell->durationLevelCapAtA2 > 0 && player->level > spell->durationLevelCapAtA2
                                           ? static_cast<std::int32_t>(spell->durationLevelCapAtA2)
                                           : static_cast<std::int32_t>(player->level);
                    const auto maximumIncrease = spell->levelsPerMaximumIncreaseAtF3 == 0
                                                     ? 0
                                                     : static_cast<std::int32_t>(spell->maximumIncreaseAtF2) * level /
                                                           spell->levelsPerMaximumIncreaseAtF3;
                    const auto minimumIncrease = spell->levelsPerMinimumIncreaseAtF7 == 0
                                                     ? 0
                                                     : static_cast<std::int32_t>(spell->minimumIncreaseAtF6) * level /
                                                           spell->levelsPerMinimumIncreaseAtF7;
                    auto minimum = static_cast<std::int32_t>(spell->minimumValueAtC0) + minimumIncrease;
                    const auto maximum = static_cast<std::int32_t>(spell->maximumValueAtC2) + maximumIncrease;
                    if (minimum > maximum)
                    {
                        minimum = maximum;
                    }
                    const auto raw = runtime.genrdn(0, maximum - minimum + 1) + minimum;
                    const auto rolledValue = multiplyDivide100(100 - modifierResistance, raw);

                    if (runtime.diagnosticMode(user) == 1)
                    {
                        runtime.append(formatText("Min/Max %d/%d -- Spell Min/Max %d/%d  (%d)\r", minimum, maximum,
                                                  spell->minimumValueAtC0, spell->maximumValueAtC2, rolledValue));
                        runtime.tell_user(user);
                    }

                    for (int slot = 0; slot < 10 && !effect.targetDied; ++slot)
                    {
                        const auto ability = spell->abilityIds[slot];
                        const auto value = spell->abilityValues[slot] == 0
                                               ? rolledValue
                                               : static_cast<std::int32_t>(spell->abilityValues[slot]);
                        if (runtime.diagnosticMode(user) == 1 && ability != 0 && ability <= 190)
                        {
                            runtime.append(kErasePrompt);
                            runtime.append(runtime.abilityName(ability));
                            runtime.append(formatText(" (%d)\r", value));
                            runtime.tell_user(user);
                        }
                        applyMonsterSpellAbility(user, monsterNumber, *player, *monster, *known, *spell, ability, value,
                                                 charmResistance, targetName.data(), effect, database, runtime);
                    }
                }
            }

            targetDied = targetDied || effect.targetDied;
            chainedSpell = effect.chainedSpell;
            chainChance = effect.chainChance;
            if (!targetDied && chainedSpell != 0 && runtime.genrdn(0, 100) < chainChance)
            {
                auto *chained = runtime.allocateSpell(chainedSpell);
                cast_monster_target(chained, user, monsterNumber, fromItem, autocombat, settings, messages, database,
                                    runtime);
                runtime.freeSpell(chained);
                chainedSpell = 0;
                stop = true;
            }
            if (targetDied)
            {
                break;
            }
        }

        if (!targetDied && autocombat.processing)
        {
            if (player->currentMana < spell->manaAtF0)
            {
                player->energyAtBA = 0;
            }
            engage_autocombat(user, -1, static_cast<int>(monsterNumber), 1, spell->number, autocombat);
        }
        return result;
    }

} // namespace wccmmud

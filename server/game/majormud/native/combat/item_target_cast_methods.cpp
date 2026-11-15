#include "item_target_cast_methods.hpp"

#include "runtime_helpers.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr std::string_view kErasePrompt = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr std::string_view kInvalidTargetRed = "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";
        constexpr std::string_view kResourceRed = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                                  "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";
        constexpr std::string_view kFailureCyan = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                                  "\x1b[[\x1b[0;36m| \b \b \b \b]";
        constexpr std::string_view kIdentifyWhite = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                                    "\x1b[[\x1b[1m| \b \b \b]" // DLL bold marker: three pairs
                                                    "\x1b[[\x1b[37m| \b \b \b]";
        constexpr std::string_view kNormalWhite = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                                  "\x1b[[\x1b[0;37m| \b \b \b \b]";

        template <typename... Args> std::string formatText(const char *format, Args... args)
        {
            std::array<char, 512> buffer{};
            std::snprintf(buffer.data(), buffer.size(), format, args...);
            return buffer.data();
        }

        void subtractMana(PlayerRecord &player, std::int32_t amount)
        {
            player.currentMana = static_cast<std::int16_t>(static_cast<std::uint16_t>(player.currentMana) -
                                                           static_cast<std::uint16_t>(amount));
        }

        class ForwardSillySpellRuntime final : public SillySpellRuntime
        {
            public:
                explicit ForwardSillySpellRuntime(ItemTargetCastRuntime &runtime) : runtime_(runtime)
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
                ItemTargetCastRuntime &runtime_;
        };

        void reportSillySpell(int user, const SpellRecord &spell, ItemTargetCastRuntime &runtime)
        {
            ForwardSillySpellRuntime adapter(runtime);
            silly_spell(user, &spell, 3, adapter);
        }

        void broadcastItemCast(int user, const PlayerRecord &player, const SpellRecord &spell, const ItemRecord &item,
                               ItemTargetCastRuntime &runtime)
        {
            runtime.append(kErasePrompt);
            runtime.append(formatText("%s casts %s on %s.\r", player.name, spell.name, item.name));
            runtime.tell_room(player.mapNumber, player.roomNumber, user, -1, 10, 1, 1, 0xff);
        }

        void identifyMagic(int user, const PlayerRecord &player, const SpellRecord &spell, const ItemRecord &item,
                           ItemTargetCastRuntime &runtime)
        {
            const auto magic = get_item_ability_value(0x1c, 0, &item, runtime);
            if (magic == 1)
            {
                runtime.append(kIdentifyWhite);
                runtime.append(formatText("%s glows faintly, indicating a small amount of magic within.\r", item.name));
            }
            else if (magic >= 2 && magic <= 3)
            {
                runtime.append(kIdentifyWhite);
                runtime.append(formatText("%s glows softly, indicating a good amount of magic within.\r", item.name));
            }
            else if (magic >= 4 && magic <= 5)
            {
                runtime.append(kIdentifyWhite);
                runtime.append(
                    formatText("%s glows brightly, indicating a large amount of magic within.\r", item.name));
            }
            else if (magic >= 6)
            {
                runtime.append(kIdentifyWhite);
                runtime.append(formatText("You are almost blinded by the aura from %s, indicating immense "
                                          "magical properties!\r",
                                          item.name));
            }
            else
            {
                runtime.append(kNormalWhite);
                runtime.append("You detect no magic in that item!\r");
            }
            runtime.tell_user(user);
            broadcastItemCast(user, player, spell, item, runtime);
        }

        void recallItemLore(int user, const PlayerRecord &player, const SpellRecord &spell, const ItemRecord &item,
                            std::int32_t value, ItemTargetCastRuntime &runtime)
        {
            runtime.append(kNormalWhite);
            if (static_cast<std::int32_t>(static_cast<std::uint16_t>(item.unknown004)) > value ||
                item.descriptionAt239[0] == '\0')
            {
                runtime.append("Despite your best efforts, you do not recall anything special.\r");
            }
            else
            {
                // One prf("%s\r") per description line.
                runtime.append(std::string(item.descriptionAt239) + "\r");
                if (item.descriptionAt276[0] != '\0')
                {
                    runtime.append(std::string(item.descriptionAt276) + "\r");
                }
                if (item.descriptionAt2B3[0] != '\0')
                {
                    runtime.append(std::string(item.descriptionAt2B3) + "\r");
                }
            }
            runtime.tell_user(user);
            broadcastItemCast(user, player, spell, item, runtime);
        }

        void applyItemAbility(int user, PlayerRecord &player, const SpellRecord &spell, const ItemRecord *item,
                              std::uint16_t ability, std::int32_t value, ItemTargetCastRuntime &runtime)
        {
            switch (ability)
            {
            case 1:
            case 2:
            case 3:
            case 7:
            case 8:
            case 9:
            case 10:
            case 17:
            case 178:
                reportSillySpell(user, spell, runtime);
                return;

            case 26:
                if (spell.targetTypeAtCC == 6 || spell.targetTypeAtCC == 7)
                {
                    if (spell.durationAtCE != 0)
                    {
                        reportSillySpell(user, spell, runtime);
                    }
                    else
                    {
                        // The command dispatcher guarantees a live item record. The
                        // DLL likewise dereferences this lookup without a null check.
                        identifyMagic(user, player, spell, *item, runtime);
                    }
                }
                return;

            case 143:
                runtime.removeItemFromRoomSlots(player.roomNumber, player.mapNumber, static_cast<std::uint32_t>(value));
                return;

            case 162:
                if (spell.targetTypeAtCC == 6 || spell.targetTypeAtCC == 7)
                {
                    if (spell.durationAtCE != 0)
                    {
                        reportSillySpell(user, spell, runtime);
                    }
                    else
                    {
                        recallItemLore(user, player, spell, *item, value, runtime);
                    }
                }
                return;

            // These cases reach a native target/duration check whose two outcomes
            // immediately rejoin the loop. They intentionally have no visible effect.
            case 4:
            case 5:
            case 6:
            case 11:
            case 12:
            case 13:
            case 14:
            case 15:
            case 16:
            case 18:
            case 19:
            case 20:
            case 21:
            case 22:
            case 23:
            case 24:
            case 53:
            case 105:
            case 106:
            case 122:
            case 150:
            case 153:
            default:
                return;
            }
        }

    } // namespace

    std::uint32_t cast_item_target(const SpellRecord *spell, int user, std::uint32_t itemNumber, bool fromItem,
                                   ItemTargetCastRuntime &runtime)
    {
        auto *player = runtime.get_player(user);
        if (!spell || !player)
        {
            return 0;
        }

        if (spell->targetTypeAtCC != 7 && spell->targetTypeAtCC != 6)
        {
            runtime.append(kInvalidTargetRed);
            runtime.append("You may not cast that spell on an item!\r");
            runtime.tell_user(user);
            return 0;
        }
        if (runtime.checkConfusion(user, *player))
        {
            return 0;
        }
        if (player->healthAtB0 < 1 || (player->flagsAt7C8 & 0x0080u) != 0)
        {
            if (runtime.autocombatBreakDisplayEnabled())
            {
                runtime.displayAutocombatBroken(user, false);
            }
            return 0;
        }

        clear_spell_told_flags(runtime.spellToldFlags());
        const auto *profession = runtime.get_class_data(player->classId);
        if (!profession)
        {
            return 0;
        }

        bool succeeded = profession->magicType == 5;
        if (fromItem)
        {
            if (spell->requiredMagicType != 0 && (profession->magicType != spell->requiredMagicType ||
                                                  profession->magicLevel < spell->requiredMagicLevel))
            {
                return 0;
            }
            succeeded = true;
        }

        const auto energyCost = static_cast<std::uint16_t>(spell->energyAtBC);
        if (player->energyAtBA < energyCost || player->currentMana < spell->manaAtF0 ||
            player->level < spell->requiredLevel)
        {
            runtime.append(kResourceRed);
            if (player->energyAtBA < energyCost)
            {
                runtime.append(formatText("You have already %s this round!\r",
                                          profession->magicType == 5 ? "invoked a power" : "cast a spell"));
                // The native branch flushes here and again at the common tail.
                runtime.tell_user(user);
            }
            else if (player->currentMana < spell->manaAtF0)
            {
                profession = runtime.get_class_data(player->classId);
                if (!profession)
                {
                    return 0;
                }
                runtime.append(formatText("You do not have enough %s.\r", profession->magicType == 5
                                                                              ? "kai to invoke that power"
                                                                              : "mana to cast that spell"));
            }
            else if (player->level < spell->requiredLevel)
            {
                runtime.append("This spell is too powerful for you to control.\r");
            }
            runtime.tell_user(user);
            return 1;
        }

        const auto roll = runtime.genrdn(0, 100);
        const auto resolveSkillRoll = [&]
        {
            if (spell->difficultyAtC8 >= 200)
            {
                succeeded = true;
                return;
            }
            const auto skill = static_cast<std::int32_t>(static_cast<std::int16_t>(player->spellCasting));
            const auto threshold = std::min(skill + spell->difficultyAtC8, 98);
            // Native does not clear a success flag already set for KAI/item casts.
            if (threshold > roll)
            {
                succeeded = true;
            }
        };

        if (spell->typeAtC4 < 3)
        {
            resolveSkillRoll();
        }
        else
        {
            if ((player->flagsAt700 & 0x0004u) == 0)
            {
                runtime.append(formatText("You have already %s this round!\r",
                                          profession->magicType == 5 ? "invoked a power" : "cast a spell"));
                runtime.tell_user(user);
                return 0;
            }
            player->flagsAt700 &= static_cast<std::uint16_t>(~0x0004u);
            resolveSkillRoll();
        }

        for (int slot = 0; slot < 10; ++slot)
        {
            if (spell->abilityIds[slot] != 0xa3)
            {
                continue;
            }
            if (!runtime.consumeSpellMaterialComponent(*player, user, *spell,
                                                       static_cast<std::uint32_t>(spell->abilityValues[slot])))
            {
                return 0;
            }
        }

        if (!succeeded)
        {
            player->energyAtBA = static_cast<std::uint16_t>(player->energyAtBA - energyCost);
            const auto halfMana = std::max<std::int32_t>(spell->manaAtF0 / 2, 0);
            subtractMana(*player, halfMana);

            runtime.append(kFailureCyan);
            runtime.append(formatText("You attempt to cast %s, but fail.\r", spell->name));
            runtime.prfPrompt(user);
            runtime.tell_user(user);
            runtime.append(kFailureCyan);
            runtime.append(formatText("%s attempted to cast %s, but failed.\r", player->name, spell->name));
            runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 10, 1, 1, 0xff);
            return 1;
        }

        player->energyAtBA = static_cast<std::uint16_t>(player->energyAtBA - energyCost);
        subtractMana(*player, std::max<std::int32_t>(spell->manaAtF0, 0));

        const auto level = spell->durationLevelCapAtA2 > 0 && player->level > spell->durationLevelCapAtA2
                               ? static_cast<std::int32_t>(spell->durationLevelCapAtA2)
                               : static_cast<std::int32_t>(player->level);
        const auto maximumIncrease =
            spell->levelsPerMaximumIncreaseAtF3 == 0
                ? 0
                : static_cast<std::int32_t>(spell->maximumIncreaseAtF2) * level / spell->levelsPerMaximumIncreaseAtF3;
        const auto minimumIncrease =
            spell->levelsPerMinimumIncreaseAtF7 == 0
                ? 0
                : static_cast<std::int32_t>(spell->minimumIncreaseAtF6) * level / spell->levelsPerMinimumIncreaseAtF7;

        const auto *item = runtime.get_item_data(itemNumber);
        auto minimum = static_cast<std::int32_t>(spell->minimumValueAtC0) + minimumIncrease;
        const auto maximum = static_cast<std::int32_t>(spell->maximumValueAtC2) + maximumIncrease;
        if (minimum > maximum)
        {
            minimum = maximum;
        }
        const auto rolledValue = runtime.genrdn(0, maximum - minimum + 1) + minimum;

        if (runtime.spellDiagnostics(user))
        {
            runtime.append(formatText("Min/Max %d/%d -- Spell Min/Max %d/%d  (%d)\r", minimum, maximum,
                                      spell->minimumValueAtC0, spell->maximumValueAtC2, rolledValue));
            runtime.tell_user(user);
        }

        for (int slot = 0; slot < 10; ++slot)
        {
            const auto ability = spell->abilityIds[slot];
            const auto value =
                spell->abilityValues[slot] != 0 ? static_cast<std::int32_t>(spell->abilityValues[slot]) : rolledValue;
            if (runtime.spellDiagnostics(user) && ability != 0 && ability <= 190)
            {
                // One prf("%s (%d)\r", abilityName, value).
                runtime.append(kErasePrompt);
                runtime.append(std::string(runtime.abilityName(ability)) + " (" + std::to_string(value) + ")\r");
                runtime.tell_user(user);
            }
            applyItemAbility(user, *player, *spell, item, ability, value, runtime);
        }
        return 1;
    }

} // namespace wccmmud

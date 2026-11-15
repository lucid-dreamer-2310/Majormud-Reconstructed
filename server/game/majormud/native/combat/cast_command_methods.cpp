#include "cast_command_methods.hpp"

#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr std::string_view kErasePrompt = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr std::string_view kRedPrompt = "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";

        void tell(CastCommandRuntime &runtime, int user, std::string_view message, std::string_view prefix = {})
        {
            if (!prefix.empty())
            {
                runtime.append(prefix);
            }
            runtime.append(message);
            runtime.tell_user(user);
        }

        void breakCombat(CastCommandRuntime &runtime, int user)
        {
            if (runtime.isInsideAutocombat(user))
            {
                runtime.displayAutocombatBroken(user, false);
            }
            runtime.killAutocombat(user, true);
        }

        std::string formatted(std::string_view beginning, const char *argument, std::string_view ending)
        {
            std::string value(beginning);
            if (argument)
            {
                value += argument;
            }
            value += ending;
            return value;
        }

    } // namespace

    std::uint32_t cmd_cast(PlayerRecord *player, std::uint32_t command, int argumentOffset,
                           CastCommandServices &services)
    {
        class Children final : public CastCommandChildren
        {
            public:
                explicit Children(CastCommandServices &services) : m_services(services)
                {
                }

                const SpellRecord *findSpellInSpellbook(int user, char *query, int *wordCount, bool allowFullName,
                                                        int *matchCount) override
                {
                    return find_spell_in_spellbook(user, query, wordCount, allowFullName, matchCount,
                                                   m_services.players, m_services.spells, m_services.text,
                                                   m_services.options, m_services.runtime);
                }

                bool userCanUseSpell(const PlayerRecord *player, const SpellRecord *spell) override
                {
                    return user_can_use_spell(player, spell, m_services.classes, m_services.spells,
                                              m_services.equipment, m_services.runtime);
                }

                bool isCombattingUser(int, int) override
                {
                    return false;
                }

            private:
                CastCommandServices &m_services;
        };

        Children children(services);
        return cmd_cast(player, command, argumentOffset, services, children);
    }

    std::uint32_t cmd_cast(PlayerRecord *player, std::uint32_t command, int argumentOffset,
                           CastCommandServices &services, CastCommandChildren &children)
    {
        auto &r = services.runtime;
        const int user = r.currentUser();
        if (!player)
        {
            return 0;
        }
        if ((player->flagsAt7C8 & 0x0080u) != 0)
        {
            tell(r, user, "You are too afraid!\r");
            return 1;
        }

        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0440u);
        player->flagsAt7C8 &= static_cast<std::uint16_t>(~0x0100u);
        const auto *profession = services.classes.get_class_data(player->classId);
        if (!profession)
        {
            return 0;
        }

        if (command == 0x1f)
        {
            if (profession->magicType == 5)
            {
                tell(r, user, "You may not cast... You are KAI!  You must invoke your powers.\r", kErasePrompt);
                return 1;
            }
            if (profession->magicType == 0)
            {
                tell(r, user, "You have no spells to cast!\r", kErasePrompt);
                return 1;
            }
            if (r.userHasAbility(0x4f, *player))
            {
                tell(r, user, "Your spell fails!\r", kRedPrompt);
                return 1;
            }
            if (r.argumentCount() == 1 && argumentOffset == 1)
            {
                breakCombat(r, user);
                if (!r.restartAutocombat(user, true))
                {
                    tell(r, user, "Syntax: CAST {spell} [{target}]\r", kRedPrompt);
                }
                return 1;
            }
        }
        else if (command == 0x6c)
        {
            if (profession->magicType != 5)
            {
                tell(r, user,
                     profession->magicType == 0
                         ? "You have no powers to invoke!\r"
                         : "You may not invoke... You are not KAI!  You must cast your spells.\r",
                     kErasePrompt);
                return 1;
            }
            if (r.userHasAbility(0x9f, *player))
            {
                tell(r, user, "Your power fails!\r", kRedPrompt);
                return 1;
            }
            if (r.argumentCount() < 2 && argumentOffset == 1)
            {
                tell(r, user, "Syntax: INVOKE {power} [{target}]\r", kRedPrompt);
                return 1;
            }
        }
        else
        {
            return 0;
        }

        player->flagsAt6F4 &= static_cast<std::uint16_t>(~0x0004u);
        player->movementBlockAt5F6 = 0;
        r.rstrin();
        int matchedWords = 0;
        int matchCount = 0;
        const auto *knownSpell = children.findSpellInSpellbook(user, r.argument(argumentOffset), &matchedWords,
                                                               argumentOffset != 0, &matchCount);
        if (r.diagnosticMode(user))
        {
            tell(r, user,
                 "find spell: " + std::to_string(matchCount) + "/" + std::to_string(matchedWords) + "/" +
                     std::to_string(knownSpell ? static_cast<int>(knownSpell->number) : -1) + "\r");
        }
        if (matchCount >= 2)
        {
            terminate_multiple_matches(0, services.options, r);
            return 1;
        }
        terminate_multiple_matches(1, services.options, r);
        if (!knownSpell)
        {
            tell(r, user, formatted("You do not know how to cast ", r.argument(argumentOffset), ".\r"), kRedPrompt);
            return 1;
        }

        auto *spell = r.allocGetSpellData(knownSpell->number);
        if (!children.userCanUseSpell(player, spell))
        {
            tell(r, user, "You may not cast this spell.\r");
            r.freeSpellData(spell);
            return 1;
        }

        r.parsin();
        if (r.argumentCount() == matchedWords + argumentOffset)
        {
            breakCombat(r, user);
            r.castNoTarget(spell, user, false);
            r.freeSpellData(spell);
            return 1;
        }

        r.rstrin();
        char *targetName = r.argument(matchedWords + argumentOffset);
        std::uint32_t targetType = 0;
        std::uint32_t auxiliary = 0;
        int ordinal = matchCount;
        auto target = r.findActionTarget(player->roomNumber, player->mapNumber, targetName, targetType, auxiliary,
                                         ordinal, get_spell_match_type(spell));
        if ((targetType & 0x20u) != 0)
        {
            terminate_multiple_matches(0, services.options, r);
            r.freeSpellData(spell);
            return 1;
        }
        terminate_multiple_matches(1, services.options, r);
        if (targetType == 0)
        {
            target = r.findActionTarget(player->roomNumber, player->mapNumber, targetName, targetType, auxiliary,
                                        ordinal, 0xf037);
            terminate_multiple_matches(1, services.options, r);
            targetType &= ~0x20u;
        }

        if (targetType == 0)
        {
            tell(r, user, formatted("You do not see ", targetName, " here!\r"), kRedPrompt);
        }
        else
        {
            // Every target type breaks combat; the player target asks is_combatting_user first.
            switch (targetType)
            {
            case 1:
            {
                // 00461724 asks is_combatting_user first; the answer only sets a flag
                // that is already one, so the cast argument below is always true.
                (void)children.isCombattingUser(user, static_cast<int>(target));
                breakCombat(r, user);
                auto *other = services.players.get_player(static_cast<int>(target));
                if (!other || other->movementBlockAt5F6 == 0 || (player->flagsAt6F4 & 0x2000u) != 0)
                {
                    r.castUserTarget(spell, user, static_cast<int>(target), false, true);
                }
                else
                {
                    tell(r, user, formatted("You do not see ", targetName, " here!\r"), kRedPrompt);
                }
                break;
            }
            case 2:
                breakCombat(r, user);
                r.castMonsterTarget(spell, user, target, false);
                break;
            case 8:
                breakCombat(r, user);
                r.castItemTarget(spell, user, target, false);
                break;
            case 4:
                breakCombat(r, user);
                tell(r, user, formatted("You are not carrying ", targetName, ".\r"), kRedPrompt);
                break;
            default:
                breakCombat(r, user);
                tell(r, user, "Why would you want to cast a spell on that?\r", kRedPrompt);
                break;
            }
        }
        r.freeSpellData(spell);
        return 1;
    }

} // namespace wccmmud

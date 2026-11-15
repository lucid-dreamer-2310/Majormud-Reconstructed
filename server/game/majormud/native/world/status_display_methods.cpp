#include "status_display_methods.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <string_view>

namespace wccmmud
{
    namespace
    {

        // The DLL's colour table at 00482de9: the status sheet labels are green, the values cyan.
        constexpr const char *clearReset = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                           "\x1b[[\x1b[0m| \b \b \b]";
        constexpr const char *green = "\x1b[[\x1b[32m| \b \b \b]";
        constexpr const char *cyan = "\x1b[[\x1b[36m| \b \b \b]";
        constexpr const char *cyanSpace = "\x1b[[\x1b[36m| \b \b \b] ";
        constexpr const char *statGreen = "\x1b[[\x1b[0;32m| \b \b \b \b]";
        constexpr const char *brightRed = "\x1b[[\x1b[1;31m| \b \b \b \b]";
        constexpr const char *brightRedStar = "\x1b[[\x1b[1;31m| \b \b \b \b]*";
        constexpr const char *brightRedStarCyan = "\x1b[[\x1b[1;31m| \b \b \b \b]*"
                                                  "\x1b[[\x1b[0;36m| \b \b \b \b]";
        constexpr const char *white = "\x1b[[\x1b[0;37;40m| \b \b \b \b \b]";

        template <typename... Args> void appendFormat(BufferedGameOutput &output, const char *format, Args... args)
        {
            std::array<char, 512> buffer{};
            std::snprintf(buffer.data(), buffer.size(), format, args...);
            output.append(buffer.data());
        }

        std::string bounded(const char *text, std::size_t capacity)
        {
            const auto *end = std::find(text, text + capacity, '\0');
            return std::string(text, end);
        }

        // One native spr("%s %s", first, last).
        std::string fullName(const PlayerRecord &player)
        {
            return bounded(player.characterName.first, sizeof player.characterName.first) + " " +
                   bounded(player.characterName.last, sizeof player.characterName.last);
        }

        std::string experienceText(const PlayerRecord &player)
        {
            std::array<char, 32> text{};
            if (player.experienceBillions == 0)
            {
                std::snprintf(text.data(), text.size(), "%lu", static_cast<unsigned long>(player.experienceRemainder));
            }
            else
            {
                std::snprintf(text.data(), text.size(), "%lu%09lu",
                              static_cast<unsigned long>(player.experienceBillions),
                              static_cast<unsigned long>(player.experienceRemainder));
            }
            return text.data();
        }

        const char *statPrefix(std::uint16_t effective, std::uint16_t base)
        {
            return effective == base ? cyanSpace : brightRedStar;
        }

        int word(std::uint16_t value)
        {
            return static_cast<std::int16_t>(value);
        }

    } // namespace

    // 00434448. Render the fixed status sheet and either diagnostic active-spell
    // rows or the ability-115 status text selected from WCCMSG2 records.
    void show_status(int playerUser, MessageCache &messages, RecordDatabase &database, StatusDisplayRuntime &runtime)
    {
        auto *player = runtime.get_player(playerUser);
        if (!player)
        {
            return;
        }
        const auto *profession = runtime.get_class_data(player->classId);
        if (!profession)
        {
            return;
        }
        if ((player->flagsAt7D4 & 0x2000u) == 0)
        {
            runtime.restructureExperience(*player);
        }

        runtime.append(clearReset);
        const auto name = fullName(*player);
        appendFormat(runtime, "%sName: %s%-29.29s    %sLives/CP:  %s%5d/%-5d\r", green, cyan, name.c_str(), green, cyan,
                     static_cast<int>(player->livesRemaining), word(player->characterPointsAt6E2));

        const auto experience = experienceText(*player);
        const char *race = runtime.raceName(player->raceId, database);
        appendFormat(runtime, "%sRace: %s%-11.11s %sExp: %s%-15.15s %sPerception:  %s%5d\r", green, cyan, race, green,
                     cyan, experience.c_str(), green, cyan, word(player->perception));

        const char *className = runtime.className(player->classId, database);
        appendFormat(runtime, "%sClass: %s%-10.10s %sLevel: %s%-5u         %sStealth:     %s%5d\r", green, cyan,
                     className, green, cyan, static_cast<unsigned>(player->level), green, cyan, word(player->stealth));

        std::int32_t damageResistance = 0;
        const auto armour = runtime.armourRating(*player, damageResistance);
        appendFormat(runtime, "%sHits: %s%5d/%-5d %sArmour Class: %s%3d/%-2d %sThievery:    %s%5d\r", green, cyan,
                     static_cast<int>(player->healthAtB0), word(player->maximumHitPoints), green, cyan, armour / 10,
                     damageResistance / 10, green, cyan, word(player->thievery));

        if (profession->magicType >= 1 && profession->magicType <= 4)
        {
            const char *manaPrefix = runtime.userHasAbility(69, *player) ? brightRedStarCyan : cyanSpace;
            appendFormat(runtime, "%sMana: %s%4d/%-5u %sSpellcasting: %s%-5d  %sTraps:       %s%5d\r", green,
                         manaPrefix, static_cast<int>(player->currentMana), static_cast<unsigned>(player->maximumMana),
                         green, cyan, word(player->spellCasting), green, cyan, word(player->traps));
        }
        else if (profession->magicType == 5)
        {
            const char *manaPrefix = runtime.userHasAbility(69, *player) ? brightRedStarCyan : cyanSpace;
            appendFormat(runtime, "%sKai:  %s%4d/%-5u                      %sTraps:       %s%5d\r", green, manaPrefix,
                         static_cast<int>(player->currentMana), static_cast<unsigned>(player->maximumMana), green, cyan,
                         word(player->traps));
        }
        else
        {
            appendFormat(runtime, "                                       %sTraps:       %s%5d\r", green, cyan,
                         word(player->traps));
        }

        appendFormat(runtime, "%s                                       Picklocks:   %s%5d\r", green, cyan,
                     word(player->picklocks));
        appendFormat(
            runtime, "%sStrength: %s%-5u  %sAgility:%s%-5u       %sTracking:    %s%5d\r", green,
            statPrefix(player->effectiveStrength, player->strength), static_cast<unsigned>(player->effectiveStrength),
            statGreen, statPrefix(player->effectiveAgility, player->agility),
            static_cast<unsigned>(player->effectiveAgility), statGreen, cyan, static_cast<int>(player->tracking));
        appendFormat(runtime, "%sIntellect:%s%-5u  %sHealth: %s%-5u       %sMartial Arts:%s%5d\r", green,
                     statPrefix(player->effectiveIntellect, player->intellect),
                     static_cast<unsigned>(player->effectiveIntellect), statGreen,
                     statPrefix(player->effectiveHealth, player->health),
                     static_cast<unsigned>(player->effectiveHealth), statGreen, cyan, word(player->martialArts));
        appendFormat(runtime, "%sWillpower:%s%-5u  %sCharm:  %s%-5u       %sMagicRes:    %s%5u\r", green,
                     statPrefix(player->effectiveWillpower, player->willpower),
                     static_cast<unsigned>(player->effectiveWillpower), statGreen,
                     statPrefix(player->effectiveCharm, player->charm), static_cast<unsigned>(player->effectiveCharm),
                     statGreen, cyan, static_cast<unsigned>(player->magicResistanceCopy));

        if (player->spellStateAtBE > 0)
        {
            // One native prf("%sYou are Poisoned!\r", brightRed).
            runtime.append(std::string(brightRed) + "You are Poisoned!\r");
        }
        runtime.append(white);
        if (player->groupRankAt6AC == 1)
        {
            runtime.append("You are in the front rank of your group.\r");
        }
        else if (player->groupRankAt6AC == 2)
        {
            runtime.append("You are in the back rank of your group.\r");
        }

        if (runtime.detailedSpellStatus(playerUser))
        {
            bool first = true;
            for (std::size_t slot = 0; slot < 10; ++slot)
            {
                if (player->activeSpells[slot] == 0)
                {
                    continue;
                }
                const auto *spell = runtime.get_spell_data(player->activeSpells[slot]);
                if (!spell)
                {
                    continue;
                }
                if (first)
                {
                    runtime.append("You have the following spell cast upon you:\r");
                    appendFormat(runtime, "  %s (%d,%d)", spell->name,
                                 static_cast<int>(player->activeSpellValues[slot]),
                                 static_cast<int>(player->activeSpellRounds[slot]));
                    first = false;
                }
                else
                {
                    appendFormat(runtime, ", %s (%d,%d)", spell->name,
                                 static_cast<int>(player->activeSpellValues[slot]),
                                 static_cast<int>(player->activeSpellRounds[slot]));
                }
            }
            if (!first)
            {
                runtime.append(".\r");
            }
            runtime.append("\r");
        }
        else
        {
            for (const auto spellId : player->activeSpells)
            {
                if (spellId == 0)
                {
                    continue;
                }
                const auto *spell = runtime.get_spell_data(spellId);
                if (!spell)
                {
                    continue;
                }
                const auto messageNumber = runtime.spellAbilityValue(115, *spell);
                if (messageNumber == 0)
                {
                    continue;
                }
                const auto *message = runtime.messageData(static_cast<std::uint32_t>(messageNumber), messages);
                if (!message)
                {
                    continue;
                }
                const auto line = message_line(*message, 3);
                if (!line.empty())
                {
                    // One native prf("%s\r", line).
                    runtime.append(std::string(line) + "\r");
                }
            }
        }
        runtime.tell_user(runtime.currentUser());
    }

} // namespace wccmmud

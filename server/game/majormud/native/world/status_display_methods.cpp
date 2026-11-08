#include "status_display_methods.hpp"

#include "support_methods.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <string_view>

namespace wccmmud
{
namespace
{

constexpr std::string_view clearReset = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                        "\x1b[[\x1b[0m| \b \b \b]";
constexpr std::string_view cyan = "\x1b[[\x1b[36m| \b \b \b]";
constexpr std::string_view cyanSpace = "\x1b[[\x1b[36m| \b \b \b] ";
constexpr std::string_view brightRed = "\x1b[[\x1b[1;31m| \b \b \b \b]";
constexpr std::string_view brightRedStar = "\x1b[[\x1b[1;31m| \b \b \b \b]*";
constexpr std::string_view white = "\x1b[[\x1b[0;37;40m| \b \b \b \b \b]";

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

std::string fullName(const PlayerRecord &player)
{
    const auto first = bounded(player.characterName.first, sizeof player.characterName.first);
    const auto last = bounded(player.characterName.last, sizeof player.characterName.last);
    return last.empty() ? first : first + " " + last;
}

std::string experienceText(const PlayerRecord &player)
{
    if (player.experienceBillions == 0)
    {
        return std::to_string(player.experienceRemainder);
    }
    std::array<char, 32> text{};
    std::snprintf(text.data(), text.size(), "%lu%09lu", static_cast<unsigned long>(player.experienceBillions),
                  static_cast<unsigned long>(player.experienceRemainder));
    return text.data();
}

std::string_view statPrefix(std::uint16_t effective, std::uint16_t base)
{
    return effective == base ? cyanSpace : brightRedStar;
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
        restructure_experience(player);
    }

    const auto name = fullName(*player);
    const std::string race = get_race_name(player->raceId, database);
    const std::string className = get_class_name(player->classId, database);
    const auto experience = experienceText(*player);

    runtime.append(clearReset);
    appendFormat(runtime, "%.*sName: %.*s%-29.29s    %.*sLives/CP:  %.*s%5d/%-5d\r", static_cast<int>(cyan.size()),
                 cyan.data(), static_cast<int>(cyan.size()), cyan.data(), name.c_str(), static_cast<int>(cyan.size()),
                 cyan.data(), static_cast<int>(cyan.size()), cyan.data(),
                 static_cast<int>(static_cast<std::int16_t>(player->livesRemaining)),
                 static_cast<int>(static_cast<std::int16_t>(player->characterPointsAt6E2)));
    appendFormat(runtime,
                 "%.*sRace: %.*s%-11.11s %.*sExp: %.*s%-15.15s "
                 "%.*sPerception:  %.*s%5d\r",
                 static_cast<int>(cyan.size()), cyan.data(), static_cast<int>(cyan.size()), cyan.data(), race.c_str(),
                 static_cast<int>(cyan.size()), cyan.data(), static_cast<int>(cyan.size()), cyan.data(),
                 experience.c_str(), static_cast<int>(cyan.size()), cyan.data(), static_cast<int>(cyan.size()),
                 cyan.data(), static_cast<int>(static_cast<std::int16_t>(player->perception)));
    appendFormat(runtime,
                 "%.*sClass: %.*s%-10.10s %.*sLevel: %.*s%-5u         "
                 "%.*sStealth:     %.*s%5d\r",
                 static_cast<int>(cyan.size()), cyan.data(), static_cast<int>(cyan.size()), cyan.data(),
                 className.c_str(), static_cast<int>(cyan.size()), cyan.data(), static_cast<int>(cyan.size()),
                 cyan.data(), static_cast<unsigned>(player->level), static_cast<int>(cyan.size()), cyan.data(),
                 static_cast<int>(cyan.size()), cyan.data(),
                 static_cast<int>(static_cast<std::int16_t>(player->stealth)));

    std::int32_t damageResistance = 0;
    const auto armour = get_armour_rating(player, damageResistance, runtime, runtime);
    appendFormat(runtime,
                 "%.*sHits: %.*s%5d/%-5d %.*sArmour Class: %.*s%3d/%-2d "
                 "%.*sThievery:    %.*s%5d\r",
                 static_cast<int>(cyan.size()), cyan.data(), static_cast<int>(cyan.size()), cyan.data(),
                 static_cast<int>(player->healthAtB0),
                 static_cast<int>(static_cast<std::int16_t>(player->maximumHitPoints)), static_cast<int>(cyan.size()),
                 cyan.data(), static_cast<int>(cyan.size()), cyan.data(), armour / 10, damageResistance / 10,
                 static_cast<int>(cyan.size()), cyan.data(), static_cast<int>(cyan.size()), cyan.data(),
                 static_cast<int>(static_cast<std::int16_t>(player->thievery)));

    const auto manaPrefix = user_has_ability(69, -1, player, runtime, runtime, runtime, runtime, runtime)
                                ? std::string(brightRedStar) + std::string(cyan)
                                : std::string(cyanSpace);
    if (profession->magicType >= 1 && profession->magicType <= 4)
    {
        appendFormat(runtime,
                     "%.*sMana: %s%4d/%-5u %.*sSpellcasting: %.*s%-5d  "
                     "%.*sTraps:       %.*s%5d\r",
                     static_cast<int>(cyan.size()), cyan.data(), manaPrefix.c_str(),
                     static_cast<int>(player->currentMana), static_cast<unsigned>(player->maximumMana),
                     static_cast<int>(cyan.size()), cyan.data(), static_cast<int>(cyan.size()), cyan.data(),
                     static_cast<int>(static_cast<std::int16_t>(player->spellCasting)), static_cast<int>(cyan.size()),
                     cyan.data(), static_cast<int>(cyan.size()), cyan.data(),
                     static_cast<int>(static_cast<std::int16_t>(player->traps)));
    }
    else if (profession->magicType == 5)
    {
        appendFormat(runtime,
                     "%.*sKai:  %s%4d/%-5u                     "
                     "%.*sTraps:       %.*s%5d\r",
                     static_cast<int>(cyan.size()), cyan.data(), manaPrefix.c_str(),
                     static_cast<int>(player->currentMana), static_cast<unsigned>(player->maximumMana),
                     static_cast<int>(cyan.size()), cyan.data(), static_cast<int>(cyan.size()), cyan.data(),
                     static_cast<int>(static_cast<std::int16_t>(player->traps)));
    }
    else
    {
        appendFormat(runtime, "                                       %.*sTraps:       %.*s%5d\r",
                     static_cast<int>(cyan.size()), cyan.data(), static_cast<int>(cyan.size()), cyan.data(),
                     static_cast<int>(static_cast<std::int16_t>(player->traps)));
    }

    appendFormat(runtime, "%.*s                                      Picklocks:   %.*s%5d\r",
                 static_cast<int>(cyan.size()), cyan.data(), static_cast<int>(cyan.size()), cyan.data(),
                 static_cast<int>(static_cast<std::int16_t>(player->picklocks)));
    appendFormat(runtime,
                 "%.*sStrength: %.*s%-5u  %.*sAgility:%.*s%-5u       "
                 "%.*sTracking:    %.*s%5d\r",
                 static_cast<int>(cyan.size()), cyan.data(),
                 static_cast<int>(statPrefix(player->effectiveStrength, player->strength).size()),
                 statPrefix(player->effectiveStrength, player->strength).data(),
                 static_cast<unsigned>(player->effectiveStrength), static_cast<int>(cyan.size()), cyan.data(),
                 static_cast<int>(statPrefix(player->effectiveAgility, player->agility).size()),
                 statPrefix(player->effectiveAgility, player->agility).data(),
                 static_cast<unsigned>(player->effectiveAgility), static_cast<int>(cyan.size()), cyan.data(),
                 static_cast<int>(cyan.size()), cyan.data(), static_cast<int>(player->tracking));
    appendFormat(runtime,
                 "%.*sIntellect:%.*s%-5u  %.*sHealth: %.*s%-5u       "
                 "%.*sMartial Arts:%.*s%5d\r",
                 static_cast<int>(cyan.size()), cyan.data(),
                 static_cast<int>(statPrefix(player->effectiveIntellect, player->intellect).size()),
                 statPrefix(player->effectiveIntellect, player->intellect).data(),
                 static_cast<unsigned>(player->effectiveIntellect), static_cast<int>(cyan.size()), cyan.data(),
                 static_cast<int>(statPrefix(player->effectiveHealth, player->health).size()),
                 statPrefix(player->effectiveHealth, player->health).data(),
                 static_cast<unsigned>(player->effectiveHealth), static_cast<int>(cyan.size()), cyan.data(),
                 static_cast<int>(cyan.size()), cyan.data(),
                 static_cast<int>(static_cast<std::int16_t>(player->martialArts)));
    appendFormat(runtime,
                 "%.*sWillpower:%.*s%-5u  %.*sCharm:  %.*s%-5u       "
                 "%.*sMagicRes:    %.*s%5u\r",
                 static_cast<int>(cyan.size()), cyan.data(),
                 static_cast<int>(statPrefix(player->effectiveWillpower, player->willpower).size()),
                 statPrefix(player->effectiveWillpower, player->willpower).data(),
                 static_cast<unsigned>(player->effectiveWillpower), static_cast<int>(cyan.size()), cyan.data(),
                 static_cast<int>(statPrefix(player->effectiveCharm, player->charm).size()),
                 statPrefix(player->effectiveCharm, player->charm).data(),
                 static_cast<unsigned>(player->effectiveCharm), static_cast<int>(cyan.size()), cyan.data(),
                 static_cast<int>(cyan.size()), cyan.data(), static_cast<unsigned>(player->magicResistanceCopy));

    if (player->spellStateAtBE > 0)
    {
        runtime.append(brightRed);
        runtime.append("You are Poisoned!\r");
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
                appendFormat(runtime, "  %s (%d,%d)", spell->name, static_cast<int>(player->activeSpellValues[slot]),
                             static_cast<int>(player->activeSpellRounds[slot]));
                first = false;
            }
            else
            {
                appendFormat(runtime, ", %s (%d,%d)", spell->name, static_cast<int>(player->activeSpellValues[slot]),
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
            const auto messageNumber = get_spell_ability_value(115, 0, spell, runtime);
            if (messageNumber == 0)
            {
                continue;
            }
            const auto *message = messages.get_message_data(static_cast<std::uint32_t>(messageNumber));
            if (!message)
            {
                continue;
            }
            const auto line = message_line(*message, 3);
            if (!line.empty())
            {
                runtime.append(line);
                runtime.append("\r");
            }
        }
    }
    runtime.tell_user(runtime.currentUser());
}

} // namespace wccmmud

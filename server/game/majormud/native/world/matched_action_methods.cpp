#include "matched_action_methods.hpp"

#include "player_methods.hpp"

#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace wccmmud
{
namespace
{

const char *nextArgument(const char *text, ActionPrimitives &primitives)
{
    if (!text)
    {
        return nullptr;
    }
    return primitives.skpwht(primitives.skpwrd(text));
}

void stopActionChain(char *&next)
{
    if (next)
    {
        next[-1] = ':';
    }
    next = nullptr;
}

std::int16_t signedWord(std::uint16_t bits)
{
    if (bits < 0x8000u)
    {
        return static_cast<std::int16_t>(bits);
    }
    return static_cast<std::int16_t>(static_cast<std::int32_t>(bits) - 0x10000);
}

void displayOptionalMessage(const char *argument, int user, const PlayerRecord &player, MatchedActionServices services,
                            MatchedActionRuntime &runtime)
{
    if (!argument)
    {
        return;
    }
    display_action_message(static_cast<std::uint32_t>(runtime.atol(argument)), user, &player, services.messages,
                           runtime);
}

bool playerHasItem(const PlayerRecord &player, std::uint32_t item)
{
    for (const auto number : player.inventoryItems)
    {
        if (number == item)
        {
            return true;
        }
    }
    // The DLL scans all 50 key slots, independent of maximumKeysAt330.
    for (const auto number : player.keyItems)
    {
        if (number == item)
        {
            return true;
        }
    }
    return false;
}

bool roomHasItem(const RoomRecord *room, std::uint32_t item)
{
    if (!room)
    {
        return false;
    }
    // Zero is deliberately compared. A room with an empty slot therefore
    // satisfies roomitem 0, matching the native loops.
    for (const auto number : room->visibleItemIdsAt470)
    {
        if (number == item)
        {
            return true;
        }
    }
    for (const auto number : room->hiddenItemIdsAt4D8)
    {
        if (number == item)
        {
            return true;
        }
    }
    return false;
}

void restoreTakenItems(int user, const std::array<std::uint32_t, 100> &removed, const MatchedActionSettings &settings,
                       MatchedActionRuntime &runtime)
{
    if (!settings.kidGloves)
    {
        return;
    }
    for (const auto item : removed)
    {
        if (item != 0)
        {
            (void)runtime.addInventoryItem(user, item, 0);
        }
    }
}

bool userHasAbility(std::uint32_t ability, int user, MatchedActionRuntime &runtime)
{
    return user_has_ability(ability, user, nullptr, runtime, runtime, runtime, runtime, runtime);
}

std::int32_t userAbilityValue(std::uint32_t ability, int user, MatchedActionRuntime &runtime)
{
    return get_user_ability_value(ability, user, nullptr, 0, nullptr, runtime, runtime, runtime, runtime, runtime);
}

} // namespace

// 00470209. The order of the sameto checks is data-visible: abbreviations can
// match more than one verb, so this is intentionally one ordered chain.
std::uint8_t perform_matched_action(int user, char *commands, const MatchedActionSettings &settings,
                                    MatchedActionServices services, MatchedActionRuntime &runtime)
{
    auto *player = runtime.get_player(user);
    std::uint32_t result = 0;
    if (!player)
    {
        return 0;
    }

    std::array<std::uint32_t, 100> removedItems{};
    char *next = commands;
    while (next && *next != '\0')
    {
        char *command = next;
        next = std::strchr(next, ':');
        if (next)
        {
            *next = '\0';
            ++next;
        }

        const auto is = [&](const char *verb) { return runtime.sameto(verb, command) != 0; };

        if (is("price"))
        {
            result = action_deduct_copper(user, player, command, next, runtime, runtime, services.messages, runtime,
                                          services.currencyNames, settings.currencyRates);
            if (result == 2)
            {
                restoreTakenItems(user, removedItems, settings, runtime);
            }
        }
        else if (is("cast"))
        {
            result = 1;
            if (const auto *spellText = nextArgument(command, runtime))
            {
                const auto spellId = static_cast<std::uint32_t>(runtime.atol(spellText));
                auto *spell = runtime.allocateSpellData(spellId);
                if (spell)
                {
                    if (!runtime.castNoTargetFromAction(spell, user, true))
                    {
                        stopActionChain(next);
                        result = 2;
                    }
                    runtime.releaseSpellData(spell);
                }
            }
        }
        else if (is("giveability"))
        {
            result = 1;
            const auto *abilityText = nextArgument(command, runtime);
            const auto *valueText = nextArgument(abilityText, runtime);
            if (abilityText && valueText)
            {
                const auto ability = runtime.atol(abilityText);
                const auto value = runtime.atol(valueText);
                bool found = false;
                for (std::size_t slot = 0; slot < 30; ++slot)
                {
                    if (player->abilityIds[slot] != ability)
                    {
                        continue;
                    }
                    found = true;
                    if (ability != 160 && value > player->abilityValues[slot])
                    {
                        player->abilityValues[slot] = static_cast<std::int16_t>(value);
                    }
                }
                for (std::size_t slot = 0; !found && slot < 30; ++slot)
                {
                    if (player->abilityIds[slot] != 0)
                    {
                        continue;
                    }
                    found = true;
                    player->abilityIds[slot] = static_cast<std::int16_t>(ability);
                    player->abilityValues[slot] = static_cast<std::int16_t>(value);
                    if (ability == 160)
                    {
                        (void)add_spell_to_spellbook(user, static_cast<std::uint32_t>(value), runtime);
                    }
                }
                if (!found)
                {
                    stopActionChain(next);
                    result = 2;
                }
            }
        }
        else if (is("addability"))
        {
            result = 1;
            const auto *abilityText = nextArgument(command, runtime);
            const auto *valueText = nextArgument(abilityText, runtime);
            if (abilityText && valueText &&
                !add_player_ability_value(player, static_cast<std::int16_t>(runtime.atol(abilityText)),
                                          static_cast<std::int16_t>(runtime.atol(valueText))))
            {
                stopActionChain(next);
                result = 2;
            }
        }
        else if (is("teleport"))
        {
            result = action_teleport(user, *player, command, next, runtime, runtime);
        }
        else if (is("removeability"))
        {
            result = 1;
            if (const auto *abilityText = nextArgument(command, runtime))
            {
                const auto ability = runtime.atol(abilityText);
                bool found = false;
                for (std::size_t slot = 0; slot < 30; ++slot)
                {
                    if (player->abilityIds[slot] != ability)
                    {
                        continue;
                    }
                    found = true;
                    if (ability == 160)
                    {
                        purge_spell_from_spellbook(*player, static_cast<std::uint32_t>(static_cast<std::int32_t>(
                                                                player->abilityValues[slot])));
                    }
                    player->abilityIds[slot] = 0;
                    player->abilityValues[slot] = 0;
                }
                if (!found)
                {
                    stopActionChain(next);
                    result = 2;
                }
            }
        }
        else if (is("nomonsters"))
        {
            result = 1;
            const auto *room = runtime.get_room_data(player->roomNumber, player->mapNumber);
            // TODO: fix (native behavior): the scan loop is guarded by the
            // pointer to the following ':' command. A final nomonsters verb
            // therefore succeeds without inspecting the room.
            if (room && next)
            {
                for (const auto monster : room->monsterIds)
                {
                    if (monster == 0)
                    {
                        continue;
                    }
                    displayOptionalMessage(nextArgument(command, runtime), user, *player, services, runtime);
                    stopActionChain(next);
                    result = 2;
                    break;
                }
            }
        }
        else if (is("monsters"))
        {
            result = 1;
            const auto *room = runtime.get_room_data(player->roomNumber, player->mapNumber);
            if (room)
            {
                bool found = false;
                for (const auto monster : room->monsterIds)
                {
                    if (monster != 0)
                    {
                        found = true;
                    }
                }
                if (!found)
                {
                    displayOptionalMessage(nextArgument(command, runtime), user, *player, services, runtime);
                    stopActionChain(next);
                    result = 2;
                }
            }
        }
        else if (is("needmonster"))
        {
            result = action_check_monster_template(user, *player, command, next, runtime, runtime, runtime,
                                                   services.messages, runtime);
        }
        else if (is("summon"))
        {
            result = 1;
            if (const auto *monsterText = nextArgument(command, runtime))
            {
                const auto monster = static_cast<std::uint32_t>(runtime.atol(monsterText));
                if (runtime.summonActionMonster(player->roomNumber, player->mapNumber, monster) == 0)
                {
                    stopActionChain(next);
                    result = 2;
                }
            }
        }
        else if (is("message"))
        {
            result = 1;
            displayOptionalMessage(nextArgument(command, runtime), user, *player, services, runtime);
        }
        else if (is("takeitem"))
        {
            result = 1;
            if (const auto *itemText = nextArgument(command, runtime))
            {
                const auto item = static_cast<std::uint32_t>(runtime.atol(itemText));
                std::int32_t ignoredUses = 0;
                if (!runtime.removeInventoryItem(user, item, ignoredUses))
                {
                    const auto *messageText = nextArgument(itemText, runtime);
                    restoreTakenItems(user, removedItems, settings, runtime);
                    displayOptionalMessage(messageText, user, *player, services, runtime);
                    stopActionChain(next);
                    result = 2;
                }
                else
                {
                    std::size_t slot = 0;
                    while (slot < removedItems.size() && removedItems[slot] != 0)
                    {
                        ++slot;
                    }
                    if (slot < removedItems.size())
                    {
                        removedItems[slot] = item;
                    }
                    else
                    {
                        // TODO: fix (native behavior): the 101st successful
                        // takeitem writes one dword past the array, aliasing
                        // the result local. Model the observed corruption
                        // explicitly instead of issuing an actual OOB write.
                        result = item;
                    }
                }
            }
        }
        else if (is("addexp"))
        {
            result = 1;
            if (const auto *amountText = nextArgument(command, runtime))
            {
                runtime.addQuestExperience(user, static_cast<std::uint32_t>(runtime.atol(amountText)), false);
            }
        }
        else if (is("giveitem"))
        {
            result = 1;
            if (const auto *itemText = nextArgument(command, runtime))
            {
                const auto item = static_cast<std::uint32_t>(runtime.atol(itemText));
                if (!runtime.addInventoryItem(user, item, -2))
                {
                    runtime.clrprf();
                    const auto *record = runtime.get_item_data(item);
                    if (record)
                    {
                        (void)runtime.addRoomItem(player->roomNumber, player->mapNumber, item, false,
                                                  record->defaultUsesAt31E);
                    }
                    stopActionChain(next);
                }
            }
        }
        else if (is("hideitem"))
        {
            result = 1;
            if (const auto *itemText = nextArgument(command, runtime))
            {
                const auto item = static_cast<std::uint32_t>(runtime.atol(itemText));
                const auto *record = runtime.get_item_data(item);
                if (record)
                {
                    (void)runtime.addRoomItem(player->roomNumber, player->mapNumber, item, true,
                                              record->defaultUsesAt31E);
                }
                stopActionChain(next);
            }
        }
        else if (is("checkability"))
        {
            result = 1;
            const auto *abilityText = nextArgument(command, runtime);
            if (abilityText)
            {
                const auto ability = static_cast<std::uint32_t>(runtime.atol(abilityText));
                if (!userHasAbility(ability, user, runtime))
                {
                    stopActionChain(next);
                    result = 2;
                }
                else if (const auto *valueText = nextArgument(abilityText, runtime))
                {
                    if (userAbilityValue(ability, user, runtime) < runtime.atol(valueText))
                    {
                        stopActionChain(next);
                        result = 2;
                    }
                }
            }
        }
        else if (is("class"))
        {
            result = 1;
            if (const auto *classText = nextArgument(command, runtime))
            {
                if (player->classId != runtime.atol(classText))
                {
                    stopActionChain(next);
                    result = 2;
                }
            }
        }
        else if (is("race"))
        {
            result = 1;
            if (const auto *raceText = nextArgument(command, runtime))
            {
                if (player->raceId != runtime.atol(raceText))
                {
                    stopActionChain(next);
                    result = 2;
                }
            }
        }
        else if (is("goodaligned"))
        {
            result = 1;
            if (const auto *scoreText = nextArgument(command, runtime))
            {
                if (player->legalScore > runtime.atol(scoreText))
                {
                    displayOptionalMessage(nextArgument(scoreText, runtime), user, *player, services, runtime);
                    stopActionChain(next);
                    result = 2;
                }
            }
        }
        else if (is("evilaligned"))
        {
            result = 1;
            if (const auto *scoreText = nextArgument(command, runtime))
            {
                if (player->legalScore < runtime.atol(scoreText))
                {
                    displayOptionalMessage(nextArgument(scoreText, runtime), user, *player, services, runtime);
                    stopActionChain(next);
                    result = 2;
                }
            }
        }
        else if (is("minlevel"))
        {
            result = 1;
            if (const auto *levelText = nextArgument(command, runtime))
            {
                if (player->level < runtime.atol(levelText))
                {
                    displayOptionalMessage(nextArgument(levelText, runtime), user, *player, services, runtime);
                    stopActionChain(next);
                    result = 2;
                }
            }
        }
        else if (is("maxlevel"))
        {
            result = 1;
            if (const auto *levelText = nextArgument(command, runtime))
            {
                if (player->level > runtime.atol(levelText))
                {
                    displayOptionalMessage(nextArgument(levelText, runtime), user, *player, services, runtime);
                    stopActionChain(next);
                    result = 2;
                }
            }
        }
        else if (is("checkitem"))
        {
            result = 1;
            if (const auto *itemText = nextArgument(command, runtime))
            {
                const auto item = static_cast<std::uint32_t>(runtime.atol(itemText));
                if (!playerHasItem(*player, item))
                {
                    displayOptionalMessage(nextArgument(itemText, runtime), user, *player, services, runtime);
                    stopActionChain(next);
                    result = 2;
                }
            }
        }
        else if (is("failitem"))
        {
            result = 1;
            if (const auto *itemText = nextArgument(command, runtime))
            {
                const auto item = static_cast<std::uint32_t>(runtime.atol(itemText));
                if (playerHasItem(*player, item))
                {
                    displayOptionalMessage(nextArgument(itemText, runtime), user, *player, services, runtime);
                    stopActionChain(next);
                    result = 2;
                }
            }
        }
        else if (is("text"))
        {
            result = 1;
            if (const auto *blockText = nextArgument(command, runtime))
            {
                (void)runtime.displayLongText(static_cast<std::uint32_t>(runtime.atol(blockText)), nullptr);
            }
        }
        else if (is("roomtext"))
        {
            result = 1;
            if (const auto *blockText = nextArgument(command, runtime))
            {
                (void)runtime.displayLongTextToRoom(player->roomNumber, player->mapNumber,
                                                    static_cast<std::uint32_t>(runtime.atol(blockText)), nullptr);
            }
        }
        else if (is("roomitem"))
        {
            result = 1;
            if (const auto *itemText = nextArgument(command, runtime))
            {
                const auto item = static_cast<std::uint32_t>(runtime.atol(itemText));
                const auto *room = runtime.get_room_data(player->roomNumber, player->mapNumber);
                if (!roomHasItem(room, item))
                {
                    displayOptionalMessage(nextArgument(itemText, runtime), user, *player, services, runtime);
                    stopActionChain(next);
                    result = 2;
                }
            }
        }
        else if (is("failroomitem"))
        {
            result = 1;
            if (const auto *itemText = nextArgument(command, runtime))
            {
                const auto item = static_cast<std::uint32_t>(runtime.atol(itemText));
                const auto *room = runtime.get_room_data(player->roomNumber, player->mapNumber);
                if (roomHasItem(room, item))
                {
                    displayOptionalMessage(nextArgument(itemText, runtime), user, *player, services, runtime);
                    stopActionChain(next);
                    result = 2;
                }
            }
        }
        else if (is("clearitem"))
        {
            result = 1;
            if (const auto *itemText = nextArgument(command, runtime))
            {
                const auto item = static_cast<std::uint32_t>(runtime.atol(itemText));
                if (!runtime.removeRoomItemSlots(player->roomNumber, player->mapNumber, item))
                {
                    displayOptionalMessage(nextArgument(itemText, runtime), user, *player, services, runtime);
                    stopActionChain(next);
                    result = 2;
                }
            }
        }
        else if (is("addevil"))
        {
            result = 1;
            if (const auto *amountText = nextArgument(command, runtime))
            {
                const auto sum = static_cast<std::uint16_t>(static_cast<std::uint16_t>(player->legalScore) +
                                                            static_cast<std::uint16_t>(runtime.atol(amountText)));
                player->legalScore = signedWord(sum);
            }
        }
        else if (is("testability"))
        {
            result = 1;
            const auto *abilityText = nextArgument(command, runtime);
            const auto *valueText = nextArgument(abilityText, runtime);
            if (abilityText && valueText)
            {
                const auto ability = static_cast<std::uint32_t>(runtime.atol(abilityText));
                const auto threshold = runtime.atol(valueText);
                bool failed = false;
                if (!userHasAbility(ability, user, runtime))
                {
                    failed = threshold >= 0;
                }
                else
                {
                    // Native comparison is threshold < actual value.
                    failed = threshold < userAbilityValue(ability, user, runtime);
                }
                if (failed)
                {
                    stopActionChain(next);
                    result = 2;
                }
            }
        }
        else if (is("failability"))
        {
            result = 1;
            const auto *abilityText = nextArgument(command, runtime);
            const auto *messageText = nextArgument(abilityText, runtime);
            if (abilityText && messageText)
            {
                const auto ability = static_cast<std::uint32_t>(runtime.atol(abilityText));
                if (userHasAbility(ability, user, runtime))
                {
                    displayOptionalMessage(messageText, user, *player, services, runtime);
                    stopActionChain(next);
                    result = 2;
                }
            }
        }
        else if (is("remoteaction"))
        {
            result = 1;
            const auto *roomText = nextArgument(command, runtime);
            const auto *messageText = nextArgument(roomText, runtime);
            const auto *actionText = nextArgument(messageText, runtime);
            const auto *exitText = nextArgument(actionText, runtime);
            if (roomText && messageText && actionText && exitText)
            {
                const auto exit = runtime.atol(exitText);
                if (exit >= 0 && exit <= 10)
                {
                    auto *room =
                        runtime.get_room_data(static_cast<std::uint32_t>(runtime.atol(roomText)), player->mapNumber);
                    if (room)
                    {
                        // TODO: fix (native behavior): exit 10 is accepted even
                        // though RoomRecord has ten exits indexed 0 through 9.
                        runtime.performRemoteExitAction(room, static_cast<std::uint32_t>(runtime.atol(messageText)),
                                                        runtime.atol(actionText), exit);
                    }
                }
            }
        }
        else if (is("random"))
        {
            result = 1;
            if (const auto *blockText = nextArgument(command, runtime))
            {
                result = perform_random_text_block(user, static_cast<std::uint32_t>(runtime.atol(blockText)),
                                                   services.textBlocks, runtime, runtime, runtime, runtime);
                if (result == 2)
                {
                    stopActionChain(next);
                }
            }
        }
        else if (is("adddelay"))
        {
            result = 1;
            if (const auto *amountText = nextArgument(command, runtime))
            {
                player->delay =
                    static_cast<std::uint8_t>(player->delay + static_cast<std::uint8_t>(runtime.atol(amountText)));
            }
        }
        else if (is("testskill"))
        {
            result = action_testskill(user, *player, command, next, 0, runtime, services.textBlocks, runtime,
                                      services.messages, runtime, runtime);
        }
        else if (is("checkskill"))
        {
            result = action_testskill(user, *player, command, next, 1, runtime, services.textBlocks, runtime,
                                      services.messages, runtime, runtime);
        }
        else if (is("givecoins"))
        {
            result = 1;
            if (const auto *amountText = nextArgument(command, runtime))
            {
                const auto amount = static_cast<std::uint32_t>(runtime.atol(amountText));
                const auto *denomination = nextArgument(amountText, runtime);
                char initial = '\0';
                if (denomination)
                {
                    initial = static_cast<char>(std::toupper(static_cast<unsigned char>(*denomination)));
                }
                switch (initial)
                {
                case 'R':
                    player->runic += amount;
                    break;
                case 'P':
                    player->platinum += amount;
                    break;
                case 'G':
                    player->gold += amount;
                    break;
                case 'S':
                    player->silver += amount;
                    break;
                default:
                    player->copper += amount;
                    break;
                }
            }
        }
        else if (is("test_tournament"))
        {
            result = settings.gameMode == 2 ? 1u : 2u;
            if (result == 2)
            {
                stopActionChain(next);
            }
        }
        else if (is("checkspell"))
        {
            result = action_checkspell(user, *player, command, next, runtime, services.textBlocks, runtime);
        }
        else if (is("flag"))
        {
            result = action_player_flag(user, *player, command, next, runtime, services.messages, runtime);
        }
        else if (is("learnspell"))
        {
            result = action_learnspell(user, *player, command, next, runtime, runtime, runtime, runtime,
                                       services.equipmentUse, runtime);
        }

        if (next)
        {
            next[-1] = ':';
        }
        if (!next || *next == '\0')
        {
            break;
        }
    }
    return static_cast<std::uint8_t>(result);
}

} // namespace wccmmud

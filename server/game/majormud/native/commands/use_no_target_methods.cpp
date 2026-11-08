#include "use_no_target_methods.hpp"

#include <array>
#include <cstring>
#include <string>

namespace wccmmud
{
namespace
{

constexpr std::array<std::size_t, 10> kOppositeDirection{1, 0, 3, 2, 7, 6, 5, 4, 9, 8};

std::int16_t add16(std::int16_t left, std::int16_t right)
{
    return static_cast<std::int16_t>(static_cast<std::uint16_t>(left) + static_cast<std::uint16_t>(right));
}

std::int32_t relockDelay(std::uint32_t value)
{
    const auto signedValue = static_cast<std::int32_t>(value);
    return signedValue < 2 ? 1 : signedValue;
}

void scheduleRelock(const RoomRecord &room, std::size_t direction, std::uint32_t delay, ExitUpdateQueue &updates,
                    UseNoTargetRuntime &runtime)
{
    add_exit_to_list(room.roomNumber, room.mapNumber, static_cast<std::uint32_t>(direction), relockDelay(delay),
                     updates, runtime);
}

void mirrorLegacyUnlock(RoomRecord &room, std::size_t direction, ExitUpdateQueue &updates, UseNoTargetRuntime &runtime)
{
    room.exitStates[direction] = 1;
    scheduleRelock(room, direction, room.exitMessages[direction], updates, runtime);

    const auto destination = room.exitRooms[direction];
    const auto map = room.mapNumber;
    const auto source = room.roomNumber;
    const auto reverse = kOppositeDirection[direction];
    auto *adjacent = runtime.get_room_data(destination, map);
    if (!adjacent || adjacent->exitRooms[reverse] != source || adjacent->exitTypes[reverse] != 2)
    {
        return;
    }

    adjacent->dirty = 1;
    adjacent->exitStates[reverse] = 1;
    scheduleRelock(*adjacent, reverse, adjacent->exitMessages[reverse], updates, runtime);
}

void mirrorModernUnlock(RoomRecord &room, std::size_t direction, ExitUpdateQueue &updates, UseNoTargetRuntime &runtime)
{
    room.exitParameters[direction] = 1;
    scheduleRelock(room, direction, room.exitVisibilityAt3B0[direction], updates, runtime);

    const auto destination = room.exitRooms[direction];
    const auto map = room.mapNumber;
    const auto source = room.roomNumber;
    const auto reverse = kOppositeDirection[direction];
    auto *adjacent = runtime.get_room_data(destination, map);
    if (!adjacent || adjacent->exitRooms[reverse] != source)
    {
        return;
    }
    const auto reverseType = adjacent->exitTypes[reverse];
    if (reverseType != 7 && reverseType != 11)
    {
        return;
    }

    adjacent->dirty = 1;
    adjacent->exitParameters[reverse] = 1;
    scheduleRelock(*adjacent, reverse, adjacent->exitVisibilityAt3B0[reverse], updates, runtime);
}

} // namespace

// 0044a630. Apply one item's no-target abilities, followed by the key/exit
// path for type-seven items. Ability 43 returns immediately after its cast.
bool use_no_target(const ItemRecord *sourceItem, int user, std::int32_t context, ExitUpdateQueue &updates,
                   MultipleOptions &options, UseNoTargetRuntime &runtime)
{
    auto *player = runtime.get_player(user);
    if (!sourceItem || !player)
    {
        return false;
    }

    bool used = false;
    bool stopAbilities = false;
    for (std::size_t slot = 0; slot < 20 && !stopAbilities; ++slot)
    {
        const auto ability = sourceItem->abilityIds[slot];
        const auto abilityValue = sourceItem->abilityValues[slot];
        switch (ability)
        {
        case 18:
            player->healthAtB0 = add16(player->healthAtB0, abilityValue);
            if (player->healthAtB0 > static_cast<std::int16_t>(player->maximumHitPoints))
            {
                player->healthAtB0 = static_cast<std::int16_t>(player->maximumHitPoints);
            }
            runtime.append("You receive " + std::to_string(abilityValue) + " hit points.\r");
            used = true;
            break;

        case 42:
        {
            const auto *spell =
                runtime.get_spell_data(static_cast<std::uint32_t>(static_cast<std::int32_t>(abilityValue)));
            if (!spell)
            {
                break;
            }

            std::array<char, 32> spellName{};
            std::strncpy(spellName.data(), spell->name, spellName.size() - 1);
            const auto spellNumber = spell->number;
            runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]");
            if (!runtime.userCanUseSpell(*player, *spell))
            {
                runtime.append("You don't know what to do with this!\r");
                break;
            }

            int matchedWords = 0;
            int matchCount = 0;
            const auto *known = find_spell_in_spellbook(user, spellName.data(), &matchedWords, true, &matchCount,
                                                        runtime, runtime, runtime, options, runtime);
            terminate_multiple_matches(1, options, runtime);
            if (known && known->number == spellNumber)
            {
                runtime.append("You realize that you already know this scroll!\r");
            }
            else if (add_spell_to_spellbook(user, static_cast<std::uint32_t>(static_cast<std::int32_t>(abilityValue)),
                                            runtime))
            {
                runtime.append("You read " + std::string(sourceItem->name) + " and learn the spell " +
                               spellName.data() + ".\r");
                used = true;
            }
            else
            {
                runtime.append("You don't know what to do with this!\r");
            }
            break;
        }

        case 43:
        {
            auto *spell = runtime.allocateSpell(abilityValue);
            if (!spell)
            {
                break;
            }
            if (spell->requiredMagicType != 0 && !runtime.userCanUseSpell(*player, *spell))
            {
                runtime.clrprf();
                runtime.freeSpell(spell);
                return false;
            }
            const bool cast = runtime.castNoTarget(*spell, user, true);
            runtime.freeSpell(spell);
            return cast;
        }

        case 54:
            player->lightAtCC = add16(player->lightAtCC, abilityValue);
            used = true;
            break;

        case 55:
            player->itemEffectValueAt6B8 = add16(player->itemEffectValueAt6B8, abilityValue);
            used = true;
            break;

        case 114:
            if (context != 11)
            {
                stopAbilities = true;
            }
            break;

        case 150:
            player->currentMana = add16(player->currentMana, abilityValue);
            if (player->currentMana < 0)
            {
                player->currentMana = 0;
            }
            if (static_cast<std::int32_t>(player->currentMana) > static_cast<std::uint32_t>(player->maximumMana))
            {
                player->currentMana = static_cast<std::int16_t>(player->maximumMana);
            }
            runtime.append("You receive " + std::to_string(abilityValue) + " mana.\r");
            used = true;
            break;

        default:
            break;
        }
    }

    if (sourceItem->typeAt2F4 == 7 && context >= 0 && context < 10)
    {
        const auto direction = static_cast<std::size_t>(context);
        auto *room = runtime.get_room_data(player->roomNumber, player->mapNumber);
        if (room && room->exitRooms[direction] != 0)
        {
            const auto type = room->exitTypes[direction];
            if (type == 2 && room->exitParameters[direction] == sourceItem->number)
            {
                used = true;
                room->dirty = 1;
                if (room->exitStates[direction] == 2)
                {
                    mirrorLegacyUnlock(*room, direction, updates, runtime);
                    runtime.append("You successfully unlocked the door.\r");
                }
                else
                {
                    runtime.append("The door was not locked.\r");
                }
            }
            else if ((type == 7 || type == 11) && room->exitMessages[direction] == sourceItem->number)
            {
                used = true;
                room->dirty = 1;
                const auto object = type == 7 ? "door" : "gate";
                if (room->exitParameters[direction] == 2)
                {
                    mirrorModernUnlock(*room, direction, updates, runtime);
                    runtime.append(std::string("You successfully unlocked the ") + object + ".\r");
                }
                else
                {
                    runtime.append(std::string("The ") + object + " was not locked.\r");
                }
            }
            else
            {
                runtime.append("The " + runtime.displayItemName(sourceItem->name) +
                               " doesn't seem to fit that lock.\r");
            }
        }
    }

    runtime.tell_user(user);
    return used;
}

} // namespace wccmmud

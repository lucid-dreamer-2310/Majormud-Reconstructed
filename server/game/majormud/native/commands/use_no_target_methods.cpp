#include "use_no_target_methods.hpp"

#include <array>
#include <cstddef>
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

        // The original indexes each exit array as `base + context * size` with no bound, so a context outside 0..9
        // reads and writes the room fields that follow (or precede) the array. Offsets outside the record read as zero
        // and are not written: the original would reach the neighbouring cache memory there.
        template <typename Field> std::int64_t exitOffset(std::size_t base, std::int32_t index)
        {
            const auto offset = static_cast<std::int64_t>(base) + static_cast<std::int64_t>(index) * sizeof(Field);
            const auto end = offset + static_cast<std::int64_t>(sizeof(Field));
            return offset >= 0 && end <= static_cast<std::int64_t>(sizeof(RoomRecord)) ? offset : -1;
        }

        template <typename Field> Field readExit(const RoomRecord &room, std::size_t base, std::int32_t index)
        {
            Field value{};
            const auto offset = exitOffset<Field>(base, index);
            if (offset >= 0)
            {
                std::memcpy(&value, reinterpret_cast<const unsigned char *>(&room) + offset, sizeof(Field));
            }
            return value;
        }

        template <typename Field> void writeExit(RoomRecord &room, std::size_t base, std::int32_t index, Field value)
        {
            const auto offset = exitOffset<Field>(base, index);
            if (offset >= 0)
            {
                std::memcpy(reinterpret_cast<unsigned char *>(&room) + offset, &value, sizeof(Field));
            }
        }

        std::uint32_t exitRoom(const RoomRecord &room, std::int32_t exit)
        {
            return readExit<std::uint32_t>(room, offsetof(RoomRecord, exitRooms), exit);
        }

        std::uint16_t exitType(const RoomRecord &room, std::int32_t exit)
        {
            return readExit<std::uint16_t>(room, offsetof(RoomRecord, exitTypes), exit);
        }

        std::uint32_t exitParameter(const RoomRecord &room, std::int32_t exit)
        {
            return readExit<std::uint32_t>(room, offsetof(RoomRecord, exitParameters), exit);
        }

        std::uint16_t exitState(const RoomRecord &room, std::int32_t exit)
        {
            return readExit<std::uint16_t>(room, offsetof(RoomRecord, exitStates), exit);
        }

        std::uint32_t exitDelay(const RoomRecord &room, std::int32_t exit)
        {
            return readExit<std::uint32_t>(room, offsetof(RoomRecord, exitVisibilityAt3B0), exit);
        }

        std::uint32_t exitMessage(const RoomRecord &room, std::int32_t exit)
        {
            return readExit<std::uint32_t>(room, offsetof(RoomRecord, exitMessages), exit);
        }

        void scheduleRelock(const RoomRecord &room, std::int32_t direction, std::uint32_t delay,
                            ExitUpdateQueue &updates, UseNoTargetRuntime &runtime)
        {
            add_exit_to_list(room.roomNumber, room.mapNumber, static_cast<std::uint32_t>(direction), relockDelay(delay),
                             updates, runtime);
        }

        // The room behind the exit. For a context outside 0..9 the original takes the reverse index from the
        // direction-name pointers that follow its opposite-direction table and reads far outside the loaded room; the
        // C++ stops after the lookup.
        RoomRecord *mirrorRoom(const RoomRecord &room, std::int32_t direction, std::size_t &reverse,
                               UseNoTargetRuntime &runtime)
        {
            auto *adjacent = runtime.get_room_data(exitRoom(room, direction), room.mapNumber);
            if (!adjacent || direction < 0 || direction >= 10)
            {
                return nullptr;
            }
            reverse = kOppositeDirection[static_cast<std::size_t>(direction)];
            return adjacent->exitRooms[reverse] == room.roomNumber ? adjacent : nullptr;
        }

        void mirrorLegacyUnlock(RoomRecord &room, std::int32_t direction, ExitUpdateQueue &updates,
                                UseNoTargetRuntime &runtime)
        {
            writeExit<std::uint16_t>(room, offsetof(RoomRecord, exitStates), direction, 1);
            scheduleRelock(room, direction, exitMessage(room, direction), updates, runtime);

            std::size_t reverse = 0;
            auto *adjacent = mirrorRoom(room, direction, reverse, runtime);
            if (!adjacent || adjacent->exitTypes[reverse] != 2)
            {
                return;
            }

            adjacent->dirty = 1;
            adjacent->exitStates[reverse] = 1;
            scheduleRelock(*adjacent, static_cast<std::int32_t>(reverse), adjacent->exitMessages[reverse], updates,
                           runtime);
        }

        void mirrorModernUnlock(RoomRecord &room, std::int32_t direction, ExitUpdateQueue &updates,
                                UseNoTargetRuntime &runtime)
        {
            writeExit<std::uint32_t>(room, offsetof(RoomRecord, exitParameters), direction, 1);
            scheduleRelock(room, direction, exitDelay(room, direction), updates, runtime);

            std::size_t reverse = 0;
            auto *adjacent = mirrorRoom(room, direction, reverse, runtime);
            if (!adjacent)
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
            scheduleRelock(*adjacent, static_cast<std::int32_t>(reverse), adjacent->exitVisibilityAt3B0[reverse],
                           updates, runtime);
        }

    } // namespace

    const SpellRecord *UseNoTargetRuntime::findKnownSpell(int user, char *spellName, int *matchedWords, int *matchCount,
                                                          MultipleOptions &options)
    {
        return find_spell_in_spellbook(user, spellName, matchedWords, true, matchCount, *this, *this, *this, options,
                                       *this);
    }

    void UseNoTargetRuntime::terminateMultipleMatches(MultipleOptions &options)
    {
        terminate_multiple_matches(1, options, *this);
    }

    bool UseNoTargetRuntime::addSpellToSpellbook(int user, std::uint32_t spellNumber)
    {
        return add_spell_to_spellbook(user, spellNumber, *this);
    }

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
                const auto *known = runtime.findKnownSpell(user, spellName.data(), &matchedWords, &matchCount, options);
                runtime.terminateMultipleMatches(options);
                if (known && known->number == spellNumber)
                {
                    runtime.append("You realize that you already know this scroll!\r");
                }
                else if (runtime.addSpellToSpellbook(
                             user, static_cast<std::uint32_t>(static_cast<std::int32_t>(abilityValue))))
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

        // The original does not bound the context here: see exitOffset.
        if (sourceItem->typeAt2F4 == 7)
        {
            const auto direction = context;
            auto *room = runtime.get_room_data(player->roomNumber, player->mapNumber);
            if (room && exitRoom(*room, direction) != 0)
            {
                const auto type = exitType(*room, direction);
                if (type == 2 && exitParameter(*room, direction) == sourceItem->number)
                {
                    used = true;
                    room->dirty = 1;
                    if (exitState(*room, direction) == 2)
                    {
                        mirrorLegacyUnlock(*room, direction, updates, runtime);
                        runtime.append("You successfully unlocked the door.\r");
                    }
                    else
                    {
                        runtime.append("The door was not locked.\r");
                    }
                }
                else if ((type == 7 || type == 11) && exitMessage(*room, direction) == sourceItem->number)
                {
                    used = true;
                    room->dirty = 1;
                    if (exitParameter(*room, direction) == 2)
                    {
                        mirrorModernUnlock(*room, direction, updates, runtime);
                        // The original reads the exit type again for the noun.
                        runtime.append(std::string("You successfully unlocked the ") +
                                       (exitType(*room, direction) == 7 ? "door" : "gate") + ".\r");
                    }
                    else
                    {
                        runtime.append(std::string("The ") + (exitType(*room, direction) == 7 ? "door" : "gate") +
                                       " was not locked.\r");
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

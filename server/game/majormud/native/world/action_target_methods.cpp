#include "action_target_methods.hpp"

#include "item_inventory_methods.hpp"

#include <cstddef>
#include <limits>
#include <optional>

namespace wccmmud
{
    namespace
    {
        void increment_match_count(int &count)
        {
            static_assert(sizeof(int) == 4 && std::numeric_limits<int>::min() == -2147483647 - 1 &&
                          std::numeric_limits<int>::max() == 2147483647);
            const auto bits = static_cast<std::uint32_t>(count) + std::uint32_t{1};
            count = bits <= static_cast<std::uint32_t>(std::numeric_limits<int>::max())
                        ? static_cast<int>(bits)
                        : static_cast<int>(static_cast<std::int64_t>(bits) - 0x100000000LL);
        }

        bool viewer_visibility_flag(const PlayerRecord *player)
        {
            static_assert(offsetof(PlayerRecord, flagsAt6F4) + 1 == 0x6f5);
            // Native 00469E5A reads this byte only after the moving/nonself gates.
            // Retain that late byte access, including the null-viewer fault.
            const auto *bytes = reinterpret_cast<const volatile unsigned char *>(player);
            return (bytes[offsetof(PlayerRecord, flagsAt6F4) + 1] & 0x20u) != 0;
        }
    } // namespace

    // 004699fc. The result is a player terminal number, monster/item number, or
    // spell number according to targetType (1, 2, 4, 8, or 16). The count and
    // options may include matches from earlier categories even if the final type
    // and result come from a later category.
    std::uint32_t find_action_target(std::uint32_t room, std::uint32_t map, char *query, std::uint32_t *targetType,
                                     std::uint32_t *auxiliary, int *matchCount, std::uint32_t flags,
                                     MultipleOptions &options, ActionTargetRuntime &runtime)
    {
        auto *roomRecord = runtime.get_room_data(room, map);
        if (!targetType)
        {
            return 0;
        }
        *targetType = 0;
        if (!query || !roomRecord || !auxiliary || !matchCount)
        {
            return 0;
        }
        *auxiliary = 0;
        *matchCount = 0;

        // Native usrnum is read at each diagnostic, self/visibility gate and
        // inventory/spell call. A record or output callback may change it.
        std::uint32_t result = 0;
        const auto report = [&]
        {
            if (runtime.searchDiagnosticsEnabled(runtime.currentUser()))
            {
                runtime.reportFindResult(*matchCount, *targetType, result);
            }
        };

        if ((flags & 1u) != 0)
        {
            const auto scanMonsters = [&](bool hiddenPass) -> std::optional<std::uint32_t>
            {
                int passes = 0;
                int shortenedWords = 0;
                char *last = query;
                do
                {
                    ++passes;
                    for (std::size_t slot = 0; slot < 15; ++slot)
                    {
                        const auto number = roomRecord->monsterIds[slot];
                        if (number == 0)
                        {
                            continue;
                        }
                        const auto *monster = runtime.get_monster_data(number);
                        if (!monster)
                        {
                            runtime.reportMissingRoomMonster(roomRecord->roomNumber, roomRecord->mapNumber,
                                                             hiddenPass ? number : roomRecord->monsterIds[slot],
                                                             hiddenPass);
                            roomRecord->dirty = 1;
                            roomRecord->monsterIds[slot] = 0;
                            continue;
                        }
                        const bool hidden = (monster->flagsAt128 & 1u) != 0;
                        if (hiddenPass ? !hidden : ((flags & 0x800u) != 0 && hidden))
                        {
                            continue;
                        }
                        if (h_ljnsame(query, monster->name, runtime) == 0)
                        {
                            continue;
                        }

                        *targetType = 2;
                        if (*matchCount == 0)
                        {
                            result = monster->number;
                        }
                        increment_match_count(*matchCount);
                        if (shortenedWords == 0 && runtime.sameas(query, monster->name) != 0)
                        {
                            report();
                            return monster->number;
                        }
                        add_multiple_option(monster->name, options, runtime);
                    }
                    last = runtime.lastWord(query);
                    if (last && last != query)
                    {
                        last[-1] = '\0';
                        ++shortenedWords;
                    }
                } while (last != query && passes < 50);

                // Restore the NUL-replaced word separators in their original order.
                char *cursor = query;
                while (shortenedWords-- > 0)
                {
                    while (*cursor != '\0')
                    {
                        ++cursor;
                    }
                    *cursor++ = ' ';
                }
                return std::nullopt;
            };

            if (const auto exact = scanMonsters(false))
            {
                return *exact;
            }
            if ((flags & 0x800u) != 0)
            {
                if (const auto exact = scanMonsters(true))
                {
                    return *exact;
                }
            }
        }

        if ((flags & 2u) != 0)
        {
            auto *currentPlayer = runtime.get_player(runtime.currentUser());
            char *split = const_cast<char *>(runtime.skpwrd(query));
            char saved = '\0';
            if (split && *split != '\0')
            {
                saved = *split;
                *split = '\0';
            }
            else
            {
                split = nullptr;
            }
            for (int targetUser = 0; targetUser < runtime.terminalCount(); ++targetUser)
            {
                if (!is_active_game_user(targetUser, runtime))
                {
                    continue;
                }
                if (targetUser == runtime.currentUser() && (flags & 0x80u) != 0)
                {
                    continue;
                }
                auto *player = runtime.get_player(targetUser);
                if (!player || player->roomNumber != room || player->mapNumber != map ||
                    h_ljnsame(query, player->name, runtime) == 0)
                {
                    continue;
                }
                const bool visible = player->movementBlockAt5F6 == 0 || targetUser == runtime.currentUser() ||
                                     viewer_visibility_flag(currentPlayer);
                if (!visible)
                {
                    continue;
                }

                *targetType = 1;
                increment_match_count(*matchCount);
                result = static_cast<std::uint32_t>(targetUser);
                if (runtime.sameas(query, player->name) != 0)
                {
                    report();
                    if (split)
                    {
                        *split = saved;
                    }
                    return result;
                }
                add_multiple_option(player->name, options, runtime);
            }
            if (split)
            {
                *split = saved;
            }
        }

        if ((flags & (4u | 8u | 0x40u)) != 0)
        {
            std::int32_t uses = 0;
            int matchedWords = 0;
            std::uint8_t slot = 0xff;
            const auto *item = find_item_in_inventory(runtime.currentUser(), query, &uses, &matchedWords, &slot,
                                                      matchCount, flags, options, runtime);
            if (item)
            {
                result = item->number;
                *targetType = 8;
                if (*matchCount == 0)
                {
                    report();
                    return result;
                }
            }
        }
        if ((flags & 0x10u) != 0)
        {
            bool hiddenMatch = false;
            bool revealedHidden = false;
            std::int32_t uses = 0;
            const auto *item = find_item_in_room(room, map, query, hiddenMatch, uses, revealedHidden, *matchCount,
                                                 runtime, runtime, runtime, options, runtime);
            if (item && (!hiddenMatch || revealedHidden || item->visibilityAt39E == 0))
            {
                result = item->number;
                *targetType = 4;
                if (*matchCount == 0)
                {
                    report();
                    return result;
                }
            }
        }
        if ((flags & 0x20u) != 0)
        {
            int matchedWords = 0;
            const auto *spell = find_spell_in_spellbook(runtime.currentUser(), query, &matchedWords, true, matchCount,
                                                        runtime, runtime, runtime, options, runtime);
            if (spell)
            {
                result = spell->number;
                *targetType = 0x10;
                if (*matchCount == 0)
                {
                    report();
                    return result;
                }
            }
        }
        if (*matchCount > 1 && *targetType != 2)
        {
            *targetType |= 0x20u;
        }
        report();
        return result;
    }

} // namespace wccmmud

#include "game_methods.hpp"
#include "native_cache_loop.hpp"

#include <algorithm>
#include <cstdio>
#include <limits>
#include <new>
#include <stdexcept>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace wccmmud
{

    // 00433724. Empty nodes remain in the chain; a miss allocates one zeroed
    // 0x7e8-byte logical record.
    TextBlockRecord *acquire_text_block_buffer(TextBlockBufferPool &pool)
    {
        for (auto *node = pool.head.get(); node; node = node->next.get())
        {
            if (node->record)
            {
                return node->record.release();
            }
        }
        return new (std::nothrow) TextBlockRecord{};
    }

    // 00433752. Return into the first empty node, otherwise prepend a new node.
    // Native allocation failure frees the supplied record instead of caching it.
    void release_text_block_buffer(TextBlockRecord *record, TextBlockBufferPool &pool)
    {
        for (auto *node = pool.head.get(); node; node = node->next.get())
        {
            if (!node->record)
            {
                node->record.reset(record);
                return;
            }
        }
        auto node = std::unique_ptr<TextBlockBufferNode>(new (std::nothrow) TextBlockBufferNode{});
        if (node)
        {
            node->next = std::move(pool.head);
            node->record.reset(record);
            pool.head = std::move(node);
        }
        else
        {
            delete record;
        }
    }

    std::string_view message_line(const MessageRecord &record, unsigned lineNumber)
    {
        const char *field = nullptr;
        switch (lineNumber)
        {
        case 1:
            field = record.line1;
            break;
        case 2:
            field = record.line2;
            break;
        case 3:
            field = record.line3;
            break;
        default:
            return {};
        }
        const char *end = std::find(field, field + 74, '\0');
        return {field, static_cast<std::size_t>(end - field)};
    }

    std::uint32_t stat_amount_used(std::uint32_t racialMinimum, std::uint32_t currentStat)
    {
        if (currentStat <= racialMinimum)
        {
            return 0;
        }
        // 004032a8 compares each wrapped 32-bit threshold before calculating its
        // bracket. Subtracting once and counting raised points loses that behavior
        // when racialMinimum is near UINT32_MAX.
        if (currentStat <= racialMinimum + 10u)
        {
            return currentStat - racialMinimum;
        }
        if (currentStat <= racialMinimum + 20u)
        {
            return ((currentStat - 10u) - racialMinimum) * 2u + 10u;
        }
        if (currentStat <= racialMinimum + 30u)
        {
            return ((currentStat - 20u) - racialMinimum) * 3u + 30u;
        }
        if (currentStat <= racialMinimum + 40u)
        {
            return ((currentStat - 30u) - racialMinimum) * 4u + 60u;
        }
        if (currentStat <= racialMinimum + 50u)
        {
            return ((currentStat - 40u) - racialMinimum) * 5u + 100u;
        }
        if (currentStat <= racialMinimum + 60u)
        {
            return ((currentStat - 50u) - racialMinimum) * 6u + 150u;
        }
        if (currentStat <= racialMinimum + 70u)
        {
            return ((currentStat - 60u) - racialMinimum) * 7u + 210u;
        }
        if (currentStat <= racialMinimum + 80u)
        {
            return ((currentStat - 70u) - racialMinimum) * 8u + 280u;
        }
        if (currentStat <= racialMinimum + 90u)
        {
            return ((currentStat - 80u) - racialMinimum) * 9u + 360u;
        }
        return ((currentStat - 90u) - racialMinimum) * 10u + 450u;
    }

    std::uint32_t convert_currency(Currency currency, CurrencyRates rates)
    {
        // ReMUD's hand-worked _convert_currency.cpp supplied the denomination
        // names. The current DLL confirms uint32_t arithmetic, not signed int
        // or an expanded 64-bit total. These checks do not catch every overflow.
        const auto combine = [](std::uint32_t higher, std::uint32_t lower, std::uint32_t rate)
        {
            std::uint32_t converted = higher * rate;
            if (converted < higher)
            {
                converted = higher;
            }
            const std::uint32_t sum = lower + converted;
            return sum >= lower ? sum : lower;
        };

        const auto platinum = combine(currency.runic, currency.platinum, rates.platinumPerRunic);
        const auto gold = combine(platinum, currency.gold, rates.goldPerPlatinum);
        const auto silver = combine(gold, currency.silver, rates.silverPerGold);
        return combine(silver, currency.copper, rates.copperPerSilver);
    }

    std::uint32_t get_user_currency(int user, PlayerCurrencySource &players, CurrencyRates rates)
    {
        const auto currency = players.currencyForUser(user);
        return currency ? convert_currency(*currency, rates) : 0;
    }

    std::optional<Currency> PlayerRecords::currencyForUser(int user)
    {
        const auto *player = get_player(user);
        if (!player)
        {
            return std::nullopt;
        }
        return Currency{player->runic, player->platinum, player->gold, player->silver, player->copper};
    }

    // 0041ebc0: seven separate promotion stages, each limited to 5000 steps.
    void cleanup_currency(int user, PlayerRecords &players, CurrencyRates rates)
    {
        auto *player = players.get_player(user);
        const std::uint32_t copperPerGold = rates.silverPerGold * rates.copperPerSilver;
        const std::uint32_t copperPerPlatinum = rates.goldPerPlatinum * copperPerGold;
        const std::uint32_t copperPerRunic = rates.platinumPerRunic * copperPerPlatinum;
        if (!player)
        {
            return;
        }
        const auto promote = [](std::uint32_t &lower, std::uint32_t &higher, std::uint32_t rate)
        {
            // Do not replace this with division: zero rates and the iteration cap
            // have observable behavior, as do wrapped 32-bit products and counts.
            for (int count = 0; count < 5000 && lower >= rate; ++count)
            {
                lower -= rate;
                ++higher;
            }
        };
        promote(player->copper, player->runic, copperPerRunic);
        promote(player->copper, player->platinum, copperPerPlatinum);
        promote(player->copper, player->gold, copperPerGold);
        promote(player->copper, player->silver, rates.copperPerSilver);
        promote(player->silver, player->gold, rates.silverPerGold);
        promote(player->gold, player->platinum, rates.goldPerPlatinum);
        promote(player->platinum, player->runic, rates.platinumPerRunic);
    }

    // 0041ed8a: two player lookups on success; MOV AL,1 preserves upper EAX.
    std::uint32_t check_currency(int user, Currency requested, PlayerRecords &players, CurrencyRates rates)
    {
        if (!players.get_player(user))
        {
            return 0;
        }
        const auto available = get_user_currency(user, players, rates);
        const auto requestedTotal = convert_currency(requested, rates);
        if (available < requestedTotal)
        {
            return 0;
        }
        return (requestedTotal & 0xffffff00u) | 1u;
    }

    // 0041f354: floor EACH denomination's count / 3 before adding; not value / 3.
    std::uint32_t get_coin_weight(int user, const PlayerRecord *player, PlayerRecords &players)
    {
        if (user != -1)
        {
            player = players.get_player(user);
        }
        if (!player)
        {
            return 0;
        }
        return player->runic / 3u + player->platinum / 3u + player->gold / 3u + player->silver / 3u +
               player->copper / 3u;
    }

    // 0046b93c: preserve the host lookups and their short-circuit order.
    bool is_active_game_user(int user, GameSessions &sessions)
    {
        if ((sessions.usroff(user).flagsAt02 & 0x80) != 0)
        {
            const auto state = sessions.runtimeState(user);
            return state == 2 || state == 4;
        }
        const auto module = sessions.usroff(user).moduleAt18;
        if (module != sessions.gameModule())
        {
            return false;
        }
        return sessions.usroff(user).substateAt1C >= 0x82;
    }

    // 0046b9a4 (FUN_0046b9a4).
    bool is_present_game_user(int user, GameSessions &sessions)
    {
        if ((sessions.usroff(user).flagsAt02 & 0x80) != 0)
        {
            const auto state = sessions.runtimeState(user);
            return state >= 1 && state <= 4;
        }
        const auto module = sessions.usroff(user).moduleAt18;
        return module == sessions.gameModule();
    }

    // 00420f1c, 00420f30, 00420f43. These flags are distinct from runtimeState.
    void init_emulation(EmulationState &state)
    {
        state.users.fill(0);
    }

    void start_emulation(int user, EmulationState &state)
    {
        state.users.at(static_cast<std::size_t>(user)) = 1;
    }

    void stop_emulation(int user, EmulationState &state)
    {
        state.users.at(static_cast<std::size_t>(user)) = 0;
    }

    namespace
    {
        std::int32_t signed32(std::uint32_t bits)
        {
            return bits <= 0x7fffffffu ? static_cast<std::int32_t>(bits)
                                       : -1 - static_cast<std::int32_t>(0xffffffffu - bits);
        }

        std::int16_t signed16(std::uint16_t bits)
        {
            return static_cast<std::int16_t>(bits <= 32767 ? static_cast<int>(bits) : static_cast<int>(bits) - 65536);
        }

        void addWord(std::uint16_t &word, std::int32_t value)
        {
            word = static_cast<std::uint16_t>(std::uint32_t(word) + static_cast<std::uint32_t>(value));
        }

        void clampNegativeWord(std::uint16_t &word)
        {
            if (signed16(word) < 0)
            {
                word = 0;
            }
        }

        void addWord(std::int16_t &word, std::int32_t value)
        {
            auto bits = static_cast<std::uint16_t>(word);
            addWord(bits, value);
            word = signed16(bits);
        }

        void clampNegativeWord(std::int16_t &word)
        {
            if (word < 0)
            {
                word = 0;
            }
        }

        // Explicit x86 signed-word wrapping without C++ signed-overflow UB or an
        // implementation-defined out-of-range uint32_t -> int32_t conversion.
        std::int32_t addSigned32(std::int32_t a, std::int32_t b)
        {
            const auto sum = static_cast<std::uint32_t>(a) + static_cast<std::uint32_t>(b);
            return signed32(sum);
        }

        std::int32_t subtractSigned32(std::int32_t a, std::int32_t b)
        {
            return signed32(static_cast<std::uint32_t>(a) - static_cast<std::uint32_t>(b));
        }

        std::int32_t multiplySigned32(std::int32_t a, std::int32_t b)
        {
            return signed32(static_cast<std::uint32_t>(a) * static_cast<std::uint32_t>(b));
        }

        std::int32_t divideSigned32(std::int32_t a, std::int32_t b)
        {
            if (b == 0 || (a == (-2147483647 - 1) && b == -1))
            {
                throw std::overflow_error("original signed division would trap");
            }
            return a / b;
        }

        bool usesHighestAbilityValue(std::uint32_t ability)
        {
            switch (ability)
            {
            case 22:
            case 71:
            case 72:
            case 87:
            case 101:
            case 105:
            case 106:
                return true;
            default:
                return false;
            }
        }
    } // namespace

    // 0042a0c8: unsigned DIV after wrapping IMUL, despite signed-looking inputs.
    std::int32_t compute_energy_used(std::uint32_t /*unused*/, std::int32_t factor1, std::int32_t factor2,
                                     std::int32_t numerator, std::int32_t modifier, std::int32_t addition,
                                     EnergyDiagnostics &diagnostics)
    {
        const auto rate = static_cast<std::uint32_t>(factor1) * static_cast<std::uint32_t>(factor2) + 45u;
        const auto adjusted = static_cast<std::uint32_t>(modifier) + 150u;
        const auto divisor = (rate * adjusted * 1500u) / 9000u;
        if (rate == 0 || adjusted == 0 || divisor == 0)
        {
            diagnostics.shocst("MajorMUD - Debug", "Avoided divide by zero in CEU...continuing");
            return 50;
        }
        return signed32((static_cast<std::uint32_t>(numerator) * 1000u) / divisor +
                        static_cast<std::uint32_t>(addition));
    }

    // 004213ab: below the target, ADD it (possibly overshooting); above it, clamp.
    void energy_update_monster(MonsterRecord &monster)
    {
        if (monster.energyAt16 < monster.energyAt114)
        {
            monster.dirty = 1;
            monster.energyAt16 = static_cast<std::uint16_t>(monster.energyAt16 + monster.energyAt114);
        }
        else if (monster.energyAt16 > monster.energyAt114)
        {
            monster.dirty = 1;
            monster.energyAt16 = monster.energyAt114;
        }
        if (monster.lastAttackerUserAt12E != 0xffff)
        {
            monster.dirty = 1;
            monster.lastAttackerUserAt12E = 0xffff;
        }
    }

    // 0043d038: preserve source order, duplicate slots and signed player IDs.
    std::int32_t get_user_ability_value(std::uint32_t ability, int user, const PlayerRecord *player,
                                        std::uint32_t secondaryAbility, std::int32_t *secondaryValue,
                                        PlayerRecords &players, SpellRecords &spells, RaceRecords &races,
                                        ClassRecords &classes, ItemRecords &items)
    {
        if (user != -1)
        {
            player = players.get_player(user);
        }
        if (!player || ability == 0)
        {
            // Invalid primary queries do not generally initialize the output.
            if (secondaryValue && *secondaryValue == -32000)
            {
                *secondaryValue = 0;
            }
            return 0;
        }
        const bool highest = usesHighestAbilityValue(ability);
        const bool secondaryHighest = usesHighestAbilityValue(secondaryAbility);
        std::int32_t total = highest ? -32000 : 0;
        if (secondaryValue)
        {
            *secondaryValue = secondaryHighest ? -32000 : 0;
        }
        bool suppressed = false;
        bool secondarySuppressed = false;
        const auto combine = [](std::int32_t &result, std::int32_t value, bool maximum)
        { result = maximum ? std::max(result, value) : addSigned32(result, value); };
        const auto addMatching = [&](std::uint32_t id, std::int32_t value)
        {
            if (id == ability)
            {
                combine(total, value, highest);
            }
            if (secondaryValue && id == secondaryAbility)
            {
                combine(*secondaryValue, value, secondaryHighest);
            }
        };
        for (std::size_t i = 0; i < 30; ++i)
        {
            addMatching(static_cast<std::uint32_t>(static_cast<std::int32_t>(player->abilityIds[i])),
                        player->abilityValues[i]);
        }
        for (std::size_t i = 0; i < 10; ++i)
        {
            if (player->activeSpells[i] == 0)
            {
                continue;
            }
            const auto *spell = spells.get_spell_data(player->activeSpells[i]);
            if (!spell)
            {
                continue;
            }
            for (std::size_t j = 0; j < 10; ++j)
            {
                const auto id = spell->abilityIds[j];
                const auto raw = spell->abilityValues[j];
                const std::int32_t value = raw != 0 ? raw : player->activeSpellValues[i];
                if (id == ability)
                {
                    combine(total, value, highest);
                }
                if (id == 124 && static_cast<std::uint32_t>(static_cast<std::int32_t>(raw)) == ability)
                {
                    // IDA 0043d234: XOR EAX,EAX. Ghidra incorrectly returns total.
                    if (!secondaryValue)
                    {
                        return 0;
                    }
                    suppressed = true;
                }
                if (secondaryValue)
                {
                    if (id == secondaryAbility)
                    {
                        combine(*secondaryValue, value, secondaryHighest);
                    }
                    if (id == 124 && static_cast<std::uint32_t>(static_cast<std::int32_t>(raw)) == secondaryAbility)
                    {
                        secondarySuppressed = true;
                    }
                }
            }
        }
        if (const auto *race = races.get_race_data(player->raceId))
        {
            for (std::size_t i = 0; i < 10; ++i)
            {
                addMatching(race->abilityIds[i], race->abilityValues[i]);
            }
        }
        if (const auto *profession = classes.get_class_data(player->classId))
        {
            for (std::size_t i = 0; i < 10; ++i)
            {
                addMatching(profession->abilityIds[i], profession->abilityValues[i]);
            }
        }
        const auto addItem = [&](std::uint32_t number, bool carried)
        {
            if (number == 0)
            {
                return;
            }
            const auto *item = items.get_item_data(number);
            if (!item || (carried && (item->typeAt2F4 == 1 || item->equipRequirementAt398 != 0)))
            {
                return;
            }
            // A missing item ability returns zero, which participates in max mode.
            combine(total, get_item_ability_value(ability, 0, item, items), highest);
            if (secondaryValue)
            {
                combine(*secondaryValue, get_item_ability_value(secondaryAbility, 0, item, items), secondaryHighest);
            }
        };
        for (auto number : player->wornItems)
        {
            addItem(number, false);
        }
        addItem(player->weaponHand, false);
        for (auto number : player->inventoryItems)
        {
            addItem(number, true);
        }
        if (suppressed || total == -32000)
        {
            total = 0;
        }
        if (secondaryValue && (secondarySuppressed || *secondaryValue == -32000))
        {
            *secondaryValue = 0;
        }
        return total;
    }

    std::int32_t RecordUserAbilities::get_user_ability_value(std::uint32_t ability, int user,
                                                             const PlayerRecord *player, std::uint32_t secondaryAbility,
                                                             std::int32_t *secondaryValue)
    {
        return wccmmud::get_user_ability_value(ability, user, player, secondaryAbility, secondaryValue, players_,
                                               spells_, races_, classes_, items_);
    }

    // 0043d570: presence is not equivalent to a nonzero calculated ability value.
    bool user_has_ability(std::uint32_t ability, int user, const PlayerRecord *player, PlayerRecords &players,
                          SpellRecords &spells, RaceRecords &races, ClassRecords &classes, ItemRecords &items)
    {
        if (user != -1)
        {
            player = players.get_player(user);
        }
        if (!player || ability == 0)
        {
            return false;
        }
        for (std::size_t i = 0; i < 10; ++i)
        {
            if (player->activeSpells[i] == 0)
            {
                continue;
            }
            const auto *spell = spells.get_spell_data(player->activeSpells[i]);
            if (!spell)
            {
                continue;
            }
            // Original indexing defect: this gate uses active-spell index i,
            // while the comparison below scans every ability slot j.
            if (spell->abilityIds[i] == 0)
            {
                continue;
            }
            for (auto id : spell->abilityIds)
            {
                if (id == ability)
                {
                    return true;
                }
            }
        }
        if (const auto *race = races.get_race_data(player->raceId))
        {
            for (auto id : race->abilityIds)
            {
                if (id == ability)
                {
                    return true;
                }
            }
        }
        if (const auto *profession = classes.get_class_data(player->classId))
        {
            for (auto id : profession->abilityIds)
            {
                if (id == ability)
                {
                    return true;
                }
            }
        }
        for (auto id : player->abilityIds)
        {
            if (static_cast<std::uint32_t>(static_cast<std::int32_t>(id)) == ability)
            {
                return true;
            }
        }
        for (auto number : player->wornItems)
        {
            if (number != 0 && item_has_ability(ability, number, nullptr, items))
            {
                return true;
            }
        }
        if (player->weaponHand != 0 && item_has_ability(ability, player->weaponHand, nullptr, items))
        {
            return true;
        }
        for (auto number : player->inventoryItems)
        {
            if (number == 0)
            {
                continue;
            }
            const auto *item = items.get_item_data(number);
            if (item && item->typeAt2F4 != 1 && item->equipRequirementAt398 == 0 &&
                item_has_ability(ability, number, nullptr, items))
            {
                return true;
            }
            // The second lookup above is present in the DLL; do not reuse item.
        }
        return false;
    }

    // 0043d71f: monsters use maximum mode for four more abilities than players.
    std::int32_t get_monster_ability_value(std::uint32_t ability, std::uint32_t number, const MonsterRecord *monster,
                                           const KnownMonsterRecord *known, MonsterRecords &monsters,
                                           SpellRecords &spells, ItemRecords &items)
    {
        if (number != 0)
        {
            monster = monsters.get_monster_data(number);
        }
        if (!monster)
        {
            return 0;
        }
        if (!known)
        {
            known = monsters.get_known_monster_data(monster->templateId);
        }
        const bool highest =
            usesHighestAbilityValue(ability) || ability == 3 || ability == 5 || ability == 65 || ability == 66;
        std::int32_t total = highest ? -32000 : 0;
        const auto combine = [&](std::int32_t value)
        { total = highest ? std::max(total, value) : addSigned32(total, value); };
        for (std::size_t i = 0; i < 5; ++i)
        {
            if (monster->activeSpells[i] == 0)
            {
                continue;
            }
            const auto *spell = spells.get_spell_data(monster->activeSpells[i]);
            if (!spell)
            {
                continue;
            }
            for (std::size_t j = 0; j < 10; ++j)
            {
                const auto id = spell->abilityIds[j];
                const auto raw = spell->abilityValues[j];
                if (id == ability)
                {
                    combine(raw != 0 ? raw : monster->activeSpellValues[i]);
                }
                if (id == 124 && static_cast<std::uint32_t>(static_cast<std::int32_t>(raw)) == ability)
                {
                    return 0;
                }
            }
        }
        if (known)
        {
            for (std::size_t i = 0; i < 10; ++i)
            {
                if (known->abilityIds[i] == ability)
                {
                    combine(known->abilityValues[i]);
                }
            }
        }
        const auto addItem = [&](std::uint32_t item)
        {
            if (item != 0)
            {
                combine(get_item_ability_value(ability, item, nullptr, items));
            }
        };
        for (auto item : monster->equipmentAtB4)
        {
            addItem(item);
        }
        addItem(monster->equipmentAtB0);
        addItem(monster->equipmentAtAC);
        return total == -32000 ? 0 : total;
    }

    // 0043d969: unlike the value getter, the supplied empty sentinel wins over ID.
    bool monster_has_ability(std::uint32_t ability, std::uint32_t number, const MonsterRecord &supplied,
                             const KnownMonsterRecord *known, MonsterRecords &monsters, SpellRecords &spells,
                             ItemRecords &items)
    {
        if (supplied.number == 0xffff)
        {
            return false;
        }
        const auto *monster = number != 0 ? monsters.get_monster_data(number) : &supplied;
        if (!monster)
        {
            return false;
        }
        for (auto spellId : monster->activeSpells)
        {
            if (spellId == 0)
            {
                continue;
            }
            const auto *spell = spells.get_spell_data(spellId);
            if (!spell)
            {
                continue;
            }
            for (auto id : spell->abilityIds)
            {
                if (id == ability)
                {
                    return true;
                }
            }
        }
        if (!known)
        {
            known = monsters.get_known_monster_data(monster->templateId);
        }
        if (known)
        {
            for (auto id : known->abilityIds)
            {
                if (id == ability)
                {
                    return true;
                }
            }
        }
        for (auto item : monster->equipmentAtB4)
        {
            if (item != 0 && item_has_ability(ability, item, nullptr, items))
            {
                return true;
            }
        }
        if (monster->equipmentAtB0 != 0 && item_has_ability(ability, monster->equipmentAtB0, nullptr, items))
        {
            return true;
        }
        return monster->equipmentAtAC != 0 && item_has_ability(ability, monster->equipmentAtAC, nullptr, items);
    }

    // 0041f09e: missing records return zero WITHOUT replacing description.
    std::int32_t get_light_level(int user, const PlayerRecord *player, std::string_view &description,
                                 PlayerRecords &players, RoomRecords &rooms, GameSessions &sessions,
                                 UserAbilities &abilities)
    {
        if (user != -1)
        {
            player = players.get_player(user);
        }
        if (!player)
        {
            return 0;
        }
        const auto map = player->mapNumber;
        const auto roomNumber = player->roomNumber;
        const auto *room = rooms.get_room_data(roomNumber, map);
        if (!room)
        {
            return 0;
        }
        std::int32_t light = room->light;
        std::int32_t extra = 0;
        const auto abilityLight = abilities.get_user_ability_value(13, -1, player, 0x35, &extra);
        light = addSigned32(light, abilityLight);
        for (int other = 0; other < sessions.terminalCount(); ++other)
        {
            if (!is_active_game_user(other, sessions))
            {
                continue;
            }
            const auto *occupant = players.get_player(other);
            if (occupant && occupant->mapNumber == map && occupant->roomNumber == roomNumber)
            {
                light = addSigned32(light, occupant->lightAtCC);
                light = addSigned32(light, occupant->lightAt6BC);
            }
        }
        light = addSigned32(std::min(light, 900), extra);
        if (light < -200)
        {
            description = "pitch black";
        }
        else if (light < -150)
        {
            description = "very dark";
        }
        else if (light < -100)
        {
            description = "barely visible";
        }
        else if (light < 0)
        {
            description = "dimly lit";
        }
        else if (light < 200)
        {
            description = "Regular Light";
        }
        else if (light < 900)
        {
            description = "Daylight";
        }
        else
        {
            description = "You are blind!";
        }
        return light;
    }

    // 0046bcf7: inclusive visible range [-150,900], despite the description at 900.
    bool can_see(int user, const PlayerRecord *player, std::int32_t *light, std::string_view *description,
                 PlayerRecords &players, RoomRecords &rooms, GameSessions &sessions, UserAbilities &abilities,
                 UserOutput &output)
    {
        if (!light || !description || !player)
        {
            return true;
        }
        if ((player->flagsAt6F4 & 0x1000) != 0)
        {
            output.tell(user, "You are blind.\r");
            return false;
        }
        // The supplied player is used for blindness only; light re-fetches user.
        *light = get_light_level(user, nullptr, *description, players, rooms, sessions, abilities);
        if (*light < -150)
        {
            output.tell(user, "The room is " + std::string(*description) + " - you can't see anything\r");
            return false;
        }
        if (*light > 900)
        {
            output.tell(user, std::string(*description) + "\r");
            return false;
        }
        return true;
    }

    // 0041758e: clear the player flag even when the room count is already zero.
    void clear_search_flags(PlayerRecord *player, RoomRecord *room)
    {
        if (!player || !room || (player->flagsAt6F4 & 0x10) == 0)
        {
            return;
        }
        player->flagsAt6F4 &= 0xffef;
        if (room->searcherCount == 0)
        {
            return;
        }
        --room->searcherCount;
        room->dirty = 1;
        if (room->searcherCount == 0)
        {
            room->searchStateAt568 = 0;
        }
    }

    namespace
    {
        struct ExperienceRatio
        {
                std::uint32_t numerator, denominator;
        };

        // Both tables (0047d540 and 00490198) contain these first 26 pairs.
        constexpr ExperienceRatio experienceRatios[] = {
            {1, 1},   {40, 20}, {44, 24}, {44, 24}, {48, 28}, {48, 28}, {52, 32}, {52, 32}, {56, 36},
            {56, 36}, {60, 40}, {60, 40}, {65, 45}, {65, 45}, {70, 50}, {70, 50}, {75, 55}, {50, 40},
            {50, 40}, {50, 40}, {50, 40}, {50, 40}, {50, 40}, {50, 40}, {50, 40}, {23, 20}};

        std::uint32_t initialExperience(std::int32_t modifier)
        {
            const auto bits = static_cast<std::uint32_t>(modifier) * 1000u + 100000u;
            // IMUL/ADD wrap, then IDIV (signed, truncating toward zero).
            return static_cast<std::uint32_t>(signed32(bits) / 100);
        }

        bool productOverflow(std::uint32_t value, std::uint32_t multiplier, std::uint32_t product)
        {
            return product < value || product / multiplier != value;
        }
    } // namespace

    // 0041671f: retain the legacy precision loss when scaling overflowing products.
    std::uint32_t calc_exp_needed(std::int32_t level, std::int32_t modifier, ExperienceTrace *trace)
    {
        auto experience = initialExperience(modifier);
        if (trace)
        {
            trace->begin();
        }
        for (std::int32_t step = 0; step < level; ++step)
        {
            const auto ratio = step < 26 ? experienceRatios[step]
                                         : ExperienceRatio{step <= 52   ? 115u
                                                           : step <= 60 ? 110u
                                                                        : 105u,
                                                           100};
            auto product = experience * ratio.numerator;
            if (!productOverflow(experience, ratio.numerator, product))
            {
                experience = product / ratio.denominator;
            }
            else
            {
                experience /= 100;
                product = experience * ratio.numerator;
                if (!productOverflow(experience, ratio.numerator, product))
                {
                    experience = product / ratio.denominator;
                }
                else
                {
                    experience /= 100;
                    experience = (experience * ratio.numerator) / ratio.denominator;
                    experience *= 100;
                }
                experience *= 100;
            }
        }
        if (trace)
        {
            trace->end();
        }
        return experience;
    }

    // 00473810: this is the actual two-word algorithm, including wrapped products.
    // Replacing it with an ordinary uint64_t growth formula changes DLL results.
    Experience new_calc_exp_needed(std::int32_t level, std::int32_t modifier)
    {
        Experience result{0, initialExperience(modifier)};
        for (std::int32_t step = 0; step < level; ++step)
        {
            const auto ratio = step < 26 ? experienceRatios[step]
                                         : ExperienceRatio{step < 54   ? 115u
                                                           : step < 57 ? 109u
                                                                       : 108u,
                                                           100};
            auto value = result.remainder;
            auto product = value * ratio.numerator;
            if (!productOverflow(value, ratio.numerator, product))
            {
                value = product / ratio.denominator;
            }
            else
            {
                int reductions = 0;
                while (productOverflow(value, ratio.numerator, product))
                {
                    ++reductions;
                    value /= 100;
                    product = value * ratio.numerator;
                }
                value = reductions <= 1 ? product / ratio.denominator : (product * 100u) / ratio.denominator;
                while (reductions-- > 0)
                {
                    value *= 100;
                }
            }
            std::uint32_t carry = result.billions * ratio.numerator * 1000000u;
            while (carry >= 1000000000u)
            {
                carry -= 1000000000u;
                ++result.billions;
            }
            carry += value;
            while (carry >= 1000000000u)
            {
                carry -= 1000000000u;
                ++result.billions;
            }
            result.remainder = carry;
        }
        return result;
    }

    // 0041f3d0: capacity modifier is ability 96's EAX result, not a player pointer.
    std::uint32_t get_max_weight(int user, const PlayerRecord *player, PlayerRecords &players, UserAbilities &abilities)
    {
        if (user != -1)
        {
            player = players.get_player(user);
        }
        if (!player)
        {
            return 800;
        }
        const auto modifier = abilities.get_user_ability_value(96, -1, player, 0, nullptr);
        std::uint32_t capacity = player->baseMaximumWeight;
        if (modifier != 0)
        {
            const auto product = (static_cast<std::uint32_t>(modifier) + 100u) * capacity;
            capacity = static_cast<std::uint32_t>(signed32(product) / 100);
        }
        return capacity != 0 ? capacity : 1;
    }

    // 0041f430: both the multiply and the stored 16-bit percentage may wrap.
    std::int32_t get_encumbrance_percent(int user, PlayerRecord *player, PlayerRecords &players,
                                         UserAbilities &abilities)
    {
        if (user != -1)
        {
            player = players.get_player(user);
        }
        if (!player)
        {
            return 100;
        }
        const auto weight = get_coin_weight(-1, player, players) + player->carriedItemWeight;
        const auto numerator = signed32(weight * 100u);
        const auto denominator = signed32(get_max_weight(-1, player, players, abilities));
        // IDIV raises Windows STATUS_INTEGER_OVERFLOW on this pair. Preserve
        // that SEH boundary without invoking C++ signed-division undefined behavior.
        if (numerator == (-2147483647 - 1) && denominator == -1)
        {
#ifdef _WIN32
            ::RaiseException(EXCEPTION_INT_OVERFLOW, 0, 0, nullptr);
#endif
            // A non-Windows build, or an unusual handler that resumes execution,
            // cannot safely evaluate INT_MIN / -1 in C++.
            throw std::overflow_error("get_encumbrance_percent: signed divide overflow");
        }
        const auto low = static_cast<std::uint16_t>(numerator / denominator);
        player->encumbrancePercent =
            static_cast<std::int16_t>(low <= 32767 ? static_cast<int>(low) : static_cast<int>(low) - 65536);
        return player->encumbrancePercent;
    }

    // 0044a596: masks are kept numeric until target-matcher flags are recovered.
    std::uint32_t get_spell_match_type(const SpellRecord *spell)
    {
        if (!spell)
        {
            return 0xf037;
        }
        switch (spell->targetTypeAtCC)
        {
        case 0:
        case 1:
        case 2:
            return spell->typeAtC4 < 3 ? 0x82 : 2;
        case 3:
        case 5:
        case 9:
        case 10:
        case 11:
        case 12:
        case 13:
            return 0;
        case 4:
            return 0x801;
        case 6:
            return 0xf837;
        case 7:
            return 0x14;
        case 8:
            return 0x803;
        default:
            return 0xf837;
        }
    }

    // 0043f608: despite its name this function does not generate a random value.
    std::int32_t get_spell_random_modifier(const SpellRecord &spell, const PlayerRecord *player,
                                           UserAbilities &abilities)
    {
        if (spell.typeAtC4 >= 3)
        {
            return 0;
        }
        std::uint32_t ability;
        switch (spell.modifierTypeAtD0)
        {
        case 0:
            ability = 3;
            break;
        case 1:
            ability = 5;
            break;
        case 2:
            ability = 65;
            break;
        case 3:
            ability = 66;
            break;
        case 5:
            ability = 147;
            break;
        case 6:
            ability = 21;
            break;
        default:
            return 0;
        }
        return abilities.get_user_ability_value(ability, -1, player, 0, nullptr);
    }

    // 0041b064: the limit is a byte. IDs compare at 32 bits but STORE at 16 bits.
    bool add_spell_to_spellbook(int user, std::uint32_t spellId, PlayerRecords &players)
    {
        auto *player = players.get_player(user);
        if (!player)
        {
            return false;
        }
        if (player->maximumKnownSpells > 100)
        {
            player->maximumKnownSpells = 100;
        }
        for (std::size_t i = 0; i < player->maximumKnownSpells; ++i)
        {
            if (player->knownSpells[i] == spellId)
            {
                return false;
            }
        }
        for (std::size_t i = 0; i < player->maximumKnownSpells; ++i)
        {
            if (player->knownSpells[i] != 0)
            {
                continue;
            }
            player->knownSpells[i] = static_cast<std::uint16_t>(spellId);
            return true;
        }
        return false;
    }

    // 0043dba6: word additions wrap; maximum and averaging comparisons are signed.
    void update_dynamic_with_ability(PlayerRecord &p, std::int32_t ability, std::int32_t value)
    {
        switch (ability)
        {
        case 2:
            addWord(p.dynamicAt70C, value);
            break;
        case 4:
            addWord(p.dynamicAt70E, value);
            break;
        case 7:
            addWord(p.dynamicAt7B6, value);
            break;
        case 10:
            addWord(p.dynamicAt7BC, value);
            break;
        case 14:
            p.lightAt6BC = signed16(static_cast<std::uint16_t>(static_cast<std::uint32_t>(p.lightAt6BC) +
                                                               static_cast<std::uint32_t>(value)));
            break;
        case 22:
        case 105:
        case 106:
            if (value > signed16(p.dynamicAt70A))
            {
                p.dynamicAt70A = static_cast<std::uint16_t>(value);
            }
            break;
        case 57:
            p.flagsAt6F4 |= 0x2000;
            break;
        case 58:
            addWord(p.martialArtsBonusAt7B4, value);
            break;
        case 60:
            p.flagsAt7C8 |= 0x80;
            break;
        case 67:
            p.flagsAt7C8 |= 4;
            break;
        case 68:
            p.flagsAt7C8 |= 2;
            break;
        case 71:
            p.flagsAt6F4 |= 0x80;
            break;
        case 74:
            p.flagsAt7C8 |= 0x20;
            break;
        case 75:
            p.flagsAt6F4 |= 0x800;
            break;
        case 76:
            p.flagsAt6F4 |= 0x100;
            break;
        case 87:
            p.dynamicAt7BA = static_cast<std::uint16_t>(
                p.dynamicAt7BA == 0 ? value : addSigned32(signed16(p.dynamicAt7BA), value) / 2);
            break;
        case 99:
            addWord(p.dynamicAt7B8, value);
            break;
        case 104:
            addWord(p.dynamicAt7BE, value);
            break;
        case 107:
            p.flagsAt6F4 |= 0x1000;
            break;
        case 123:
            addWord(p.dynamicAt7D8, value);
            break;
        case 145:
            addWord(p.dynamicAt7DA, value);
            break;
        }
    }

    // 0043de06: negation clears an accumulated field, rather than subtracting a
    // source. The sole DLL caller ignores incidental EAX; this API returns void.
    void negate_dynamic_with_ability(PlayerRecord &p, std::int32_t ability)
    {
        switch (ability)
        {
        case 2:
            p.dynamicAt70C = 0;
            break;
        case 4:
            p.dynamicAt70E = 0;
            break;
        case 7:
            p.dynamicAt7B6 = 0;
            break;
        case 10:
            p.dynamicAt7BC = 0;
            break;
        case 14:
            p.lightAt6BC = 0;
            break;
        case 22:
        case 105:
        case 106:
            p.dynamicAt70A = 0;
            break;
        case 57:
            p.flagsAt6F4 &= 0xdfff;
            break;
        case 58:
            p.martialArtsBonusAt7B4 = 0;
            break;
        case 60:
            p.flagsAt7C8 &= 0xff7f;
            break;
        case 67:
            p.flagsAt7C8 &= 0xfffb;
            break;
        case 68:
            p.flagsAt7C8 &= 0xfffd;
            break;
        case 71:
            p.flagsAt6F4 &= 0xff7f;
            break;
        case 74:
            p.flagsAt7C8 &= 0xffdf;
            break;
        case 75:
            p.flagsAt6F4 &= 0xf7ff;
            break;
        case 76:
            p.flagsAt6F4 &= 0xfeff;
            break;
        case 87:
            p.dynamicAt7BA = 0;
            break;
        case 99:
            p.dynamicAt7B8 = 0;
            break;
        case 104:
            p.dynamicAt7BE = 0;
            break;
        case 107:
            p.flagsAt6F4 &= 0xefff;
            break;
        case 123:
            p.dynamicAt7D8 = 0;
            break;
        case 145:
            p.dynamicAt7DA = 0;
            break;
        }
    }

    // 0043e056: source order matters for ability 87 and repeated item entries.
    void update_dynamic_stats(PlayerRecord *player, SpellRecords &spells, RaceRecords &races, ClassRecords &classes,
                              ItemRecords &items)
    {
        if (!player)
        {
            return;
        }
        auto &p = *player;
        p.flagsAt6F4 &= 0xc67f;
        p.flagsAt7C8 &= 0xff59;
        p.dynamicAt70A = 0x8300; // signed -32000 sentinel
        p.dynamicAt70C = p.dynamicAt70E = p.martialArtsBonusAt7B4 = 0;
        p.dynamicAt7B6 = p.dynamicAt7B8 = p.dynamicAt7BA = 0;
        p.dynamicAt7BC = p.dynamicAt7BE = p.dynamicAt7D8 = p.dynamicAt7DA = 0;
        p.lightAt6BC = 0;
        const auto apply = [&p](const auto &record)
        {
            for (std::size_t i = 0; i < sizeof(record.abilityIds) / sizeof(record.abilityIds[0]); ++i)
            {
                if (record.abilityIds[i] != 0)
                {
                    update_dynamic_with_ability(p, record.abilityIds[i], record.abilityValues[i]);
                }
            }
        };
        apply(p);
        bool hasNegation = false;
        for (std::size_t i = 0; i < 10; ++i)
        {
            if (p.activeSpells[i] == 0)
            {
                continue;
            }
            const auto *spell = spells.get_spell_data(p.activeSpells[i]);
            if (!spell)
            {
                continue;
            }
            for (std::size_t j = 0; j < 10; ++j)
            {
                const auto ability = spell->abilityIds[j];
                if (ability == 124)
                {
                    hasNegation = true;
                }
                else if (ability != 0)
                {
                    update_dynamic_with_ability(
                        p, ability, spell->abilityValues[j] != 0 ? spell->abilityValues[j] : p.activeSpellValues[i]);
                }
            }
        }
        if (const auto *race = races.get_race_data(p.raceId))
        {
            apply(*race);
        }
        if (const auto *characterClass = classes.get_class_data(p.classId))
        {
            apply(*characterClass);
        }
        for (const auto id : p.wornItems)
        {
            if (id != 0)
            {
                if (const auto *item = items.get_item_data(id))
                {
                    apply(*item);
                }
            }
        }
        if (p.weaponHand != 0)
        {
            if (const auto *item = items.get_item_data(p.weaponHand))
            {
                apply(*item);
            }
        }
        for (const auto id : p.inventoryItems)
        {
            if (id == 0)
            {
                continue;
            }
            const auto *item = items.get_item_data(id);
            if (item && item->typeAt2F4 != 1 && item->equipRequirementAt398 == 0)
            {
                apply(*item);
            }
        }
        if (hasNegation)
        {
            // Repeat lookups as in the DLL. Here zero is an ability ID, not a
            // request to substitute the active spell's per-player value.
            for (const auto id : p.activeSpells)
            {
                if (id == 0)
                {
                    continue;
                }
                const auto *spell = spells.get_spell_data(id);
                if (!spell)
                {
                    continue;
                }
                for (std::size_t j = 0; j < 10; ++j)
                {
                    if (spell->abilityIds[j] == 124)
                    {
                        negate_dynamic_with_ability(p, spell->abilityValues[j]);
                    }
                }
            }
        }
        if (p.dynamicAt70A == 0x8300)
        {
            p.dynamicAt70A = 0;
        }
    }

    void RecordDynamicPlayerStats::update_dynamic_stats(PlayerRecord *player)
    {
        wccmmud::update_dynamic_stats(player, spells_, races_, classes_, items_);
    }

    // 0041a424: each stored word truncates before later signed-word comparisons.
    void calculate_secondary_stats(int user, std::uint8_t mode, PlayerRecords &players, SpellRecords &spells,
                                   RaceRecords &races, ClassRecords &classes, ItemRecords &items,
                                   DynamicPlayerStats &dynamic)
    {
        auto *player = players.get_player(user);
        if (!player)
        {
            return;
        }
        const auto *profession = classes.get_class_data(player->classId);
        if (!profession)
        {
            return;
        }
        const auto *race = races.get_race_data(player->raceId);
        if (!race)
        {
            return;
        }
        dynamic.update_dynamic_stats(player);
        const auto value = [&](std::uint32_t id, std::uint32_t second = 0, std::int32_t *output = nullptr)
        { return get_user_ability_value(id, -1, player, second, output, players, spells, races, classes, items); };
        const auto has = [&](std::uint32_t id)
        { return user_has_ability(id, -1, player, players, spells, races, classes, items); };
        const auto adjustedLevel = [&]() -> std::int32_t
        { return player->level <= 15 ? player->level : 15 + (player->level - 15) / 2; };
        player->baseMaximumWeight = static_cast<std::uint16_t>(player->effectiveStrength * 48);
        if (player->effectiveStrength > 100)
        {
            addWord(player->baseMaximumWeight, player->effectiveStrength * 36 - 3600);
        }
        player->perception = static_cast<std::uint16_t>(
            (player->effectiveIntellect * 5 + player->effectiveWillpower * 2 + player->effectiveCharm) / 8);
        std::int32_t secondary = 0;
        addWord(player->perception, value(77, 27, &secondary));
        const bool ability103 = has(103);
        const bool ability102 = has(102);
        if (!ability103 && !ability102)
        {
            player->stealth = 0;
            player->flagsAt7D4 &= 0xff9f;
        }
        else
        {
            const int stealthLevel = player->level <= 15 ? player->level * 2 : player->level + 15;
            player->stealth = static_cast<std::uint16_t>(player->effectiveCharm / 6 + player->effectiveAgility / 4 +
                                                         stealthLevel + player->effectiveIntellect / 8 + 20);
            if (ability102 && !ability103)
            {
                player->flagsAt7D4 = (player->flagsAt7D4 | 0x40) & 0xffdf;
                addWord(player->stealth, -15);
            }
            else if (ability103 && !ability102)
            {
                player->flagsAt7D4 = (player->flagsAt7D4 | 0x20) & 0xffbf;
            }
            else
            {
                player->flagsAt7D4 |= 0x60;
                addWord(player->stealth, 10);
            }
            addWord(player->stealth, secondary);
            clampNegativeWord(player->stealth);
        }
        if (has(39))
        {
            player->thievery = static_cast<std::uint16_t>((player->effectiveAgility + player->effectiveIntellect +
                                                           player->effectiveCharm + adjustedLevel() * 24) /
                                                          6);
            addWord(player->thievery, value(39));
            clampNegativeWord(player->thievery);
        }
        else
        {
            player->thievery = 0;
        }
        if (has(40))
        {
            player->traps = static_cast<std::uint16_t>((player->effectiveIntellect + player->effectiveAgility +
                                                        player->effectiveCharm * 2 + adjustedLevel() * 28) /
                                                       7);
            player->baseTraps = player->traps;
            addWord(player->traps, value(40, 41, &secondary));
            addWord(player->traps, value(179));
            clampNegativeWord(player->traps);
            addWord(player->baseTraps, secondary);
            clampNegativeWord(player->baseTraps);
        }
        else
        {
            player->traps = 0;
            player->baseTraps = 0;
        }
        if (has(37))
        {
            player->picklocks = static_cast<std::uint16_t>(
                (player->effectiveAgility + player->effectiveIntellect + adjustedLevel() * 10) * 2 / 7);
            addWord(player->picklocks, value(37, 180, &secondary));
            addWord(player->picklocks, secondary);
            clampNegativeWord(player->picklocks);
        }
        else
        {
            player->picklocks = 0;
        }
        if (has(38))
        {
            player->tracking = static_cast<std::uint16_t>((player->effectiveIntellect * 2 + player->effectiveWillpower +
                                                           player->effectiveCharm + adjustedLevel() * 40) /
                                                          8);
            addWord(player->tracking, value(38));
            clampNegativeWord(player->tracking);
        }
        else
        {
            player->tracking = 0;
        }

        std::int32_t magicBase;
        switch (profession->magicType)
        {
        case 1:
        case 2:
        case 3:
        case 4:
            player->maximumMana = static_cast<std::uint16_t>(value(69));
            addWord(player->maximumMana, multiplySigned32(multiplySigned32(profession->magicLevel, player->level), 2));
            addWord(player->maximumMana, player->manaBonusAt46C);
            addWord(player->maximumMana, 6);
            if (profession->magicType == 1)
            {
                magicBase = (player->effectiveIntellect * 3 + player->effectiveWillpower) / 6;
            }
            else if (profession->magicType == 2)
            {
                magicBase = (player->effectiveWillpower * 3 + player->effectiveIntellect) / 6;
            }
            else if (profession->magicType == 3)
            {
                magicBase = (player->effectiveIntellect + player->effectiveWillpower) / 3;
            }
            else
            {
                magicBase = (player->effectiveCharm * 3 + player->effectiveWillpower) / 6;
            }
            break;
        case 5:
            player->maximumMana = static_cast<std::uint16_t>(player->level - 1);
            magicBase = 500;
            break;
        default:
            player->maximumMana = 0;
            player->spellCasting = 0;
            magicBase = -150;
            break;
        }
        // DLL's apparent negative-mana clamp tests a zero-extended word, so never
        // runs. Preserve wrapped mana instead of adding a new clamp.
        player->spellCasting = static_cast<std::uint16_t>(player->level * 2 + magicBase + profession->magicLevel * 5);
        addWord(player->spellCasting, value(70, 36, &secondary));
        player->magicResistance =
            static_cast<std::uint16_t>((player->effectiveIntellect + player->effectiveWillpower * 3) / 4);
        addWord(player->magicResistance, secondary);
        player->magicResistanceCopy = player->magicResistance;
        if ((mode & 1) == 0)
        {
            player->maximumHitPoints = player->health / 2;
            addWord(player->maximumHitPoints, multiplySigned32(player->level, profession->minimumHitPoints));
            addWord(player->maximumHitPoints, multiplySigned32(player->level, race->hitPointBonus));
            addWord(player->maximumHitPoints, multiplySigned32(player->health - 50, player->level) / 16);
            addWord(player->maximumHitPoints, player->hitPointBonusAt724);
            addWord(player->maximumHitPoints, value(88));
            addWord(player->maximumHitPoints, player->hitPointBonusAt468);
        }
        if ((mode & 1) != 0)
        {
            if (player->currentMana > static_cast<std::int32_t>(player->maximumMana))
            {
                player->maximumMana = static_cast<std::uint16_t>(player->currentMana);
            }
            if (player->magicResistanceCopy > player->magicResistance)
            {
                player->magicResistance = player->magicResistanceCopy;
            }
        }
        else if ((mode & 2) == 0)
        {
            player->currentMana = signed16(player->maximumMana);
            player->healthAtB0 = signed16(player->maximumHitPoints);
        }
        const auto baseMartial = player->level / 10 + (player->effectiveIntellect - 50) / 10 +
                                 (player->effectiveAgility - 50) / 20 + (player->effectiveCharm - 50) / 30;
        player->baseMartialArts = static_cast<std::uint8_t>(std::clamp(baseMartial, 1, 75));
        player->martialArts = static_cast<std::uint16_t>(value(34));
        addWord(player->martialArts, player->baseMartialArts);
        addWord(player->martialArts, player->martialArtsBonusAt7B4);
        addWord(player->martialArts, player->effectiveCharm / 10);
        addWord(player->martialArts, player->effectiveAgility / 5);
        addWord(player->martialArts, player->level / 5);
        if (has(35))
        {
            addWord(player->martialArts, player->level);
            player->martialArts = static_cast<std::uint16_t>(player->martialArts * 2);
        }
    }

    // 0041b0e6: clear every matching slot, leaving holes and order intact.
    void purge_spell_from_spellbook(PlayerRecord &player, std::uint32_t spellId)
    {
        for (auto &known : player.knownSpells)
        {
            if (known == spellId)
            {
                known = 0;
            }
        }
    }

    // 0041c815: the wielded weapon at +0x624 is outside these 20 slots.
    bool user_is_wearing(int user, std::uint32_t itemId, PlayerRecords &players)
    {
        const auto *player = players.get_player(user);
        if (!player)
        {
            return false;
        }
        for (auto worn : player->wornItems)
        {
            if (worn == itemId)
            {
                return true;
            }
        }
        return false;
    }

    // 0041b83b: presence in the shop's catalog, regardless of stock count.
    bool shop_sells_item(const ShopRecord *shop, const ItemRecord *item)
    {
        if (!shop || !item)
        {
            return false;
        }
        for (auto number : shop->itemIds)
        {
            if (number == item->number)
            {
                return true;
            }
        }
        return false;
    }

    // 0046bca4: unsigned quantity != 0, including 0xffff. Search all duplicates.
    bool item_is_in_stock(std::uint32_t itemId, const ShopRecord *shop)
    {
        if (!shop)
        {
            return false;
        }
        for (std::size_t i = 0; i < 20; ++i)
        {
            if (shop->itemIds[i] == itemId && shop->currentStock[i] != 0)
            {
                return true;
            }
        }
        return false;
    }

    // 0041e57e: even an amount of zero disables echo when the player exists.
    void add_delay(int user, std::uint8_t amount, PlayerRecords &players, TerminalEcho &terminal)
    {
        auto *player = players.get_player(user);
        if (!player)
        {
            return;
        }
        terminal.setEcho(user, false);
        player->delay = static_cast<std::uint8_t>(player->delay + amount);
    }

    // 0041e5ab: a missing player is not considered ready.
    bool delay_done(int user, PlayerRecords &players)
    {
        const auto *player = players.get_player(user);
        return player && player->delay == 0;
    }

    // 00473a30: migration from the legacy word; this is not an XP award operation.
    void restructure_experience(PlayerRecord *player)
    {
        if (!player)
        {
            return;
        }
        player->experienceRemainder = player->legacyExperience;
        while (player->experienceRemainder >= 1000000000u)
        {
            ++player->experienceBillions;
            player->experienceRemainder -= 1000000000u;
        }
        player->flagsAt7D4 |= 0x2000;
    }

    // 0043da8e: a supplied record takes precedence over the numeric item ID.
    std::int32_t get_item_ability_value(std::uint32_t abilityId, std::uint32_t itemId, const ItemRecord *item,
                                        ItemRecords &items)
    {
        if (!item)
        {
            if (itemId == 0)
            {
                return 0;
            }
            item = items.get_item_data(itemId);
        }
        if (!item)
        {
            return 0;
        }
        for (std::size_t i = 0; i < 20; ++i)
        {
            if (item->abilityIds[i] == abilityId)
            {
                return item->abilityValues[i];
            }
        }
        return 0;
    }

    // 0043dadd: unlike the value getter, a nonzero ID overrides the record.
    bool item_has_ability(std::uint32_t abilityId, std::uint32_t itemId, const ItemRecord *item, ItemRecords &items)
    {
        if (itemId != 0)
        {
            item = items.get_item_data(itemId);
        }
        if (!item)
        {
            return false;
        }
        for (auto id : item->abilityIds)
        {
            if (id == abilityId)
            {
                return true;
            }
        }
        return false;
    }

    // 0043db19: a nonzero ID overrides the supplied record. The first matching
    // value is sign-extended from 16 bits; matches are not summed.
    std::int32_t get_spell_ability_value(std::uint32_t abilityId, std::uint32_t spellId, const SpellRecord *spell,
                                         SpellRecords &spells)
    {
        if (spellId != 0)
        {
            spell = spells.get_spell_data(spellId);
        }
        if (!spell)
        {
            return 0;
        }
        for (std::size_t i = 0; i < 10; ++i)
        {
            if (spell->abilityIds[i] == abilityId)
            {
                return spell->abilityValues[i];
            }
        }
        return 0;
    }

    // 0043db62: zero-valued abilities still count as present.
    bool spell_has_ability(std::uint32_t abilityId, std::uint32_t spellId, const SpellRecord *spell,
                           SpellRecords &spells)
    {
        if (spellId != 0)
        {
            spell = spells.get_spell_data(spellId);
        }
        if (!spell)
        {
            return false;
        }
        for (auto id : spell->abilityIds)
        {
            if (id == abilityId)
            {
                return true;
            }
        }
        return false;
    }

    // 0046bcd9: only exactly one selects the singular table. Invalid indices throw
    // in this interface; the DLL reads beyond the table for such inputs.
    std::string_view proper_currency_name(std::int32_t amount, std::size_t currency, const CurrencyNames &names)
    {
        // The terminal empty plural slot models the native null pointer at
        // 0048025c, not a pointer to an allocated empty string.
        if (amount != 1 && currency == 5 && names.plural.at(currency).empty())
        {
            return {};
        }
        return amount == 1 ? names.singular.at(currency) : names.plural.at(currency);
    }

    // 0042bb24: the format string at 0048169f is simply "%d".
    const char *get_damage_descriptor(std::int32_t damage)
    {
        static char descriptor[12]{}; // INT32_MIN and its terminating NUL fit.
        std::snprintf(descriptor, sizeof descriptor, "%d", static_cast<int>(damage));
        return descriptor;
    }

    // 00416818. The legacy total and the split billion/remainder total are both
    // retained because the DLL updates both when the structured-experience flag is set.
    void add_experience(int user, std::uint32_t amount, bool display, ExperienceGainRuntime &runtime)
    {
        auto *player = runtime.get_player(user);
        if (!player)
        {
            return;
        }

        bool reject = false;
        std::uint32_t *thresholdPair = runtime.incomingExperienceRegister();
        const auto *playerClass = runtime.get_class_data(player->classId);
        const auto *race = runtime.get_race_data(player->raceId);
        if (playerClass && race && static_cast<std::int32_t>(amount) > 0)
        {
            const auto modifier = static_cast<std::int32_t>(playerClass->experienceModifierAt24) +
                                  static_cast<std::int32_t>(race->experienceModifierAt62);
            // The original helper allocates the eight-byte threshold pair. Its
            // demo comparison allocates another pair and leaves that pair live.
            thresholdPair = runtime.allocateExperiencePair();
            auto limit = new_calc_exp_needed(static_cast<std::int32_t>(player->level) + runtime.experienceLevelOffset(),
                                             modifier);
            thresholdPair[0] = limit.billions;
            thresholdPair[1] = limit.remainder;

            if ((player->flagsAt7D4 & 0x2000) == 0)
            {
                runtime.tellExperienceNeedsRestructure(user);
                reject = true;
            }
            else
            {
                if (runtime.demoMode())
                {
                    auto *demoPair = runtime.allocateExperiencePair();
                    const auto demoLimit = new_calc_exp_needed(4, modifier);
                    demoPair[0] = demoLimit.billions;
                    demoPair[1] = demoLimit.remainder;
                    if (demoLimit.billions < limit.billions ||
                        (demoLimit.billions == limit.billions && demoLimit.remainder < limit.remainder))
                    {
                        limit = demoLimit;
                        thresholdPair[0] = limit.billions;
                        thresholdPair[1] = limit.remainder;
                    }
                    // TODO: native behavior: the second allocation is leaked at
                    // 00416818..00416AC7, including on the reject branch.
                }
                // The first comparison is gated by display in the DLL. The equal
                // billions/remainder comparison is not.
                if ((limit.billions < player->experienceBillions && display) ||
                    (limit.billions == player->experienceBillions && limit.remainder < player->experienceRemainder))
                {
                    runtime.tellExperienceNeedsTraining(user);
                    reject = true;
                }
            }
        }
        if (reject)
        {
            runtime.freeExperiencePair(thresholdPair);
            return;
        }

        if (static_cast<std::int32_t>(amount) > 1 && player->gangNameAt6C8[0] != '\0')
        {
            if (auto *gang = runtime.getGangData(player->gangNameAt6C8))
            {
                if ((gang->flagsAt50 & 0x08) == 0)
                {
                    gang->rollover = 0;
                    gang->rollTimes &= 0xffff0000U; // native stores only the low word
                    const auto updated = gang->experience + amount;
                    if (updated < gang->experience)
                    {
                        gang->rollover = amount - (std::numeric_limits<std::uint32_t>::max() - gang->experience);
                        gang->experience = std::numeric_limits<std::uint32_t>::max();
                        gang->flagsAt50 |= 0x08;
                    }
                    else
                    {
                        gang->experience = updated;
                    }
                }
                else
                {
                    const auto updated = gang->rollover + amount;
                    if (updated < gang->rollover)
                    {
                        gang->rollover = amount - (std::numeric_limits<std::uint32_t>::max() - gang->rollover);
                        const auto low = static_cast<std::uint16_t>(gang->rollTimes) + 1U;
                        gang->rollTimes = (gang->rollTimes & 0xffff0000U) | static_cast<std::uint16_t>(low);
                    }
                    else
                    {
                        gang->rollover = updated;
                    }
                }
                gang->dirty = 1;
            }
        }

        player->legacyExperience += amount;
        std::uint32_t displayedAmount = amount;
        if ((player->flagsAt7D4 & 0x2000) != 0)
        {
            while (displayedAmount >= 1'000'000'000U)
            {
                displayedAmount -= 1'000'000'000U;
                ++player->experienceBillions;
            }
            player->experienceRemainder += displayedAmount;
            if (player->experienceRemainder >= 1'000'000'000U)
            {
                player->experienceRemainder -= 1'000'000'000U;
                ++player->experienceBillions;
            }
        }
        if (display)
        {
            runtime.tellExperienceGain(user, displayedAmount);
        }
        // On paths without a positive amount or a valid class/race, 00416AB9
        // passes the untouched caller EDI to galfree. Both stock callers enter
        // with a nonzero static address; the runtime maps that register value.
        runtime.freeExperiencePair(thresholdPair);
    }

    AutocombatState::AutocombatState(std::size_t terminalCount)
    {
        init_autocombat(*this, terminalCount);
    }

    // 0044c4d6: the queue and per-user targets are distinct pieces of state.
    void init_autocombat(AutocombatState &state, std::size_t terminalCount)
    {
        state.users.assign(terminalCount, AutocombatEntry{});
        state.queue.fill(-1);
    }

    // 0044bd00: only targets are cleared; attack type and queue are retained.
    void clear_autocombat_info(int user, AutocombatState &state)
    {
        // The DLL erroneously permits user == nterms after allocating nterms
        // records. This reconstruction handles only actual allocated entries.
        if (user < 0 || static_cast<std::size_t>(user) >= state.users.size())
        {
            return;
        }
        auto &entry = state.users[static_cast<std::size_t>(user)];
        entry.targetUser = -1;
        entry.targetMonster = 0xffff;
    }

    // 0044bd37: 4 is backstab; 5 is the default set by init_autocombat.
    void clear_backstab_attack_type(int user, AutocombatState &state)
    {
        if (user < 0 || static_cast<std::size_t>(user) >= state.users.size())
        {
            return;
        }
        auto &entry = state.users[static_cast<std::size_t>(user)];
        if (entry.attackType == 4)
        {
            entry.attackType = 5;
        }
    }

    // 0044be00: scan all 550 entries, not just a head-to-tail ring interval.
    bool is_inside_autocombat(int user, const AutocombatState &state)
    {
        return std::find(state.queue.begin(), state.queue.end(), user) != state.queue.end();
    }

    // 0044be21: target equality alone is insufficient; user must be queued.
    bool is_combatting_user(int user, int target, const AutocombatState &state)
    {
        return state.users.at(static_cast<std::size_t>(user)).targetUser == target && is_inside_autocombat(user, state);
    }

    // 0044be4b.
    bool is_combatting_monster(int user, int target, const AutocombatState &state)
    {
        return state.users.at(static_cast<std::size_t>(user)).targetMonster == target &&
               is_inside_autocombat(user, state);
    }

    // 0044c031: no implicit reset and no player lookup.
    std::int32_t get_my_attack_type(int user, const AutocombatState &state)
    {
        return state.users.at(static_cast<std::size_t>(user)).attackType;
    }

    // 0044c8c2: remove every occurrence; retain per-user targeting information.
    void kill_autocombat(int user, bool clampEnergy, AutocombatState &state, PlayerRecords &players)
    {
        for (auto &queued : state.queue)
        {
            if (queued == user)
            {
                queued = -1;
            }
        }
        if (!clampEnergy)
        {
            return;
        }
        auto *player = players.get_player(user);
        if (player && player->energyAtBA > player->energyAtB8)
        {
            player->energyAtBA = player->energyAtB8;
        }
    }

    // 0044be76.
    bool is_being_attacked(int target, const AutocombatState &state, GameSessions &sessions)
    {
        for (int user = 0; user < sessions.terminalCount(); ++user)
        {
            if (is_active_game_user(user, sessions) && is_combatting_user(user, target, state))
            {
                return true;
            }
        }
        return false;
    }

    // 0044c046: first active attacker in terminal order; zero when absent.
    std::int32_t attacker_type(int target, const AutocombatState &state, GameSessions &sessions)
    {
        for (int other = 0; other < sessions.terminalCount(); ++other)
        {
            if (is_active_game_user(other, sessions) && is_combatting_user(other, target, state) &&
                is_inside_autocombat(other, state))
            {
                return state.users.at(static_cast<std::size_t>(other)).attackType;
            }
        }
        return 0;
    }

    // 0044beb0: an active other user attacking OR being attacked counts.
    bool is_in_pvp_combat(int user, const AutocombatState &state, GameSessions &sessions)
    {
        for (int other = 0; other < sessions.terminalCount(); ++other)
        {
            if (is_active_game_user(other, sessions) &&
                (is_combatting_user(user, other, state) || is_combatting_user(other, user, state)))
            {
                return true;
            }
        }
        return false;
    }

    // 0044bef8: any attacker in this room, not necessarily attacker_type's first.
    bool attacker_is_in_same_room(int user, const AutocombatState &state, PlayerRecords &players,
                                  GameSessions &sessions)
    {
        const auto *player = players.get_player(user);
        if (!player)
        {
            return false;
        }
        for (int other = 0; other < sessions.terminalCount(); ++other)
        {
            if (!is_active_game_user(other, sessions) || !is_combatting_user(other, user, state))
            {
                continue;
            }
            const auto *attacker = players.get_player(other);
            if (!attacker)
            {
                continue;
            }
            const auto targetRoom = player->roomNumber;
            if (targetRoom != attacker->roomNumber)
            {
                continue;
            }
            const auto targetMap = player->mapNumber;
            if (targetMap == attacker->mapNumber)
            {
                return true;
            }
        }
        return false;
    }

    // 0046bd91: a first attacker using backstab bypasses the player-combat gate.
    bool can_sneak(int user, const AutocombatState &state, PlayerRecords &players, GameSessions &sessions,
                   MonsterThreats &monsters)
    {
        auto *player = players.get_player(user);
        if (!player)
        {
            return false;
        }
        if (is_being_attacked(user, state, sessions) && attacker_type(user, state, sessions) != 4 &&
            attacker_is_in_same_room(user, state, players, sessions))
        {
            return false;
        }
        if (player->sneakBlockAt6F0 > 0)
        {
            return false;
        }
        return !monsters.monster_could_attack(-1, player);
    }

    // 0041974d: try the BBS prefix matcher at successive word starts.
    int ljnsame(const char *query, const char *text, TextPrimitives &primitives)
    {
        if (!query || !text)
        {
            return 0;
        }
        const char *afterWord = text;
        int matched = primitives.sameto(query, text);
        while (matched == 0 && *text != '\0' && *afterWord != '\0')
        {
            afterWord = primitives.skpwrd(text);
            if (*afterWord != '\0')
            {
                text = primitives.skpwht(afterWord);
                if (*text != '\0')
                {
                    matched = primitives.sameto(query, text);
                }
            }
        }
        return matched;
    }

    // 0041973a: Ghidra says void, but assembly preserves ljnsame's return in EAX.
    int h_ljnsame(const char *query, const char *text, TextPrimitives &primitives)
    {
        return ljnsame(query, text, primitives);
    }

    // 0044bf6b: no queue-membership or room check; targetType disambiguates user 0.
    std::int32_t match_combat_target(int user, const char *query, std::int32_t *targetType,
                                     const AutocombatState &state, PlayerRecords &players, MonsterRecords &monsters,
                                     TextPrimitives &primitives)
    {
        if (!query || !targetType)
        {
            return 0;
        }
        *targetType = 0;
        const auto &entry = state.users.at(static_cast<std::size_t>(user));
        if (entry.targetUser != -1)
        {
            const auto *target = players.get_player(entry.targetUser);
            if (target && ljnsame(query, target->name, primitives) != 0)
            {
                *targetType = 1;
                return entry.targetUser;
            }
        }
        else if (entry.targetMonster != 0xffff)
        {
            const auto *target = monsters.get_monster_data(static_cast<std::uint32_t>(entry.targetMonster));
            if (target && ljnsame(query, target->name, primitives) != 0)
            {
                *targetType = 2;
                return entry.targetMonster;
            }
        }
        return 0;
    }

    // 004197bf: first empty slot; duplicate IDs and a zero ID are accepted.
    int add_monster_to_room(RoomRecord *room, std::uint32_t roomNumber, std::uint32_t map, std::uint32_t monster,
                            RoomRecords &rooms)
    {
        if (!room)
        {
            room = rooms.get_room_data(roomNumber, map);
        }
        if (!room)
        {
            return -1;
        }
        for (int slot = 0; slot < 15; ++slot)
        {
            if (room->monsterIds[slot] != 0)
            {
                continue;
            }
            room->dirty = 1;
            room->monsterIds[slot] = monster;
            return slot;
        }
        return -1;
    }

    // 00419810: clear only the first matching slot, including a zero query.
    int take_monster_from_room(RoomRecord *room, std::uint32_t roomNumber, std::uint32_t map, std::uint32_t monster,
                               RoomRecords &rooms)
    {
        if (!room)
        {
            room = rooms.get_room_data(roomNumber, map);
        }
        if (!room)
        {
            return -1;
        }
        for (int slot = 0; slot < 15; ++slot)
        {
            if (room->monsterIds[slot] != monster)
            {
                continue;
            }
            room->dirty = 1;
            room->monsterIds[slot] = 0;
            return slot;
        }
        return -1;
    }

    // 00419862: return the slot index, not a boolean.
    int confirm_monster_in_room(std::uint32_t roomNumber, std::uint32_t map, std::uint32_t monster, RoomRecords &rooms)
    {
        const auto *room = rooms.get_room_data(roomNumber, map);
        if (!room)
        {
            return -1;
        }
        for (int slot = 0; slot < 15; ++slot)
        {
            if (room->monsterIds[slot] == monster)
            {
                return slot;
            }
        }
        return -1;
    }

    // 00420b51: this predicate also dirties rooms and consumes a protection use.
    bool monster_could_attack(int user, PlayerRecord *player, PlayerRecords &players, RoomRecords &rooms,
                              MonsterRecords &monsters, SpellRecords &spells, ItemRecords &items,
                              TextPrimitives &primitives)
    {
        if (user != -1)
        {
            player = players.get_player(user);
        }
        if (!player)
        {
            return false;
        }
        if ((static_cast<std::uint8_t>(player->flagsAt6F4) & 4u) != 0 &&
            (static_cast<std::uint8_t>(player->flagsAt6F4) & 0x40u) != 0)
        {
            return false;
        }
        const auto map = player->mapNumber;
        const auto roomNumber = player->roomNumber;
        auto *room = rooms.get_room_data(roomNumber, map);
        if (!room)
        {
            return false;
        }
        for (int slot = 0; slot < 15; ++slot)
        {
            if (room->monsterIds[slot] == 0)
            {
                room->dirty = 1; // even an already empty slot is marked dirty
                room->monsterIds[slot] = 0;
                continue;
            }
            const auto *monster = monsters.get_monster_data(room->monsterIds[slot]);
            // The DLL reads monster+4 before testing null. Make its invalid-record
            // failure explicit instead of inventing a skip/recovery behavior.
            if (!monster)
            {
                throw std::runtime_error("monster_could_attack: missing room monster");
            }
            const auto *known = monsters.get_known_monster_data(monster->templateId);
            if (((monster->flagsAt128 & 1) != 0 && primitives.sameas(player->name, monster->ownerName) != 0) ||
                monster->attackBlockAt116 != 0)
            {
                continue;
            }
            if (!monster_has_ability(185, 0, *monster, known, monsters, spells, items))
            {
                return true;
            }
            const auto protection =
                static_cast<std::uint32_t>(get_monster_ability_value(185, 0, monster, known, monsters, spells, items));
            if (player->protectionItemAt7E4 == protection)
            {
                --player->protectionUsesAt7E8; // wraps, including 0 -> 65535
                return true;
            }
            // IDA confirms EBX is reused for this inventory scan. After 100 misses
            // the outer loop exits; subsequent monsters are not considered.
            for (int item = 0; item < 100; ++item)
            {
                if (player->inventoryItems[item] == protection)
                {
                    return false;
                }
                // The second scan starts at +0x334 and spans +0x4c3, overlapping
                // other mapped fields. Preserve byte reads without a false array
                // declaration that would corrupt the logical record layout.
                const auto *bytes = reinterpret_cast<const unsigned char *>(player) + 0x334 + item * 4;
                const auto other = static_cast<std::uint32_t>(bytes[0]) | (static_cast<std::uint32_t>(bytes[1]) << 8) |
                                   (static_cast<std::uint32_t>(bytes[2]) << 16) |
                                   (static_cast<std::uint32_t>(bytes[3]) << 24);
                if (other == protection)
                {
                    return false;
                }
            }
            return false;
        }
        return false;
    }

    bool RecordMonsterThreats::monster_could_attack(int user, PlayerRecord *player)
    {
        return wccmmud::monster_could_attack(user, player, players_, rooms_, monsters_, spells_, items_, primitives_);
    }

    // 0044c914 and 0044c952: only active users are considered, even if queued.
    void kill_autocombat_against(int target, AutocombatState &state, PlayerRecords &players, GameSessions &sessions)
    {
        for (int user = 0; user < sessions.terminalCount(); ++user)
        {
            if (is_active_game_user(user, sessions) && is_combatting_user(user, target, state))
            {
                kill_autocombat(user, true, state, players);
            }
        }
    }

    void kill_autocombat_against_monster(int target, AutocombatState &state, PlayerRecords &players,
                                         GameSessions &sessions)
    {
        for (int user = 0; user < sessions.terminalCount(); ++user)
        {
            if (is_active_game_user(user, sessions) && is_combatting_monster(user, target, state))
            {
                kill_autocombat(user, true, state, players);
            }
        }
    }

    // 0044c990. Experience is split among queued combatants other than the source;
    // the divisor begins at one so the source's share is always reserved.
    void distribute_experience(int sourceUser, std::uint32_t amount, int targetUser, std::uint32_t targetMonster,
                               std::uint32_t roomNumber, std::uint32_t mapNumber, AutocombatState &combat,
                               ExperienceDistributionRuntime &runtime)
    {
        const bool monsterTarget = targetUser == -1 && targetMonster != 0xffff;
        const bool playerTarget = targetUser != -1 && targetMonster == 0xffff;
        if (amount == 0 || (!monsterTarget && !playerTarget))
        {
            return;
        }

        const auto directlyTargetsVictim = [&](const AutocombatEntry &entry)
        { return monsterTarget ? entry.targetMonster == targetMonster : entry.targetUser == targetUser; };
        const auto isUntargeted = [](const AutocombatEntry &entry)
        { return entry.targetUser == -1 && entry.targetMonster == 0xffff; };
        const auto isInKillRoom = [&](int user)
        {
            const auto *player = runtime.get_player(user);
            return player && player->roomNumber == roomNumber && player->mapNumber == mapNumber;
        };

        std::uint32_t shares = 1;
        const int terminals = std::min<int>(runtime.terminalCount(), static_cast<int>(combat.users.size()));
        for (int user = 0; user < terminals; ++user)
        {
            const auto &entry = combat.users[static_cast<std::size_t>(user)];
            if (directlyTargetsVictim(entry))
            {
                if (user != sourceUser && is_inside_autocombat(user, combat))
                {
                    ++shares;
                }
            }
            else if (isUntargeted(entry) && user != sourceUser && is_inside_autocombat(user, combat) &&
                     isInKillRoom(user))
            {
                ++shares;
            }
        }

        amount /= shares;
        if (amount == 0)
        {
            amount = 1;
        }
        for (int user = 0; user < terminals; ++user)
        {
            const auto &entry = combat.users[static_cast<std::size_t>(user)];
            if (directlyTargetsVictim(entry) || user == sourceUser)
            {
                if (user == sourceUser || is_inside_autocombat(user, combat))
                {
                    runtime.addExperience(user, amount, true);
                    runtime.killAutocombat(user, true, combat);
                    runtime.displayAutocombatBroken(user, false);
                }
            }
            else if (isUntargeted(entry) && (user == sourceUser || is_inside_autocombat(user, combat)) &&
                     isInKillRoom(user))
            {
                runtime.addExperience(user, amount, true);
            }
        }
    }

    void ExperienceDistributionRuntime::killAutocombat(int user, bool clampEnergy, AutocombatState &combat)
    {
        kill_autocombat(user, clampEnergy, combat, *this);
    }

    // 0044c555: consume an empty slot too. There is no empty-queue exception.
    int pop_autocombat(AutocombatState &state)
    {
        const auto user = state.queue.at(state.readCursor);
        state.queue[state.readCursor] = -1;
        if (++state.readCursor >= state.queue.size())
        {
            state.readCursor = 0;
        }
        return user;
    }

    // 0044c58d: neither deduplicates entries nor checks for a full ring.
    void push_autocombat(int user, AutocombatState &state)
    {
        state.queue.at(state.writeCursor) = user;
        if (++state.writeCursor >= state.queue.size())
        {
            state.writeCursor = 0;
        }
    }

    // 0044c85f: attack type is copied from a mutable global, not hardcoded to 5.
    void engage_autocombat(int user, int targetUser, int targetMonster, std::uint8_t casting, std::uint32_t spellId,
                           AutocombatState &state)
    {
        auto &entry = state.users.at(static_cast<std::size_t>(user));
        entry.targetUser = targetUser;
        entry.targetMonster = targetMonster;
        entry.attackType = state.attackTypeAtE4;
        entry.casting = casting;
        entry.spellId = spellId;
        push_autocombat(user, state);
    }

    // 0044c167. Restart dispatches one saved attack immediately but does not put
    // the user back into the ring queue. Its two shared attack-type values can
    // diverge when a saved backstab is no longer usable from the current state.
    bool restart_autocombat(int user, std::uint8_t casting, AutocombatState &state, PlayerRecords &players,
                            MonsterRecords &monsters, ItemRecords &items, GameSessions &sessions,
                            CombatRuntime &runtime)
    {
        if (user < 0 || static_cast<std::size_t>(user) >= state.users.size() || user > sessions.terminalCount() ||
            is_inside_autocombat(user, state))
        {
            return false;
        }

        auto &entry = state.users[static_cast<std::size_t>(user)];
        if (entry.casting != casting)
        {
            return false;
        }

        state.processing = false;
        state.restarting = true;
        state.attackTypeAtE0 = entry.attackType;
        state.attackTypeAtE4 = entry.attackType;

        if (casting == 0 && state.attackTypeAtE4 == 4)
        {
            auto *player = players.get_player(user);
            if (player && player->weaponHand != 0)
            {
                const auto *weapon = items.get_item_data(player->weaponHand);
                if (weapon && (weapon->weaponType == 1 || weapon->weaponType == 3))
                {
                    runtime.append("You cannot backstab with this weapon.\r");
                    runtime.tell_user(user);
                    state.attackTypeAtE0 = 5;
                    state.attackTypeAtE4 = 5;
                    entry.attackType = 5;
                }
            }
            if (player && (player->movementBlockAt5F6 == 0 || (player->flagsAt6F4 & 0x0004u) != 0))
            {
                state.attackTypeAtE4 = 5;
            }
        }

        if (entry.targetUser != -1)
        {
            if (!is_active_game_user(entry.targetUser, sessions))
            {
                state.processing = false;
                state.restarting = false;
                return false;
            }
            const auto *target = players.get_player(entry.targetUser);
            const auto *actor = players.get_player(user);
            if (target && actor &&
                (target->roomNumber != actor->roomNumber || target->mapNumber != actor->mapNumber ||
                 (target->movementBlockAt5F6 != 0 && (actor->flagsAt6F4 & 0x2000u) == 0)))
            {
                runtime.append("\x1b[[\x1b[1;31;40m| \b \b \b \b \b]");
                runtime.append("You do not see ");
                runtime.append(target->name);
                runtime.append(" here!\r");
                runtime.tell_user(user);
                state.restarting = false;
                return false;
            }
            if (entry.casting == 0)
            {
                runtime.attack_user_user(user, entry.targetUser, true);
            }
            else
            {
                auto *spell = runtime.alloc_get_spell_data(entry.spellId);
                if (!spell)
                {
                    state.restarting = false;
                    return false;
                }
                runtime.cast_user_target(spell, user, entry.targetUser, false, true);
                // 0044c393/0044c48e clear restart before returning the copy.
                state.restarting = false;
                runtime.free_spell_data(spell);
                return true;
            }
            state.restarting = false;
            return true;
        }

        if (entry.targetMonster != 0xffff)
        {
            const auto *target = monsters.get_monster_data(static_cast<std::uint32_t>(entry.targetMonster));
            const auto *actor = players.get_player(user);
            if (target && actor && (target->roomNumber != actor->roomNumber || target->mapNumber != actor->mapNumber))
            {
                runtime.append("You don't see your target here!\r");
                runtime.tell_user(user);
                state.restarting = false;
                return false;
            }
            if (entry.casting == 0)
            {
                runtime.attack_user_monster(user, static_cast<std::uint32_t>(entry.targetMonster));
            }
            else
            {
                auto *spell = runtime.alloc_get_spell_data(entry.spellId);
                if (!spell)
                {
                    state.restarting = false;
                    return false;
                }
                runtime.cast_monster_target(spell, user, static_cast<std::uint32_t>(entry.targetMonster), false);
                // 0044c393/0044c48e clear restart before returning the copy.
                state.restarting = false;
                runtime.free_spell_data(spell);
                return true;
            }
            state.restarting = false;
            return true;
        }

        state.restarting = false;
        return false;
    }

    // 0044c5e9: a dispatch success does not mean an attack hit or a spell existed.
    bool do_autocombat_for_user(int user, AutocombatState &state, PlayerRecords &players, GameSessions &sessions,
                                CombatRuntime &runtime)
    {
        if (user == -1 || !is_active_game_user(user, sessions))
        {
            return false;
        }
        const auto *player = players.get_player(user);
        if (!player)
        {
            return false;
        }
        if (player->healthAtB0 <= 0)
        {
            runtime.display_autocombat_broken(user, false);
            return false;
        }
        if (runtime.diagnosticsEnabled() && runtime.diagnosticMode(user) == 3)
        {
            const int previous = runtime.currentUser();
            runtime.curusr(user);
            runtime.clear_statistics();
            runtime.curusr(previous);
        }
        state.processing = true;
        auto &entry = state.users.at(static_cast<std::size_t>(user));
        state.attackTypeAtE0 = entry.attackType;
        state.attackTypeAtE4 = entry.attackType;
        if (entry.targetUser != -1)
        {
            if (!is_active_game_user(entry.targetUser, sessions))
            {
                runtime.display_autocombat_broken(user, false);
                state.processing = false;
                return false;
            }
            if (entry.casting != 0)
            {
                auto *spell = runtime.alloc_get_spell_data(entry.spellId);
                if (spell)
                {
                    runtime.cast_user_target(spell, user, entry.targetUser, false, true);
                    runtime.free_spell_data(spell);
                }
            }
            else
            {
                runtime.attack_user_user(user, entry.targetUser, true);
            }
        }
        else if (entry.targetMonster != 0xffff)
        {
            if (entry.casting != 0)
            {
                auto *spell = runtime.alloc_get_spell_data(entry.spellId);
                if (spell)
                {
                    runtime.cast_monster_target(spell, user, static_cast<std::uint32_t>(entry.targetMonster), false);
                    runtime.free_spell_data(spell);
                }
            }
            else
            {
                runtime.attack_user_monster(user, static_cast<std::uint32_t>(entry.targetMonster));
            }
        }
        else if (entry.casting != 0)
        {
            auto *spell = runtime.alloc_get_spell_data(entry.spellId);
            if (spell)
            {
                runtime.cast_no_target(spell, user, false);
                runtime.free_spell_data(spell);
            }
        }
        state.processing = false;
        if (runtime.diagnosticsEnabled() && runtime.diagnosticMode(user) == 3)
        {
            const int previous = runtime.currentUser();
            runtime.curusr(user);
            runtime.display_buffer_statistics();
            runtime.curusr(previous);
        }
        return true;
    }

    // 0044c5bb: append an end-of-pass marker, then process up to 1000 slots.
    void do_autocombat(AutocombatState &state, PlayerRecords &players, GameSessions &sessions, CombatRuntime &runtime)
    {
        push_autocombat(-2, state);
        int user = pop_autocombat(state);
        for (int count = 0; user != -2 && count < 1000; ++count)
        {
            do_autocombat_for_user(user, state, players, sessions, runtime);
            // The original consumes one more entry before checking the limit.
            user = pop_autocombat(state);
        }
    }

    // 0044c827.
    bool do_backstab_autocombat_for_user(int user, AutocombatState &state, PlayerRecords &players,
                                         GameSessions &sessions, CombatRuntime &runtime)
    {
        if (user == -1)
        {
            return false;
        }
        const auto &entry = state.users.at(static_cast<std::size_t>(user));
        if (entry.attackType != 4 || entry.casting != 0)
        {
            return false;
        }
        return do_autocombat_for_user(user, state, players, sessions, runtime);
    }

    // 0044cd97: unlike the normal pass, non-backstab users are explicitly requeued.
    void do_backstab_autocombat(AutocombatState &state, PlayerRecords &players, GameSessions &sessions,
                                CombatRuntime &runtime)
    {
        push_autocombat(-2, state);
        int user = pop_autocombat(state);
        for (int count = 0; user != -2 && count < 1000; ++count)
        {
            if (user != -1 && !do_backstab_autocombat_for_user(user, state, players, sessions, runtime))
            {
                push_autocombat(user, state);
            }
            user = pop_autocombat(state);
        }
    }

    // 0042b800. All products are reduced to 32 bits BEFORE signed division.
    AttackResult *calculate_attack(FighterView *attacker, const FighterView *defender, const AutocombatState &state,
                                   AttackResult &result, RandomSource &random)
    {
        result = {};
        if (!attacker || !defender)
        {
            return nullptr;
        }
        std::int32_t accuracyAdjustment = 0;
        std::int32_t damagePercent = 0;
        switch (state.attackTypeAtE4)
        {
        case 2:
            damagePercent = 33;
            break;
        case 3:
            damagePercent = 66;
            break;
        case 4:
            attacker->criticalChance = 0;
            break;
        case 6:
            accuracyAdjustment = -15;
            damagePercent = 10;
            attacker->criticalChance = 0;
            break;
        case 7:
            accuracyAdjustment = -25;
            damagePercent = 20;
            attacker->criticalChance = 0;
            break;
        case 8:
            accuracyAdjustment = -75;
            damagePercent = 125;
            attacker->criticalChance = 0;
            break;
        default:
            break;
        }
        accuracyAdjustment = addSigned32(accuracyAdjustment, defender->attackerModifierAt248);
        if (damagePercent != 0)
        {
            attacker->minimumDamage = multiplySigned32(damagePercent + 100, attacker->minimumDamage) / 100;
            attacker->maximumDamage = multiplySigned32(damagePercent + 100, attacker->maximumDamage) / 100;
        }
        result.attackerValueAt14 = attacker->valueAt14;
        const auto hitRoll = random.genrdn(1, 100);
        std::int32_t hitChance;
        if (defender->defensiveChanceAt20 < 0 &&
            random.genrdn(0, 100) > addSigned32(defender->defensiveChanceAt20, 100))
        {
            hitChance = 99;
        }
        else if (state.attackTypeAtE4 == 4)
        {
            hitChance = subtractSigned32(attacker->attackRating, defender->defenseRating);
        }
        else
        {
            const auto rating = addSigned32(attacker->attackRating, accuracyAdjustment);
            const auto divisor = (multiplySigned32(rating, rating) / 14) / 10;
            if (divisor == 0)
            {
                hitChance = 5;
            }
            else
            {
                const auto defense = addSigned32(defender->defenseRating, defender->defenseBonus);
                hitChance = subtractSigned32(100, divideSigned32(multiplySigned32(defense, defense), divisor));
            }
        }
        hitChance = std::clamp(hitChance, 10, 99);
        if (attacker->criticalChance > 40)
        {
            attacker->criticalChance = (attacker->criticalChance - 40) / 3 + 40;
        }
        if (hitRoll < hitChance)
        {
            // This random call happens even when criticalChance is zero.
            if (random.genrdn(0, 100) < attacker->criticalChance && state.attackTypeAtE4 != 7 &&
                state.attackTypeAtE4 != 6)
            {
                result.outcome = 4;
                attacker->minimumDamage = multiplySigned32(attacker->maximumDamage, 2);
                attacker->maximumDamage = multiplySigned32(attacker->maximumDamage, 4);
            }
            if (attacker->maximumDamage < attacker->minimumDamage)
            {
                attacker->maximumDamage = attacker->minimumDamage;
            }
            const auto spread = addSigned32(subtractSigned32(attacker->maximumDamage, attacker->minimumDamage), 1);
            const auto damageRoll = random.genrdn(0, spread);
            result.damage = subtractSigned32(addSigned32(damageRoll, attacker->minimumDamage), defender->armor / 10);
            std::int32_t defenseChance = 0;
            if (attacker->attackRating > 8)
            {
                defenseChance =
                    divideSigned32(multiplySigned32(defender->defensiveChanceAt20, 10), attacker->attackRating / 8);
            }
            defenseChance = std::min(defenseChance, 95); // no lower bound in DLL
            if (state.attackTypeAtE4 == 4)
            {
                defenseChance /= 5;
            }
            if (state.attackTypeAtE4 == 6)
            {
                result.damage = multiplySigned32(result.damage, 3);
            }
            else if (state.attackTypeAtE4 == 7)
            {
                result.damage = multiplySigned32(result.damage, 5);
            }
            if (defender->defensiveChanceAt20 > 0 && random.genrdn(0, 100) < defenseChance)
            {
                result.outcome = 3;
                result.damage = 0;
                return &result; // damageCopy remains its reset value
            }
            if (result.damage <= 0)
            {
                result.damage = 0;
                result.outcome = 1;
            }
            else
            {
                if (result.outcome != 4)
                {
                    result.outcome = 2;
                }
                result.defenderValueAt10 = defender->valueAt10;
            }
        }
        result.damageCopy = result.damage;
        return &result;
    }

    // 0044e859: first matching pair controls the status; preserve list ordering.
    std::uint8_t already_evil(int user, int otherUser, const EvilEntry *head)
    {
        for (auto *entry = head; entry; entry = entry->next)
        {
            if (entry->user != user || entry->otherUser != otherUser)
            {
                continue;
            }
            if ((entry->flags & 1) == 0)
            {
                return 1;
            }
            return (entry->flags & 2) != 0 ? 3 : 2;
        }
        return 0;
    }

    // 0044e45f: reversed relationship is queried first. Result is 0, 1 or 2.
    std::uint8_t should_give_evil(int user, int otherUser, const EvilEntry *head)
    {
        if (already_evil(otherUser, user, head) != 0)
        {
            return 0;
        }
        const auto status = already_evil(user, otherUser, head);
        if (status == 0)
        {
            return 2;
        }
        return status == 1 ? 0 : 1;
    }

    // 0044e89f: unlike already_evil, continue past matches without the flag.
    bool evil_for_robbing(int user, int otherUser, const EvilEntry *head)
    {
        for (auto *entry = head; entry; entry = entry->next)
        {
            if (entry->user == user && entry->otherUser == otherUser && (entry->flags & 1) != 0)
            {
                return true;
            }
        }
        return false;
    }

    // 0044e8d7: this is a predicate; it does not itself print a star.
    bool display_evil_star(int user, int otherUser, const EvilEntry *head)
    {
        for (auto *entry = head; entry; entry = entry->next)
        {
            if (entry->user == user && entry->otherUser == otherUser && (entry->flags & 2) != 0)
            {
                return false;
            }
        }
        return true;
    }

    // 0044f06e: any nonzero +0xc value counts, including negative values.
    bool is_in_retaliation(int user, const EvilEntry *head)
    {
        for (auto *entry = head; entry; entry = entry->next)
        {
            if (entry->user == user && entry->retaliationAt0C != 0)
            {
                return true;
            }
        }
        return false;
    }

    MessageCache::MessageCache(std::uint32_t maxSlotIndex, MessageTable &table)
        : maxSlotIndex_(maxSlotIndex), table_(table), slots_(maxSlotIndex + 1)
    {
        if (maxSlotIndex == 0)
        {
            throw std::invalid_argument("message cache needs slots");
        }
    }

    bool MessageCache::saveIfDirty(MessageRecord &record)
    {
        // save_message_from_buffer (0x00433570) checks byte +0xfa.
        if (record.number == 0 || record.trailing[8] == 0)
        {
            return false;
        }
        record.trailing[8] = 0;
        table_.save(record);
        return true;
    }

    // 00433558: WGS ptrblok returns the low-WORD slot address without checking
    // capacity. Internal mutation callers below keep the owned-cache guard.
    MessageRecord *MessageCache::mem_get_message(std::uint16_t slot)
    {
        const auto base = reinterpret_cast<std::uintptr_t>(slots_.data());
        return reinterpret_cast<MessageRecord *>(base + std::uintptr_t(slot) * sizeof(MessageRecord));
    }

    bool MessageCache::save_message_from_buffer(std::uint16_t slot)
    {
        auto *record = slot < slots_.size() ? mem_get_message(slot) : nullptr;
        return record && saveIfDirty(*record);
    }

    // 00433613: load directly into the selected slot. A failed adapter is allowed
    // to modify it, and occupancy is repaired from that post-call record number.
    MessageRecord *MessageCache::load_message_into_buffer(std::uint32_t number, std::uint16_t slot)
    {
        auto *record = slot < slots_.size() ? mem_get_message(slot) : nullptr;
        if (!record)
        {
            return nullptr;
        }
        if (record->number != 0)
        {
            --occupied_;
        }
        const bool found = table_.load(number, *record);
        if (found)
        {
            ++occupied_;
            table_.finishLoad();
            return record;
        }
        if (record->number != 0)
        {
            ++occupied_;
        }
        table_.finishLoad();
        return nullptr;
    }

    void MessageCache::resetHostStorage()
    {
        std::fill(slots_.begin(), slots_.end(), MessageRecord{});
        lastUsedSlot_ = 0xffffffffu;
        hits_ = misses_ = occupied_ = 0;
    }

    // 0043160e.
    void MessageCache::clear_message(std::uint16_t slot, EnergyDiagnostics &diagnostics)
    {
        auto *record = slot < slots_.size() ? mem_get_message(slot) : nullptr;
        if (!record)
        {
            diagnostics.shocst("Error with message", "Message NULL");
            return;
        }
        *record = {};
    }

    // 00431761: clearing does not adjust occupancy, hit/miss counts or last-used.
    void MessageCache::clear_messages_to_null(EnergyDiagnostics &diagnostics)
    {
        clear_messages_to_null(static_cast<std::int32_t>(maxSlotIndex_), diagnostics);
    }

    void MessageCache::clear_messages_to_null(const std::int32_t &maximum, EnergyDiagnostics &diagnostics)
    {
        clear_native_cache_slots(maximum,
                                 [this, &diagnostics](std::uint16_t slot) { clear_message(slot, diagnostics); });
    }

    MessageRecord *MessageCache::get_message_data(std::uint32_t number)
    {
        if (number == 0)
        {
            return nullptr;
        }

        const std::uint32_t firstSlot = number % maxSlotIndex_;
        std::optional<std::uint32_t> emptySlot;
        for (std::uint32_t slot = firstSlot; slot <= maxSlotIndex_; ++slot)
        {
            if (slots_[slot].number == number)
            {
                lastUsedSlot_ = slot;
                ++hits_;
                return &slots_[slot];
            }
            if (slots_[slot].number == 0)
            {
                emptySlot = slot;
                break;
            }
        }

        ++misses_;
        std::uint32_t replacement = emptySlot.value_or(firstSlot);
        if (replacement == lastUsedSlot_)
        {
            ++replacement;
            if (replacement > maxSlotIndex_)
            {
                replacement = firstSlot;
            }
        }

        save_message_from_buffer(static_cast<std::uint16_t>(replacement));
        auto *loaded = load_message_into_buffer(number, static_cast<std::uint16_t>(replacement));
        if (!loaded)
        {
            return nullptr;
        }
        lastUsedSlot_ = replacement;
        return loaded;
    }

    void decode_text_block_in_place(TextBlockRecord *record)
    {
        if (!record)
        {
            return;
        }
        for (auto *cursor = record->encodedText; *cursor != '\0'; ++cursor)
        {
            const auto value = static_cast<std::uint8_t>(*cursor);
            *cursor = static_cast<char>(value - 0x20);
        }
    }

    // 0043379c. The DLL writes the requested key into its caller's record before
    // Btrieve acquire 9, decodes that record even on a failed seek, and clears its
    // final byte before comparing the acquired block number with the request.
    int get_text_block_into(TextBlockTable &table, std::uint32_t number, std::uint16_t part,
                            TextBlockRecord *destination)
    {
        if (!destination)
        {
            return 0;
        }
        destination->number = number;
        destination->partNumber = part;
        const bool found = table.seekAtOrAfter(number, part, *destination);
        // TODO: native decoding scans before it writes this final NUL. A malformed
        // unterminated record can overrun 0x7e8 bytes; this remains bounded here.
        destination->encodedText[sizeof destination->encodedText - 1] = '\0';
        decode_text_block_in_place(destination);
        destination->encodedText[sizeof destination->encodedText - 1] = '\0';
        return found && destination->number == number ? 1 : 0;
    }

    std::optional<DecodedTextBlock> get_text_block(TextBlockTable &table, std::uint32_t number, std::uint16_t part)
    {
        TextBlockRecord encoded{};
        if (get_text_block_into(table, number, part, &encoded) == 0)
        {
            return std::nullopt;
        }
        std::size_t length = 0;
        while (length < sizeof encoded.encodedText && encoded.encodedText[length] != '\0')
        {
            ++length;
        }
        std::string text(encoded.encodedText, length);
        return DecodedTextBlock{encoded.number, encoded.partNumber, encoded.linkTo, std::move(text)};
    }

    std::uint8_t perform_text_block_as_special_command(int user, std::uint32_t blockNumber, TextBlockTable &blocks,
                                                       ActionExecutor &actions, CommandTrace *trace)
    {
        auto *record = acquire_text_block_buffer(blocks.textBlockBuffers());

        struct ReturnBuffer
        {
                TextBlockRecord *&record;
                TextBlockBufferPool &pool;

                ~ReturnBuffer()
                {
                    release_text_block_buffer(record, pool);
                }
        } returned{record, blocks.textBlockBuffers()};

        std::uint8_t lastResult = 0;
        int lineNumber = 1;
        if (!record)
        {
            return lastResult;
        }

        // The original owns one mutable 0x7e8 record across all 50 acquisitions.
        // Bytes after an embedded NUL remain observable after 00471e18 overwrites
        // that terminator with LF. Never invent adjacent allocator bytes at +0x7e8.
        char *const limit = record->encodedText + sizeof record->encodedText;
        const auto requireByte = [limit](const char *cursor)
        {
            if (cursor == limit)
            {
                throw std::out_of_range("Native text-action scan requires bytes beyond its supplied record");
            }
        };
        for (std::uint16_t part = 0; part < 50; ++part)
        {
            if (!get_text_block_into(blocks, blockNumber, part, record))
            {
                break;
            }
            if (record->number != blockNumber)
            {
                break;
            }
            char *line = record->encodedText;
            while (true)
            {
                char *end = line;
                while (true)
                {
                    requireByte(end);
                    if (*end == '\0' || *end == '\n')
                    {
                        break;
                    }
                    ++end;
                }
                if (*end != '\0')
                {
                    *end = '\0';
                }
                // The native DEBUG byte is read anew for each line. An explicit
                // trace is a caller-provided observation override.
                auto *currentTrace = trace ? trace : actions.textActionTrace(user);
                if (currentTrace)
                {
                    currentTrace->actionLine(user, lineNumber++, line);
                }
                lastResult = actions.performMatchedActionBuffer(user, line);
                if (lastResult == 1)
                {
                    return lastResult; // Leave the split NUL intact.
                }

                *end = '\n'; // Includes a former terminating NUL, not only LF.
                line = end + 1;
                auto *colon = line;
                while (true)
                {
                    requireByte(colon);
                    if (*colon == '\0' || *colon == ':')
                    {
                        break;
                    }
                    ++colon;
                }
                if (*colon == '\0')
                {
                    break;
                }
            }
        }
        return lastResult;
    }

    std::uint8_t perform_special_command(int user, std::uint32_t blockNumber, TextBlockTable &blocks,
                                         InputMatcher &input, ActionExecutor &actions, CommandTrace *trace)
    {
        auto *record = acquire_text_block_buffer(blocks.textBlockBuffers());

        struct ReturnBuffer
        {
                TextBlockRecord *&record;
                TextBlockBufferPool &pool;

                ~ReturnBuffer()
                {
                    release_text_block_buffer(record, pool);
                }
        } returned{record, blocks.textBlockBuffers()};

        std::uint8_t lastResult = 0;
        input.reset(); // rstrin() in the DLL
        if (!record)
        {
            return lastResult;
        }

        // The original lends the same mutable 0x7e8 record to every text part and
        // to perform_matched_action. Replacing a trailing NUL with LF can expose
        // bytes later in that record; never invent allocator bytes past its end.
        char *const limit = record->encodedText + sizeof record->encodedText;
        const auto requireByte = [limit](const char *cursor)
        {
            if (cursor == limit)
            {
                throw std::out_of_range("Native special-command scan requires bytes beyond its supplied record");
            }
        };
        const auto findColon = [&requireByte](char *cursor) -> char *
        {
            for (;;)
            {
                requireByte(cursor);
                if (*cursor == ':')
                {
                    return cursor;
                }
                if (*cursor == '\0')
                {
                    return nullptr;
                }
                ++cursor;
            }
        };
        for (std::uint16_t part = 0; part < 50; ++part)
        {
            if (!get_text_block_into(blocks, blockNumber, part, record))
            {
                break;
            }
            if (record->number != blockNumber)
            {
                break;
            }
            char *pattern = record->encodedText;
            char *colon = findColon(pattern);
            if (!colon)
            {
                continue;
            }
            *colon = '\0';
            auto *currentTrace = trace ? trace : actions.textActionTrace(user);
            if (currentTrace)
            {
                currentTrace->inputPattern(user, pattern);
            }
            bool matched = input.matches(pattern);
            char *action = colon + 1;
            for (;;)
            {
                if (matched)
                {
                    char *end = action;
                    while (true)
                    {
                        requireByte(end);
                        if (*end == '\0' || *end == '\n')
                        {
                            break;
                        }
                        ++end;
                    }
                    if (*end != '\0')
                    {
                        *end = '\0';
                    }
                    lastResult = actions.performMatchedActionBuffer(user, action);
                    if (lastResult == 1)
                    {
                        return lastResult;
                    }
                    *end = '\n'; // Native 00471B30 also overwrites an old NUL.
                }
                pattern = action;
                while (true)
                {
                    requireByte(pattern);
                    if (*pattern == '\0' || *pattern == '\n')
                    {
                        break;
                    }
                    ++pattern;
                }
                if (*pattern != '\0')
                {
                    ++pattern;
                }
                action = findColon(pattern);
                if (!action)
                {
                    break;
                }
                *action = '\0';
                ++action;
                currentTrace = trace ? trace : actions.textActionTrace(user);
                if (currentTrace)
                {
                    currentTrace->inputPattern(user, pattern);
                }
                matched = input.matches(pattern);
            }
        }
        return lastResult;
    }

} // namespace wccmmud

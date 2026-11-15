#include "equipment_methods.hpp"

#include <algorithm>
#include <iterator>
#include <stdexcept>
#include <string>

namespace wccmmud
{
    namespace
    {
        template <class HasAbility> bool blockedByLegalLevel(std::uint8_t level, HasAbility has)
        {
            if (level < 2)
            {
                return has(98) || has(97);
            }
            if (level < 6)
            {
                return has(97) || has(111) || has(112);
            }
            if (level < 8)
            {
                return has(98) || has(110) || has(112);
            }
            return false;
        }

        const ItemRecord *requireReload(ItemRecords &items, std::uint32_t number)
        {
            const auto *item = items.get_item_data(number);
            if (!item)
            {
                throw std::runtime_error("Item disappeared during eligibility lookup");
            }
            return item;
        }

        std::int16_t signedWord(std::uint16_t bits)
        {
            return static_cast<std::int16_t>(bits < 0x8000 ? static_cast<int>(bits) : static_cast<int>(bits) - 0x10000);
        }

        std::int32_t signedDword(std::uint32_t bits)
        {
            if (bits <= 0x7fffffffu)
            {
                return static_cast<std::int32_t>(bits);
            }
            return static_cast<std::int32_t>(static_cast<std::int64_t>(bits) - 0x100000000LL);
        }
    } // namespace

    // 0044e390: ordered SIGNED score thresholds; result is the byte in AL.
    std::uint8_t get_legal_level(std::int32_t score)
    {
        if (score < -200)
        {
            return 7;
        }
        if (score < -50)
        {
            return 6;
        }
        if (score < 30)
        {
            return 0;
        }
        if (score < 40)
        {
            return 1;
        }
        if (score < 80)
        {
            return 2;
        }
        if (score < 120)
        {
            return 3;
        }
        if (score < 210)
        {
            return 4;
        }
        return 5;
    }

    // 0041f1eb. The return is armour rating; damageResistance receives the second
    // accumulated value used by the status display.
    std::int32_t get_armour_rating(PlayerRecord *player, std::int32_t &damageResistance, ItemRecords &items,
                                   UserAbilities &abilities)
    {
        damageResistance = 0;
        if (!player)
        {
            return 0;
        }

        std::uint32_t ratingBits = 0;
        std::uint32_t resistanceBits = 0;
        if (player->weaponHand != 0)
        {
            const auto *weapon = items.get_item_data(player->weaponHand);
            if (weapon)
            {
                ratingBits += weapon->armourRatingAt342;
            }
        }

        bool hasTypes3Through6 = false;
        bool hasType7 = false;
        bool hasType8 = false;
        bool hasType9 = false;
        for (auto &itemNumber : player->wornItems)
        {
            if (itemNumber == 0)
            {
                continue;
            }
            const auto *item = items.get_item_data(itemNumber);
            if (!item)
            {
                itemNumber = 0;
                continue;
            }
            if (item->typeAt2F4 != 0)
            {
                continue;
            }
            ratingBits += item->armourRatingAt342;
            resistanceBits += item->damageResistanceAt39C;
            if (item->armourType >= 3 && item->armourType <= 6)
            {
                hasTypes3Through6 = true;
            }
            else if (item->armourType == 7)
            {
                hasType7 = true;
            }
            else if (item->armourType == 8)
            {
                hasType8 = true;
            }
            else if (item->armourType == 9)
            {
                hasType9 = true;
            }
        }

        auto modifier = abilities.get_user_ability_value(10, -1, player, 0, nullptr);
        if (modifier != 0)
        {
            if (hasType9)
            {
                modifier /= 4;
            }
            else if (hasType7 || hasType8)
            {
                modifier /= 3;
            }
            else if (hasTypes3Through6)
            {
                modifier /= 2;
            }
            ratingBits += static_cast<std::uint32_t>(modifier) * 10u;
        }

        std::int32_t secondary = 0;
        const auto resistanceModifier = abilities.get_user_ability_value(7, -1, player, 2, &secondary);
        resistanceBits += static_cast<std::uint32_t>(resistanceModifier);
        ratingBits += static_cast<std::uint32_t>(secondary) * 10u;
        damageResistance = signedDword(resistanceBits);
        const auto rating = signedDword(ratingBits);
        return rating < 0 ? 0 : rating;
    }

    // 0042029b: appends a partial error prefix but does not send it to a user.
    bool user_can_use_spell(const PlayerRecord *player, const SpellRecord *spell, ClassRecords &classes,
                            SpellRecords &spells, EquipmentUseState &state, BufferedGameOutput &output)
    {
        if (!player || !spell)
        {
            return false;
        }
        const auto *profession = classes.get_class_data(player->classId);
        if (!profession)
        {
            return false;
        }
        if (spell->requiredMagicType != 0 &&
            (profession->magicType != spell->requiredMagicType || profession->magicLevel < spell->requiredMagicLevel))
        {
            return false;
        }
        if (spell->requiredLevel > player->level)
        {
            state.spellTooPowerful = 1;
            output.append("This spell is too powerful for you - ");
            return false;
        }
        return !blockedByLegalLevel(get_legal_level(player->legalScore), [&](std::uint32_t ability)
                                    { return spell_has_ability(ability, 0, spell, spells); });
    }

    // 0041fced: retain early exits and repeated lookups; this is not a single
    // declarative permission predicate because it also changes shared output.
    bool user_can_use(const PlayerRecord *player, const ItemRecord *item, PlayerRecords &players, SpellRecords &spells,
                      RaceRecords &races, ClassRecords &classes, ItemRecords &items, EquipmentUseState &state,
                      BufferedGameOutput &output)
    {
        state.spellTooPowerful = 0;
        if (!player || !item)
        {
            return false;
        }
        const auto *profession = classes.get_class_data(player->classId);
        if (!profession)
        {
            return false;
        }
        const auto number = item->number;
        constexpr std::uint32_t type11Classes[]{1, 2, 3, 4, 9}; // DLL 0047d7f0
        if (item->typeAt2F4 == 11 &&
            std::find(std::begin(type11Classes), std::end(type11Classes), player->classId) == std::end(type11Classes))
        {
            return false;
        }
        if (blockedByLegalLevel(get_legal_level(player->legalScore),
                                [&](std::uint32_t ability) { return item_has_ability(ability, 0, item, items); }))
        {
            return false;
        }

        bool explicitMatch = false;
        bool restricted = false;
        bool matched = false;
        for (const auto id : item->allowedClasses)
        {
            if (id == 0)
            {
                continue;
            }
            restricted = true;
            if (id == player->classId)
            {
                matched = explicitMatch = true;
            }
        }
        if (restricted && !matched)
        {
            return false;
        }
        restricted = matched = false;
        for (const auto id : item->allowedRaces)
        {
            if (id == 0)
            {
                continue;
            }
            restricted = true;
            if (id == player->raceId)
            {
                matched = explicitMatch = true;
            }
        }
        if (restricted && !matched)
        {
            return false;
        }
        if (user_has_ability(51, -1, player, players, spells, races, classes, items))
        {
            item = requireReload(items, number);
            for (const auto ability : item->abilityIds)
            {
                if (ability == 28)
                {
                    return false;
                }
            }
        }
        item = requireReload(items, number);
        for (std::size_t i = 0; i < 20; ++i)
        {
            if (item->abilityIds[i] == 135 && player->level < item->abilityValues[i])
            {
                return false;
            }
            if (item->abilityIds[i] == 136 && player->level > item->abilityValues[i])
            {
                return false;
            }
        }
        // This return bypasses BOTH category restrictions and scroll spell checks.
        if (explicitMatch)
        {
            return true;
        }

        bool allowed = true;
        if (item->typeAt2F4 == 0)
        {
            allowed = profession->armourCategory >= item->armourType;
            if (allowed &&
                (profession->weaponCategory == 0 || profession->weaponCategory == 2 || profession->weaponCategory == 4))
            {
                allowed = item->equipRequirementAt398 != 12;
            }
        }
        else if (item->typeAt2F4 == 1)
        {
            allowed = false;
            if (item->weaponType >= 0 && item->weaponType <= 3)
            {
                const int category = profession->weaponCategory;
                if (category == 9)
                {
                    allowed = std::find(state.category9Weapons.begin(), state.category9Weapons.end(), item->number) !=
                              state.category9Weapons.end();
                }
                else if (category >= 0 && category <= 8)
                {
                    constexpr unsigned masks[]{0x191, 0x1a2, 0x154, 0x168};
                    allowed = (masks[item->weaponType] & (1u << category)) != 0;
                }
            }
        }
        for (std::size_t i = 0; !allowed && i < 20; ++i)
        {
            if (item->abilityIds[i] == 59 && player->classId == item->abilityValues[i])
            {
                allowed = true;
            }
        }
        if (allowed && item->typeAt2F4 == 9)
        {
            // No break on failure: the LAST ability-42 spell decides the result.
            for (std::size_t i = 0; i < 20; ++i)
            {
                if (item->abilityIds[i] != 42)
                {
                    continue;
                }
                const auto id = static_cast<std::uint32_t>(static_cast<std::int32_t>(item->abilityValues[i]));
                const auto *spell = spells.get_spell_data(id);
                allowed = user_can_use_spell(player, spell, classes, spells, state, output);
                output.clrprf();
            }
        }
        return allowed;
    }

    // 0044b23c: HP words wrap, and every matching ability entry contributes.
    void equip_apply_item_abilities(int user, PlayerRecord *player, const ItemRecord *item, PlayerRecords &players,
                                    EquipmentAbilitySpellCallbacks *callbacks)
    {
        if (!player || !item)
        {
            return;
        }
        for (std::size_t i = 0; i < 20; ++i)
        {
            if (item->abilityIds[i] == 88)
            {
                player->maximumHitPoints =
                    static_cast<std::uint16_t>(player->maximumHitPoints + item->abilityValues[i]);
                player->healthAtB0 =
                    signedWord(static_cast<std::uint16_t>(player->healthAtB0 + item->abilityValues[i]));
            }
            else if (item->abilityIds[i] == 160)
            {
                const auto spell = static_cast<std::int32_t>(item->abilityValues[i]);
                if (callbacks)
                {
                    callbacks->add(user, spell);
                }
                else
                {
                    add_spell_to_spellbook(user, static_cast<std::uint32_t>(spell), players);
                }
            }
        }
    }

    // 0044b2a5: user is unused in the DLL. Purging a granted spell does not check
    // whether it was already learned or granted by another equipped item.
    void unequip_apply_item_abilities(int /*user*/, PlayerRecord *player, const ItemRecord *item,
                                      EquipmentAbilitySpellCallbacks *callbacks)
    {
        if (!player || !item)
        {
            return;
        }
        for (std::size_t i = 0; i < 20; ++i)
        {
            if (item->abilityIds[i] == 88)
            {
                player->maximumHitPoints =
                    static_cast<std::uint16_t>(player->maximumHitPoints - item->abilityValues[i]);
                player->healthAtB0 =
                    signedWord(static_cast<std::uint16_t>(player->healthAtB0 - item->abilityValues[i]));
            }
            else if (item->abilityIds[i] == 160)
            {
                const auto spell = static_cast<std::int32_t>(item->abilityValues[i]);
                if (callbacks)
                {
                    callbacks->purge(*player, spell);
                }
                else
                {
                    purge_spell_from_spellbook(*player, static_cast<std::uint32_t>(spell));
                }
            }
        }
    }

    // 00414b38: worn items apply removal effects before output; the weapon does
    // output before removal effects. Keep that difference and both item lookups.
    void update_allowed_worn_items(PlayerRecord &player, int user, PlayerRecords &players, SpellRecords &spells,
                                   RaceRecords &races, ClassRecords &classes, ItemRecords &items,
                                   EquipmentUseState &state, BufferedGameOutput &output,
                                   WornItemEligibility *eligibility)
    {
        const auto canUse = [&](const ItemRecord *item)
        {
            return eligibility ? eligibility->userCanUse(player, *item)
                               : user_can_use(&player, item, players, spells, races, classes, items, state, output);
        };
        const auto tellRemoved = [&](const ItemRecord *item)
        {
            output.append(std::string("Your ") + item->name + " has been removed.\r");
            output.tell_user(user);
        };
        for (auto &id : player.wornItems)
        {
            if (id == 0)
            {
                continue;
            }
            const auto *item = items.get_item_data(id);
            if (!item)
            {
                id = 0;
            }
            else if (!canUse(item))
            {
                item = requireReload(items, id);
                unequip_apply_item_abilities(user, &player, item);
                tellRemoved(item);
                id = 0;
            }
        }
        if (player.weaponHand != 0)
        {
            const auto *item = items.get_item_data(player.weaponHand);
            if (!item)
            {
                player.weaponHand = 0;
            }
            else if (!canUse(item))
            {
                item = requireReload(items, player.weaponHand);
                tellRemoved(item);
                unequip_apply_item_abilities(user, &player, item);
                player.weaponHand = 0;
            }
        }
    }

    // 0041c846. The empty destination slot is selected before any conflicting
    // equipment is removed, which can intentionally leave an earlier hole.
    std::uint8_t wear_armour(int user, const char *query, ItemRecord *suppliedItem, MultipleOptions &options,
                             WearArmourRuntime &runtime)
    {
        auto *player = runtime.get_player(user);
        if (!query || !player)
        {
            return 1;
        }

        // The DLL prints the clear-line and the bright-red prefixes as two prf calls for the not-found and
        // may-not-be-worn refusals, and one combined prf (the 1;31m variant) for the other refusals.
        constexpr auto brightRed = "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";
        constexpr auto clearBrightRed = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                        "\x1b[[\x1b[1;31m| \b \b \b \b]";
        constexpr auto clearYellow = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                     "\x1b[[\x1b[0;33m| \b \b \b \b]";
        constexpr auto clearLine = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";

        std::size_t emptySlot = 20;
        for (std::size_t slot = 0; slot < 20; ++slot)
        {
            if (player->wornItems[slot] == 0)
            {
                emptySlot = slot;
                break;
            }
        }
        if (emptySlot == 20)
        {
            runtime.append("You have no more room to wear that item!\r");
            runtime.tell_user(user);
            return 0;
        }

        std::int32_t uses = 0;
        if (!suppliedItem)
        {
            std::int32_t matchedWords = 0;
            std::uint8_t inventorySlot = 0;
            std::int32_t matchCount = 0;
            suppliedItem =
                runtime.findWearableInventoryItem(user, query, uses, matchedWords, inventorySlot, matchCount, 8);
            terminate_multiple_matches(1, options, runtime);
        }
        if (!suppliedItem)
        {
            runtime.append(clearLine);
            runtime.append(brightRed);
            runtime.append("You do not have any " + std::string(query) + ".\r");
            runtime.tell_user(user);
            runtime.calculateSecondaryStats(user, 2);
            return 0;
        }

        const auto requirement = suppliedItem->equipRequirementAt398;
        const auto itemNumber = suppliedItem->number;
        if (requirement == 0)
        {
            runtime.append(clearLine);
            runtime.append(brightRed);
            runtime.append(std::string(suppliedItem->name) + " may not be worn!\r");
            runtime.tell_user(user);
            runtime.calculateSecondaryStats(user, 2);
            return 0;
        }
        if (!runtime.userCanUse(*player, *suppliedItem))
        {
            runtime.append(clearBrightRed);
            runtime.append("You may not wear that item!\r");
            runtime.tell_user(user);
            runtime.calculateSecondaryStats(user, 2);
            return 0;
        }

        const auto isFirstPair = [](std::uint8_t value) { return value == 4 || value == 13; };
        const auto isSecondPair = [](std::uint8_t value) { return value == 14 || value == 17; };
        const auto conflicts = [&](std::uint8_t existing)
        {
            return existing == requirement || existing == 1 || (isFirstPair(requirement) && isFirstPair(existing)) ||
                   (isSecondPair(requirement) && isSecondPair(existing));
        };
        const auto announceRemoval = [&](const ItemRecord &existing, bool flushUser)
        {
            runtime.append(clearYellow);
            runtime.append(std::string(player->name) + " removes " + existing.name + "!\r");
            runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 0, 1, 1, 0xff);
            runtime.append(clearLine);
            runtime.append("You have removed " + std::string(existing.name) + ".\r");
            if (flushUser)
            {
                runtime.tell_user(user);
            }
        };
        const auto removeSlot = [&](std::size_t slot, const ItemRecord &existing, bool flushUser)
        {
            unequip_apply_item_abilities(user, player, &existing);
            player->wornItems[slot] = 0;
            player->wornItemUsesAt67C[slot] = 0;
            announceRemoval(existing, flushUser);
        };

        std::uint8_t firstPairCount = 0;
        std::uint8_t secondPairCount = 0;
        for (std::size_t slot = 0; slot < 20; ++slot)
        {
            if (player->wornItems[slot] == 0)
            {
                continue;
            }
            const auto *existing = runtime.get_item_data(player->wornItems[slot]);
            if (!existing)
            {
                player->wornItems[slot] = 0;
                player->wornItemUsesAt67C[slot] = 0;
                continue;
            }
            const auto existingRequirement = existing->equipRequirementAt398;
            if (!conflicts(existingRequirement))
            {
                continue;
            }

            const bool special = isFirstPair(existingRequirement) || isSecondPair(existingRequirement);
            if (special)
            {
                ++firstPairCount;
                ++secondPairCount;
                if (item_has_ability(82, 0, existing, runtime) || item_has_ability(83, 0, existing, runtime))
                {
                    return 0;
                }

                const bool overFirstPair = firstPairCount >= 2 && isFirstPair(existingRequirement);
                const bool overSecondPair = secondPairCount >= 2 && isSecondPair(existingRequirement);
                if (overFirstPair || overSecondPair)
                {
                    removeSlot(slot, *existing, true);
                    --firstPairCount;
                    runtime.calculateSecondaryStats(user, 2);
                }
                else if (existing->number == itemNumber)
                {
                    removeSlot(slot, *existing, true);
                    runtime.calculateSecondaryStats(user, 2);
                }
                continue;
            }

            if (item_has_ability(82, 0, existing, runtime) || item_has_ability(83, 0, existing, runtime))
            {
                runtime.append("You are already wearing " + std::string(existing->name) +
                               " and it may not be removed.\r");
                runtime.tell_user(user);
                return 0;
            }
            // The DLL flushes to the user after this removal too.
            removeSlot(slot, *existing, true);
        }

        if (requirement == 12 && player->weaponHand != 0)
        {
            const auto *weapon = runtime.get_item_data(player->weaponHand);
            if (weapon && (weapon->weaponType == 1 || weapon->weaponType == 3))
            {
                runtime.append(clearBrightRed);
                runtime.append("You may not wear an off-hand item while you have "
                               "a 2-handed weapon readied.\r");
                runtime.tell_user(user);
                return 0;
            }
        }

        if (runtime.isInsideAutocombat(user))
        {
            runtime.displayAutocombatBroken(user, true);
        }
        runtime.killAutocombat(user, true);
        player->wornItems[emptySlot] = itemNumber;
        player->wornItemUsesAt67C[emptySlot] = static_cast<std::int16_t>(uses);

        runtime.append(clearYellow);
        if (const auto *item = runtime.get_item_data(itemNumber))
        {
            equip_apply_item_abilities(user, player, item, runtime);
            runtime.append(std::string(player->name) + " wears " + item->name + "!\r");
            runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 0, 1, 1, 0xff);
            runtime.append(clearLine);
            runtime.append("You are now wearing " + std::string(item->name) + ".\r");
        }
        runtime.tell_user(user);
        runtime.calculateSecondaryStats(user, 2);
        return 1;
    }

    // 0041ce18. Every worn copy with the selected item number is removed. Lights
    // and the readied weapon follow their separate native paths.
    void remove_armour(int user, const char *query, bool force, PlayerRecords &players, ItemRecords &items,
                       MultipleOptions &options, RemoveArmourRuntime &runtime)
    {
        auto *player = players.get_player(user);
        if (!query || !player)
        {
            return;
        }
        std::int32_t uses = 0;
        std::int32_t matchedWords = 0;
        std::uint8_t inventorySlot = 0;
        std::int32_t matchCount = 0;
        auto *item = runtime.findWornInventoryItem(user, query, uses, matchedWords, inventorySlot, matchCount, 0x40);
        terminate_multiple_matches(1, options, runtime);

        constexpr auto clearBrightRed = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                        "\x1b[[\x1b[1;31;40m| \b \b \b \b \b]";
        constexpr auto clearYellow = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                     "\x1b[[\x1b[0;33m| \b \b \b \b]";
        constexpr auto clearLine = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        if (!item)
        {
            // Native prf boundaries: the prefix, then one formatted line.
            runtime.append(clearBrightRed);
            runtime.append(std::string("You are not wearing ") + query + ".\r");
        }
        else if (!force && (item_has_ability(0x52, 0, item, items) || item_has_ability(0x53, 0, item, items)))
        {
            runtime.append(std::string("You cannot remove ") + item->name + "!\r");
            runtime.tell_user(user);
            return;
        }
        else if (item->typeAt2F4 == 6)
        {
            // The DLL compares the zero-extended slot byte with the sign-extended marker, so a slot of 0xff never
            // matches the -1 marker.
            if (static_cast<std::int32_t>(player->lightItemSlotAt6BA) == static_cast<std::int32_t>(inventorySlot))
            {
                player->lightItemSlotAt6BA = -1;
                const auto light = get_item_ability_value(0x36, 0, item, items);
                player->lightAtCC = static_cast<std::int16_t>(static_cast<std::uint16_t>(player->lightAtCC - light));
                runtime.append(clearYellow);
                runtime.append(std::string(player->name) + " removes " + item->name + "!\r");
                runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 0, 1, 1, 0xff);
                runtime.append(clearLine);
                runtime.append(std::string("You have removed ") + item->name + " and extinguished it.\r");
            }
            else
            {
                runtime.append(clearBrightRed);
                runtime.append(std::string("You do not have ") + query + " lit.\r");
            }
        }
        else if (item->number == player->weaponHand)
        {
            runtime.readyWeapon(user, nullptr, nullptr);
        }
        else
        {
            for (std::size_t slot = 0; slot < 20; ++slot)
            {
                if (player->wornItems[slot] != item->number)
                {
                    continue;
                }
                unequip_apply_item_abilities(user, player, item);
                player->wornItems[slot] = 0;
                player->wornItemUsesAt67C[slot] = 0;
                runtime.append(clearYellow);
                runtime.append(std::string(player->name) + " removes " + item->name + "!\r");
                runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 0, 1, 1, 0xff);
                runtime.append(clearLine);
                runtime.append(std::string("You have removed ") + item->name + ".\r");
                if (runtime.isInsideAutocombat(user))
                {
                    runtime.displayAutocombatBroken(user, true);
                }
                runtime.killAutocombat(user, true);
            }
        }
        runtime.calculateSecondaryStats(user, 2);
        runtime.tell_user(user);
    }

    // 0046db3f. A null query means unready the current weapon. A supplied item
    // bypasses the inventory-name search but follows every later eligibility gate.
    std::uint8_t ready_weapon(int user, const char *query, ItemRecord *suppliedItem, PlayerRecords &players,
                              ItemRecords &items, MultipleOptions &options, ReadyWeaponRuntime &runtime)
    {
        auto *player = players.get_player(user);
        if (!player)
        {
            return 0;
        }

        constexpr auto clearYellow = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                     "\x1b[[\x1b[0;33m| \b \b \b \b]";
        constexpr auto clearBrightRed = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                        "\x1b[[\x1b[1;31m| \b \b \b \b]";
        constexpr auto clearLine = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        // Each message is one native prf; the prefixes are separate prf calls.
        const auto appendRoomRemoval = [&](const ItemRecord &item)
        {
            runtime.append(clearYellow);
            runtime.append(std::string(player->name) + " removes " + item.name + ".\r");
            runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 0, 1, 1, 0xff);
        };

        if (player->weaponHand != 0)
        {
            const auto *current = items.get_item_data(player->weaponHand);
            if (item_has_ability(0x52, 0, current, items) || item_has_ability(0x53, 0, current, items))
            {
                // The DLL passes the name through spr as a format before printing it.
                runtime.append(std::string("You cannot remove ") + current->name + "!\r");
                runtime.tell_user(user);
                return 0;
            }
        }

        if (!query)
        {
            if (player->weaponHand != 0)
            {
                const auto *current = items.get_item_data(player->weaponHand);
                if (current)
                {
                    runtime.append(clearYellow);
                    runtime.append("You now have no weapon readied.\r");
                    runtime.tell_user(runtime.currentUser());
                    appendRoomRemoval(*current);
                    if (runtime.isInsideAutocombat(user))
                    {
                        runtime.displayAutocombatBroken(user, true);
                    }
                    runtime.killAutocombat(user, true);
                    unequip_apply_item_abilities(user, player, current);
                }
            }
            player->weaponHand = 0;
            runtime.calculateSecondaryStats(user, 2);
            return 1;
        }

        ItemRecord *selected = suppliedItem;
        if (!selected)
        {
            std::int32_t uses = 0;
            std::uint8_t firstScratch = 0;
            std::uint8_t secondScratch = 0;
            std::uint32_t matchState = 0;
            selected = runtime.findInventoryItem(user, query, uses, firstScratch, secondScratch, matchState, 8);
            terminate_multiple_matches(1, options, runtime);
        }

        std::uint8_t result = 0;
        if (!selected)
        {
            runtime.append(clearLine);
            runtime.append(std::string("You do not have a ") + query + ".\r");
        }
        else if (selected->typeAt2F4 != 1)
        {
            runtime.append(clearLine);
            runtime.append(std::string(selected->name) + " is not a weapon!\r");
        }
        else
        {
            const auto selectedNumber = selected->number;
            if (!runtime.userCanUse(*player, *selected))
            {
                runtime.append(clearBrightRed);
                runtime.append("You may not use that weapon.\r");
            }
            else
            {
                selected = const_cast<ItemRecord *>(items.get_item_data(selectedNumber));
                if (selected && (selected->weaponType == 1 || selected->weaponType == 3))
                {
                    for (const auto wornNumber : player->wornItems)
                    {
                        if (wornNumber == 0)
                        {
                            continue;
                        }
                        const auto *worn = items.get_item_data(wornNumber);
                        if (!worn || worn->equipRequirementAt398 != 0x0c)
                        {
                            continue;
                        }
                        runtime.append(clearBrightRed);
                        runtime.append(std::string("You may not ready a 2-handed weapon with your ") + worn->name +
                                       " worn!\r");
                        runtime.tell_user(user);
                        return 0;
                    }
                }

                if (runtime.isInsideAutocombat(user))
                {
                    runtime.displayAutocombatBroken(user, true);
                }
                runtime.killAutocombat(user, true);

                if (player->weaponHand != 0)
                {
                    const auto *current = items.get_item_data(player->weaponHand);
                    if (current)
                    {
                        appendRoomRemoval(*current);
                        unequip_apply_item_abilities(user, player, current);
                    }
                }

                player->weaponHand = selectedNumber;
                selected = const_cast<ItemRecord *>(items.get_item_data(selectedNumber));
                if (!selected)
                {
                    player->weaponHand = 0;
                }
                else
                {
                    result = 1;
                    runtime.append(clearYellow);
                    runtime.append(std::string(player->name) + " wields " + selected->name + "!\r");
                    runtime.tell_room(player->mapNumber, player->roomNumber, user, -1, 0, 1, 1, 0xff);
                    runtime.append(clearLine);
                    runtime.append(std::string("You are now holding ") + selected->name + ".\r");
                    if (selected->minimumStrengthAt3A0 > static_cast<std::int32_t>(player->effectiveStrength))
                    {
                        runtime.append("This weapon feels heavy in your hands.\r");
                    }
                    if (runtime.isWeaponTooFast(*player) &&
                        selected->minimumStrengthAt3A0 <= static_cast<std::int32_t>(player->effectiveStrength))
                    {
                        runtime.append("You are extremely quick and deadly with this weapon.\r");
                    }
                    equip_apply_item_abilities(user, player, selected, players);
                }
            }
        }

        runtime.tell_user(user);
        runtime.calculateSecondaryStats(user, 2);
        return result;
    }

} // namespace wccmmud

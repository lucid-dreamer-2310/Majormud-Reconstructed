#include "robbery_methods.hpp"

#include "player_methods.hpp"
#include "target_filter_methods.hpp"

#include <array>
#include <cstdint>
#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr auto clearLine = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr auto clearAndBrightRed = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                           "\x1b[[\x1b[1;31m| \b \b \b \b]";

        // add_evil_points accepts its narrower runtime interface. Forward it to the
        // same host state without adding another PlayerRecords/BufferedGameOutput base
        // to RobUserRuntime.
        class RobEvilPointRuntime final : public EvilPointRuntime
        {
            public:
                explicit RobEvilPointRuntime(RobUserRuntime &runtime) : runtime_(runtime)
                {
                }

                PlayerRecord *get_player(int user) override
                {
                    return runtime_.get_player(user);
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

                EvilEntry *allocateZeroed() override
                {
                    return runtime_.allocateZeroed();
                }

                void release(EvilEntry *entry) override
                {
                    runtime_.release(entry);
                }

                void updateAllowedWornItems(PlayerRecord &player, int user) override
                {
                    runtime_.updateAllowedWornItems(player, user);
                }

            private:
                RobUserRuntime &runtime_;
        };

        // prf(clear and bright red); prf("Your skills fail as you try to rob %s.\r", victim): the line is one prf.
        void appendFailure(const PlayerRecord &victim, RobUserRuntime &runtime)
        {
            runtime.append(clearAndBrightRed);
            runtime.append("Your skills fail as you try to rob " + std::string(victim.name) + ".\r");
            runtime.tell_user(runtime.currentUser());
        }

        std::uint32_t *currencyField(PlayerRecord &player, int currency)
        {
            switch (currency)
            {
            case 0:
                return &player.copper;
            case 1:
                return &player.silver;
            case 2:
                return &player.gold;
            case 3:
                return &player.platinum;
            case 4:
                return &player.runic;
            default:
                return nullptr;
            }
        }

        std::int32_t signedCurrencyMaximum(std::uint32_t amount)
        {
            if ((amount & 0x80000000u) != 0)
            {
                return 0;
            }
            return static_cast<std::int32_t>(amount);
        }

        std::uint8_t addRobberyEvil(int user, int targetUser, std::uint8_t mode, RobUserRuntime &runtime)
        {
            RobEvilPointRuntime evilRuntime(runtime);
            return add_evil_points(user, targetUser, 1, 0x0b, mode, runtime.evilPointState(), evilRuntime);
        }

    } // namespace

    bool RobUserRuntime::robTargetAllowed(const PlayerRecord &robber, const PlayerRecord &victim, int user,
                                          int targetUser)
    {
        return hostile_player_target_allowed(robber, victim, user, targetUser, maximumHostileLevelDifference(),
                                             evilPointState().entries);
    }

    std::uint8_t RobUserRuntime::robAddEvilPoints(int user, int targetUser, std::uint8_t mode)
    {
        return addRobberyEvil(user, targetUser, mode, *this);
    }

    int RobUserRuntime::robMatchCurrency(char *query)
    {
        const auto &names = currencyNames();
        const std::array<const char *, 6> currencyChoices{{names.plural[0].c_str(), names.plural[1].c_str(),
                                                           names.plural[2].c_str(), names.plural[3].c_str(),
                                                           names.plural[4].c_str(), nullptr}};
        return match_string(query, currencyChoices.data(), false, static_cast<SpellbookSearchPrimitives &>(*this));
    }

    const ItemRecord *RobUserRuntime::robFindItem(int targetUser, char *query, std::int32_t *uses,
                                                  MultipleOptions &options)
    {
        int matchedWords = 0;
        std::uint8_t slot = 0;
        int matchCount = 0;
        return find_item_in_inventory(targetUser, query, uses, &matchedWords, &slot, &matchCount, 8, options, *this);
    }

    void RobUserRuntime::robTerminateMatches(MultipleOptions &options)
    {
        (void)terminate_multiple_matches(1, options, *this);
    }

    bool RobUserRuntime::robItemHasAbility(const ItemRecord *item)
    {
        return item_has_ability(100, 0, item, *this);
    }

    void RobUserRuntime::robRemoveItem(int targetUser, std::uint32_t itemNumber, std::int32_t *uses)
    {
        (void)remove_item_from_inventory(targetUser, itemNumber, uses, nullptr, *this, *this, *this,
                                         static_cast<ItemOwnerRuntime &>(*this));
    }

    bool RobUserRuntime::robAddItem(int user, std::int32_t uses, ItemRecord *item)
    {
        return add_item_to_inventory(user, 0, uses, item, *this, *this, *this, *this,
                                     static_cast<ItemOwnerRuntime &>(*this), *this);
    }

    // 0041f48d. This preserves the DLL's three thievery outcomes, its random
    // last-matching-item selection, and its unusual ability-100 filter.
    void rob_user(int targetUser, char *itemQuery, MultipleOptions &options, RobUserRuntime &runtime)
    {
        const int user = runtime.currentUser();
        auto *robber = runtime.get_player(user);
        auto *victim = runtime.get_player(targetUser);
        if (!robber || !victim)
        {
            return;
        }

        const auto &evilState = runtime.evilPointState();
        if ((static_cast<std::uint8_t>(robber->robberyRestrictionAt544) == 0xf6 &&
             evilState.restrictedLifestyleRules) ||
            (robber->flagsAt700 & 0x0010u) != 0)
        {
            runtime.append("You have chosen a way of life which prevents this action.\r");
            runtime.tell_user(user);
            return;
        }
        if (user == targetUser)
        {
            runtime.append("Why would you want to rob yourself?\r");
            runtime.tell_user(user);
            return;
        }

        auto *room = runtime.get_room_data(robber->roomNumber, robber->mapNumber);
        if (!room)
        {
            return;
        }
        if (!runtime.robTargetAllowed(*robber, *victim, user, targetUser) && !runtime.privilegedUser(user))
        {
            runtime.append("Such an action would result in a very unbalanced game.\r");
            runtime.tell_user(user);
            return;
        }
        if ((room->flagsAt564 & 1u) != 0 || (room->roomType == 5 && runtime.arenaRoomRestrictionsEnabled()))
        {
            runtime.append(clearAndBrightRed);
            runtime.append("You are overcome with a feeling of guilt and return "
                           "your hands to your own pockets\r");
            runtime.tell_user(user);
            return;
        }

        // The original reads thievery as a signed word (movsx).
        const auto thievery = static_cast<std::int32_t>(static_cast<std::int16_t>(robber->thievery));
        const auto roll = runtime.genrdn(1, 100);
        if (roll > thievery + 10)
        {
            if (runtime.robAddEvilPoints(user, targetUser, 1) != 0)
            {
                return;
            }

            // Each line is one prf, printed after its colour prefix and its pronoun lookup.
            runtime.append(clearAndBrightRed);
            const std::string objectPronoun = object_pronoun(targetUser, runtime);
            runtime.append("You bump " + std::string(victim->name) + " as you try to rob " + objectPronoun + ".\r");
            runtime.tell_user(user);

            runtime.append(clearAndBrightRed);
            const std::string subjectPronoun = subject_pronoun(user, runtime);
            runtime.append(std::string(robber->name) + " bumps you as " + subjectPronoun + " tries to rob you!\r");
            runtime.prfPrompt(targetUser);
            runtime.tell_user(targetUser);
            return;
        }
        if (roll > thievery)
        {
            if (runtime.robAddEvilPoints(user, targetUser, 2) != 0)
            {
                return;
            }
            appendFailure(*victim, runtime);
            return;
        }
        if (runtime.robAddEvilPoints(user, targetUser, 2) != 0)
        {
            return;
        }

        bool itemSelected = false;
        bool currencySelected = false;
        int currency = 0;
        const ItemRecord *selectedItem = nullptr;
        std::int32_t uses = 0;

        if (itemQuery)
        {
            currency = runtime.robMatchCurrency(itemQuery);
            if (currency == -1)
            {
                selectedItem = runtime.robFindItem(targetUser, itemQuery, &uses, options);
                runtime.robTerminateMatches(options);
                itemSelected = selectedItem != nullptr;
            }
            else
            {
                currencySelected = true;
            }
        }
        else if (runtime.genrdn(1, 100) < 50)
        {
            currencySelected = true;
            currency = runtime.genrdn(0, 4);
        }
        else
        {
            for (const auto itemNumber : victim->inventoryItems)
            {
                if (itemNumber == 0 || runtime.genrdn(1, 100) >= 50)
                {
                    continue;
                }
                selectedItem = runtime.get_item_data(itemNumber);
                itemSelected = true;
                if (!runtime.robItemHasAbility(selectedItem))
                {
                    itemSelected = false;
                }
            }
            if (!itemSelected)
            {
                for (const auto itemNumber : victim->keyItems)
                {
                    if (itemNumber == 0 || runtime.genrdn(1, 100) >= 50)
                    {
                        continue;
                    }
                    selectedItem = runtime.get_item_data(itemNumber);
                    itemSelected = true;
                }
            }
        }

        if (currencySelected)
        {
            auto *victimAmount = currencyField(*victim, currency);
            auto *robberAmount = currencyField(*robber, currency);
            std::int32_t amount = 0;
            if (victimAmount && robberAmount)
            {
                amount = runtime.genrdn(0, signedCurrencyMaximum(*victimAmount));
                if (amount != 0)
                {
                    const auto transferred = static_cast<std::uint32_t>(amount);
                    *victimAmount -= transferred;
                    *robberAmount += transferred;
                }
            }
            if (amount == 0)
            {
                appendFailure(*victim, runtime);
                return;
            }

            // prf("You stole %s %s from %s.\r", spr("%lu", amount), currency name, victim): one prf.
            runtime.append(clearAndBrightRed);
            runtime.append(
                "You stole " + std::to_string(static_cast<std::uint32_t>(amount)) + " " +
                std::string(proper_currency_name(amount, static_cast<std::size_t>(currency), runtime.currencyNames())) +
                " from " + std::string(victim->name) + ".\r");
            runtime.tell_user(user);
            return;
        }

        if (!itemSelected)
        {
            appendFailure(*victim, runtime);
            return;
        }
        // A selected key with a missing record would be dereferenced by the DLL.
        // Runtime record adapters must preserve the native valid-record invariant.
        if (selectedItem->robableAt42B == 0)
        {
            appendFailure(*victim, runtime);
            return;
        }

        int copies = 0;
        for (const auto itemNumber : victim->inventoryItems)
        {
            if (itemNumber == selectedItem->number)
            {
                ++copies;
            }
        }
        for (const auto itemNumber : victim->keyItems)
        {
            if (itemNumber == selectedItem->number)
            {
                ++copies;
            }
        }
        if (copies == 1)
        {
            for (const auto itemNumber : victim->wornItems)
            {
                if (itemNumber != selectedItem->number)
                {
                    continue;
                }
                appendFailure(*victim, runtime);
                return;
            }
            if (victim->weaponHand == selectedItem->number)
            {
                appendFailure(*victim, runtime);
                return;
            }
        }

        runtime.robRemoveItem(targetUser, selectedItem->number, &uses);
        if (!runtime.robAddItem(user, uses, const_cast<ItemRecord *>(selectedItem)))
        {
            (void)runtime.robAddItem(targetUser, uses, const_cast<ItemRecord *>(selectedItem));
            appendFailure(*victim, runtime);
            return;
        }

        // prf("You successfully stole %s from %s.\r", item, victim): one prf.
        runtime.append(clearLine);
        runtime.append("You successfully stole " + std::string(selectedItem->name) + " from " +
                       std::string(victim->name) + ".\r");
        runtime.tell_user(user);
    }

} // namespace wccmmud

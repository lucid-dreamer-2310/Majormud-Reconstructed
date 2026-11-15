#pragma once

#include "action_target_methods.hpp"
#include "character_methods.hpp"

#include <cstdint>

namespace wccmmud
{

    class GiveCommandRuntime : public ActionTargetRuntime, public UserAbilities
    {
        public:
            virtual std::int32_t argumentCount() const = 0;
            virtual char *argument(std::int32_t index) = 0;
            virtual void rstrin() = 0;
            virtual void parsin() = 0;
            virtual std::int32_t parseNumber(const char *text) const = 0;
            virtual std::int32_t matchCurrency(const char *text) const = 0;
            virtual const CurrencyNames &currencyNames() const = 0;

            virtual void removeArmour(int user, const char *query, bool force) = 0;
            virtual bool removeItemFromInventory(int user, std::uint32_t item, std::int32_t &uses) = 0;
            virtual bool addItemToInventory(int user, std::uint32_t itemNumber, std::int32_t uses,
                                            ItemRecord *suppliedItem) = 0;
            virtual void savePlayer(int user) = 0;
            virtual void prfPrompt(int user) = 0;
            virtual void internalError(const char *operation, int user) = 0;
            virtual void tell_room(std::uint32_t map, std::uint32_t room, int argument3, int argument4, int argument5,
                                   std::uint8_t argument6, std::uint8_t argument7, std::uint8_t argument8) = 0;

            // The verified searches 0046a19c and 004699fc; hosts forward to
            // find_item_in_inventory and find_action_target.
            virtual const ItemRecord *findItemInInventory(int user, char *query, std::int32_t &uses, int &matchedWords,
                                                          std::uint8_t &slot, int &matchCount, std::uint32_t flags,
                                                          MultipleOptions &options) = 0;
            virtual std::uint32_t findActionTarget(std::uint32_t room, std::uint32_t map, char *query,
                                                   std::uint32_t &targetType, std::uint32_t &auxiliary, int &matchCount,
                                                   std::uint32_t flags, MultipleOptions &options) = 0;
    };

    // 00467744. Give an inventory item or a bounded currency amount to one user.
    std::uint32_t cmd_give(PlayerRecord *player, MultipleOptions &options, GiveCommandRuntime &runtime);

} // namespace wccmmud

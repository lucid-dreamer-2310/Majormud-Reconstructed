#pragma once

#include "character_methods.hpp"
#include "game_methods.hpp"

#include <cstdint>

namespace wccmmud
{

    class DropCommandRuntime : public RoomBroadcast, public PlayerRecords, public ItemRecords, public RoomRecords
    {
        public:
            virtual std::int32_t argumentCount() const = 0;
            virtual const char *argument(std::int32_t index) const = 0;
            virtual void rstrin() = 0;
            virtual ItemRecord *findItemInInventory(int user, const char *query, std::int32_t &uses,
                                                    std::int32_t &matchedWords, std::uint8_t &slot,
                                                    std::int32_t &matchCount, std::uint32_t flags) = 0;
            virtual void terminateMultipleMatches(bool discard) = 0;
            virtual std::int32_t parseNumber(const char *text) const = 0;
            virtual std::int32_t matchCurrency(const char *text) const = 0;
            virtual const CurrencyNames &currencyNames() const = 0;
            virtual void internalError(const char *operation, int user) = 0;

            virtual void removeArmour(int user, const char *query, bool force) = 0;
            virtual bool removeItemFromInventory(int user, std::uint32_t item, std::int32_t &uses) = 0;
            virtual int addItemToRoom(std::uint32_t room, std::uint32_t map, std::uint32_t item, bool hidden,
                                      std::int32_t uses) = 0;
            virtual bool addItemToInventory(int user, std::uint32_t itemNumber, std::int32_t uses,
                                            ItemRecord *suppliedItem) = 0;
            virtual void updateEncumbrance(PlayerRecord &player) = 0;
            virtual void calculateSecondaryStats(int user, std::int32_t mode) = 0;
    };

    std::uint32_t cmd_drop(PlayerRecord *player, DropCommandRuntime &runtime);

} // namespace wccmmud

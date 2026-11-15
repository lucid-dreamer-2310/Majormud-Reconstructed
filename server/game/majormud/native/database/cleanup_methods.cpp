#include "cleanup_methods.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr std::uint32_t gangHouseRoomFlag = 0x40;
        constexpr std::uint32_t deleteAtCleanupRoomFlag = 0x10;
        constexpr std::uint32_t evictHouseFlag = 0x01;
        constexpr std::uint32_t houseTaxPaidFlag = 0x02;

        // The compiler laid these local arrays over one 72-byte block per house.
        // Keeping the recovered layout together makes the otherwise opaque stack
        // indexing in the native body explicit.
        struct GangHouseState
        {
                std::uint32_t flags;
                char leader[30];
                char gang[22];
                std::uint32_t tax;
                std::uint32_t removedVisibleItems;
                std::uint32_t removedHiddenItems;
                std::uint32_t occupied;
        };

        static_assert(sizeof(GangHouseState) == 0x48);

#pragma pack(push, 1)

        struct GangHouseBankKey
        {
                char account[32];
                std::uint32_t shopNumber;
        };

#pragma pack(pop)
        static_assert(sizeof(GangHouseBankKey) == 0x24);

        std::uint16_t wordBits(std::int16_t value)
        {
            std::uint16_t result;
            std::memcpy(&result, &value, sizeof result);
            return result;
        }

        std::int16_t signedWord(std::uint16_t value)
        {
            std::int16_t result;
            std::memcpy(&result, &value, sizeof result);
            return result;
        }

        std::int32_t signedDword(std::uint32_t value)
        {
            std::int32_t result;
            std::memcpy(&result, &value, sizeof result);
            return result;
        }

        std::int32_t wrappedAdd(std::int32_t first, std::int32_t second)
        {
            return signedDword(static_cast<std::uint32_t>(first) + static_cast<std::uint32_t>(second));
        }

        // This is the exact x86 sequence used wherever the source appears to test
        // houseTaxPaidFlag: cmp flags,1; sbb reg,reg; neg reg; test reg,2. The compare
        // produces only zero or one, so bit two can never be set. It is intentionally
        // retained instead of being repaired to `(flags & 2) != 0`.
        bool nativeBrokenTaxFlagTest(std::uint32_t flags)
        {
            const auto comparison = static_cast<std::uint8_t>(flags < 1u);
            return (comparison & houseTaxPaidFlag) != 0;
        }

        bool houseUnavailable(const GangHouseState &house)
        {
            return (house.flags & evictHouseFlag) != 0 || nativeBrokenTaxFlagTest(house.flags) || house.occupied == 0;
        }

        GangHouseState &nativeHouseIndex(GangHouseState *houses, std::int32_t index)
        {
            // TODO: fix after compatibility validation. Ability 181/183 values are
            // checked only for <= 10 in several native branches, so negative values
            // index before this stack array. Valid game data uses 1 through 10.
            return *(houses + index);
        }

        void clearVisibleItem(RoomRecord &room, std::size_t slot)
        {
            room.dirty = 1;
            room.visibleItemIdsAt470[slot] = 0;
            room.visibleItemUsesAt4B4[slot] = -1;
            room.visibleItemDuplicatesAt574[slot] = 0;
        }

        void clearHiddenItem(RoomRecord &room, std::size_t slot)
        {
            room.dirty = 1;
            room.hiddenItemIdsAt4D8[slot] = 0;
            room.hiddenItemUsesAt514[slot] = -1;
            room.hiddenItemDuplicatesAt596[slot] = 0;
        }

        void moveVisibleCurrencyToHidden(RoomRecord &room)
        {
            auto move = [&](std::uint32_t &visible, std::uint32_t &hidden)
            {
                if (visible == 0)
                {
                    return;
                }
                room.dirty = 1;
                hidden += visible; // native DWORD wrapping
                visible = 0;
            };
            move(room.runicAt534, room.hiddenRunicAt548);
            move(room.platinumAt538, room.hiddenPlatinumAt54C);
            move(room.goldAt53C, room.hiddenGoldAt550);
            move(room.silverAt540, room.hiddenSilverAt554);
            move(room.copperAt544, room.hiddenCopperAt558);
        }

        bool isPlacedItem(const RoomRecord &room, std::uint32_t itemNumber)
        {
            return std::find(std::begin(room.placedItemIdsAt5CC), std::end(room.placedItemIdsAt5CC), itemNumber) !=
                   std::end(room.placedItemIdsAt5CC);
        }

        void removeRoomItemByName(RoomRecord &room, const ItemRecord &item, GameCleanupRuntime &runtime)
        {
            char name[256]{};
            // The DLL uses strcpy into its shared argument buffer, then forces byte 30
            // to NUL. A malformed unterminated item name can still over-read here.
            // TODO: fix after compatibility validation by bounding the source copy.
            std::strcpy(name, item.name);
            name[30] = '\0';
            std::uint8_t wasHidden = 0;
            std::int32_t uses = 0;
            runtime.cleanupRemoveRoomItem(room.roomNumber, room.mapNumber, name, &wasHidden, &uses);
        }

        void clearInvalidGangHouse(RoomRecord &room, GangHouseState &house, GameCleanupRuntime &runtime)
        {
            house.removedVisibleItems = 0;
            house.removedHiddenItems = 0;

            // Runic currency at +0x534/+0x548 is conspicuously omitted by the DLL.
            auto clearPairWhenVisible = [&](std::uint32_t &visible, std::uint32_t &hidden)
            {
                if (visible == 0)
                {
                    return;
                }
                room.dirty = 1;
                visible = 0;
                hidden = 0;
            };
            clearPairWhenVisible(room.platinumAt538, room.hiddenPlatinumAt54C);
            clearPairWhenVisible(room.goldAt53C, room.hiddenGoldAt550);
            clearPairWhenVisible(room.silverAt540, room.hiddenSilverAt554);
            clearPairWhenVisible(room.copperAt544, room.hiddenCopperAt558);

            for (std::size_t slot = 0; slot < 17; ++slot)
            {
                if (room.visibleItemIdsAt470[slot] == 0)
                {
                    continue;
                }
                ++house.removedVisibleItems;
                clearVisibleItem(room, slot);
            }
            for (std::size_t slot = 0; slot < 15; ++slot)
            {
                if (room.hiddenItemIdsAt4D8[slot] == 0)
                {
                    continue;
                }
                ++house.removedHiddenItems;
                clearHiddenItem(room, slot);
            }

            if (room.roomType != 1)
            {
                return;
            }
            auto *shop = runtime.get_shop_data(room.shopIdAt440);
            // TODO: fix after compatibility validation. The native branch
            // dereferences a missing gang shop record without a null check.
            if (shop->typeAtCC != 11)
            {
                return;
            }
            for (std::size_t slot = 0; slot < 10; ++slot)
            {
                shop->itemIds[slot] = 0;
                shop->currentStock[slot] = 0;
                shop->restockIntervalMinutes[slot] = 0;
                shop->restockAmounts[slot] = 0;
            }
            shop->gangLeaderAccountAt128[0] = '\0';
            shop->dirtyAt1DC = 1;
        }

        void removeUnavailableHouseItems(RoomRecord &room, GangHouseState *houses, GameCleanupRuntime &runtime)
        {
            for (std::size_t slot = 0; slot < 17; ++slot)
            {
                const auto itemNumber = room.visibleItemIdsAt470[slot];
                if (itemNumber == 0 || !runtime.cleanupItemHasAbility(0xb7, itemNumber, nullptr))
                {
                    continue;
                }
                const auto houseNumber = runtime.cleanupItemAbilityValue(0xb7, itemNumber, nullptr);
                if (houseNumber > 10 || !houseUnavailable(nativeHouseIndex(houses, houseNumber)))
                {
                    continue;
                }
                ++nativeHouseIndex(houses, houseNumber).removedVisibleItems;
                clearVisibleItem(room, slot);
            }
            for (std::size_t slot = 0; slot < 15; ++slot)
            {
                const auto itemNumber = room.hiddenItemIdsAt4D8[slot];
                if (itemNumber == 0 || !runtime.cleanupItemHasAbility(0xb7, itemNumber, nullptr))
                {
                    continue;
                }
                const auto houseNumber = runtime.cleanupItemAbilityValue(0xb7, itemNumber, nullptr);
                if (houseNumber > 10 || !houseUnavailable(nativeHouseIndex(houses, houseNumber)))
                {
                    continue;
                }
                ++nativeHouseIndex(houses, houseNumber).removedHiddenItems;
                clearHiddenItem(room, slot);
            }
        }

        void restoreEvictedDeeds(RoomRecord &room, GangHouseState *houses, CleanupServices services,
                                 GameCleanupRuntime &runtime)
        {
            if (room.roomType != 1)
            {
                return;
            }
            auto *shop = runtime.get_shop_data(room.shopIdAt440);
            if (!shop || shop->typeAtCC != 12)
            {
                return;
            }

            for (std::size_t slot = 0; slot < 20; ++slot)
            {
                const auto itemNumber = shop->itemIds[slot];
                if (itemNumber == 0 || !runtime.cleanupItemHasAbility(0xb5, itemNumber, nullptr))
                {
                    continue;
                }
                const auto houseNumber = runtime.cleanupItemAbilityValue(0xb5, itemNumber, nullptr);
                if (houseNumber > 10 || !houseUnavailable(nativeHouseIndex(houses, houseNumber)) ||
                    shop->currentStock[slot] == 1)
                {
                    continue;
                }
                MMLog(services.log, runtime,
                      "GANGHOUSE : Adding gang house deed for gang house %d back into deed shop.\r\n", houseNumber);
                shop->currentStock[slot] = 1;
                shop->restockIntervalMinutes[slot] = 0;
                shop->restockChances[slot] = 0;
                shop->dirtyAt1DC = 1;
                nativeHouseIndex(houses, houseNumber).flags |= evictHouseFlag;
            }
        }

        void sweepVisibleItems(RoomRecord &room, std::int32_t &hiddenItems, CleanupServices services,
                               GameCleanupRuntime &runtime)
        {
            int validItemCount = 0;
            for (std::size_t slot = 0; slot < 17; ++slot)
            {
                const auto itemNumber = room.visibleItemIdsAt470[slot];
                if (itemNumber == 0)
                {
                    continue;
                }
                const auto *item = runtime.get_item_data(itemNumber);
                if (!item)
                {
                    continue;
                }
                ++validItemCount;

                if (item->visibilityAt39E == 0)
                {
                    if (!runtime.cleanupItemHasAbility(0xb5, 0, item))
                    {
                        continue;
                    }
                    const auto houseNumber = runtime.cleanupItemAbilityValue(0xb5, 0, item);
                    removeRoomItemByName(room, *item, runtime);
                    MMLog(services.log, runtime,
                          "GANGHOUSE : Removing GANGHOUSE DEED %d from Room %u Map %u floor.\r\n", houseNumber,
                          static_cast<unsigned>(room.roomNumber), static_cast<unsigned>(room.mapNumber));
                    continue;
                }

                if ((room.flagsAt564 & deleteAtCleanupRoomFlag) != 0)
                {
                    if (item->gameLimit == 0)
                    {
                        clearVisibleItem(room, slot);
                    }
                    else
                    {
                        for (int attempts = 0; room.visibleItemDuplicatesAt574[slot] > 0 && attempts < 500; ++attempts)
                        {
                            removeRoomItemByName(room, *item, runtime);
                        }
                    }
                    continue;
                }

                const bool disposable = item->baseCostAt322 == 0 || runtime.cleanupItemHasAbility(0x77, 0, item);
                if (disposable && item->gameLimit == 0)
                {
                    clearVisibleItem(room, slot);
                    continue;
                }
                // Both tests run: the ability is queried even for a placed item.
                const bool placed = isPlacedItem(room, itemNumber);
                const bool fixed = runtime.cleanupItemHasAbility(0x9a, 0, item);
                if (placed || fixed)
                {
                    continue;
                }

                bool moved = false;
                for (std::size_t hidden = 0; hidden < 15; ++hidden)
                {
                    if (room.hiddenItemIdsAt4D8[hidden] != itemNumber || room.visibleItemUsesAt4B4[slot] != -1)
                    {
                        continue;
                    }
                    room.dirty = 1;
                    room.hiddenItemUsesAt514[hidden] = room.visibleItemUsesAt4B4[slot];
                    room.hiddenItemDuplicatesAt596[hidden] =
                        signedWord(static_cast<std::uint16_t>(wordBits(room.hiddenItemDuplicatesAt596[hidden]) +
                                                              wordBits(room.visibleItemDuplicatesAt574[slot])));
                    clearVisibleItem(room, slot);
                    ++hiddenItems;
                    moved = true;
                    break;
                }
                if (moved)
                {
                    continue;
                }
                for (std::size_t hidden = 0; hidden < 15; ++hidden)
                {
                    if (room.hiddenItemIdsAt4D8[hidden] != 0)
                    {
                        continue;
                    }
                    room.dirty = 1;
                    room.hiddenItemIdsAt4D8[hidden] = itemNumber;
                    room.hiddenItemUsesAt514[hidden] = room.visibleItemUsesAt4B4[slot];
                    room.hiddenItemDuplicatesAt596[hidden] = room.visibleItemDuplicatesAt574[slot];
                    clearVisibleItem(room, slot);
                    ++hiddenItems;
                    break;
                }
            }

            if (validItemCount <= 8)
            {
                return;
            }
            for (std::size_t slot = 0; slot < 17; ++slot)
            {
                const auto itemNumber = room.visibleItemIdsAt470[slot];
                if (itemNumber == 0)
                {
                    continue;
                }
                const auto *item = runtime.get_item_data(itemNumber);
                if (!item || item->visibilityAt39E == 0)
                {
                    continue;
                }
                bool remove = !isPlacedItem(room, itemNumber);
                if (remove && item->currencyIndexAt429 > 2)
                {
                    remove = false;
                }
                if (remove && item->currencyIndexAt429 == 2 && item->baseCostAt322 > 14)
                {
                    remove = false;
                }
                if (remove && item->gameLimit == 0)
                {
                    clearVisibleItem(room, slot);
                }
            }
        }

        void sweepHiddenItems(RoomRecord &room, GameCleanupRuntime &runtime)
        {
            if ((room.flagsAt564 & deleteAtCleanupRoomFlag) != 0)
            {
                for (std::size_t slot = 0; slot < 15; ++slot)
                {
                    const auto itemNumber = room.hiddenItemIdsAt4D8[slot];
                    if (itemNumber == 0)
                    {
                        continue;
                    }
                    const auto *item = runtime.get_item_data(itemNumber);
                    if (!item || item->visibilityAt39E == 0)
                    {
                        continue;
                    }
                    if (item->gameLimit == 0)
                    {
                        clearHiddenItem(room, slot);
                    }
                    else
                    {
                        for (int attempts = 0; room.hiddenItemDuplicatesAt596[slot] > 0 && attempts < 500; ++attempts)
                        {
                            removeRoomItemByName(room, *item, runtime);
                        }
                    }
                }
            }

            for (std::size_t slot = 0; slot < 15; ++slot)
            {
                const auto itemNumber = room.hiddenItemIdsAt4D8[slot];
                if (itemNumber == 0)
                {
                    continue;
                }
                const auto *item = runtime.get_item_data(itemNumber);
                if (!item || item->visibilityAt39E == 0)
                {
                    continue;
                }
                const bool disposable = item->baseCostAt322 == 0 || runtime.cleanupItemHasAbility(0x77, 0, item);
                if (disposable && item->gameLimit == 0)
                {
                    clearHiddenItem(room, slot);
                }
            }
        }

    } // namespace

    namespace
    {

        void discoverGangHouses(GangHouseState *houses, CleanupServices services, GameCleanupRuntime &runtime)
        {
            PlayerRecord player{};
            runtime.dfaSetBlk(RecordTable::player);
            bool found = runtime.dfaAcqLock(&player, sizeof player, nullptr, 0, 0, 0x0c, 0);
            int nativeGuard = 0;
            while (found && nativeGuard < 10000)
            {
                // The native routine initializes this guard but never increments it.
                // Keep that defect: an ordinary finite Btrieve traversal still ends at
                // EOF, while a broken adapter can repeat forever as the DLL could.
                if (player.gangNameAt6C8[0] != '\0')
                {
                    for (const auto itemNumber : player.inventoryItems)
                    {
                        if (itemNumber == 0 || !runtime.cleanupItemHasAbility(0xb5, itemNumber, nullptr))
                        {
                            continue;
                        }
                        const auto *item = runtime.get_item_data(itemNumber);
                        if (!item)
                        {
                            continue;
                        }
                        const auto value = runtime.cleanupItemAbilityValue(0xb5, 0, item);
                        const auto houseNumber = static_cast<std::uint16_t>(value);
                        if (houseNumber >= 11)
                        {
                            continue;
                        }
                        auto &house = houses[houseNumber];
                        // Both native copies are unbounded. The destination sizes are
                        // recovered from the 72-byte stack stride.
                        // TODO: fix after compatibility validation for malformed DATs.
                        std::strcpy(house.leader, player.bbsName);
                        std::strcpy(house.gang, player.gangNameAt6C8);
                        const auto taxValue = runtime.cleanupItemAbilityValue(0xb6, 0, item);
                        house.tax = static_cast<std::uint32_t>(taxValue) * 100u;
                        house.flags = 0;
                        house.occupied = 1;
                        MMLog(services.log, runtime, "GANGHOUSE : NMBR %u - LEADER %s - GANG %s - HOUSE TAX %u. \r\n",
                              static_cast<unsigned>(houseNumber), house.leader, house.gang,
                              static_cast<unsigned>(house.tax));
                    }
                }
                found = runtime.dfaAcqLock(&player, sizeof player, &player, sizeof player, 0, 8, 0);
            }
            runtime.dfaRstBlk();
        }

        void collectGangHouseTaxes(GangHouseState *houses, CleanupServices services, GameCleanupRuntime &runtime)
        {
            for (int houseNumber = 1; houseNumber <= 10; ++houseNumber)
            {
                auto &house = houses[houseNumber];
                if (house.tax == 0)
                {
                    continue;
                }

                runtime.dfaSetBlk(RecordTable::bankbook);
                GangHouseBankKey key{};
                key.shopNumber = 8;
                // Native initializes shop 8 and then performs an unbounded copy.
                // TODO: fix after compatibility validation for malformed account keys.
                std::strcpy(key.account, house.leader);
                BankbookRecord bankbook{};
                int paymentResult = 0;
                bool stop = false;
                bool found = runtime.dfaAcqLock(&bankbook, sizeof bankbook, &key, sizeof key, 0, 9, 0);
                int examined = 0;
                while (found && !stop && examined < 1000)
                {
                    ++examined;
                    if (runtime.sameas(bankbook.bbsName, house.leader) != 0)
                    {
                        stop = true;
                        if (bankbook.cash < house.tax)
                        {
                            paymentResult = 0;
                            MMLog(services.log, runtime,
                                  "GANGHOUSE : Gang leader %s couldn't pay his gang house tax. BALANCE %u. \r\n",
                                  bankbook.bbsName, static_cast<unsigned>(bankbook.cash));
                        }
                        else
                        {
                            paymentResult = 1;
                            const auto oldBalance = bankbook.cash;
                            bankbook.cash -= house.tax;
                            MMLog(
                                services.log, runtime,
                                "GANGHOUSE : Leader %s paid house tax. OLD SILVERMERE BALANCE %u NEW BALANCE %u. \r\n",
                                bankbook.bbsName, static_cast<unsigned>(oldBalance),
                                static_cast<unsigned>(bankbook.cash));
                            const auto position = runtime.dfaAbs();
                            runtime.dfaGetAbsLock(nullptr, position, 0, 0);
                            if (!runtime.dfaUpdateDup(&bankbook, sizeof bankbook))
                            {
                                runtime.internal_error("Failed update of bankbook during Ganghouse Taxation", -1);
                            }
                        }
                    }
                    // Operation 9 is repeated even after stop becomes true. This is
                    // the exact native call order rather than the usual op-8 advance.
                    found = runtime.dfaAcqLock(&bankbook, sizeof bankbook, &key, sizeof key, 0, 9, 0);
                }
                runtime.dfaRstBlk();

                if (paymentResult == 0)
                {
                    house.flags |= evictHouseFlag;
                    house.flags &= ~houseTaxPaidFlag;
                    house.occupied = 0;
                }
                else
                {
                    house.flags &= ~evictHouseFlag;
                    house.flags |= houseTaxPaidFlag;
                    house.occupied = 1;
                }
            }
        }

        std::int32_t sweepRooms(GangHouseState *houses, CleanupServices services, GameCleanupRuntime &runtime)
        {
            std::int32_t hiddenItems = 0;
            int missingMaps = 0;
            for (std::uint32_t map = 1; missingMaps < 100 && map <= 0x7fffffffu; ++map)
            {
                int missingRooms = 0;
                bool foundRoomOnMap = false;
                bool countedMissingMap = false;
                for (std::uint32_t roomNumber = 1; missingRooms < 50 && roomNumber <= 0x7fffffffu; ++roomNumber)
                {
                    auto *room = runtime.get_room_data(roomNumber, map);
                    if (!room)
                    {
                        ++missingRooms;
                        if (!foundRoomOnMap && !countedMissingMap)
                        {
                            ++missingMaps;
                            countedMissingMap = true;
                        }
                        continue;
                    }
                    foundRoomOnMap = true;

                    if ((room->flagsAt564 & gangHouseRoomFlag) != 0)
                    {
                        const auto houseNumber = room->gangShopKeyAbilityValueAt46E;
                        if (houseNumber > 10)
                        {
                            continue;
                        }
                        auto &house = houses[houseNumber];
                        if (houseUnavailable(house))
                        {
                            if (houseNumber != 0)
                            {
                                clearInvalidGangHouse(*room, house, runtime);
                            }
                        }
                        else
                        {
                            removeUnavailableHouseItems(*room, houses, runtime);
                        }
                    }
                    else
                    {
                        restoreEvictedDeeds(*room, houses, services, runtime);
                    }

                    if (room->gangShopKeyAbilityValueAt46E == 0)
                    {
                        moveVisibleCurrencyToHidden(*room);
                        sweepVisibleItems(*room, hiddenItems, services, runtime);
                    }

                    // The error arm is unreachable given the preceding condition, but
                    // it exists in the native control flow and is retained verbatim.
                    if ((room->flagsAt564 & deleteAtCleanupRoomFlag) != 0 && room->gangShopKeyAbilityValueAt46E == 0)
                    {
                        // The deletion pass is performed by sweepHiddenItems below.
                    }
                    else if (room->gangShopKeyAbilityValueAt46E != 0)
                    {
                        MMLog(services.log, runtime,
                              "GANGHOUSE : DELETE_AT_CLEANUP : Skipping room cleanup. Room %u Map %u Gang house Number "
                              "%u.\r\n",
                              static_cast<unsigned>(room->roomNumber), static_cast<unsigned>(room->mapNumber),
                              static_cast<unsigned>(room->gangShopKeyAbilityValueAt46E));
                    }
                    else if ((room->flagsAt564 & deleteAtCleanupRoomFlag) != 0)
                    {
                        MMLog(services.log, runtime,
                              "GANGHOUSE : ERROR : DELETE_AT_CLEANUP : Skipping room cleanup. Room %u Map %u Gang "
                              "house Number "
                              "%u.\r\n",
                              static_cast<unsigned>(room->roomNumber), static_cast<unsigned>(room->mapNumber),
                              static_cast<unsigned>(room->gangShopKeyAbilityValueAt46E));
                    }

                    if (room->gangShopKeyAbilityValueAt46E == 0)
                    {
                        sweepHiddenItems(*room, runtime);
                    }
                }
            }
            return hiddenItems;
        }

        std::int32_t forgivenessFor(std::int32_t elapsedTicks, const PlayerRecord &player,
                                    const CleanupSettings &settings)
        {
            std::int32_t result = 2;
            if ((player.flagsAt700 & 0x0040u) == 0)
            {
                const auto periods =
                    static_cast<std::uint32_t>(elapsedTicks) / static_cast<std::uint32_t>(settings.ticksPerForgiveness);
                const auto raw = periods * static_cast<std::uint32_t>(settings.forgivenessPerPeriod) + 3u;
                result = signedDword(raw);
            }
            // The cap applies to the flagged amount as well.
            if (result > settings.forgivenessCap)
            {
                result = settings.forgivenessCap;
            }
            return result;
        }

        void forgiveLegalScore(PlayerRecord &player, std::int32_t amount, std::int32_t &totalForgiven)
        {
            if (!((player.level < 4 && player.legalScore > 0) || player.level > 3))
            {
                return;
            }

            const auto projected =
                signedDword(static_cast<std::uint32_t>(static_cast<std::int32_t>(player.legalScore)) -
                            static_cast<std::uint32_t>(amount));
            if (projected < -200)
            {
                if (player.legalScore > -200)
                {
                    totalForgiven = wrappedAdd(totalForgiven, player.legalScore + 200);
                    player.legalScore = -200;
                }
                return;
            }

            player.legalScore = signedWord(
                static_cast<std::uint16_t>(wordBits(player.legalScore) - static_cast<std::uint16_t>(amount)));
            totalForgiven = wrappedAdd(totalForgiven, amount);
            if (player.legalScore >= 0)
            {
                return;
            }
            if (player.level < 4)
            {
                player.legalScore = 0;
                return;
            }

            player.legalScore = signedWord(static_cast<std::uint16_t>(wordBits(player.legalScore) + 2u));
            totalForgiven = wrappedAdd(totalForgiven, -2);
            if (player.legalScore > 0)
            {
                player.legalScore = 0;
            }
            if (player.legalScore < -220)
            {
                player.legalScore = -220;
            }
        }

        template <std::size_t Count>
        void cleanPlayerItemArray(std::uint32_t (&items)[Count], std::int16_t (&uses)[Count], PlayerRecord &player,
                                  GangHouseState *houses, GameCleanupRuntime &runtime)
        {
            for (std::size_t slot = 0; slot < Count; ++slot)
            {
                const auto itemNumber = items[slot];
                if (itemNumber == 0)
                {
                    continue;
                }
                if (uses[slot] >= 0)
                {
                    const auto replacement = runtime.cleanupItemAbilityValue(0x79, itemNumber, nullptr);
                    if (replacement != 0)
                    {
                        uses[slot] = signedWord(static_cast<std::uint16_t>(replacement));
                    }
                }

                std::int32_t removedUses = 0;
                if (runtime.cleanupItemHasAbility(0x95, itemNumber, nullptr))
                {
                    runtime.cleanupRemoveInventoryItem(-1, itemNumber, &removedUses, &player);
                }

                const auto houseNumber = runtime.cleanupItemAbilityValue(0xb7, itemNumber, nullptr);
                if (houseNumber == 0 || houseNumber > 10)
                {
                    continue;
                }
                auto &house = nativeHouseIndex(houses, houseNumber);
                if (houseUnavailable(house))
                {
                    runtime.cleanupRemoveInventoryItem(-1, itemNumber, &removedUses, &player);
                    if (runtime.sameas(house.leader, player.bbsName) != 0)
                    {
                        player.flagsAt7D4 |= 0x0800u;
                    }
                    if (runtime.sameas(house.gang, player.gangNameAt6C8) != 0)
                    {
                        player.flagsAt7D4 |= 0x1000u;
                    }
                }
                if (runtime.sameas(player.gangNameAt6C8, house.gang) == 0)
                {
                    runtime.cleanupRemoveInventoryItem(-1, itemNumber, &removedUses, &player);
                }
            }
        }

        void cleanPlayers(GangHouseState *houses, CleanupServices services, GameCleanupRuntime &runtime,
                          const CleanupSettings &settings)
        {
            PlayerRecord player{};
            runtime.dfaSetBlk(RecordTable::player);
            bool found = runtime.dfaAcqLock(&player, sizeof player, nullptr, 0, 0, 0x0c, 0);
            int examined = 0;
            int cleaned = 0;
            int totalUsers = 0;
            std::uint32_t totalMinutes = 0;
            std::int32_t totalForgiven = 0;

            while (found && examined < 10000)
            {
                ++examined;
                ++totalUsers;
                if (player.publicValueAt706 > 0)
                {
                    ++cleaned;
                    const auto elapsedTicks = static_cast<std::int32_t>(player.publicValueAt706);
                    const auto elapsedMinutes = elapsedTicks / 2;
                    totalMinutes += static_cast<std::uint32_t>(elapsedMinutes);
                    player.publicValueAt706 = 0;
                    player.characterLifeAt7C0 += static_cast<std::uint32_t>(elapsedMinutes);

                    const auto forgiveness = forgivenessFor(elapsedMinutes, player, settings);
                    forgiveLegalScore(player, forgiveness, totalForgiven);
                    player.flagsAt700 &= 0xffbfu;

                    cleanPlayerItemArray(player.inventoryItems, player.inventoryUses, player, houses, runtime);
                    cleanPlayerItemArray(player.keyItems, player.keyUses, player, houses, runtime);
                    player.protectionItemAt7E4 = 0;
                    player.flagsAt7D4 &= 0xbfffu;

                    auto *room = runtime.get_room_data(player.roomNumber, player.mapNumber);
                    // TODO: fix after compatibility validation. The DLL dereferences
                    // a missing current room during cleanup.
                    if ((room->flagsAt564 & gangHouseRoomFlag) != 0)
                    {
                        auto &house = nativeHouseIndex(houses, room->gangShopKeyAbilityValueAt46E);
                        if (houseUnavailable(house) && room->gangShopKeyAbilityValueAt46E != 0)
                        {
                            player.mapNumber = 1;
                            player.roomNumber =
                                player.legalScore < 40 ? settings.normalStartRoom : settings.evilStartRoom;
                        }
                    }

                    if (!runtime.dfaUpdateDup(&player, sizeof player))
                    {
                        runtime.internal_error("Failplayerupdatclean", -1);
                    }
                }
                found = runtime.dfaAcqLock(&player, sizeof player, &player, sizeof player, 0, 8, 0);
            }
            runtime.dfaRstBlk();

            runtime.shocst("MajorMUD User cleanup", std::to_string(cleaned) + " (" + std::to_string(totalUsers) +
                                                        ") users, " + std::to_string(totalMinutes) + " mins, " +
                                                        std::to_string(totalForgiven) + " EPs forgiven");
            if (runtime.cleanupDiagnosticsEnabled())
            {
                runtime.internal_error(std::to_string(cleaned) + " users, " + std::to_string(totalMinutes) +
                                           " minutes, " + std::to_string(totalForgiven) + " evil points, " +
                                           std::to_string(totalUsers) + " total users.\r",
                                       -1);
            }
        }

        void pruneDisbandedGangs(GameCleanupRuntime &runtime)
        {
            runtime.dfaSetBlk(RecordTable::gang);
            GangRecord gang{};
            bool found = runtime.dfaStepLock(&gang, sizeof gang, 0x21, 0);
            int examined = 0;
            while (found && examined < 10000)
            {
                ++examined;
                const bool retain = gang.members != 0 && (gang.flagsAt50 & 0x02u) == 0;
                if (retain)
                {
                    found = runtime.dfaStepLock(&gang, sizeof gang, 0x18, 0);
                    continue;
                }
                const auto position = runtime.dfaAbs();
                if (runtime.dfaAcqAbsLock(&gang, sizeof gang, position, 0, 0))
                {
                    runtime.dfaDelete();
                }
                found = runtime.dfaStepLock(&gang, sizeof gang, 0x21, 0);
            }
            runtime.dfaRstBlk();
        }

    } // namespace

    void ljngame_mcurou(CleanupServices services, GameCleanupRuntime &runtime, CleanupSettings settings)
    {
        // The DLL initializes only these three fields for houses 1 through 10 and
        // leaves house 0 and the names on its stack uninitialized; the table is
        // zeroed here so an undiscovered house reads as empty names.
        GangHouseState houses[11]{};
        for (int house = 1; house <= 10; ++house)
        {
            houses[house].flags = 0;
            houses[house].occupied = 0;
            houses[house].tax = 0;
        }

        runtime.shocst("MajorMUD - Notice", "Starting Cleanup");
        runtime.serviceHost(1);
        open_mm_log(services.log, runtime);
        MMLog(services.log, runtime, "Entering cleanup\n");

        discoverGangHouses(houses, services, runtime);
        collectGangHouseTaxes(houses, services, runtime);
        const auto hiddenItems = sweepRooms(houses, services, runtime);
        runtime.shocst("MajorMUD Items swept up", "Hid " + std::to_string(hiddenItems) + " items.");

        for (int houseNumber = 1; houseNumber <= 10; ++houseNumber)
        {
            const auto &house = houses[houseNumber];
            if ((house.flags & evictHouseFlag) != 0)
            {
                MMLog(services.log, runtime, "GANGHOUSE : HOUSE %d : Effective eviction flag set.\r\n", houseNumber);
            }
            if (nativeBrokenTaxFlagTest(house.flags))
            {
                MMLog(services.log, runtime, "GANGHOUSE : HOUSE %d : House tax paid flag NOT set.\r\n", houseNumber);
            }
            if (house.occupied == 0)
            {
                MMLog(services.log, runtime, "GANGHOUSE : HOUSE %d : Not Occupied.\r\n", houseNumber);
            }
        }

        cleanPlayers(houses, services, runtime, settings);
        runtime.cleanupSaveBuffers(services.buffers);
        pruneDisbandedGangs(runtime);
        runtime.shocst("MajorMUD - Notice", "Cleanup Complete");
        close_mm_log(services.log, runtime);
    }

    bool GameCleanupRuntime::cleanupItemHasAbility(std::uint32_t ability, std::uint32_t itemNumber,
                                                   const ItemRecord *item)
    {
        return item_has_ability(ability, itemNumber, item, *this);
    }

    std::int32_t GameCleanupRuntime::cleanupItemAbilityValue(std::uint32_t ability, std::uint32_t itemNumber,
                                                             const ItemRecord *item)
    {
        return get_item_ability_value(ability, itemNumber, item, *this);
    }

    void GameCleanupRuntime::cleanupRemoveInventoryItem(int user, std::uint32_t itemNumber, std::int32_t *uses,
                                                        PlayerRecord *player)
    {
        (void)remove_item_from_inventory(user, itemNumber, uses, player, *this, *this, *this, *this);
    }

    void GameCleanupRuntime::cleanupRemoveRoomItem(std::uint32_t room, std::uint32_t map, const char *name,
                                                   std::uint8_t *wasHidden, std::int32_t *uses)
    {
        (void)remove_item_from_room(room, map, name, wasHidden, uses, *this, *this, *this, *this);
    }

    void GameCleanupRuntime::cleanupSaveBuffers(const BufferAllocationState &buffers)
    {
        save_buffers(0, buffers, *this);
    }

} // namespace wccmmud

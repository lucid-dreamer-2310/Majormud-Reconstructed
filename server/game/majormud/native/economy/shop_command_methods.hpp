#pragma once

#include "addon_methods.hpp"
#include "combat_command_methods.hpp"
#include "item_inventory_methods.hpp"
#include "spell_effect_methods.hpp"

namespace wccmmud
{

class ShopItemDisplayRuntime
{
    public:
        virtual ~ShopItemDisplayRuntime() = default;
        // The native helper returns a pointer into ShopRecord::itemIds. The
        // adapter returns that item number directly and reports how many partial
        // matches it displayed when no single item was selected.
        virtual const std::uint32_t *getShopItemFromName(const char *query, ShopRecord &shop,
                                                         std::int32_t &matchCount) = 0;
        virtual void displayItemDescription(std::uint32_t item) = 0;
};

bool display_item_in_shop(int user, const char *query, PlayerRecords &players, RoomRecords &rooms, ShopRecords &shops,
                          ShopItemDisplayRuntime &runtime);

class SellCommandRuntime : public AppraiseRuntime, public BufferedGameOutput
{
};

bool cmd_sell(PlayerRecord *player, RoomRecords &rooms, SellCommandRuntime &runtime);

class SellItemRuntime : public RoomBroadcast,
                        public PlayerRecords,
                        public ShopRecords,
                        public ItemRecords,
                        public ItemOwnerRuntime,
                        public RecordDatabase
{
    public:
        virtual ItemRecord *findItemInInventory(int user, const char *query, std::int32_t &uses,
                                                std::int32_t &matchedWords, std::uint8_t &slot,
                                                std::int32_t &matchCount, std::uint32_t flags) = 0;
};
void sell_item(std::uint32_t shopNumber, const char *query, bool appraiseOnly, MultipleOptions &options,
               const CurrencyNames &currencyNames, SellItemRuntime &runtime, CurrencyRates rates = {});

struct BuyItemSettings
{
        // DLL option at 00482d10, multiplied by 10,000 with 32-bit wrapping.
        std::uint32_t gangHouseExperienceBase = 0;
};

class BuyItemRuntime : public GangShopDepositRuntime,
                       public PlayerRecords,
                       public ShopRecords,
                       public ClassRecords,
                       public SpellRecords,
                       public ItemRecords,
                       public UserAbilities,
                       public ItemOwnerRuntime,
                       public RecordDatabase,
                       public SpellUpkeepRuntime
{
    public:
        virtual bool diagnosticsEnabled(int user) const = 0;
        virtual void trainLevel(int user) = 0;
        virtual void tell_room(std::uint32_t map, std::uint32_t room, int argument3, int argument4, int argument5,
                               std::uint8_t argument6, std::uint8_t argument7, std::uint8_t argument8) = 0;
};

// 0041b86f. Purchase one shop item or invoke the type-five/type-eight service.
void buy_item(std::uint32_t shopNumber, const char *query, MultipleOptions &options, GangCache &gangs,
              BankbookCache *bankbooks, const CurrencyNames &currencyNames, const BuyItemSettings &settings,
              BuyItemRuntime &runtime, CurrencyRates rates = {});

class UnstockCommandRuntime : public RoomBroadcast,
                              public PlayerRecords,
                              public RoomRecords,
                              public ShopRecords,
                              public ItemRecords,
                              public UserAbilities,
                              public ItemOwnerRuntime,
                              public RecordDatabase
{
    public:
        virtual int argumentCount() const = 0;
        virtual const char *argument(std::size_t index) const = 0;
        virtual void rstrin() = 0;
        virtual bool diagnosticsEnabled(int user) const = 0;
};
std::uint32_t cmd_unstock(PlayerRecord *player, MultipleOptions &options, UnstockCommandRuntime &runtime);

class StockCommandRuntime : public InventorySearchRuntime,
                            public RoomRecords,
                            public ShopRecords,
                            public RecordDatabase,
                            public ItemOwnerRuntime
{
    public:
        virtual int argumentCount() const = 0;
        // STOCK passes argv[1] to a native helper that may edit the query in place.
        virtual char *argument(std::size_t index) = 0;
        virtual void rstrin() = 0;
        virtual const CurrencyNames &currencyNames() const = 0;
        virtual bool stockDiagnosticsEnabled(int user) const = 0;
        // Keeps the native spr("%lu", item) then prf(diagnostic, slot, result)
        // sequence visible to the host adapter.
        virtual std::string_view sprStockItemNumber(std::uint32_t item) = 0;
        virtual void prfGangShopSlot(int slot, std::string_view itemNumber) = 0;
        virtual void tell_room(std::uint32_t map, std::uint32_t room, int argument3, int argument4, int argument5,
                               std::uint8_t argument6, std::uint8_t argument7, std::uint8_t argument8) = 0;
};
std::uint32_t cmd_stock(PlayerRecord *player, MultipleOptions &options, StockCommandRuntime &runtime);

class BuyCommandRuntime : public BufferedGameOutput, public TextPrimitives
{
    public:
        virtual int argumentCount() const = 0;
        virtual const char *argument(std::size_t index) const = 0;
        virtual void rstrin() = 0;
        virtual void buyItem(std::uint32_t shop, const char *query) = 0;
        virtual bool performSpecialCommand(int user, std::uint32_t textBlock) = 0;
        virtual void prfPrompt(int user) = 0;
        virtual void resetMessageBlock() = 0;
        virtual bool bufferDiagnosticsEnabled() const = 0;
        virtual std::uint8_t diagnosticMode(int user) const = 0;
        virtual void displayBufferStatistics() = 0;
};

bool cmd_buy(PlayerRecord *player, RoomRecords &rooms, BuyCommandRuntime &runtime);

class EquipCommandRuntime : public BufferedGameOutput
{
    public:
        virtual int argumentCount() const = 0;
        virtual const char *argument(std::size_t index) const = 0;
        virtual void rstrin() = 0;
        virtual void displayInventoryItems(int user) = 0;
        // find_item_in_inventory also receives three byte-sized scratch outputs.
        // cmd_equip never reads them, so the adapter owns them. matchState is the
        // fourth output and is initialized to zero before every lookup.
        virtual ItemRecord *findUnequippedInventoryItem(int user, const char *query, std::uint32_t &matchState,
                                                        std::uint32_t flags) = 0;
        virtual void readyWeapon(int user, const char *query, ItemRecord &item) = 0;
        virtual void wearArmour(int user, const char *query, ItemRecord &item) = 0;
};

bool cmd_equip(PlayerRecord *player, MultipleOptions &options, EquipCommandRuntime &runtime);

} // namespace wccmmud

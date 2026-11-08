#pragma once

#include "character_methods.hpp"
#include "equipment_methods.hpp"
#include "item_owner_methods.hpp"

#include <cstdint>
#include <string_view>

namespace wccmmud
{

class ItemChargeRuntime : public RoomBroadcast, public PlayerRecords, public ItemOwnerRuntime
{
    public:
        virtual void appendItemFormat(std::string_view format, const char *itemName) = 0;
        virtual void appendPlayerItemFormat(std::string_view format, const char *playerName, const char *itemName) = 0;
};

// Native result convention: true for invalid inputs, a missing matching slot,
// or an item removed at zero uses; false when a charge remains or uses is -1.
bool deduct_item_charge(int user, ItemRecord *item, std::int32_t &uses, ItemRecords &items, MessageCache &messages,
                        RecordDatabase &database, ItemChargeRuntime &runtime);

class SpellComponentRuntime : public ItemChargeRuntime
{
    public:
        virtual void prfPrompt(int user) = 0;
};

// Recovered semantic name for FUN_0043fdcc.
bool consume_spell_material_component(PlayerRecord &player, int user, const SpellRecord &spell,
                                      std::uint32_t requiredItem, ItemRecords &items, MessageCache &messages,
                                      RecordDatabase &database, SpellComponentRuntime &runtime);

} // namespace wccmmud

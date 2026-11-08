#pragma once

#include "item_charge_methods.hpp"
#include "room_item_cleanup_methods.hpp"

#include <cstdint>
#include <string_view>

namespace wccmmud
{

class ItemTargetCastRuntime : public SpellComponentRuntime,
                              public RoomItemCleanupRuntime,
                              public ClassRecords,
                              public ItemRecords,
                              public RandomSource
{
    public:
        virtual bool checkConfusion(int user, PlayerRecord &player) = 0;
        // Native global 004877f4 controls whether the interrupted-combat message
        // is displayed on the dead/afraid early exit.
        virtual bool autocombatBreakDisplayEnabled() const = 0;
        virtual void displayAutocombatBroken(int user, bool announceToRoom) = 0;
        virtual SpellToldFlags &spellToldFlags() = 0;
        virtual bool spellDiagnostics(int user) const = 0;
        virtual std::string_view abilityName(std::uint16_t ability) const = 0;
        virtual void internalError(std::string_view message, int user) = 0;
};

// 00449232. Casts a spell whose native target kind is carried/room item.
std::uint32_t cast_item_target(const SpellRecord *spell, int user, std::uint32_t itemNumber, bool fromItem,
                               MessageCache &messages, RecordDatabase &database, ItemTargetCastRuntime &runtime);

} // namespace wccmmud

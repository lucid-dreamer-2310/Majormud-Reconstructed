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

            // Direct native calls to the draft children FUN_0043fdcc and
            // FUN_0046c241; hosts forward to consume_spell_material_component and
            // remove_item_from_room_slots so the root can be compared with them controlled.
            virtual bool consumeSpellMaterialComponent(PlayerRecord &player, int user, const SpellRecord &spell,
                                                       std::uint32_t requiredItem) = 0;
            virtual bool removeItemFromRoomSlots(std::uint32_t roomNumber, std::uint32_t mapNumber,
                                                 std::uint32_t itemNumber) = 0;
    };

    // 00449232. Casts a spell whose native target kind is carried/room item. The
    // DLL returns its result in AL; the upper EAX bytes are not part of the contract.
    std::uint32_t cast_item_target(const SpellRecord *spell, int user, std::uint32_t itemNumber, bool fromItem,
                                   ItemTargetCastRuntime &runtime);

} // namespace wccmmud

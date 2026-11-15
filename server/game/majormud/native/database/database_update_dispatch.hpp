#pragma once

#include "database_update_methods.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace wccmmud
{

    // The original requests2032 bytes of capacity; stock logical update rows are
    // 2020 bytes. The borrowed payload begins at+8 and may retain the opaque tail.
    struct UpdateImportRecord
    {
            std::array<std::uint8_t, 0x7f0> bytes{};
    };

    struct DatabaseUpdateDispatchBindings
    {
            char *argumentBuffer = nullptr;    // 004790d8; captured after scratch acquire
            void *textBlockDatabase = nullptr; // 00479148; read at type9 selection
            void *actionDatabase = nullptr;    // 0047914c; read at type10 selection
    };

    // Each method represents a distinct original call. Import implementations and
    // cache/pool/log services remain separate from verification of this root.
    class DatabaseUpdateDispatchRuntime : public BufferedGameOutput
    {
        public:
            virtual TextBlockRecord *acquireTextBlockBuffer() = 0;            // 00433724
            virtual void releaseTextBlockBuffer(TextBlockRecord *record) = 0; // 00433752
            // Race/class/spell arguments are DWORD pushes of zero-extended input WORDs.
            virtual RaceRecord *raceForUpdate(std::uint32_t number) = 0;
            virtual ClassRecord *classForUpdate(std::uint32_t number) = 0;
            virtual RoomRecord *roomForUpdate(std::uint32_t room, std::uint32_t map) = 0;
            virtual ShopRecord *shopForUpdate(std::uint32_t number) = 0;
            virtual ItemRecord *itemForUpdate(std::uint32_t number) = 0;
            virtual SpellRecord *spellForUpdate(std::uint32_t number) = 0;
            virtual KnownMonsterRecord *knownMonsterForUpdate(std::uint32_t number) = 0;
            virtual MessageRecord *messageForUpdate(std::uint32_t number) = 0;
            virtual void selectUpdateDatabase(void *handle) = 0;
            virtual std::uint16_t acquireUpdateTarget(void *destination, void *key, int keyNumber, int operation,
                                                      int lock) = 0; // AX truth
            virtual void resetSelection() = 0;
            virtual void clearActionBuffer(void *destination, std::size_t bytes) = 0;
            virtual void copyActionName(char *destination, const char *source) = 0;
            virtual std::uint16_t sameActionName(const char *first, const char *second) = 0;
            virtual void beginUpdateLog() = 0;                  // 00476d84
            virtual void appendUpdateLog(const char *text) = 0; // MMLog
            virtual void endUpdateLog() = 0;                    // 00476daa
            virtual void insertRace(const RaceRecord *incoming) = 0;
            virtual void updateRace(const RaceRecord *incoming, RaceRecord *existing) = 0;
            virtual void insertClass(const ClassRecord *incoming) = 0;
            virtual void updateClass(const ClassRecord *incoming, ClassRecord *existing) = 0;
            virtual void insertRoom(const RoomRecord *incoming) = 0;
            virtual void updateRoom(const RoomRecord *incoming, RoomRecord *existing) = 0;
            virtual void insertShop(const ShopRecord *incoming) = 0;
            virtual void updateShop(const ShopRecord *incoming, ShopRecord *existing) = 0;
            virtual void insertItem(const ItemRecord *incoming) = 0;
            virtual void updateItem(const ItemRecord *incoming, ItemRecord *existing) = 0;
            virtual void insertSpell(const SpellRecord *incoming) = 0;
            virtual void updateSpell(const SpellRecord *incoming, SpellRecord *existing) = 0;
            virtual void insertKnownMonster(const KnownMonsterRecord *incoming) = 0;
            virtual void updateKnownMonster(const KnownMonsterRecord *incoming, KnownMonsterRecord *existing) = 0;
            virtual void insertMessage(const MessageRecord *incoming) = 0;
            virtual void updateMessage(const MessageRecord *incoming, MessageRecord *existing) = 0;
            virtual void insertTextBlock(const TextBlockRecord *incoming) = 0;
            virtual void updateTextBlock(const TextBlockRecord *incoming, const TextBlockRecord *existing) = 0;
            virtual void insertAction(const ActionRecord *incoming) = 0;
            virtual void updateAction(const ActionRecord *incoming, const ActionRecord *existing) = 0;
    };

    // 0045e113. NULL and unknown kinds still acquire and return the scratch buffer.
    void dispatch_database_update_record(const UpdateImportRecord *borrowedRecord, DatabaseUpdatePollingState &state,
                                         DatabaseUpdateDispatchBindings &bindings,
                                         DatabaseUpdateDispatchRuntime &runtime);

} // namespace wccmmud

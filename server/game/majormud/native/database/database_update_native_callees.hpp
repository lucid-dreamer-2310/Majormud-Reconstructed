#pragma once

#include "database_update_dispatch.hpp"

namespace wccmmud
{

    // Functional bridge to the existing reconstructed import callees. Pool,
    // lookup, string, DFA and host/log services remain abstract. Root replay does
    // not establish full equivalence of these independently drafted callees.
    class DatabaseUpdateNativeCallees : public DatabaseUpdateDispatchRuntime
    {
        public:
            DatabaseUpdateNativeCallees(GameRecordCaches &caches, RecordDatabase &database,
                                        DatabaseUpdateProgress &progress)
                : caches_(caches), database_(database), progress_(progress)
            {
            }

            void insertRace(const RaceRecord *incoming) override;
            void updateRace(const RaceRecord *incoming, RaceRecord *existing) override;
            void insertClass(const ClassRecord *incoming) override;
            void updateClass(const ClassRecord *incoming, ClassRecord *existing) override;
            void insertRoom(const RoomRecord *incoming) override;
            void updateRoom(const RoomRecord *incoming, RoomRecord *existing) override;
            void insertShop(const ShopRecord *incoming) override;
            void updateShop(const ShopRecord *incoming, ShopRecord *existing) override;
            void insertItem(const ItemRecord *incoming) override;
            void updateItem(const ItemRecord *incoming, ItemRecord *existing) override;
            void insertSpell(const SpellRecord *incoming) override;
            void updateSpell(const SpellRecord *incoming, SpellRecord *existing) override;
            void insertKnownMonster(const KnownMonsterRecord *incoming) override;
            void updateKnownMonster(const KnownMonsterRecord *incoming, KnownMonsterRecord *existing) override;
            void insertMessage(const MessageRecord *incoming) override;
            void updateMessage(const MessageRecord *incoming, MessageRecord *existing) override;
            void insertTextBlock(const TextBlockRecord *incoming) override;
            void updateTextBlock(const TextBlockRecord *incoming, const TextBlockRecord *existing) override;
            void insertAction(const ActionRecord *incoming) override;
            void updateAction(const ActionRecord *incoming, const ActionRecord *existing) override;

        private:
            GameRecordCaches &caches_;
            RecordDatabase &database_;
            DatabaseUpdateProgress &progress_;
    };

} // namespace wccmmud

#include "database_update_native_callees.hpp"
#include "shop_sync_methods.hpp"

namespace wccmmud
{
    namespace
    {
        class ShopImportOutput final : public ShopSyncRuntime
        {
            public:
                ShopImportOutput(DatabaseUpdateProgress &progress, BufferedGameOutput &output)
                    : progress_(progress), output_(output)
                {
                }

                int currentUser() const override
                {
                    return output_.currentUser();
                }

                void append(std::string_view text) override
                {
                    output_.append(text);
                }

                void tell_user(int user) override
                {
                    output_.tell_user(user);
                }

                void clrprf() override
                {
                    output_.clrprf();
                }

                bool suppressWaitCycle() const override
                {
                    return progress_.silent;
                }

                void prfWaitCycle() override
                {
                    prf_wait_cycle(progress_.waitCycle, output_);
                }

            private:
                DatabaseUpdateProgress &progress_;
                BufferedGameOutput &output_;
        };
    } // namespace

    void DatabaseUpdateNativeCallees::insertRace(const RaceRecord *incoming)
    {
        insert_race_for_import(incoming, database_, progress_, *this);
    }

    void DatabaseUpdateNativeCallees::updateRace(const RaceRecord *incoming, RaceRecord *existing)
    {
        update_race_record_for_import(incoming, existing, progress_, *this);
    }

    void DatabaseUpdateNativeCallees::insertClass(const ClassRecord *incoming)
    {
        insert_class_for_import(incoming, database_, progress_, *this);
    }

    void DatabaseUpdateNativeCallees::updateClass(const ClassRecord *incoming, ClassRecord *existing)
    {
        update_class_record_for_import(incoming, existing, progress_, *this);
    }

    void DatabaseUpdateNativeCallees::insertRoom(const RoomRecord *incoming)
    {
        insert_room_for_import(incoming, database_, progress_, *this);
    }

    void DatabaseUpdateNativeCallees::updateRoom(const RoomRecord *incoming, RoomRecord *existing)
    {
        update_room_record_for_import(incoming, existing, caches_, progress_, *this);
    }

    void DatabaseUpdateNativeCallees::insertShop(const ShopRecord *incoming)
    {
        insert_shop_for_import(incoming, database_, progress_, *this);
    }

    void DatabaseUpdateNativeCallees::updateShop(const ShopRecord *incoming, ShopRecord *existing)
    {
        ShopImportOutput output(progress_, *this);
        synchronize_shop_record(incoming, existing, output);
    }

    void DatabaseUpdateNativeCallees::insertItem(const ItemRecord *incoming)
    {
        insert_item_for_import(incoming, database_, progress_, *this);
    }

    void DatabaseUpdateNativeCallees::updateItem(const ItemRecord *incoming, ItemRecord *existing)
    {
        update_item_record_for_import(incoming, existing, progress_, *this);
    }

    void DatabaseUpdateNativeCallees::insertSpell(const SpellRecord *incoming)
    {
        insert_spell_for_import(incoming, database_, progress_, *this);
    }

    void DatabaseUpdateNativeCallees::updateSpell(const SpellRecord *incoming, SpellRecord *existing)
    {
        update_spell_record_for_import(incoming, existing, progress_, *this);
    }

    void DatabaseUpdateNativeCallees::insertKnownMonster(const KnownMonsterRecord *incoming)
    {
        insert_known_monster_for_import(incoming, database_, progress_, *this);
    }

    void DatabaseUpdateNativeCallees::updateKnownMonster(const KnownMonsterRecord *incoming,
                                                         KnownMonsterRecord *existing)
    {
        update_known_monster_for_import(incoming, existing, progress_, *this);
    }

    void DatabaseUpdateNativeCallees::insertMessage(const MessageRecord *incoming)
    {
        insert_message_for_import(incoming, database_, progress_, *this);
    }

    void DatabaseUpdateNativeCallees::updateMessage(const MessageRecord *incoming, MessageRecord *existing)
    {
        update_message_record_for_import(incoming, existing, progress_, *this);
    }

    void DatabaseUpdateNativeCallees::insertTextBlock(const TextBlockRecord *incoming)
    {
        insert_text_block_for_import(incoming, database_, progress_, *this);
    }

    void DatabaseUpdateNativeCallees::updateTextBlock(const TextBlockRecord *incoming, const TextBlockRecord *existing)
    {
        update_text_block_for_import(incoming, existing, database_, progress_, *this);
    }

    void DatabaseUpdateNativeCallees::insertAction(const ActionRecord *incoming)
    {
        insert_action_for_import(incoming, database_, progress_, *this);
    }

    void DatabaseUpdateNativeCallees::updateAction(const ActionRecord *incoming, const ActionRecord *existing)
    {
        update_action_record_for_import(incoming, existing, database_, progress_, *this);
    }

} // namespace wccmmud

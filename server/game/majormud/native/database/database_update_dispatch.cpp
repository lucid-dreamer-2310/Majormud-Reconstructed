#include "database_update_dispatch.hpp"

#include <cstring>

namespace wccmmud
{
    namespace
    {
        template <typename T> T readAt(const void *pointer, std::size_t offset)
        {
            T value;
            std::memcpy(&value, static_cast<const std::uint8_t *>(pointer) + offset, sizeof value);
            return value;
        }

        template <typename T> void writeAt(void *pointer, std::size_t offset, T value)
        {
            std::memcpy(static_cast<std::uint8_t *>(pointer) + offset, &value, sizeof value);
        }
    } // namespace

    // 0045e113. Keep borrowed source/scratch/argument pointers alive across services;
    //  do not copy payloads or replace the original shared buffers with locals.
    void dispatch_database_update_record(const UpdateImportRecord *borrowedRecord, DatabaseUpdatePollingState &state,
                                         DatabaseUpdateDispatchBindings &bindings,
                                         DatabaseUpdateDispatchRuntime &runtime)
    {
        auto *scratch = runtime.acquireTextBlockBuffer();
        char *const argumentBuffer = bindings.argumentBuffer;
        const auto *incoming = reinterpret_cast<const std::uint8_t *>(borrowedRecord);
        if (incoming == nullptr)
        {
            runtime.releaseTextBlockBuffer(scratch);
            return;
        }
        switch (incoming[4])
        {
        case 1:
        {
            auto *existing = runtime.raceForUpdate(readAt<std::uint16_t>(incoming, 8));
            const auto *payload = reinterpret_cast<const RaceRecord *>(incoming + 8);
            if (existing)
            {
                runtime.updateRace(payload, existing);
            }
            else
            {
                runtime.insertRace(payload);
            }
            break;
        }
        case 2:
        {
            auto *existing = runtime.classForUpdate(readAt<std::uint16_t>(incoming, 8));
            const auto *payload = reinterpret_cast<const ClassRecord *>(incoming + 8);
            if (existing)
            {
                runtime.updateClass(payload, existing);
            }
            else
            {
                runtime.insertClass(payload);
            }
            break;
        }
        case 3:
        {
            auto *existing =
                runtime.roomForUpdate(readAt<std::uint32_t>(incoming, 12), readAt<std::uint32_t>(incoming, 8));
            const auto *payload = reinterpret_cast<const RoomRecord *>(incoming + 8);
            if (existing)
            {
                runtime.updateRoom(payload, existing);
            }
            else
            {
                runtime.insertRoom(payload);
            }
            break;
        }
        case 4:
        {
            auto *existing = runtime.shopForUpdate(readAt<std::uint32_t>(incoming, 8));
            if (existing == nullptr)
            {
                runtime.insertShop(reinterpret_cast<const ShopRecord *>(incoming + 8));
            }
            else if (readAt<std::uint16_t>(existing, 0xcc) == 11)
            {
                runtime.beginUpdateLog();
                runtime.appendUpdateLog("AUTO UPDATE : skipping GANG SHOP.\r\n");
                runtime.endUpdateLog();
            }
            else
            {
                runtime.updateShop(reinterpret_cast<const ShopRecord *>(incoming + 8), existing);
            }
            break;
        }
        case 5:
        {
            auto *existing = runtime.itemForUpdate(readAt<std::uint32_t>(incoming, 8));
            const auto *payload = reinterpret_cast<const ItemRecord *>(incoming + 8);
            if (existing)
            {
                runtime.updateItem(payload, existing);
            }
            else
            {
                runtime.insertItem(payload);
            }
            break;
        }
        case 6:
        {
            auto *existing = runtime.spellForUpdate(readAt<std::uint16_t>(incoming, 8));
            const auto *payload = reinterpret_cast<const SpellRecord *>(incoming + 8);
            if (existing)
            {
                runtime.updateSpell(payload, existing);
            }
            else
            {
                runtime.insertSpell(payload);
            }
            break;
        }
        case 7:
        {
            auto *existing = runtime.knownMonsterForUpdate(readAt<std::uint32_t>(incoming, 8));
            const auto *payload = reinterpret_cast<const KnownMonsterRecord *>(incoming + 8);
            if (existing)
            {
                runtime.updateKnownMonster(payload, existing);
            }
            else
            {
                runtime.insertKnownMonster(payload);
            }
            break;
        }
        case 8:
        {
            auto *existing = runtime.messageForUpdate(readAt<std::uint32_t>(incoming, 8));
            const auto *payload = reinterpret_cast<const MessageRecord *>(incoming + 8);
            if (existing)
            {
                runtime.updateMessage(payload, existing);
            }
            else
            {
                runtime.insertMessage(payload);
            }
            break;
        }
        case 9:
        {
            runtime.selectUpdateDatabase(bindings.textBlockDatabase);
            writeAt<std::uint32_t>(scratch, 0x10, readAt<std::uint32_t>(incoming, 0x18));
            writeAt<std::uint16_t>(scratch, 0, readAt<std::uint16_t>(incoming, 8));
            const bool found = runtime.acquireUpdateTarget(scratch, scratch, 0, 9, 0) != 0 &&
                               readAt<std::uint32_t>(scratch, 0x10) == readAt<std::uint32_t>(incoming, 0x18) &&
                               readAt<std::uint16_t>(scratch, 0) == readAt<std::uint16_t>(incoming, 8);
            runtime.resetSelection();
            const auto *payload = reinterpret_cast<const TextBlockRecord *>(incoming + 8);
            if (found)
            {
                runtime.updateTextBlock(payload, scratch);
            }
            else
            {
                runtime.insertTextBlock(payload);
            }
            break;
        }
        case 10:
        {
            runtime.selectUpdateDatabase(bindings.actionDatabase);
            runtime.clearActionBuffer(argumentBuffer, 0x3f2);
            runtime.copyActionName(argumentBuffer, reinterpret_cast<const char *>(incoming + 8));
            const bool found =
                runtime.acquireUpdateTarget(argumentBuffer, argumentBuffer, 0, 9, 0) != 0 &&
                runtime.sameActionName(argumentBuffer, reinterpret_cast<const char *>(incoming + 8)) != 0;
            runtime.resetSelection();
            const auto *payload = reinterpret_cast<const ActionRecord *>(incoming + 8);
            if (found)
            {
                runtime.updateAction(payload, reinterpret_cast<const ActionRecord *>(argumentBuffer));
            }
            else
            {
                runtime.insertAction(payload);
            }
            break;
        }
        default:
            runtime.releaseTextBlockBuffer(scratch);
            return;
        }
        if (state.automatic == 0)
        {
            runtime.tell_user(runtime.currentUser());
        }
        runtime.releaseTextBlockBuffer(scratch);
    }

} // namespace wccmmud

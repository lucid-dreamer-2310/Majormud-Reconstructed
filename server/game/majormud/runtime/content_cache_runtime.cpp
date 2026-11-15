#include "world_runtime.hpp"
#include "sqlite_record_reader.hpp"
#include "player_methods.hpp"
#include <type_traits>

namespace wccmmud::runtime
{
    void WorldRuntime::loadSourceContentRecords()
    {
        contentTables_.clear();
        const auto load = [&](auto prototype, RecordTable table, const char *file)
        {
            using Record = decltype(prototype);
            std::vector<std::uint8_t> bytes;
            std::uint64_t count = 0;
            std::string error;
            if (!readSqliteRecords(data.directory() / file, sizeof(Record), bytes, count, error))
            {
                throw std::runtime_error(error);
            }
            AutoincrementTable::Rows rows;
            for (std::size_t offset = 0; offset < bytes.size(); offset += sizeof(Record))
            {
                Record record;
                std::memcpy(&record, bytes.data() + offset, sizeof record);
                // Only immutable imports lose state belonging to the previous game.
                if constexpr (std::is_same_v<Record, ItemRecord>)
                {
                    record.logicalOwnerCountAt2F0 = 0;
                }
                if constexpr (std::is_same_v<Record, KnownMonsterRecord>)
                {
                    clearUnrestoredKnownMonsterState(record);
                }
                const auto *begin = reinterpret_cast<const unsigned char *>(&record);
                rows.emplace_back(begin, begin + sizeof record);
            }
            contentTables_.try_emplace(table, sizeof(Record), sizeof(prototype.number))
                .first->second.restore(std::move(rows));
        };
        load(ItemRecord{}, RecordTable::item, "wccitem2.db");
        load(SpellRecord{}, RecordTable::spell, "wccspel2.db");
        load(RaceRecord{}, RecordTable::race, "wccrace2.db");
        load(ClassRecord{}, RecordTable::profession, "wccclas2.db");
        load(KnownMonsterRecord{}, RecordTable::knownMonster, "wccknms2.db");
        load(ShopRecord{}, RecordTable::shop, "wccshop2.db");
    }

    AutoincrementTable *WorldRuntime::selectedContentTable()
    {
        const auto found = contentTables_.find(cursor_.table);
        if (found == contentTables_.end())
        {
            return nullptr;
        }
        if (cursor_.keyNumber != 0)
        {
            throw std::runtime_error("Content table has only key zero");
        }
        return &found->second;
    }

    namespace
    {
        class WorldBuffers final : public BufferLifecycleRuntime, public EnergyDiagnostics
        {
            public:
                explicit WorldBuffers(WorldRuntime &world) : world_(world)
                {
                }

                WorldBuffers(WorldRuntime &world, const int &terminalCount, PlayerRecords &players,
                             PlayerBufferDiagnostics &diagnostics)
                    : world_(world), terminalCount_(&terminalCount), players_(&players), diagnostics_(&diagnostics)
                {
                }

                bool allocateBuffer(BufferFamily, std::uint32_t, std::size_t) override
                {
                    if (!players_)
                    {
                        throw std::logic_error("Host cache storage is constructed by WorldRuntime");
                    }
                    // WorldRuntime constructed the eleven cache arrays; GameRuntime owns
                    // the terminal records before entering this original call sequence.
                    return true;
                }

                void clearBuffer(BufferFamily family) override
                {
                    if (!players_)
                    {
                        throw std::logic_error("Host cache reset requires lifecycle context");
                    }
                    switch (family)
                    {
                    case BufferFamily::player:
                        clear_players_to_null(*terminalCount_, *players_, *diagnostics_);
                        break;
                    case BufferFamily::room:
                        world_.roomCache.clearAll();
                        break;
                    case BufferFamily::monster:
                        world_.monsterCache.clearAll();
                        break;
                    case BufferFamily::knownMonster:
                        world_.knownMonsterCache.clearAll();
                        break;
                    case BufferFamily::item:
                        world_.itemCache.clearAll();
                        break;
                    case BufferFamily::spell:
                        world_.spellCache.clearAll();
                        break;
                    case BufferFamily::profession:
                        world_.classCache.clearAll();
                        break;
                    case BufferFamily::race:
                        world_.raceCache.clearAll();
                        break;
                    case BufferFamily::shop:
                        world_.shopCache.clearAll();
                        break;
                    case BufferFamily::bankbook:
                        world_.bankbooks.clear_bankbooks_to_null();
                        break;
                    case BufferFamily::message:
                        world_.messages.clear_messages_to_null(*this);
                        break;
                    case BufferFamily::gang:
                        world_.gangs.clear_gangs_to_null();
                        break;
                    case BufferFamily::count:
                        throw std::logic_error("Unexpected buffer family");
                    }
                }

                std::uint8_t saveBuffer(BufferFamily family, std::uint16_t slot) override
                {
                    switch (family)
                    {
                    case BufferFamily::room:
                        return world_.roomCache.save(slot);
                    case BufferFamily::monster:
                        return world_.monsterCache.save(slot);
                    case BufferFamily::knownMonster:
                        return world_.knownMonsterCache.save(slot);
                    case BufferFamily::item:
                        return world_.itemCache.save(slot);
                    case BufferFamily::spell:
                        return world_.spellCache.save(slot);
                    case BufferFamily::profession:
                        return world_.classCache.save(slot);
                    case BufferFamily::race:
                        return world_.raceCache.save(slot);
                    case BufferFamily::shop:
                        return world_.shopCache.save(slot);
                    case BufferFamily::bankbook:
                        return world_.bankbooks.save_bankbook_from_buffer(slot);
                    case BufferFamily::message:
                        return world_.messages.save_message_from_buffer(slot);
                    case BufferFamily::gang:
                        return world_.gangs.save_gang_from_buffer(slot);
                    default:
                        throw std::logic_error("Unexpected save-buffer family");
                    }
                }

                void showStatus(std::string_view title, std::string_view message) override
                {
                    world_.shocst(title, message);
                }

                void shocst(std::string_view title, std::string_view message) override
                {
                    world_.shocst(title, message);
                }

            private:
                WorldRuntime &world_;
                const int *terminalCount_ = nullptr;
                PlayerRecords *players_ = nullptr;
                PlayerBufferDiagnostics *diagnostics_ = nullptr;
        };

        // The standalone host has no WGS message or Btrieve handles. Its marker and
        // log effects are committed after the atomic world checkpoint succeeds.
        class FinalRoomBuffers final : public FinalizationRuntime
        {
            public:
                FinalRoomBuffers(WorldRuntime &world, bool retainRecoveryMarker,
                                 const std::filesystem::path &markerPath)
                    : buffers_(world), retainRecoveryMarker_(retainRecoveryMarker), markerPath_(markerPath)
                {
                }

                bool allocateBuffer(BufferFamily family, std::uint32_t count, std::size_t bytes) override
                {
                    return buffers_.allocateBuffer(family, count, bytes);
                }

                void clearBuffer(BufferFamily family) override
                {
                    buffers_.clearBuffer(family);
                }

                std::uint8_t saveBuffer(BufferFamily family, std::uint16_t slot) override
                {
                    return buffers_.saveBuffer(family, slot);
                }

                void showStatus(std::string_view title, std::string_view message) override
                {
                    buffers_.showStatus(title, message);
                }

                void closeUpdateDatabase() override
                {
                    throw std::logic_error("Standalone host has no update database handle");
                }

                void closeMessageFile(std::uintptr_t) override
                {
                    throw std::logic_error("Standalone host has no WGS message handle");
                }

                void closeDatabase(std::uintptr_t) override
                {
                    throw std::logic_error("Standalone host has no Btrieve handle");
                }

                bool fileExists(std::string_view path) const override
                {
                    if (path != "WCCRECOV.FLG")
                    {
                        throw std::logic_error("Unexpected final-room file lookup");
                    }
                    return !retainRecoveryMarker_ && std::filesystem::exists(markerPath_);
                }

                void removeFile(std::string_view path) override
                {
                    if (path != "WCCRECOV.FLG")
                    {
                        throw std::logic_error("Unexpected final-room file removal");
                    }
                    effects_.removeRecoveryMarker = true;
                }

                void closeMudLog() override
                {
                    effects_.closeMudLog = true;
                }

                FinalRoomEffects effects() const
                {
                    return effects_;
                }

            private:
                WorldBuffers buffers_;
                bool retainRecoveryMarker_;
                std::filesystem::path markerPath_;
                FinalRoomEffects effects_{};
        };

        BufferAllocationState bufferState(WorldRuntime &world)
        {
            BufferAllocationState buffers;
            buffers.allocated.fill(true);
            auto &limits = buffers.limits;
            limits.rooms = world.roomCache.maximumSlotIndex();
            limits.monsters = world.monsterCache.maximumSlotIndex();
            limits.knownMonsters = world.knownMonsterCache.maximumSlotIndex();
            limits.items = world.itemCache.maximumSlotIndex();
            limits.spells = world.spellCache.maximumSlotIndex();
            limits.classes = world.classCache.maximumSlotIndex();
            limits.races = world.raceCache.maximumSlotIndex();
            limits.shops = world.shopCache.maximumSlotIndex();
            limits.bankbooks = world.bankbooks.maximumSlotIndex();
            limits.messages = world.messages.maximumSlotIndex();
            limits.gangs = world.gangs.maximumSlotIndex();
            return buffers;
        }
    } // namespace

    void WorldRuntime::initializeNativeBuffers(const int &terminalCount, PlayerRecords &players,
                                               PlayerBufferDiagnostics &diagnostics)
    {
        auto buffers = bufferState(*this);
        buffers.limits.terminals = static_cast<std::uint16_t>(terminalCount);
        WorldBuffers runtime(*this, terminalCount, players, diagnostics);
        allocate_buffers(buffers, runtime);
    }

    void WorldRuntime::saveAllBuffers(std::int32_t maximumWrites)
    {
        const auto buffers = bufferState(*this);
        WorldBuffers runtime(*this);
        save_buffers(maximumWrites, buffers, runtime);
    }

    void WorldRuntime::saveNextBuffer()
    {
        const auto buffers = bufferState(*this);
        WorldBuffers runtime(*this);
        save_next_buffer(background.bufferSaving, buffers, runtime);
    }

    FinalRoomEffects WorldRuntime::prepareFinalRoom(bool retainRecoveryMarker, const std::filesystem::path &markerPath)
    {
        FinalizationState state{};
        state.recoveryIncomplete = monsterGeneration.recoveryInProgress != 0;
        state.offlineRecoveryRequired = monsterGeneration.recoveryRequired != 0;
        const auto buffers = bufferState(*this);
        FinalRoomBuffers runtime(*this, retainRecoveryMarker, markerPath);
        ljngame_finrou(state, buffers, runtime);
        return runtime.effects();
    }
} // namespace wccmmud::runtime

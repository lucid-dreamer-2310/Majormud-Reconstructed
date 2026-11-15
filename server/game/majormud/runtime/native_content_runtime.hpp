#pragma once

#include "dat_store.hpp"
#include "game_methods.hpp"
#include "character_methods.hpp"
#include "cold_start_monster_state.hpp"
#include "record_caches.hpp"

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <unordered_map>

namespace wccmmud::runtime
{

    // Content interfaces shared by native consumers and detached renderers.
    class NativeContent final : public ItemRecords,
                                public SpellRecords,
                                public RaceRecords,
                                public ClassRecords,
                                public MessageTable,
                                public TextBlockTable
    {
        public:
            explicit NativeContent(const DatStore &data) : data_(data)
            {
            }

            void bindCaches(LogicalRecordCache<ItemRecord> &items, LogicalRecordCache<SpellRecord> &spells,
                            LogicalRecordCache<RaceRecord> &races, LogicalRecordCache<ClassRecord> &classes,
                            LogicalRecordCache<KnownMonsterRecord> &known)
            {
                itemCache_ = &items;
                spellCache_ = &spells;
                raceCache_ = &races;
                classCache_ = &classes;
                knownCache_ = &known;
            }

            const ItemRecord *get_item_data(std::uint32_t number) override
            {
                if (itemCache_)
                {
                    return itemCache_->get(number);
                }
                const auto found = items_.find(number);
                if (found != items_.end())
                {
                    return &found->second;
                }
                ItemRecord value{};
                if (!data_.copyRecord(number, value))
                {
                    return nullptr;
                }
                // The converted DAT snapshot carries another game's owner counts,
                // but a fresh local world has no matching ItemOwnerRecord table.
                // World startup registers surviving stock room placements through the
                // native owner helper. Checkpoint restores preserve saved counts.
                value.logicalOwnerCountAt2F0 = 0;
                return &items_.emplace(number, value).first->second;
            }

            const SpellRecord *get_spell_data(std::uint32_t number) override
            {
                if (spellCache_)
                {
                    return spellCache_->get(number);
                }
                return record(number, spells_);
            }

            const RaceRecord *get_race_data(std::uint32_t number) override
            {
                if (raceCache_)
                {
                    return raceCache_->get(number);
                }
                return record(number, races_);
            }

            const ClassRecord *get_class_data(std::uint32_t number) override
            {
                if (classCache_)
                {
                    return classCache_->get(number);
                }
                return record(number, classes_);
            }

            const KnownMonsterRecord *get_known_monster_data(std::uint32_t number)
            {
                if (knownCache_)
                {
                    return knownCache_->get(number);
                }
                const auto found = knownMonsters_.find(number);
                if (found != knownMonsters_.end())
                {
                    return &found->second;
                }
                KnownMonsterRecord value{};
                if (!data_.copyRecord(number, value))
                {
                    return nullptr;
                }
                // Converted templates may contain another game's active counts.
                // Local instances start empty; MM WORLD 2 restores matching copies.
                clearUnrestoredKnownMonsterState(value);
                return &knownMonsters_.emplace(number, value).first->second;
            }

            KnownMonsterRecord *knownMonsterForUpdate(std::uint32_t number)
            {
                return const_cast<KnownMonsterRecord *>(get_known_monster_data(number));
            }

            bool load(std::uint32_t number, MessageRecord &target) override
            {
                // Detached renderers have a read-only view, but retain every source byte.
                // Runtime consumers borrow WorldRuntime::messages for mutable content.
                return data_.copyRecord(number, target);
            }

            void save(const MessageRecord &) override
            {
                throw std::logic_error("content message records are read-only");
            }

            bool seekAtOrAfter(std::uint32_t number, std::uint16_t part, TextBlockRecord &target) override
            {
                return data_.copyTextBlockAtOrAfter(number, part, target);
            }

        private:
            template <typename T> const T *record(std::uint32_t number, std::unordered_map<std::uint32_t, T> &records)
            {
                const auto found = records.find(number);
                if (found != records.end())
                {
                    return &found->second;
                }
                T value{};
                if (!data_.copyRecord(number, value))
                {
                    return nullptr;
                }
                return &records.emplace(number, value).first->second;
            }

            template <std::size_t Size> static void copy(char (&target)[Size], const std::string &source)
            {
                std::memcpy(target, source.data(), std::min(source.size(), Size - 1));
            }

            const DatStore &data_;
            // Detached renderers keep read-only source views. Runtime consumers use
            // the original caches owned by WorldRuntime, with original pointer lifetime.
            LogicalRecordCache<ItemRecord> *itemCache_ = nullptr;
            LogicalRecordCache<SpellRecord> *spellCache_ = nullptr;
            LogicalRecordCache<RaceRecord> *raceCache_ = nullptr;
            LogicalRecordCache<ClassRecord> *classCache_ = nullptr;
            LogicalRecordCache<KnownMonsterRecord> *knownCache_ = nullptr;
            std::unordered_map<std::uint32_t, ItemRecord> items_;
            std::unordered_map<std::uint32_t, SpellRecord> spells_;
            std::unordered_map<std::uint32_t, RaceRecord> races_;
            std::unordered_map<std::uint32_t, ClassRecord> classes_;
            std::unordered_map<std::uint32_t, KnownMonsterRecord> knownMonsters_;
    };

} // namespace wccmmud::runtime

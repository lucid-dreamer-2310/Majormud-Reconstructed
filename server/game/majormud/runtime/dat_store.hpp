#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace wccmmud
{
    struct ItemRecord;
    struct SpellRecord;
    struct KnownMonsterRecord;
    struct RoomRecord;
    struct RaceRecord;
    struct ClassRecord;
    struct ShopRecord;
    struct MessageRecord;
    struct TextBlockRecord;
} // namespace wccmmud

namespace wccmmud::runtime
{

    struct ExitDefinition
    {
            std::int32_t room = 0;
            std::int16_t type = 0;
            std::int32_t parameter1 = 0;
            std::int16_t state = 0;
            std::uint32_t visibility = 0;
            std::uint32_t messageNumber = 0;
    };

    struct MessageDefinition
    {
            std::uint32_t number = 0;
            std::array<std::string, 3> lines{};
    };

    struct TextBlockDefinition
    {
            std::uint32_t number = 0;
            std::uint16_t part = 0;
            std::uint32_t linkTo = 0;
            std::string text;
    };

    struct ActionDefinition
    {
            std::string name;
            std::int16_t flags = 0;
            std::string singleToUser;
            std::string singleToRoom;
            std::string userToUser;
            std::string userToOtherUser;
            std::string userToRoom;
            std::string monsterToUser;
            std::string monsterToRoom;
            std::string inventoryToUser;
            std::string inventoryToRoom;
            std::string floorItemToUser;
            std::string floorItemToRoom;
    };

    struct RoomDefinition
    {
            std::int32_t map = 0;
            std::int32_t number = 0;
            std::string name;
            std::string description;
            std::array<std::string, 7> descriptionFields{};
            std::array<ExitDefinition, 10> exits{};
            // RoomRecord +0x400 stores active monster instance IDs. The permanent
            // NPC template is a separate DWORD at +0x5c8.
            std::array<std::uint32_t, 15> activeMonsterIds{};
            std::array<std::uint32_t, 17> visibleItemIds{};
            // Number of additional copies in each visible item slot.
            std::array<std::int16_t, 17> visibleItemDuplicates{};
            // Runic, platinum, gold, silver, copper at RoomRecord +0x534.
            std::array<std::uint32_t, 5> visibleCurrencies{};
            std::uint32_t permanentNpcTemplate = 0;
            std::int16_t type = 0;
            std::int32_t shopNumber = 0;
            std::int16_t minimumMonsterIndex = 0;
            std::int16_t maximumMonsterIndex = 0;
            std::int32_t maximumRegeneration = 0;
            std::int16_t monsterGroup = 0;
            std::uint32_t returnRoomOnDeath = 0;
    };

    struct StockPlacedRoomItem
    {
            std::uint32_t map = 0;
            std::uint32_t room = 0;
            std::uint32_t item = 0;
    };

    struct ItemDefinition
    {
            std::int32_t number = 0;
            std::string name;
            std::string description;
            std::array<std::string, 6> descriptionFields{};
            std::uint32_t longDescriptionText = 0;
            std::int16_t weight = 0;
            std::int16_t type = 0;
            std::int16_t defaultUses = 0;
            std::uint16_t baseCost = 0;
            std::uint8_t currencyIndex = 0;
            std::array<std::uint16_t, 10> allowedClasses{};
            std::array<std::uint32_t, 10> allowedRaces{};
            std::int16_t minimumDamage = 0;
            std::int16_t maximumDamage = 0;
            std::int16_t armourRating = 0;
            std::int16_t weaponType = 0;
            std::int16_t armourType = 0;
            std::int16_t accuracy = 0;
            std::uint16_t damageResistance = 0;
            std::int16_t minimumStrength = 0;
            std::int16_t speed = 0;
            std::uint8_t equipRequirement = 0;
            std::array<std::uint16_t, 20> abilityIds{};
            std::array<std::int16_t, 20> abilityValues{};
    };

    struct SpellDefinition
    {
            std::uint16_t number = 0;
            std::string name;
            std::uint16_t requiredLevel = 0;
            std::uint16_t requiredMagicType = 0;
            std::int16_t requiredMagicLevel = 0;
            std::array<std::uint16_t, 10> abilityIds{};
            std::array<std::int16_t, 10> abilityValues{};
    };

    struct ShopDefinition
    {
            std::int32_t number = 0;
            std::string name;
            std::string description;
            std::array<std::string, 3> descriptionFields{};
            std::int16_t type = 0;
            std::uint16_t minimumLevel = 0;
            std::uint16_t maximumLevel = 0;
            std::uint16_t markupPercent = 0;
            std::array<std::int32_t, 20> itemNumbers{};
            std::array<std::uint16_t, 20> maximumStock{};
            std::array<std::uint16_t, 20> currentStock{};
            std::array<std::uint16_t, 20> restockMinutes{};
            std::array<std::uint16_t, 20> restockAmounts{};
    };

    struct MonsterDefinition
    {
            std::int32_t number = 0;
            std::string name;
            std::int16_t group = 0;
            std::int32_t level = 0;
            std::int16_t index = 0;
            std::int32_t weaponNumber = 0;
            std::int16_t damageResistance = 0;
            std::int16_t armour = 0;
            std::int16_t followChance = 0;
            std::int16_t magicResistance = 0;
            std::int16_t backstabDefense = 0;
            std::int32_t experience = 0;
            std::int16_t hitPoints = 0;
            std::int16_t energy = 0;
            std::array<std::uint8_t, 5> attackTypes{};
            std::array<std::int16_t, 5> attackRatings{};
            std::array<std::uint8_t, 5> attackPercentages{};
            std::array<std::int16_t, 5> minimumDamage{};
            std::array<std::int16_t, 5> maximumDamage{};
            std::array<std::int16_t, 5> attackEnergy{};
    };

    struct RaceDefinition
    {
            std::int16_t number = 0;
            std::string name;
            std::int16_t experienceModifier = 0;
            std::array<std::int16_t, 6> minimumStats{};
            // Intellect, willpower, strength, health, agility, charm (RaceRecord +0x66).
            std::array<std::int16_t, 6> maximumStats{};
            std::int16_t hitPointBonus = 0;
            std::uint16_t startingCharacterPoints = 0;
            std::array<std::uint16_t, 10> abilityIds{};
            std::array<std::int16_t, 10> abilityValues{};
            std::int32_t manaAbilityValue = 0;
    };

    struct ClassDefinition
    {
            std::int16_t number = 0;
            std::string name;
            std::int16_t experienceModifier = 0;
            std::int16_t minimumHitPoints = 0;
            std::int16_t maximumHitPoints = 0;
            std::int16_t combat = 0;
            std::uint16_t magicType = 0;
            std::int16_t magicLevel = 0;
            std::int16_t weaponCategory = 0;
            std::int16_t armourCategory = 0;
            std::array<std::uint16_t, 10> abilityIds{};
            std::array<std::int16_t, 10> abilityValues{};
            std::int32_t manaAbilityValue = 0;
    };

    struct DatStatistics
    {
            std::uint32_t filesLoaded = 0;
            std::uint32_t rooms = 0;
            std::uint32_t shops = 0;
            std::uint32_t items = 0;
            std::uint32_t monsters = 0;
            std::uint32_t races = 0;
            std::uint32_t classes = 0;
    };

    class DatStore
    {
        public:
            bool load(const std::filesystem::path &directory, std::string &error);

            const RoomDefinition *room(std::int32_t map, std::int32_t number) const;
            const ShopDefinition *shop(std::int32_t number) const;
            const ItemDefinition *item(std::int32_t number) const;
            const SpellDefinition *spell(std::uint16_t number) const;
            const MonsterDefinition *monster(std::int32_t number) const;
            bool monsterNameExists(std::string_view name) const;
            const MessageDefinition *message(std::uint32_t number) const;
            const TextBlockDefinition *textBlock(std::uint32_t number, std::uint16_t part) const;
            const TextBlockDefinition *textBlockAtOrAfter(std::uint32_t number, std::uint16_t part) const;
            // Same bounded block/part selection as textBlockAtOrAfter, retaining the
            // complete encoded row for native callers' reusable record buffers.
            bool copyTextBlockAtOrAfter(std::uint32_t number, std::uint16_t part,
                                        wccmmud::TextBlockRecord &record) const;
            const ActionDefinition *action(std::string_view name) const;
            const RaceDefinition *race(std::int16_t number) const;
            const ClassDefinition *characterClass(std::int16_t number) const;

            bool copyRoomRecord(std::uint32_t map, std::uint32_t number, wccmmud::RoomRecord &record) const;
            std::vector<std::uint64_t> roomKeysInRecordOrder() const;
            std::vector<StockPlacedRoomItem> stockPlacedRoomItems() const;

            // Copy the complete logical SQLite record. Native routines may depad or
            // modify their working copy; the preserved content remains immutable.
            bool copyRecord(std::uint32_t number, wccmmud::ItemRecord &record) const;
            bool copyRecord(std::uint32_t number, wccmmud::SpellRecord &record) const;
            bool copyRecord(std::uint32_t number, wccmmud::KnownMonsterRecord &record) const;
            bool copyRecord(std::uint32_t number, wccmmud::RaceRecord &record) const;
            bool copyRecord(std::uint32_t number, wccmmud::ClassRecord &record) const;
            bool copyRecord(std::uint32_t number, wccmmud::ShopRecord &record) const;
            bool copyRecord(std::uint32_t number, wccmmud::MessageRecord &record) const;

            std::vector<const MonsterDefinition *> monstersForGenerator(std::int16_t group, std::int16_t minimumIndex,
                                                                        std::int16_t maximumIndex) const;
            std::vector<const RaceDefinition *> races() const;
            std::vector<const ClassDefinition *> classes() const;

            const DatStatistics &statistics() const
            {
                return statistics_;
            }

            const std::filesystem::path &directory() const
            {
                return directory_;
            }

        private:
            // Test-only scoped fixtures update the encoded row and decoded view
            // together. No mutable text-content API is exposed to the game runtime.
            friend class ScopedTextBlockFixture;
            using Bytes = std::vector<std::uint8_t>;

            bool loadSqliteFiles(const std::filesystem::path &directory, std::string &error);
            void parseRooms(const Bytes &bytes);
            void parseShops(const Bytes &bytes);
            void parseItems(const Bytes &bytes);
            void parseSpells(const Bytes &bytes);
            void parseMonsters(const Bytes &bytes);
            void parseMessages(const Bytes &bytes);
            void parseTextBlocks(const Bytes &bytes);
            void parseActions(const Bytes &bytes);
            void parseRaces(const Bytes &bytes);
            void parseClasses(const Bytes &bytes);

            static std::uint64_t roomKey(std::int32_t map, std::int32_t room);
            static std::uint64_t textBlockKey(std::uint32_t number, std::uint16_t part);

            std::filesystem::path directory_;
            std::unordered_map<std::string, Bytes> records_;
            std::unordered_map<std::uint64_t, std::size_t> roomOffsets_;
            std::unordered_map<std::uint32_t, std::size_t> itemOffsets_;
            std::unordered_map<std::uint32_t, std::size_t> spellOffsets_;
            std::unordered_map<std::uint32_t, std::size_t> monsterOffsets_;
            std::unordered_map<std::uint32_t, std::size_t> messageOffsets_;
            std::unordered_map<std::uint64_t, std::size_t> textBlockOffsets_;
            std::unordered_map<std::uint64_t, RoomDefinition> rooms_;
            std::unordered_map<std::int32_t, ShopDefinition> shops_;
            std::unordered_map<std::int32_t, ItemDefinition> items_;
            std::unordered_map<std::uint16_t, SpellDefinition> spells_;
            std::unordered_map<std::int32_t, MonsterDefinition> monsters_;
            std::unordered_map<std::uint32_t, MessageDefinition> messages_;
            std::unordered_map<std::uint64_t, TextBlockDefinition> textBlocks_;
            std::unordered_map<std::string, ActionDefinition> actions_;
            std::unordered_map<std::int16_t, RaceDefinition> races_;
            std::unordered_map<std::int16_t, ClassDefinition> classes_;
            DatStatistics statistics_{};
    };

} // namespace wccmmud::runtime

#include "dat_store.hpp"
#include "game_methods.hpp"
#include "sqlite_record_reader.hpp"
#include "game_records.hpp"

#include <algorithm>
#include <cstring>

namespace wccmmud::runtime
{
    namespace
    {

        constexpr std::array<const char *, 14> kSqliteFiles{{
            "wccacts2.db",
            "wccbank2.db",
            "wccclas2.db",
            "wccgang2.db",
            "wccitem2.db",
            "wccitow2.db",
            "wccknms2.db",
            "wccmp002.db",
            "wccmsg2.db",
            "wccrace2.db",
            "wccshop2.db",
            "wccspel2.db",
            "wcctext2.db",
            "wccuser2.db",
        }};

        constexpr std::array<std::size_t, 14> kLogicalRecordLengths{{
            1010,
            0,
            156,
            0,
            1072,
            0,
            756,
            1544,
            256,
            126,
            504,
            260,
            2024,
            0,
        }};

        template <typename T> T readLittle(const std::vector<std::uint8_t> &bytes, std::size_t offset)
        {
            T value{};
            std::memcpy(&value, bytes.data() + offset, sizeof(value));
            return value;
        }

        std::string fixedText(const std::vector<std::uint8_t> &bytes, std::size_t offset, std::size_t length)
        {
            std::size_t end = 0;
            while (end < length && bytes[offset + end] != 0)
            {
                ++end;
            }
            while (end > 0 && bytes[offset + end - 1] == ' ')
            {
                --end;
            }
            return std::string(reinterpret_cast<const char *>(bytes.data() + offset), end);
        }

        std::string nulTerminatedField(const std::vector<std::uint8_t> &bytes, std::size_t offset, std::size_t length)
        {
            std::size_t end = 0;
            while (end < length && bytes[offset + end] != 0)
            {
                ++end;
            }
            return std::string(reinterpret_cast<const char *>(bytes.data() + offset), end);
        }

        bool sameAsciiName(std::string_view left, std::string_view right)
        {
            if (left.size() != right.size())
            {
                return false;
            }
            for (std::size_t index = 0; index < left.size(); ++index)
            {
                const auto fold = [](unsigned char byte)
                { return byte >= 'a' && byte <= 'z' ? static_cast<unsigned char>(byte - ('a' - 'A')) : byte; };
                if (fold(static_cast<unsigned char>(left[index])) != fold(static_cast<unsigned char>(right[index])))
                {
                    return false;
                }
            }
            return true;
        }

        std::string joinTextFields(const std::vector<std::uint8_t> &bytes, std::size_t base, std::size_t width,
                                   std::size_t count)
        {
            std::string result;
            for (std::size_t index = 0; index < count; ++index)
            {
                const auto line = fixedText(bytes, base + index * width, width);
                if (line.empty())
                {
                    continue;
                }
                if (!result.empty())
                {
                    result.push_back(' ');
                }
                result += line;
            }
            return result;
        }

    } // namespace

    bool DatStore::load(const std::filesystem::path &directory, std::string &error)
    {
        directory_ = directory;
        records_.clear();
        roomOffsets_.clear();
        itemOffsets_.clear();
        spellOffsets_.clear();
        monsterOffsets_.clear();
        messageOffsets_.clear();
        textBlockOffsets_.clear();
        rooms_.clear();
        shops_.clear();
        items_.clear();
        spells_.clear();
        monsters_.clear();
        messages_.clear();
        textBlocks_.clear();
        actions_.clear();
        races_.clear();
        classes_.clear();
        statistics_ = {};

        if (!loadSqliteFiles(directory, error))
        {
            return false;
        }

        parseRooms(records_.at("wccmp002.db"));
        parseShops(records_.at("wccshop2.db"));
        parseItems(records_.at("wccitem2.db"));
        parseSpells(records_.at("wccspel2.db"));
        parseMonsters(records_.at("wccknms2.db"));
        parseMessages(records_.at("wccmsg2.db"));
        parseTextBlocks(records_.at("wcctext2.db"));
        parseActions(records_.at("wccacts2.db"));
        parseRaces(records_.at("wccrace2.db"));
        parseClasses(records_.at("wccclas2.db"));

        statistics_.filesLoaded = static_cast<std::uint32_t>(records_.size());
        statistics_.rooms = static_cast<std::uint32_t>(rooms_.size());
        statistics_.shops = static_cast<std::uint32_t>(shops_.size());
        statistics_.items = static_cast<std::uint32_t>(items_.size());
        statistics_.monsters = static_cast<std::uint32_t>(monsters_.size());
        statistics_.races = static_cast<std::uint32_t>(races_.size());
        statistics_.classes = static_cast<std::uint32_t>(classes_.size());

        const auto *entrance = room(1, 2140);
        const auto *arena = room(1, 2150);
        if (!entrance || entrance->name != "Newhaven, Village Entrance" || !arena || arena->name != "Newhaven, Arena" ||
            !shop(45) || !item(90))
        {
            error = "SQLite content opened, but V1.11p Newhaven records did not decode "
                    "with the Nightmare Redux field map (entrance=" +
                    (entrance ? entrance->name : std::string("missing")) +
                    ", arena=" + (arena ? arena->name : std::string("missing")) +
                    ", shop45=" + (shop(45) ? std::string("yes") : "no") +
                    ", item90=" + (item(90) ? std::string("yes") : "no") +
                    ", decodedRooms=" + std::to_string(statistics_.rooms) + ")";
            return false;
        }
        return true;
    }

    bool DatStore::loadSqliteFiles(const std::filesystem::path &directory, std::string &error)
    {
        if (!std::filesystem::is_directory(directory))
        {
            error = "SQLite game-data directory does not exist: " + directory.string();
            return false;
        }
        for (std::size_t index = 0; index < kSqliteFiles.size(); ++index)
        {
            const auto *name = kSqliteFiles[index];
            const auto path = directory / name;
            if (!std::filesystem::is_regular_file(path))
            {
                error = "required converted MajorMUD SQLite file is missing: " + path.string();
                return false;
            }
            Bytes records;
            std::uint64_t count = 0;
            if (!readSqliteRecords(path, kLogicalRecordLengths[index], records, count, error))
            {
                return false;
            }
            records_.emplace(name, std::move(records));
        }
        return true;
    }

    void DatStore::parseRooms(const Bytes &bytes)
    {
        constexpr std::size_t kSize = 1544;
        constexpr std::array<std::size_t, 10> kDirections{{0, 1, 2, 3, 4, 5, 6, 7, 8, 9}};
        for (std::size_t offset = 0; offset + kSize <= bytes.size(); offset += kSize)
        {
            const auto map = readLittle<std::int32_t>(bytes, offset);
            const auto number = readLittle<std::int32_t>(bytes, offset + 4);
            const auto name = fixedText(bytes, offset + 261, 53);

            RoomDefinition room{};
            room.map = map;
            room.number = number;
            room.name = name;
            room.description = joinTextFields(bytes, offset + 314, 71, 7);
            for (std::size_t index = 0; index < room.descriptionFields.size(); ++index)
            {
                room.descriptionFields[index] = fixedText(bytes, offset + 0x13a + index * 0x47, 70);
            }
            for (const auto direction : kDirections)
            {
                auto &exit = room.exits[direction];
                exit.room = readLittle<std::int32_t>(bytes, offset + 824 + direction * 4);
                exit.type = readLittle<std::int16_t>(bytes, offset + 864 + direction * 2);
                exit.parameter1 = readLittle<std::int32_t>(bytes, offset + 884 + direction * 4);
                exit.state = readLittle<std::int16_t>(bytes, offset + 924 + direction * 2);
                exit.visibility = readLittle<std::uint32_t>(bytes, offset + 944 + direction * 4);
                exit.messageNumber = readLittle<std::uint32_t>(bytes, offset + 984 + direction * 4);
            }
            for (std::size_t index = 0; index < room.activeMonsterIds.size(); ++index)
            {
                room.activeMonsterIds[index] = readLittle<std::uint32_t>(bytes, offset + 1024 + index * 4);
            }
            for (std::size_t index = 0; index < room.visibleItemIds.size(); ++index)
            {
                room.visibleItemIds[index] = readLittle<std::uint32_t>(bytes, offset + 0x470 + index * 4);
                room.visibleItemDuplicates[index] = readLittle<std::int16_t>(bytes, offset + 0x574 + index * 2);
            }
            for (std::size_t index = 0; index < room.visibleCurrencies.size(); ++index)
            {
                room.visibleCurrencies[index] = readLittle<std::uint32_t>(bytes, offset + 0x534 + index * 4);
            }
            room.permanentNpcTemplate = readLittle<std::uint32_t>(bytes, offset + 1480);
            room.type = readLittle<std::int16_t>(bytes, offset + 1084);
            room.shopNumber = readLittle<std::int32_t>(bytes, offset + 1088);
            room.minimumMonsterIndex = readLittle<std::int16_t>(bytes, offset + 1122);
            room.maximumMonsterIndex = readLittle<std::int16_t>(bytes, offset + 1124);
            room.maximumRegeneration = readLittle<std::int32_t>(bytes, offset + 1372);
            room.monsterGroup = readLittle<std::int16_t>(bytes, offset + 1376);
            room.returnRoomOnDeath = readLittle<std::uint32_t>(bytes, offset + 1388);
            roomOffsets_.insert_or_assign(roomKey(map, number), offset);
            rooms_.insert_or_assign(roomKey(map, number), std::move(room));
        }
    }

    void DatStore::parseShops(const Bytes &bytes)
    {
        constexpr std::size_t kSize = 504;
        for (std::size_t offset = 0; offset + kSize <= bytes.size(); offset += kSize)
        {
            const auto number = readLittle<std::int32_t>(bytes, offset);
            const auto name = fixedText(bytes, offset + 4, 39);
            const auto type = readLittle<std::int16_t>(bytes, offset + 204);

            ShopDefinition shop{};
            shop.number = number;
            shop.name = name;
            shop.description = joinTextFields(bytes, offset + 44, 53, 3);
            for (std::size_t index = 0; index < shop.descriptionFields.size(); ++index)
            {
                shop.descriptionFields[index] = fixedText(bytes, offset + 0x2c + index * 0x35, 52);
            }
            shop.type = type;
            shop.minimumLevel = readLittle<std::uint16_t>(bytes, offset + 206);
            shop.maximumLevel = readLittle<std::uint16_t>(bytes, offset + 208);
            shop.markupPercent = readLittle<std::uint16_t>(bytes, offset + 210);
            for (std::size_t index = 0; index < shop.itemNumbers.size(); ++index)
            {
                shop.itemNumbers[index] = readLittle<std::int32_t>(bytes, offset + 216 + index * 4);
                shop.maximumStock[index] = readLittle<std::uint16_t>(bytes, offset + 296 + index * 2);
                shop.currentStock[index] = readLittle<std::uint16_t>(bytes, offset + 336 + index * 2);
                shop.restockMinutes[index] = readLittle<std::uint16_t>(bytes, offset + 0x178 + index * 2);
                shop.restockAmounts[index] = readLittle<std::uint16_t>(bytes, offset + 0x1a0 + index * 2);
            }
            shops_.insert_or_assign(number, std::move(shop));
        }
    }

    void DatStore::parseItems(const Bytes &bytes)
    {
        constexpr std::size_t kSize = 1072;
        for (std::size_t offset = 0; offset + kSize <= bytes.size(); offset += kSize)
        {
            const auto number = readLittle<std::int32_t>(bytes, offset);
            const auto name = fixedText(bytes, offset + 173, 29);

            ItemDefinition item{};
            item.number = number;
            item.name = name;
            item.description = fixedText(bytes, offset + 203, 60);
            for (std::size_t index = 0; index < item.descriptionFields.size(); ++index)
            {
                item.descriptionFields[index] = fixedText(bytes, offset + 0x0cb + index * 0x3d, 60);
            }
            item.longDescriptionText = readLittle<std::uint32_t>(bytes, offset + 0x414);
            item.weight = readLittle<std::int16_t>(bytes, offset + 754);
            item.type = readLittle<std::int16_t>(bytes, offset + 756);
            item.defaultUses = readLittle<std::int16_t>(bytes, offset + 798);
            item.baseCost = readLittle<std::uint16_t>(bytes, offset + 802);
            item.currencyIndex = bytes[offset + 0x429];
            for (std::size_t index = 0; index < item.allowedClasses.size(); ++index)
            {
                item.allowedClasses[index] = readLittle<std::uint16_t>(bytes, offset + 0x324 + index * 2);
            }
            for (std::size_t index = 0; index < item.allowedRaces.size(); ++index)
            {
                item.allowedRaces[index] = readLittle<std::uint32_t>(bytes, offset + 0x344 + index * 4);
            }
            item.minimumDamage = readLittle<std::int16_t>(bytes, offset + 830);
            item.maximumDamage = readLittle<std::int16_t>(bytes, offset + 832);
            item.armourRating = readLittle<std::int16_t>(bytes, offset + 834);
            item.weaponType = readLittle<std::int16_t>(bytes, offset + 916);
            item.armourType = readLittle<std::int16_t>(bytes, offset + 918);
            item.accuracy = readLittle<std::int16_t>(bytes, offset + 922);
            item.damageResistance = readLittle<std::uint16_t>(bytes, offset + 924);
            item.minimumStrength = readLittle<std::int16_t>(bytes, offset + 928);
            item.speed = readLittle<std::int16_t>(bytes, offset + 990);
            item.equipRequirement = bytes[offset + 920];
            for (std::size_t slot = 0; slot < item.abilityIds.size(); ++slot)
            {
                item.abilityIds[slot] = readLittle<std::uint16_t>(bytes, offset + 758 + slot * 2);
                item.abilityValues[slot] = readLittle<std::int16_t>(bytes, offset + 994 + slot * 2);
            }
            itemOffsets_.insert_or_assign(number, offset);
            items_.insert_or_assign(number, std::move(item));
        }
    }

    void DatStore::parseSpells(const Bytes &bytes)
    {
        constexpr std::size_t kSize = 260;
        for (std::size_t offset = 0; offset + kSize <= bytes.size(); offset += kSize)
        {
            SpellDefinition spell{};
            spell.number = readLittle<std::uint16_t>(bytes, offset);
            spell.name = fixedText(bytes, offset + 2, 30);
            spell.requiredLevel = readLittle<std::uint16_t>(bytes, offset + 0xbe);
            spell.requiredMagicType = readLittle<std::uint16_t>(bytes, offset + 0xd6);
            spell.requiredMagicLevel = readLittle<std::int16_t>(bytes, offset + 0xf4);
            for (std::size_t index = 0; index < spell.abilityIds.size(); ++index)
            {
                spell.abilityValues[index] = readLittle<std::int16_t>(bytes, offset + 0xa8 + index * 2);
                spell.abilityIds[index] = readLittle<std::uint16_t>(bytes, offset + 0xd8 + index * 2);
            }
            spellOffsets_.insert_or_assign(spell.number, offset);
            spells_.insert_or_assign(spell.number, std::move(spell));
        }
    }

    void DatStore::parseMonsters(const Bytes &bytes)
    {
        constexpr std::size_t kSize = 756;
        for (std::size_t offset = 0; offset + kSize <= bytes.size(); offset += kSize)
        {
            const auto number = readLittle<std::int32_t>(bytes, offset);
            const auto name = fixedText(bytes, offset + 54, 29);

            MonsterDefinition monster{};
            monster.number = number;
            monster.name = name;
            monster.group = readLittle<std::int16_t>(bytes, offset + 84);
            monster.level = readLittle<std::int32_t>(bytes, offset + 88);
            monster.index = readLittle<std::int16_t>(bytes, offset + 92);
            monster.weaponNumber = readLittle<std::int32_t>(bytes, offset + 100);
            monster.damageResistance = readLittle<std::int16_t>(bytes, offset + 104);
            monster.armour = readLittle<std::int16_t>(bytes, offset + 106);
            monster.followChance = readLittle<std::int16_t>(bytes, offset + 110);
            monster.magicResistance = readLittle<std::int16_t>(bytes, offset + 112);
            monster.backstabDefense = readLittle<std::int16_t>(bytes, offset + 114);
            monster.experience = readLittle<std::int32_t>(bytes, offset + 116);
            monster.hitPoints = readLittle<std::int16_t>(bytes, offset + 120);
            monster.energy = readLittle<std::int16_t>(bytes, offset + 122);
            for (std::size_t index = 0; index < 5; ++index)
            {
                monster.attackTypes[index] = bytes[offset + 296 + index];
                monster.attackRatings[index] = readLittle<std::int16_t>(bytes, offset + 302 + index * 2);
                monster.attackPercentages[index] = bytes[offset + 312 + index];
                monster.minimumDamage[index] = readLittle<std::int16_t>(bytes, offset + 318 + index * 2);
                monster.maximumDamage[index] = readLittle<std::int16_t>(bytes, offset + 328 + index * 2);
                monster.attackEnergy[index] = readLittle<std::int16_t>(bytes, offset + 400 + index * 2);
            }
            monsterOffsets_.insert_or_assign(number, offset);
            monsters_.insert_or_assign(number, std::move(monster));
        }
    }

    void DatStore::parseMessages(const Bytes &bytes)
    {
        constexpr std::array<std::size_t, 3> kLineOffsets{{4, 86, 168}};
        constexpr std::size_t kSize = 256;
        for (std::size_t offset = 0; offset + kSize <= bytes.size(); offset += kSize)
        {
            const auto number = readLittle<std::uint32_t>(bytes, offset);
            MessageDefinition message{};
            message.number = number;
            for (std::size_t line = 0; line < message.lines.size(); ++line)
            {
                message.lines[line] = nulTerminatedField(bytes, offset + kLineOffsets[line], 74);
            }
            messages_.try_emplace(number, std::move(message));
            messageOffsets_.try_emplace(number, offset);
        }
    }

    void DatStore::parseTextBlocks(const Bytes &bytes)
    {
        constexpr std::size_t kSize = 2024;
        constexpr std::size_t kTextOffset = 24;
        constexpr std::size_t kTextCapacity = 2000;
        for (std::size_t offset = 0; offset + kSize <= bytes.size(); offset += kSize)
        {
            TextBlockDefinition block{};
            block.part = readLittle<std::uint16_t>(bytes, offset);
            block.number = readLittle<std::uint32_t>(bytes, offset + 16);
            block.linkTo = readLittle<std::uint32_t>(bytes, offset + 20);
            // The DLL decodes each byte before the first NUL by subtracting 0x20.
            for (std::size_t index = 0; index < kTextCapacity; ++index)
            {
                const auto encoded = bytes[offset + kTextOffset + index];
                if (encoded == 0)
                {
                    break;
                }
                const auto decoded = static_cast<std::uint8_t>(encoded - 0x20);
                block.text.push_back(static_cast<char>(decoded));
            }
            textBlockOffsets_.insert_or_assign(textBlockKey(block.number, block.part), offset);
            textBlocks_.insert_or_assign(textBlockKey(block.number, block.part), std::move(block));
        }
    }

    void DatStore::parseActions(const Bytes &bytes)
    {
        constexpr std::size_t kSize = 1010;
        constexpr std::array<std::size_t, 11> kMessageOffsets{{
            30,
            110,
            190,
            270,
            350,
            430,
            510,
            590,
            670,
            750,
            830,
        }};
        for (std::size_t offset = 0; offset + kSize <= bytes.size(); offset += kSize)
        {
            ActionDefinition action{};
            action.name = fixedText(bytes, offset, 29);
            action.flags = readLittle<std::int16_t>(bytes, offset + 0x38e);
            const std::array<std::string *, 11> messages{{
                &action.singleToUser,
                &action.singleToRoom,
                &action.userToUser,
                &action.userToOtherUser,
                &action.userToRoom,
                &action.monsterToUser,
                &action.monsterToRoom,
                &action.inventoryToUser,
                &action.inventoryToRoom,
                &action.floorItemToUser,
                &action.floorItemToRoom,
            }};
            for (std::size_t index = 0; index < messages.size(); ++index)
            {
                *messages[index] = nulTerminatedField(bytes, offset + kMessageOffsets[index], 74);
            }
            actions_.insert_or_assign(action.name, std::move(action));
        }
    }

    void DatStore::parseRaces(const Bytes &bytes)
    {
        constexpr std::size_t kSize = 126;
        for (std::size_t offset = 0; offset + kSize <= bytes.size(); offset += kSize)
        {
            const auto number = readLittle<std::int16_t>(bytes, offset);
            const auto name = fixedText(bytes, offset + 2, 29);
            RaceDefinition race{};
            race.number = number;
            race.name = name;
            race.experienceModifier = readLittle<std::int16_t>(bytes, offset + 98);
            for (std::size_t index = 0; index < race.minimumStats.size(); ++index)
            {
                race.minimumStats[index] = readLittle<std::int16_t>(bytes, offset + 32 + index * 2);
                race.maximumStats[index] = readLittle<std::int16_t>(bytes, offset + 102 + index * 2);
            }
            race.hitPointBonus = readLittle<std::int16_t>(bytes, offset + 44);
            race.startingCharacterPoints = readLittle<std::uint16_t>(bytes, offset + 70);
            for (std::size_t slot = 0; slot < race.abilityIds.size(); ++slot)
            {
                race.abilityIds[slot] = readLittle<std::uint16_t>(bytes, offset + 50 + slot * 2);
                race.abilityValues[slot] = readLittle<std::int16_t>(bytes, offset + 72 + slot * 2);
                if (race.abilityIds[slot] == 69)
                {
                    race.manaAbilityValue += race.abilityValues[slot];
                }
            }
            races_.insert_or_assign(number, std::move(race));
        }
    }

    void DatStore::parseClasses(const Bytes &bytes)
    {
        constexpr std::size_t kSize = 156;
        for (std::size_t offset = 0; offset + kSize <= bytes.size(); offset += kSize)
        {
            const auto number = readLittle<std::int16_t>(bytes, offset);
            const auto name = fixedText(bytes, offset + 2, 29);
            ClassDefinition characterClass{};
            characterClass.number = number;
            characterClass.name = name;
            characterClass.experienceModifier = readLittle<std::int16_t>(bytes, offset + 36);
            characterClass.minimumHitPoints = readLittle<std::int16_t>(bytes, offset + 32);
            characterClass.maximumHitPoints = readLittle<std::int16_t>(bytes, offset + 34);
            characterClass.combat = readLittle<std::int16_t>(bytes, offset + 72);
            characterClass.magicType = readLittle<std::uint16_t>(bytes, offset + 64);
            characterClass.magicLevel = readLittle<std::int16_t>(bytes, offset + 66);
            characterClass.weaponCategory = readLittle<std::int16_t>(bytes, offset + 68);
            characterClass.armourCategory = readLittle<std::int16_t>(bytes, offset + 70);
            for (std::size_t slot = 0; slot < characterClass.abilityIds.size(); ++slot)
            {
                characterClass.abilityIds[slot] = readLittle<std::uint16_t>(bytes, offset + 44 + slot * 2);
                characterClass.abilityValues[slot] = readLittle<std::int16_t>(bytes, offset + 74 + slot * 2);
                if (characterClass.abilityIds[slot] == 69)
                {
                    characterClass.manaAbilityValue += characterClass.abilityValues[slot];
                }
            }
            classes_.insert_or_assign(number, std::move(characterClass));
        }
    }

    std::uint64_t DatStore::roomKey(std::int32_t map, std::int32_t room)
    {
        return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(map)) << 32) | static_cast<std::uint32_t>(room);
    }

    std::uint64_t DatStore::textBlockKey(std::uint32_t number, std::uint16_t part)
    {
        return (static_cast<std::uint64_t>(number) << 16) | part;
    }

    const RoomDefinition *DatStore::room(std::int32_t map, std::int32_t number) const
    {
        const auto found = rooms_.find(roomKey(map, number));
        return found == rooms_.end() ? nullptr : &found->second;
    }

    const ShopDefinition *DatStore::shop(std::int32_t number) const
    {
        const auto found = shops_.find(number);
        return found == shops_.end() ? nullptr : &found->second;
    }

    const ItemDefinition *DatStore::item(std::int32_t number) const
    {
        const auto found = items_.find(number);
        return found == items_.end() ? nullptr : &found->second;
    }

    const SpellDefinition *DatStore::spell(std::uint16_t number) const
    {
        const auto found = spells_.find(number);
        return found == spells_.end() ? nullptr : &found->second;
    }

    const MonsterDefinition *DatStore::monster(std::int32_t number) const
    {
        const auto found = monsters_.find(number);
        return found == monsters_.end() ? nullptr : &found->second;
    }

    bool DatStore::monsterNameExists(std::string_view name) const
    {
        return std::any_of(monsters_.begin(), monsters_.end(),
                           [&](const auto &entry) { return sameAsciiName(entry.second.name, name); });
    }

    const MessageDefinition *DatStore::message(std::uint32_t number) const
    {
        const auto found = messages_.find(number);
        return found == messages_.end() ? nullptr : &found->second;
    }

    const TextBlockDefinition *DatStore::textBlock(std::uint32_t number, std::uint16_t part) const
    {
        const auto found = textBlocks_.find(textBlockKey(number, part));
        return found == textBlocks_.end() ? nullptr : &found->second;
    }

    const TextBlockDefinition *DatStore::textBlockAtOrAfter(std::uint32_t number, std::uint16_t part) const
    {
        const TextBlockDefinition *selected = nullptr;
        std::uint64_t selectedKey = 0;
        const auto requestedKey = textBlockKey(number, part);
        for (const auto &entry : textBlocks_)
        {
            if (entry.first < requestedKey)
            {
                continue;
            }
            if (!selected || entry.first < selectedKey)
            {
                selected = &entry.second;
                selectedKey = entry.first;
            }
        }
        return selected;
    }

    bool DatStore::copyTextBlockAtOrAfter(std::uint32_t number, std::uint16_t part,
                                          wccmmud::TextBlockRecord &record) const
    {
        const auto *selected = textBlockAtOrAfter(number, part);
        if (!selected)
        {
            return false;
        }
        const auto offset = textBlockOffsets_.at(textBlockKey(selected->number, selected->part));
        std::memcpy(&record, records_.at("wcctext2.db").data() + offset, sizeof record);
        return true;
    }

    const ActionDefinition *DatStore::action(std::string_view name) const
    {
        const auto found = std::find_if(actions_.begin(), actions_.end(),
                                        [&](const auto &entry) { return sameAsciiName(entry.first, name); });
        return found == actions_.end() ? nullptr : &found->second;
    }

    const RaceDefinition *DatStore::race(std::int16_t number) const
    {
        const auto found = races_.find(number);
        return found == races_.end() ? nullptr : &found->second;
    }

    const ClassDefinition *DatStore::characterClass(std::int16_t number) const
    {
        const auto found = classes_.find(number);
        return found == classes_.end() ? nullptr : &found->second;
    }

    std::vector<const MonsterDefinition *> DatStore::monstersForGenerator(std::int16_t group, std::int16_t minimumIndex,
                                                                          std::int16_t maximumIndex) const
    {
        std::vector<const MonsterDefinition *> result;
        for (const auto &[number, monster] : monsters_)
        {
            if (monster.group == group && monster.index >= minimumIndex && monster.index <= maximumIndex)
            {
                result.push_back(&monster);
            }
        }
        std::sort(result.begin(), result.end(),
                  [](const auto *left, const auto *right) { return left->number < right->number; });
        return result;
    }

    std::vector<const RaceDefinition *> DatStore::races() const
    {
        std::vector<const RaceDefinition *> result;
        for (const auto &[number, race] : races_)
        {
            result.push_back(&race);
        }
        std::sort(result.begin(), result.end(),
                  [](const auto *left, const auto *right) { return left->number < right->number; });
        return result;
    }

    std::vector<const ClassDefinition *> DatStore::classes() const
    {
        std::vector<const ClassDefinition *> result;
        for (const auto &[number, characterClass] : classes_)
        {
            result.push_back(&characterClass);
        }
        std::sort(result.begin(), result.end(),
                  [](const auto *left, const auto *right) { return left->number < right->number; });
        return result;
    }

    bool DatStore::copyRoomRecord(std::uint32_t map, std::uint32_t number, wccmmud::RoomRecord &record) const
    {
        static_assert(sizeof(record) == 1544);
        const auto found = roomOffsets_.find(roomKey(map, number));
        if (found == roomOffsets_.end())
        {
            return false;
        }
        std::memcpy(&record, records_.at("wccmp002.db").data() + found->second, sizeof(record));
        return true;
    }

    std::vector<std::uint64_t> DatStore::roomKeysInRecordOrder() const
    {
        const auto &bytes = records_.at("wccmp002.db");
        std::vector<std::uint64_t> keys;
        keys.reserve(bytes.size() / sizeof(RoomRecord));
        for (std::size_t offset = 0; offset + sizeof(RoomRecord) <= bytes.size(); offset += sizeof(RoomRecord))
        {
            keys.push_back(readLittle<std::uint64_t>(bytes, offset));
        }
        return keys;
    }

    std::vector<StockPlacedRoomItem> DatStore::stockPlacedRoomItems() const
    {
        std::vector<StockPlacedRoomItem> result;
        for (const auto &[key, offset] : roomOffsets_)
        {
            (void)offset;
            const auto map = static_cast<std::uint32_t>(key >> 32);
            const auto room = static_cast<std::uint32_t>(key);
            RoomRecord record{};
            if (!copyRoomRecord(map, room, record))
            {
                continue;
            }
            for (const auto item : record.placedItemIdsAt5CC)
            {
                if (!item)
                {
                    continue;
                }
                // The baseline placement must still occupy a room slot. Dynamic
                // items in the imported room snapshot are not stock placements.
                const bool visible =
                    std::find(std::begin(record.visibleItemIdsAt470), std::end(record.visibleItemIdsAt470), item) !=
                    std::end(record.visibleItemIdsAt470);
                const bool hidden =
                    std::find(std::begin(record.hiddenItemIdsAt4D8), std::end(record.hiddenItemIdsAt4D8), item) !=
                    std::end(record.hiddenItemIdsAt4D8);
                if (visible || hidden)
                {
                    result.push_back({map, room, item});
                }
            }
        }
        std::sort(result.begin(), result.end(),
                  [](const auto &left, const auto &right)
                  {
                      if (left.map != right.map)
                      {
                          return left.map < right.map;
                      }
                      if (left.room != right.room)
                      {
                          return left.room < right.room;
                      }
                      return left.item < right.item;
                  });
        return result;
    }

    bool DatStore::copyRecord(std::uint32_t number, wccmmud::ItemRecord &record) const
    {
        static_assert(sizeof(record) == 1072);
        const auto found = itemOffsets_.find(number);
        if (found == itemOffsets_.end())
        {
            return false;
        }
        std::memcpy(&record, records_.at("wccitem2.db").data() + found->second, sizeof(record));
        return true;
    }

    bool DatStore::copyRecord(std::uint32_t number, wccmmud::MessageRecord &record) const
    {
        const auto found = messageOffsets_.find(number);
        if (found == messageOffsets_.end())
        {
            return false;
        }
        std::memcpy(&record, records_.at("wccmsg2.db").data() + found->second, sizeof record);
        return true;
    }

    bool DatStore::copyRecord(std::uint32_t number, wccmmud::SpellRecord &record) const
    {
        static_assert(sizeof(record) == 260);
        const auto found = spellOffsets_.find(number);
        if (found == spellOffsets_.end())
        {
            return false;
        }
        std::memcpy(&record, records_.at("wccspel2.db").data() + found->second, sizeof(record));
        return true;
    }

    bool DatStore::copyRecord(std::uint32_t number, wccmmud::KnownMonsterRecord &record) const
    {
        static_assert(sizeof(record) == 756);
        const auto found = monsterOffsets_.find(number);
        if (found == monsterOffsets_.end())
        {
            return false;
        }
        std::memcpy(&record, records_.at("wccknms2.db").data() + found->second, sizeof(record));
        return true;
    }

    bool DatStore::copyRecord(std::uint32_t number, wccmmud::RaceRecord &record) const
    {
        static_assert(sizeof(record) == 126);
        const auto &bytes = records_.at("wccrace2.db");
        for (std::size_t offset = 0; offset + sizeof(record) <= bytes.size(); offset += sizeof(record))
        {
            if (readLittle<std::uint16_t>(bytes, offset) != number)
            {
                continue;
            }
            std::memcpy(&record, bytes.data() + offset, sizeof(record));
            return true;
        }
        return false;
    }

    bool DatStore::copyRecord(std::uint32_t number, wccmmud::ClassRecord &record) const
    {
        static_assert(sizeof(record) == 156);
        const auto &bytes = records_.at("wccclas2.db");
        for (std::size_t offset = 0; offset + sizeof(record) <= bytes.size(); offset += sizeof(record))
        {
            if (readLittle<std::uint16_t>(bytes, offset) != number)
            {
                continue;
            }
            std::memcpy(&record, bytes.data() + offset, sizeof(record));
            return true;
        }
        return false;
    }

    bool DatStore::copyRecord(std::uint32_t number, wccmmud::ShopRecord &record) const
    {
        static_assert(sizeof(record) == 504);
        const auto &bytes = records_.at("wccshop2.db");
        for (std::size_t offset = 0; offset + sizeof(record) <= bytes.size(); offset += sizeof(record))
        {
            if (readLittle<std::uint32_t>(bytes, offset) != number)
            {
                continue;
            }
            std::memcpy(&record, bytes.data() + offset, sizeof(record));
            return true;
        }
        return false;
    }

} // namespace wccmmud::runtime

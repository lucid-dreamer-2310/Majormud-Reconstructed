#include "status_runtime.hpp"
#include "host_text.hpp"

#include "status_display_methods.hpp"
#include "user_description_methods.hpp"
#include "description_output.hpp"
#include "native_content_runtime.hpp"
#include "runtime_helpers.hpp"
#include "create_player_methods.hpp"

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace wccmmud::runtime
{
    namespace
    {

        template <std::size_t Size> void copyText(char (&target)[Size], const std::string &source)
        {
            const auto length = std::min(source.size(), Size - 1);
            std::memset(target, 0, Size);
            std::memcpy(target, source.data(), length);
        }

        class HostTitleFormatter final : public TitleFormatter
        {
            public:
                void depad(std::string &text) override
                {
                    depadText(text);
                }
        };

        enum class NativeRecordMode
        {
            preserve,
            merge,
            mergeAndCalculate
        };

        class StatusAdapter final : public wccmmud::StatusDisplayRuntime
        {
            public:
                StatusAdapter(const DatStore &data, const StatusCharacterView &character, const RaceDefinition &race,
                              const ClassDefinition &profession, bool initializeResources = false,
                              std::uint8_t secondaryMode = 1, NativeRecordMode nativeMode = NativeRecordMode::preserve)
                    : data_(data)
                {
                    if (character.nativeState)
                    {
                        player_ = *character.nativeState;
                    }
                    // Every native consumer receives the full logical DAT record.
                    if (!data.copyRecord(static_cast<std::uint32_t>(race.number), race_) ||
                        !data.copyRecord(static_cast<std::uint32_t>(profession.number), profession_))
                    {
                        throw std::runtime_error("Missing native race/class record");
                    }
                    if (character.nativeState && nativeMode == NativeRecordMode::preserve)
                    {
                        return;
                    }
                    copyText(player_.bbsName, character.account);
                    copyText(player_.characterName.first, character.givenName);
                    copyText(player_.characterName.last, character.familyName);
                    player_.raceId = race_.number;
                    player_.classId = profession_.number;
                    player_.level = character.level;
                    player_.intellect = character.stats[0];
                    player_.willpower = character.stats[1];
                    player_.strength = character.stats[2];
                    player_.health = character.stats[3];
                    player_.agility = character.stats[4];
                    player_.charm = character.stats[5];
                    if (!character.nativeState)
                    {
                        player_.effectiveIntellect = player_.intellect;
                        player_.effectiveWillpower = player_.willpower;
                        player_.effectiveStrength = player_.strength;
                        player_.effectiveHealth = player_.health;
                        player_.effectiveAgility = player_.agility;
                        player_.effectiveCharm = player_.charm;
                        player_.hitPointBonusAt724 = static_cast<std::uint8_t>(profession_.maximumHitPoints);
                        player_.characterPointsAt6FA = race_.startingCharacterPoints;
                    }
                    player_.characterPointsAt6E2 = character.characterPointsRemaining;
                    player_.hairLengthAt6DC = character.hairLength;
                    player_.hairColorAt6DD = character.hairColor;
                    player_.eyeColorAt6DF = character.eyeColor;
                    if (!character.nativeState)
                    {
                        const NewPlayerDefaults defaults{};
                        // Original create_player 00416234 writes WORD +0x6a4 = 1.
                        player_.autoCombatGateAt6A4 = 1;
                        // Original create_player also stamps the current record version.
                        player_.recordVersionAt720 = 22;
                        player_.livesRemaining = 9;
                        player_.maximumKeysAt330 = 50;
                        player_.maximumKnownSpells = 100;
                        player_.energyAtB6 = static_cast<std::uint16_t>(defaults.energy);
                        player_.energyAtB8 = static_cast<std::uint16_t>(defaults.energy);
                        player_.energyAtBA = static_cast<std::uint16_t>(defaults.energy);
                        player_.unknownAtBC = static_cast<std::uint16_t>(defaults.unknownAtBC);
                        player_.spellCounterAtCE = 1000;
                        player_.spellCounterAtD0 = 1000;
                        player_.lightItemSlotAt6BA = -1;
                        player_.savedHitPointsAt712 = character.hitPoints;
                        player_.followingUserAt6AA = -1;
                        player_.queuedExitAt6F6 = -1;
                        player_.draggedUser = -1;
                        player_.groupMembersAt6AE[0] = -1;
                        player_.groupMembersAt6AE[1] = -1;
                        player_.groupMembersAt6AE[2] = -1;
                        player_.groupMembersAt6AE[3] = -1;
                        player_.groupMembersAt6AE[4] = -1;
                        player_.maximumPagesAt6FE = 3;
                        player_.messageLimit2At702 = 3;
                        player_.messageLimit4At703 = 3;
                        player_.flagsAt700 = 0x410;
                        player_.talkModeAt5F4 = 1;
                        player_.roomDescriptionModeAt5F0 = 1;
                    }
                    if (!character.nativeState)
                    {
                        player_.flagsAt7D4 |= 0x2000;
                    }
                    const auto nativeExperience =
                        static_cast<std::uint64_t>(player_.experienceBillions) * 1'000'000'000ull +
                        player_.experienceRemainder;
                    if (!character.nativeState || nativeExperience != character.experience)
                    {
                        // Preserve native word representation when the profile is only
                        // reflecting it. Legacy migration can leave a remainder above a
                        // billion (00415031); unrelated prompts/checkpoints must not carry it.
                        player_.experienceBillions = static_cast<std::uint32_t>(character.experience / 1'000'000'000u);
                        player_.experienceRemainder = static_cast<std::uint32_t>(character.experience % 1'000'000'000u);
                    }
                    const auto total = convert_currency(
                        {player_.runic, player_.platinum, player_.gold, player_.silver, player_.copper});
                    if (!character.nativeState || total != static_cast<std::uint32_t>(character.copper))
                    {
                        player_.runic = player_.platinum = player_.gold = player_.silver = 0;
                        player_.copper = static_cast<std::uint32_t>(character.copper);
                    }
                    player_.weaponHand = static_cast<std::uint32_t>(character.weapon);
                    if (!character.nativeState)
                    {
                        player_.statlineModeAt5F5 = 2;
                    }

                    // Equipped IDs also remain in native inventory; death disposes that array.
                    std::vector<std::int32_t> liveInventory, liveWorn;
                    for (auto id : player_.inventoryItems)
                    {
                        if (id)
                        {
                            liveInventory.push_back(id);
                        }
                    }
                    for (auto id : player_.wornItems)
                    {
                        if (id)
                        {
                            liveWorn.push_back(id);
                        }
                    }
                    // Displays and stat refreshes must preserve native slots and charges.
                    // The compatibility vectors are reconciled only when a local routine
                    // (currently BUY) actually changed them; native commands own the slots.
                    const bool inventoryChanged = !character.nativeState || liveInventory != character.inventory;
                    if (inventoryChanged)
                    {
                        const auto old = player_;
                        std::fill(std::begin(player_.inventoryItems), std::end(player_.inventoryItems), 0);
                        std::fill(std::begin(player_.inventoryUses), std::end(player_.inventoryUses), -1);
                        std::array<bool, 100> consumed{};
                        player_.lightItemSlotAt6BA = -1;
                        for (std::size_t i = 0; i < character.inventory.size() && i < 100; ++i)
                        {
                            const auto id = static_cast<std::uint32_t>(character.inventory[i]);
                            player_.inventoryItems[i] = id;
                            if (const auto *item = data.item(id))
                            {
                                player_.inventoryUses[i] = item->defaultUses;
                            }
                            for (std::size_t j = 0; j < 100; ++j)
                            {
                                if (consumed[j] || old.inventoryItems[j] != id)
                                {
                                    continue;
                                }
                                consumed[j] = true;
                                player_.inventoryUses[i] = old.inventoryUses[j];
                                if (old.lightItemSlotAt6BA == static_cast<std::int8_t>(j))
                                {
                                    player_.lightItemSlotAt6BA = static_cast<std::int8_t>(i);
                                }
                                break;
                            }
                        }
                    }
                    if (!character.nativeState || liveWorn != character.wornItems)
                    {
                        std::fill(std::begin(player_.wornItems), std::end(player_.wornItems), 0);
                        for (std::size_t i = 0; i < character.wornItems.size() && i < 20; ++i)
                        {
                            player_.wornItems[i] = character.wornItems[i];
                        }
                    }

                    if (inventoryChanged)
                    {
                        player_.carriedItemWeight = 0;
                        const auto addWeight = [&](std::uint32_t id)
                        {
                            if (const auto *item = data.item(id))
                            {
                                player_.carriedItemWeight =
                                    static_cast<std::uint16_t>(player_.carriedItemWeight + item->weight);
                            }
                        };
                        for (auto id : player_.inventoryItems)
                        {
                            if (id)
                            {
                                addWeight(id);
                            }
                        }
                        for (auto id : player_.keyItems)
                        {
                            if (id)
                            {
                                addWeight(id);
                            }
                        }
                    }

                    // Local combat still updates compatibility fields. Merge them before
                    // calling native logic; never restore them over a native calculation.
                    if (!character.nativeState || nativeMode == NativeRecordMode::merge)
                    {
                        player_.maximumHitPoints = static_cast<std::uint16_t>(character.maximumHitPoints);
                        player_.healthAtB0 = static_cast<std::int16_t>(character.hitPoints);
                        player_.maximumMana = character.maximumMana;
                        player_.currentMana = character.currentMana;
                    }
                    // Native mode controls HP initialization and mana recalculation. Mode
                    // one still recalculates maximumMana and can raise it to currentMana.
                    if (!character.nativeState || nativeMode == NativeRecordMode::mergeAndCalculate)
                    {
                        wccmmud::RecordDynamicPlayerStats dynamic(*this, *this, *this, *this);
                        wccmmud::calculate_secondary_stats(0, initializeResources ? 0 : secondaryMode, *this, *this,
                                                           *this, *this, *this, dynamic);
                    }
                }

                int currentUser() const override
                {
                    return 0;
                }

                void append(std::string_view text) override
                {
                    output_.append(text);
                }

                void tell_user(int) override
                {
                }

                void clrprf() override
                {
                    output_.clear();
                }

                wccmmud::PlayerRecord *get_player(int user) override
                {
                    return user == 0 ? &player_ : nullptr;
                }

                const wccmmud::SpellRecord *get_spell_data(std::uint32_t id) override
                {
                    auto found = spells_.find(id);
                    if (found != spells_.end())
                    {
                        return &found->second;
                    }
                    SpellRecord record{};
                    if (!data_.copyRecord(id, record))
                    {
                        return nullptr;
                    }
                    return &spells_.emplace(id, record).first->second;
                }

                const wccmmud::RaceRecord *get_race_data(std::uint32_t number) override
                {
                    return number == race_.number ? &race_ : nullptr;
                }

                const wccmmud::ClassRecord *get_class_data(std::uint32_t number) override
                {
                    return number == profession_.number ? &profession_ : nullptr;
                }

                const wccmmud::ItemRecord *get_item_data(std::uint32_t number) override
                {
                    const auto existing = items_.find(number);
                    if (existing != items_.end())
                    {
                        return &existing->second;
                    }
                    wccmmud::ItemRecord record{};
                    if (!data_.copyRecord(number, record))
                    {
                        return nullptr;
                    }
                    return &items_.emplace(number, record).first->second;
                }

                std::int32_t get_user_ability_value(std::uint32_t ability, int user,
                                                    const wccmmud::PlayerRecord *player, std::uint32_t secondaryAbility,
                                                    std::int32_t *secondaryValue) override
                {
                    return wccmmud::get_user_ability_value(ability, user, player, secondaryAbility, secondaryValue,
                                                           *this, *this, *this, *this, *this);
                }

                bool detailedSpellStatus(int) const override
                {
                    return false;
                }

                const wccmmud::RaceRecord &race() const
                {
                    return race_;
                }

                const wccmmud::ClassRecord &profession() const
                {
                    return profession_;
                }

                const wccmmud::PlayerRecord &player() const
                {
                    return player_;
                }

                const std::string &output() const
                {
                    return output_;
                }

            private:
                const DatStore &data_;
                wccmmud::PlayerRecord player_{};
                wccmmud::RaceRecord race_{};
                wccmmud::ClassRecord profession_{};
                std::unordered_map<std::uint32_t, wccmmud::ItemRecord> items_;
                std::unordered_map<std::uint32_t, SpellRecord> spells_;
                std::string output_;
        };

        // Reuse calculated native stats, while presenting the full inventory expected
        // by display_user_desc (equipped items retain their inventory slots).
        class UserDescriptionAdapter final : public DescriptionOutput<UserDescriptionRuntime>
        {
            public:
                UserDescriptionAdapter(const DatStore &data, const StatusCharacterView &character,
                                       const RaceDefinition &race, const ClassDefinition &profession,
                                       std::uint8_t diagnosticMode, TextSink textSink = {}, ErrorSink errorSink = {})
                    : DescriptionOutput<UserDescriptionRuntime>(std::move(textSink), std::move(errorSink)),
                      status_(data, character, race, profession), content_(data), raceName_(race.name),
                      className_(profession.name), diagnosticMode_(diagnosticMode)
                {
                    auto *player = status_.get_player(0);
                    if (!character.nativeState)
                    {
                        std::fill(std::begin(player->inventoryItems), std::end(player->inventoryItems), 0);
                        for (std::size_t i = 0; i < character.inventory.size() && i < 100; ++i)
                        {
                            player->inventoryItems[i] = static_cast<std::uint32_t>(character.inventory[i]);
                        }
                    }
                    if (!character.nativeState)
                    {
                        player->lightItemSlotAt6BA = -1;
                    }
                    // TODO: map WG account sex at character creation. The checkpoint keeps
                    // the native field, but new local accounts still use neutral pronouns.
                }

                PlayerRecord *get_player(int user) override
                {
                    return status_.get_player(user);
                }

                const SpellRecord *get_spell_data(std::uint32_t number) override
                {
                    return content_.get_spell_data(number);
                }

                const ItemRecord *get_item_data(std::uint32_t number) override
                {
                    return content_.get_item_data(number);
                }

                const RaceRecord *get_race_data(std::uint32_t number) override
                {
                    return status_.get_race_data(number);
                }

                const ClassRecord *get_class_data(std::uint32_t number) override
                {
                    return status_.get_class_data(number);
                }

                std::int32_t get_user_ability_value(std::uint32_t ability, int user, const PlayerRecord *player,
                                                    std::uint32_t secondary, std::int32_t *value) override
                {
                    return wccmmud::get_user_ability_value(ability, user, player, secondary, value, *this, *this, *this,
                                                           *this, *this);
                }

                std::uint8_t diagnosticMode(int) const override
                {
                    return diagnosticMode_;
                }

                std::string raceName(std::uint32_t) override
                {
                    return raceName_;
                }

                std::string className(std::uint32_t) override
                {
                    return className_;
                }

                NativeContent &content()
                {
                    return content_;
                }

            private:
                StatusAdapter status_;
                NativeContent content_;
                std::string raceName_;
                std::string className_;
                std::uint8_t diagnosticMode_ = 0;
        };

        class FighterAdapter final : public FighterConstructionRuntime
        {
            public:
                FighterAdapter(const DatStore &data, const StatusCharacterView &character, const RaceDefinition &race,
                               const ClassDefinition &profession, std::uint32_t map, std::uint32_t room,
                               RandomSource &random, MessageCache *sharedMessages)
                    : status_(data, character, race, profession), content_(data), messages_(30, content_),
                      sharedMessages_(sharedMessages ? *sharedMessages : messages_), random_(random)
                {
                    auto *player = status_.get_player(0);
                    player->mapNumber = map;
                    player->roomNumber = room;
                    hasRoom_ = data.copyRoomRecord(map, room, room_);
                    // Compatibility-only callers need initial backing fields. Native
                    // callers already own their energy, weight and encumbrance; constructing
                    // a fighter view must not overwrite them before the recovered helper.
                    if (!character.nativeState)
                    {
                        player->energyAtB8 = static_cast<std::uint16_t>(NewPlayerDefaults{}.energy);
                        player->carriedItemWeight = 0;
                        for (const auto id : character.inventory)
                        {
                            if (const auto *item = content_.get_item_data(id))
                            {
                                player->carriedItemWeight =
                                    static_cast<std::uint16_t>(player->carriedItemWeight + item->weightAt2F2);
                            }
                        }
                        get_encumbrance_percent(-1, player, *this, *this);
                    }
                }

                PlayerRecord *get_player(int user) override
                {
                    return status_.get_player(user);
                }

                const SpellRecord *get_spell_data(std::uint32_t number) override
                {
                    return content_.get_spell_data(number);
                }

                const ItemRecord *get_item_data(std::uint32_t number) override
                {
                    return content_.get_item_data(number);
                }

                const RaceRecord *get_race_data(std::uint32_t number) override
                {
                    return status_.get_race_data(number);
                }

                const ClassRecord *get_class_data(std::uint32_t number) override
                {
                    return status_.get_class_data(number);
                }

                RoomRecord *get_room_data(std::uint32_t room, std::uint32_t map) override
                {
                    const auto *player = status_.get_player(0);
                    return hasRoom_ && player->roomNumber == room && player->mapNumber == map ? &room_ : nullptr;
                }

                std::int32_t get_user_ability_value(std::uint32_t ability, int user, const PlayerRecord *player,
                                                    std::uint32_t secondary, std::int32_t *value) override
                {
                    return wccmmud::get_user_ability_value(ability, user, player, secondary, value, *this, *this, *this,
                                                           *this, *this);
                }

                MessageRecord *getMessageData(std::uint32_t number) override
                {
                    return sharedMessages_.get_message_data(number);
                }

                std::int32_t genrdn(std::int32_t first, std::int32_t second) override
                {
                    return random_.genrdn(first, second);
                }

                int terminalCount() const override
                {
                    return 1;
                }

                HostUserView usroff(int) override
                {
                    return {0, 1, 0x82};
                }

                std::int32_t gameModule() const override
                {
                    return 1;
                }

                std::uint8_t runtimeState(int) const override
                {
                    return 2;
                }

                std::int32_t combatRatingPenalty() const override
                {
                    return 0;
                }

                void internalError(std::string_view text, int) override
                {
                    throw std::runtime_error(std::string(text));
                }

                void shocst(std::string_view, std::string_view text) override
                {
                    throw std::runtime_error(std::string(text));
                }

            private:
                StatusAdapter status_;
                NativeContent content_;
                MessageCache messages_;
                MessageCache &sharedMessages_;
                RandomSource &random_;
                RoomRecord room_{};
                bool hasRoom_ = false;
        };

        class StatusDatabase final : public wccmmud::RecordDatabase
        {
            public:
                StatusDatabase(const wccmmud::RaceRecord &race, const wccmmud::ClassRecord &profession)
                    : race_(race), profession_(profession)
                {
                }

                void dfaSetBlk(wccmmud::RecordTable table) override
                {
                    table_ = table;
                }

                void dfaRstBlk() override
                {
                }

                bool dfaAcqLock(void *record, std::size_t bytes, const void *key, std::size_t keyBytes, int keyNumber,
                                int operation, int lock) override
                {
                    if (!key || keyBytes != sizeof(std::uint16_t) || keyNumber != 0 || operation != 5 || lock != 0)
                    {
                        return false;
                    }
                    std::uint16_t number = 0;
                    std::memcpy(&number, key, sizeof number);
                    if (table_ == wccmmud::RecordTable::race && bytes == sizeof race_ && number == race_.number)
                    {
                        std::memcpy(record, &race_, bytes);
                        return true;
                    }
                    if (table_ == wccmmud::RecordTable::profession && bytes == sizeof profession_ &&
                        number == profession_.number)
                    {
                        std::memcpy(record, &profession_, bytes);
                        return true;
                    }
                    return false;
                }

                bool dfaQuery(const void *, std::size_t, int, int) override
                {
                    throw std::logic_error("unsupported status database query");
                }

                bool dfaQueryNextPosition(int) override
                {
                    throw std::logic_error("unsupported status database step");
                }

                bool dfaStepLock(void *, std::size_t, int, int) override
                {
                    throw std::logic_error("unsupported status database step lock");
                }

                std::uint32_t dfaAbs() override
                {
                    throw std::logic_error("unsupported status database position");
                }

                bool dfaAcqAbsLock(void *, std::size_t, std::uint32_t, int, int) override
                {
                    throw std::logic_error("unsupported status database absolute lock");
                }

                void dfaGetAbsLock(void *, std::uint32_t, int, int) override
                {
                    throw std::logic_error("unsupported status database absolute read");
                }

                bool dfaUpdateDup(const void *, std::size_t) override
                {
                    throw std::logic_error("unsupported status database update");
                }

                bool dfaInsertDup(const void *, std::size_t) override
                {
                    throw std::logic_error("unsupported status database insert");
                }

                bool dfaInsertVariable(const void *, std::size_t) override
                {
                    throw std::logic_error("unsupported status database variable insert");
                }

                void dfaDelete() override
                {
                    throw std::logic_error("unsupported status database delete");
                }

                void internal_error(std::string_view, int) override
                {
                    throw std::logic_error("status database error");
                }

                void shocst(std::string_view, std::string_view) override
                {
                    throw std::logic_error("status database error");
                }

            private:
                const wccmmud::RaceRecord &race_;
                const wccmmud::ClassRecord &profession_;
                wccmmud::RecordTable table_ = wccmmud::RecordTable::race;
        };

        class EmptyMessageTable final : public wccmmud::MessageTable
        {
            public:
                bool load(std::uint32_t, wccmmud::MessageRecord &) override
                {
                    return false;
                }

                void save(const wccmmud::MessageRecord &) override
                {
                }
        };

    } // namespace

    NativeStatusView::NativeStatusView(const PlayerRecord &p)
        : player(p), account(p.bbsName), first(p.characterName.first), last(p.characterName.last),
          stats{static_cast<std::int16_t>(p.intellect), static_cast<std::int16_t>(p.willpower),
                static_cast<std::int16_t>(p.strength),  static_cast<std::int16_t>(p.health),
                static_cast<std::int16_t>(p.agility),   static_cast<std::int16_t>(p.charm)}
    {
        for (auto id : p.inventoryItems)
        {
            if (id)
            {
                inventory.push_back(id);
            }
        }
        for (auto id : p.wornItems)
        {
            if (id)
            {
                worn.push_back(id);
            }
        }
    }

    StatusCharacterView NativeStatusView::view() const
    {
        const auto &p = player;
        return {account,
                first,
                last,
                static_cast<std::int16_t>(p.raceId),
                static_cast<std::int16_t>(p.classId),
                p.hairLengthAt6DC,
                p.hairColorAt6DD,
                p.eyeColorAt6DF,
                stats,
                p.characterPointsAt6E2,
                p.level,
                static_cast<std::uint64_t>(p.experienceBillions) * 1000000000ull + p.experienceRemainder,
                p.maximumHitPoints,
                p.healthAtB0,
                p.maximumMana,
                p.currentMana,
                static_cast<std::int32_t>(convert_currency({p.runic, p.platinum, p.gold, p.silver, p.copper})),
                inventory,
                worn,
                static_cast<std::int32_t>(p.weaponHand),
                &p};
    }

    PlayerRecord buildRuntimePlayer(const DatStore &data, const StatusCharacterView &character)
    {
        const auto *race = data.race(character.race);
        const auto *profession = data.characterClass(character.characterClass);
        if (!race || !profession)
        {
            throw std::runtime_error("Missing character race/class");
        }
        StatusAdapter adapter(data, character, *race, *profession, false, 1, NativeRecordMode::merge);
        return *adapter.get_player(0);
    }

    void refreshNativeClassTitle(const DatStore &data, PlayerRecord &player)
    {
        NativeContent content(data);
        HostTitleFormatter formatter;
        const auto title = get_class_title(player.classId, player.level, player.sex, content, content, formatter);
        if (title.size() >= sizeof player.title)
        {
            throw std::length_error("Class title exceeds player field");
        }
        copyText(player.title, title);
    }

    void refreshNativePlayer(const DatStore &data, PlayerRecord &p, std::uint8_t mode)
    {
        NativeStatusView backing(p);
        const auto view = backing.view();
        const auto *race = data.race(view.race);
        const auto *profession = data.characterClass(view.characterClass);
        if (!race || !profession)
        {
            throw std::runtime_error("Missing character race/class");
        }
        StatusAdapter adapter(data, view, *race, *profession, false, mode, NativeRecordMode::mergeAndCalculate);
        p = *adapter.get_player(0);
    }

    std::optional<InitialResources> initialResources(const DatStore &data, const StatusCharacterView &character)
    {
        const auto *race = data.race(character.race);
        const auto *profession = data.characterClass(character.characterClass);
        if (!race || !profession)
        {
            return std::nullopt;
        }
        StatusAdapter runtime(data, character, *race, *profession, true);
        const auto &player = runtime.player();
        return InitialResources{
            player.maximumHitPoints,
            player.healthAtB0,
            player.maximumMana,
            player.currentMana,
        };
    }

    std::optional<std::int32_t> baseMeleeCriticalChance(const DatStore &data, const StatusCharacterView &character)
    {
        const auto *race = data.race(character.race);
        const auto *profession = data.characterClass(character.characterClass);
        if (!race || !profession)
        {
            return std::nullopt;
        }
        StatusAdapter runtime(data, character, *race, *profession);
        const auto &player = runtime.player();
        return std::max(1, static_cast<std::int32_t>(player.baseMartialArts) +
                               static_cast<std::int16_t>(player.martialArtsBonusAt7B4));
    }

    std::string renderStatusRaw(const DatStore &data, const StatusCharacterView &character, PlayerRecord *updatedPlayer)
    {
        const auto *race = data.race(character.race);
        const auto *profession = data.characterClass(character.characterClass);
        if (!race || !profession)
        {
            return "Status records unavailable.\r\n";
        }

        StatusAdapter runtime(data, character, *race, *profession);
        StatusDatabase database(runtime.race(), runtime.profession());
        NativeContent table(data);
        wccmmud::MessageCache messages(30, table);
        wccmmud::show_status(0, messages, database, runtime);
        if (updatedPlayer)
        {
            *updatedPlayer = runtime.player();
        }
        return runtime.output();
    }

    std::optional<AttackCommandState> selectMeleeAttack(const DatStore &data, const StatusCharacterView &character,
                                                        std::int32_t command)
    {
        const auto *race = data.race(character.race);
        const auto *profession = data.characterClass(character.characterClass);
        if (!race || !profession)
        {
            return std::nullopt;
        }
        StatusAdapter records(data, character, *race, *profession);

        class Selection final : public AttackCommandRuntime
        {
            public:
                explicit Selection(StatusAdapter &records) : records_(records)
                {
                }

                bool userHasAbility(std::uint32_t ability, int user, const PlayerRecord *player) override
                {
                    return user_has_ability(ability, user, player, records_, records_, records_, records_, records_);
                }

                std::uint32_t cmdAnyAttack(PlayerRecord &, const char *) override
                {
                    return 1;
                }

            private:
                StatusAdapter &records_;
        } runtime(records);

        AttackCommandState attack;
        auto *player = records.get_player(0);
        std::uint32_t accepted = 0;
        switch (command)
        {
        case 0x0b:
            accepted = cmd_attack(player, nullptr, attack, runtime);
            break;
        case 0x61:
            accepted = cmd_punch(player, nullptr, attack, runtime);
            break;
        case 0x5a:
            accepted = cmd_kick(player, nullptr, attack, runtime);
            break;
        case 0x69:
            accepted = cmd_jumpkick(player, nullptr, attack, runtime);
            break;
        }
        return accepted ? std::optional<AttackCommandState>(attack) : std::nullopt;
    }

    FighterView buildPlayerFighter(const DatStore &data, const StatusCharacterView &character, std::uint32_t map,
                                   std::uint32_t room, const AttackCommandState &attack, RandomSource &random,
                                   std::int8_t requestedMode, MessageCache *sharedMessages)
    {
        const auto *race = data.race(character.race);
        const auto *profession = data.characterClass(character.characterClass);
        if (!race || !profession)
        {
            throw std::runtime_error("Fighter records unavailable");
        }
        FighterAdapter runtime(data, character, *race, *profession, map, room, random, sharedMessages);
        FighterView fighter{};
        bool weaponTooFast = false;
        if (!move_player_to_fighter(runtime.get_player(0), &fighter, requestedMode, attack, weaponTooFast, runtime))
        {
            throw std::runtime_error("Player fighter construction failed");
        }
        return fighter;
    }

    bool runtimeWeaponTooFast(const DatStore &data, PlayerRecord &player, AttackCommandState &attack,
                              RandomSource &random, MessageCache *sharedMessages)
    {
        NativeStatusView backing(player);
        const auto *race = data.race(player.raceId);
        const auto *profession = data.characterClass(player.classId);
        if (!race || !profession)
        {
            throw std::runtime_error("Fighter records unavailable");
        }
        FighterAdapter runtime(data, backing.view(), *race, *profession, player.mapNumber, player.roomNumber, random,
                               sharedMessages);
        const auto result = is_weapon_too_fast_for_user(runtime.get_player(0), attack, runtime);
        player = *runtime.get_player(0);
        return result;
    }

    std::string renderUserDescriptionRaw(const DatStore &data, const StatusCharacterView &character,
                                         MessageCache *sharedMessages, std::uint8_t diagnosticMode,
                                         PlayerRecord *updatedPlayer,
                                         std::function<void(std::string_view, int)> textSink,
                                         std::function<void(std::string_view, std::string_view, int)> errorSink)
    {
        const auto *race = data.race(character.race);
        const auto *profession = data.characterClass(character.characterClass);
        if (!race || !profession)
        {
            constexpr auto missing = "Character description records unavailable.\r";
            if (textSink)
            {
                textSink(missing, 0);
            }
            return missing;
        }
        UserDescriptionAdapter runtime(data, character, *race, *profession, diagnosticMode, std::move(textSink),
                                       std::move(errorSink));
        MessageCache messages(30, runtime.content());
        MudAddonRegistry addons{}; // No add-ons are registered by this host yet.
        display_user_desc(0, sharedMessages ? *sharedMessages : messages, runtime.content(), addons, runtime);
        if (updatedPlayer)
        {
            *updatedPlayer = *runtime.get_player(0);
        }
        return runtime.output();
    }

} // namespace wccmmud::runtime

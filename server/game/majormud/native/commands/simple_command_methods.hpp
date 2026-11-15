#pragma once

#include "command_methods.hpp"
#include "character_methods.hpp"
#include "game_methods.hpp"
#include "exit_updates.hpp"
#include "robbery_methods.hpp"

#include <cstdint>

namespace wccmmud
{

    class ShopListRuntime : public BufferedGameOutput
    {
        public:
            virtual int argumentCount() const = 0;
            virtual void displayShopItems(std::uint32_t shop, int user) = 0;
    };

    bool cmd_list(PlayerRecord *player, RoomRecords &rooms, ShopListRuntime &runtime);

    class MonsterConversationRuntime : public BufferedGameOutput
    {
        public:
            virtual int argumentCount() const = 0;
            virtual const char *argument(int index) const = 0;
            virtual void rstrin() = 0;
            virtual std::uint32_t findActionTarget(std::uint32_t room, std::uint32_t map, const char *query,
                                                   std::int32_t &targetType, std::uint32_t &auxiliary,
                                                   std::int32_t &ordinal, std::uint32_t flags) = 0;
            virtual void askMonsterAQuestion(std::uint32_t monster, const char *question) = 0;
    };

    bool cmd_ask(PlayerRecord *player, MultipleOptions &options, MonsterConversationRuntime &runtime);
    bool cmd_greet(PlayerRecord *player, MultipleOptions &options, MonsterConversationRuntime &runtime);

    class AidCommandRuntime : public MonsterConversationRuntime
    {
        public:
            virtual void prfPrompt(int user) = 0;
    };

    bool cmd_aid(PlayerRecord *player, PlayerRecords &players, MultipleOptions &options, AidCommandRuntime &runtime);

    class ConsumableCommandRuntime : public RoomBroadcast
    {
        public:
            virtual int argumentCount() const = 0;
            virtual const char *argument(int index) const = 0;
            virtual void rstrin() = 0;
            virtual ItemRecord *findItemInInventory(int user, const char *query, std::int32_t &uses,
                                                    std::int32_t &matchedWords, std::uint8_t &slot,
                                                    std::int32_t &matchCount, std::uint32_t flags) = 0;
            virtual bool userCanUse(const PlayerRecord &player, const ItemRecord &item) = 0;
            virtual bool useNoTarget(ItemRecord &item, int user, std::int32_t context) = 0;
            virtual void deductItemCharge(int user, ItemRecord *item, std::int32_t &uses) = 0;
    };

    bool cmd_eat(PlayerRecord *player, std::int32_t context, ItemRecords &items, MultipleOptions &options,
                 ConsumableCommandRuntime &runtime);
    bool cmd_drink(PlayerRecord *player, std::int32_t context, ItemRecords &items, MultipleOptions &options,
                   ConsumableCommandRuntime &runtime);

    // The native body reaches rob_user (0041f48d) and rob_monster (0041fc96) as
    // direct calls; both stay behind this runtime so the command root can be
    // compared with its children controlled.
    class RobCommandRuntime : public BufferedGameOutput
    {
        public:
            virtual int argumentCount() const = 0;
            virtual const char *argument(int index) const = 0;
            virtual void rstrin() = 0;
            virtual std::uint32_t findActionTarget(std::uint32_t room, std::uint32_t map, const char *query,
                                                   std::int32_t &targetType, std::uint32_t &auxiliary,
                                                   std::int32_t &ordinal, std::uint32_t flags) = 0;
            virtual void addDelay(int user, std::uint8_t amount) = 0;
            virtual void robMonster(std::uint32_t targetMonster, std::uint32_t item) = 0;
            virtual void robUser(int targetUser, char *itemQuery, MultipleOptions &options) = 0;
    };

    bool cmd_rob(PlayerRecord *player, PlayerRecords &players, MultipleOptions &options, RobCommandRuntime &runtime);

    class MarkupCommandRuntime : public BufferedGameOutput
    {
        public:
            virtual int argumentCount() const = 0;
            virtual const char *argument(int index) const = 0;
            virtual void rstrin() = 0;
            // The imported _atol: leading white space, one optional sign, decimal digits accumulated with 32-bit wrap.
            virtual std::int32_t atol(const char *text);
    };

    bool cmd_markup(PlayerRecord *player, RoomRecords &rooms, ShopRecords &shops, ItemRecords &items,
                    MarkupCommandRuntime &runtime);

    class SneakCommandRuntime : public BufferedGameOutput,
                                public PlayerRecords,
                                public GameSessions,
                                public RoomRecords,
                                public RandomSource,
                                public UserAbilities
    {
        public:
            virtual int argumentCount() const = 0;
            virtual void displayAutocombatBroken(int user, bool announceToRoom) = 0;
            virtual void killAutocombat(int user, bool clampEnergy) = 0;
            virtual void addDelay(int user, std::uint8_t amount) = 0;
            virtual bool diagnosticsEnabled(int user) const = 0;
            virtual bool userHasAbility(std::uint32_t ability, int user, const PlayerRecord *player) = 0;
    };

    std::uint32_t cmd_sneak(PlayerRecord *player, AutocombatState &autocombat, MonsterThreats &monsters,
                            SneakCommandRuntime &runtime);

    class LightCommandRuntime : public RoomBroadcast,
                                public PlayerRecords,
                                public GameSessions,
                                public RoomRecords,
                                public UserAbilities
    {
        public:
            virtual int argumentCount() const = 0;
            virtual const char *argument(int index) const = 0;
            virtual void rstrin() = 0;
            virtual ItemRecord *findLightableInventoryItem(int user, const char *query, std::int32_t &uses,
                                                           std::int32_t &matchedWords, std::uint8_t &slot,
                                                           std::int32_t &matchCount, std::uint32_t flags) = 0;
            virtual bool userCanUse(const PlayerRecord &player, const ItemRecord &item) = 0;
            virtual bool useNoTarget(ItemRecord &item, int user, std::int32_t context) = 0;
            virtual bool diagnosticsEnabled(int user) const = 0;
    };

    bool cmd_light(PlayerRecord *player, std::int32_t context, ItemRecords &items, MultipleOptions &options,
                   LightCommandRuntime &runtime);

    class MapCommandOutput : public BufferedGameOutput
    {
        public:
            // Native cmd_map passes each file chunk to prf without variadic arguments.
            // Literal bytes and %% are deterministic; consuming conversions are not.
            virtual void appendMapFormat(std::string_view format) = 0;
    };

    bool cmd_map(PlayerRecord *player, RoomRecords &rooms, MapCommandOutput &output);

    class LockCommandRuntime : public BufferedGameOutput, public RoomRecords
    {
        public:
            virtual int argumentCount() const = 0;
            virtual const char *argument(int index) const = 0;
            virtual std::uint32_t parseCommand(std::int32_t &command, const char *token) = 0;
            virtual bool isInsideAutocombat(int user) const = 0;
            virtual bool isBeingAttacked(int user) const = 0;
            virtual bool monsterCouldAttack(std::int32_t excludedMonster, const PlayerRecord &player) const = 0;
            virtual void addDelay(int user, std::uint8_t amount) = 0;
    };

    std::uint32_t cmd_lock(PlayerRecord *player, LockCommandRuntime &runtime);

    class PicklockCommandRuntime : public RoomBroadcast,
                                   public RoomRecords,
                                   public RandomSource,
                                   public ExitUpdateScheduler
    {
        public:
            virtual int argumentCount() const = 0;
            virtual const char *argument(int index) const = 0;
            virtual std::uint32_t parseCommand(std::int32_t &command, const char *token) = 0;
            virtual bool isInsideAutocombat(int user) const = 0;
            virtual void displayAutocombatBroken(int user, bool announceToRoom) = 0;
            virtual void killAutocombat(int user, bool clampEnergy) = 0;
            virtual void addDelay(int user, std::uint8_t amount) = 0;
            virtual void roomCastOnUser(int user, std::uint16_t spell) = 0;
    };

    std::uint32_t cmd_picklock(PlayerRecord *player, ExitUpdateQueue &updates, PicklockCommandRuntime &runtime);

    class CloseCommandRuntime : public RoomBroadcast, public RoomRecords
    {
        public:
            virtual int argumentCount() const = 0;
            virtual const char *argument(int index) const = 0;
            virtual std::uint32_t parseCommand(std::int32_t &command, const char *token) = 0;
            virtual bool isInsideAutocombat(int user) const = 0;
            virtual bool isBeingAttacked(int user) const = 0;
            virtual bool monsterCouldAttack(std::int32_t excludedMonster, const PlayerRecord &player) const = 0;
            virtual void addDelay(int user, std::uint8_t amount) = 0;
    };

    std::uint32_t cmd_close(PlayerRecord *player, CloseCommandRuntime &runtime);

    class OpenCommandRuntime : public RoomBroadcast, public RoomRecords
    {
        public:
            virtual int argumentCount() const = 0;
            virtual const char *argument(int index) const = 0;
            virtual void rstrin() = 0;
            virtual std::uint32_t parseCommand(std::int32_t &command, const char *token) = 0;
            virtual bool isInsideAutocombat(int user) const = 0;
            virtual void displayAutocombatBroken(int user, bool announceToRoom) = 0;
            virtual void killAutocombat(int user, bool clampEnergy) = 0;
            virtual ItemRecord *findItemInInventory(int user, const char *query, std::int32_t &uses,
                                                    std::int32_t &matchedWords, std::uint8_t &slot,
                                                    std::int32_t &matchCount, std::uint32_t flags) = 0;
            virtual bool userCanUse(const PlayerRecord &player, const ItemRecord &item) = 0;
            virtual bool useNoTarget(ItemRecord &item, int user, std::int32_t context) = 0;
            virtual void deductItemCharge(int user, ItemRecord &item, std::int32_t &uses) = 0;
            virtual std::uint32_t longRandom(std::uint32_t first, std::uint32_t second) = 0;
            virtual void addDelay(int user, std::uint8_t amount) = 0;
            virtual void addExitToList(std::uint32_t room, std::uint32_t map, std::uint32_t direction,
                                       std::uint32_t delay) = 0;
    };

    std::uint32_t cmd_open(PlayerRecord *player, std::int32_t context, ItemRecords &items, MultipleOptions &options,
                           OpenCommandRuntime &runtime);

    class DragCommandRuntime : public RoomBroadcast, public PlayerRecords, public GameSessions, public RoomRecords
    {
        public:
            virtual int argumentCount() const = 0;
            virtual const char *argument(int index) const = 0;
            virtual void rstrin() = 0;
            virtual std::uint32_t findActionTarget(std::uint32_t room, std::uint32_t map, const char *query,
                                                   std::int32_t &targetType, std::uint32_t &auxiliary,
                                                   std::int32_t &ordinal, std::uint32_t flags) = 0;
            virtual void prfPrompt(int user) = 0;
            virtual std::uint32_t parseCommand(std::int32_t &command, const char *token) = 0;
            virtual void addDelay(int user, std::uint8_t amount) = 0;
            virtual bool arenaDragRestrictionEnabled() const = 0;
            // Verified child, separable so a check can record it; the default calls the production method.
            virtual bool userBeingDragged(int user);
    };

    std::uint32_t cmd_drag(PlayerRecord *player, MultipleOptions &options, DragCommandRuntime &runtime);

    class ShareCommandRuntime : public BufferedGameOutput, public TextPrimitives
    {
        public:
            virtual int argumentCount() const = 0;
            virtual const char *argument(int index) const = 0;
            virtual std::int32_t atol(const char *text) = 0;
            virtual std::int32_t matchCurrency(const char *text) = 0;
            virtual std::uint32_t shareCurrency(int user, std::uint32_t amount, std::int32_t currency,
                                                bool withRoom) = 0;
    };

    std::uint32_t cmd_share(PlayerRecord *player, ShareCommandRuntime &runtime);

    class SearchCommandRuntime : public RoomBroadcast, public UserOutput
    {
        public:
            void tell(int user, std::string_view text) override
            {
                append(text);
                tell_user(user);
            }

            virtual int argumentCount() const = 0;
            virtual const char *argument(int index) const = 0;
            virtual bool isInsideAutocombat(int user) const = 0;
            virtual void addDelay(int user, std::uint8_t amount) = 0;
            virtual void displayItemsInRoom(int user, int argument2, bool argument3, bool argument4) = 0;
            virtual std::uint32_t parseCommand(std::int32_t &command, const char *token) = 0;
            virtual void searchForHiddenExits(int user, std::int32_t direction) = 0;
    };

    std::uint32_t cmd_search(PlayerRecord *player, PlayerRecords &players, RoomRecords &rooms, GameSessions &sessions,
                             UserAbilities &abilities, SearchCommandRuntime &runtime);

    class HiddenExitSearchRuntime : public RoomBroadcast, public RandomSource, public ExitUpdateScheduler
    {
    };

    void search_for_hidden_exits(int user, std::int32_t direction, PlayerRecords &players, RoomRecords &rooms,
                                 ExitUpdateQueue &updates, HiddenExitSearchRuntime &runtime);

    class TrainCommandRuntime : public BufferedGameOutput, public RoomRecords, public ShopRecords, public TextPrimitives
    {
        public:
            virtual int argumentCount() const = 0;
            virtual const char *argument(int index) const = 0;
            virtual bool trainingBlocked() const = 0;
            virtual bool playerHasAbility(std::uint32_t ability, const PlayerRecord &player) = 0;
            virtual void trainLevel(int user) = 0;
            virtual void savePlayer(int user) = 0;
            virtual bool suppressDepartureAnnouncement(int user) const = 0;
            virtual void announceDeparture(int excludedUser, const char *playerName) = 0;
            virtual void leaveGameForEditor() = 0;
            virtual void editCharacterStats(bool creating) = 0;
    };

    std::uint32_t cmd_train(PlayerRecord *player, TrainCommandRuntime &runtime);

    class LevelTrainingRuntime : public BufferedGameOutput,
                                 public PlayerRecords,
                                 public RoomRecords,
                                 public ShopRecords,
                                 public RaceRecords,
                                 public ClassRecords,
                                 public RandomSource
    {
        public:
            virtual bool diagnosticsEnabled(int user) const = 0;
            virtual void updateKaiPowers(int user) = 0;
            virtual std::uint8_t maximumTrainableLevel() const = 0;
            virtual bool hasTrainingOverrideKey() const = 0;
            virtual std::string classTitle(std::uint32_t classId, std::int32_t level, std::uint8_t sex) = 0;
            virtual std::int16_t livesPerLevel() const = 0;
            virtual void calculateSecondaryStats(int user, std::uint8_t mode) = 0;
    };

    bool train_level(int user, const CurrencyNames &currencyNames, LevelTrainingRuntime &runtime,
                     CurrencyRates rates = {});

    class ExperienceCommandRuntime : public BufferedGameOutput, public RaceRecords, public ClassRecords
    {
        public:
            virtual int argumentCount() const = 0;
            virtual bool diagnosticsEnabled(int user) const = 0;
            // Original alczer(8)/galfree boundaries, including the early-return leak.
            virtual std::uint32_t *allocateExperiencePair() = 0;
            virtual void freeExperiencePair(std::uint32_t *pair) = 0;
    };

    std::uint32_t cmd_experience(PlayerRecord *player, ExperienceCommandRuntime &runtime);

    class MoveCommandRuntime : public RoomBroadcast
    {
        public:
            virtual bool canMoveDirection(const PlayerRecord &player, std::int32_t direction) = 0;
            virtual void removeFromGroup(int user) = 0;
            virtual void updateEncumbrance(PlayerRecord &player) = 0;
            virtual void addDelay(int user, std::uint8_t amount) = 0;
            virtual bool diagnosticsEnabled(int user) const = 0;
    };

    std::uint32_t cmd_move(PlayerRecord *player, std::int32_t direction, MoveCommandRuntime &runtime);

    class DisarmCommandRuntime : public RoomBroadcast,
                                 public PlayerRecords,
                                 public RoomRecords,
                                 public RandomSource,
                                 public ExitUpdateScheduler
    {
        public:
            virtual const char *argument(int index) const = 0;
            virtual std::uint32_t parseCommand(std::int32_t &command, const char *token) = 0;
            virtual void appendNameFormat(std::string_view format, const char *formattedName) = 0;
            virtual void moveUser(int user, std::int32_t direction, std::int32_t mode) = 0;
            virtual void roomCastOnUser(int user, std::uint16_t spell) = 0;
    };

    std::uint32_t cmd_disarm(PlayerRecord *player, MessageCache &messages, ExitUpdateQueue &updates,
                             DisarmCommandRuntime &runtime);

} // namespace wccmmud

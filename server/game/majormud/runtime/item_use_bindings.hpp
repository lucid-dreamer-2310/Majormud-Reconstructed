// Included after the cast bindings inside room_command_runtime.cpp.
// Item targeting and charge decisions remain in the recovered native methods.
class RoomItemUseBindings final : public UseCommandRuntime,
                                  public UseNoTargetRuntime,
                                  public UsePlayerTargetRuntime,
                                  public UseMonsterTargetRuntime,
                                  public UseItemTargetRuntime,
                                  public LightCommandRuntime
{
    public:
        RoomItemUseBindings(RoomCommandAdapter &room, WorldRuntime &world)
            : room_(room), world_(world), copies_(room, world)
        {
        }

        int currentUser() const override
        {
            return room_.currentUser();
        }

        void append(std::string_view text) override
        {
            room_.append(text);
        }

        void tell_user(int user) override
        {
            room_.tell_user(user);
        }

        void clrprf() override
        {
            room_.clrprf();
        }

        void prfPrompt(int user) override
        {
            room_.prfPrompt(user);
        }

        void tell_room(std::uint32_t map, std::uint32_t room, int a, int b, int c, std::uint8_t d, std::uint8_t e,
                       std::uint8_t f) override
        {
            room_.tell_room(map, room, a, b, c, d, e, f);
        }

        int terminalCount() const override
        {
            return room_.terminalCount();
        }

        HostUserView usroff(int user) override
        {
            return room_.usroff(user);
        }

        std::int32_t gameModule() const override
        {
            return room_.gameModule();
        }

        std::uint8_t runtimeState(int user) const override
        {
            return room_.runtimeState(user);
        }

        PlayerRecord *get_player(int user) override
        {
            return room_.get_player(user);
        }

        RoomRecord *get_room_data(std::uint32_t room, std::uint32_t map) override
        {
            return room_.get_room_data(room, map);
        }

        const ItemRecord *get_item_data(std::uint32_t n) override
        {
            return world_.content.get_item_data(n);
        }

        const SpellRecord *get_spell_data(std::uint32_t n) override
        {
            return world_.content.get_spell_data(n);
        }

        const MonsterRecord *get_monster_data(std::uint32_t n) override
        {
            return room_.spellCombat().get_monster_data(n);
        }

        const KnownMonsterRecord *get_known_monster_data(std::uint32_t n) override
        {
            return world_.content.get_known_monster_data(n);
        }

        std::int32_t genrdn(std::int32_t low, std::int32_t high) override
        {
            return room_.genrdn(low, high);
        }

        std::int32_t get_user_ability_value(std::uint32_t id, int user, const PlayerRecord *p, std::uint32_t secondary,
                                            std::int32_t *value) override
        {
            return room_.get_user_ability_value(id, user, p, secondary, value);
        }

        int argumentCount() const override
        {
            return room_.argumentCount();
        }

        const char *argument(int index) const override
        {
            return room_.argument(index);
        }

        void rstrin() override
        {
            room_.rstrin();
        }

        void parsin() override
        {
            room_.parseArguments();
        }

        std::int16_t sameto(const char *a, const char *b) override
        {
            return room_.sameto(a, b);
        }

        std::int16_t sameas(const char *a, const char *b) override
        {
            return room_.sameas(a, b);
        }

        const char *skpwrd(const char *p) override
        {
            return room_.skpwrd(p);
        }

        const char *skpwht(const char *p) override
        {
            return room_.skpwht(p);
        }

        char *lastWord(char *text) override
        {
            return room_.lastWord(text);
        }

        ItemRecord *findItemInInventory(int user, const char *query, std::int32_t &uses, std::int32_t &words,
                                        std::uint8_t &slot, std::int32_t &count, std::uint32_t flags) override
        {
            // The command passes its mutable restored input, as did original margv.
            return const_cast<ItemRecord *>(find_item_in_inventory(user, const_cast<char *>(query), &uses, &words,
                                                                   &slot, &count, flags, room_.spellCommandOptions(),
                                                                   room_.targeting()));
        }

        ItemRecord *findLightableInventoryItem(int user, const char *query, std::int32_t &uses, std::int32_t &words,
                                               std::uint8_t &slot, std::int32_t &count, std::uint32_t flags) override
        {
            return findItemInInventory(user, query, uses, words, slot, count, flags);
        }

        void terminateMultipleMatches(bool discard) override
        {
            terminate_multiple_matches(discard ? 1 : 0, room_.spellCommandOptions(),
                                       static_cast<UseCommandRuntime &>(*this));
        }

        bool userCanUse(const PlayerRecord &p, const ItemRecord &item) override
        {
            return room_.userCanUse(p, item);
        }

        bool userCanUseSpell(const PlayerRecord &p, const SpellRecord &spell) override
        {
            return room_.userCanUseSpell(p, spell);
        }

        std::uint32_t cmdLook(PlayerRecord &p, std::int32_t) override
        {
            return room_.command(p, 0x0e);
        }

        std::uint32_t cmdLight(PlayerRecord &p, std::int32_t context) override
        {
            return cmd_light(&p, context, world_.content, room_.spellCommandOptions(), *this);
        }

        bool performSpecialCommand(int user, std::uint32_t block) override
        {
            HostCommandTrace trace([this](std::string_view value) { room_.append(value); },
                                   [this](int target) { room_.tell_user(target); },
                                   [this] { return std::string_view(room_.commandInput().input()); });
            return perform_special_command(user, block, world_.content, room_, room_,
                                           room_.diagnosticMode(user) != 0 ? &trace : nullptr) != 0;
        }

        std::int32_t parseCommand(std::int32_t &code, const char *text) override
        {
            return static_cast<std::int32_t>(room_.parseCommand(code, text));
        }

        std::uint32_t findActionTarget(std::uint32_t room, std::uint32_t map, const char *query, std::uint32_t &type,
                                       std::uint32_t &auxiliary, std::int32_t &ordinal, std::uint32_t flags) override
        {
            return find_action_target(room, map, const_cast<char *>(query), &type, &auxiliary, &ordinal, flags,
                                      room_.spellCommandOptions(), room_.targeting());
        }

        bool diagnosticsEnabled(int user) const override
        {
            return room_.diagnosticMode(user) != 0;
        }

        bool useNoTarget(ItemRecord &item, int user, std::int32_t context) override
        {
            return use_no_target(&item, user, context, world_.exits, room_.spellCommandOptions(), *this);
        }

        bool usePlayerTarget(ItemRecord &item, int user, int target, std::int32_t context) override
        {
            return use_player_target(&item, user, target, context, *this);
        }

        bool useMonsterTarget(ItemRecord &item, int user, std::uint32_t target, std::int32_t context) override
        {
            return use_monster_target(&item, user, target, context, *this);
        }

        bool useItemTarget(ItemRecord &item, int user, std::uint32_t target) override
        {
            return use_item_target(&item, user, target, world_.content, *this) != 0;
        }

        bool useSpellTarget(ItemRecord &item, int user, std::uint32_t target) override
        {
            return use_spell_target(&item, user, target, world_.content);
        }

        void deductItemCharge(int user, ItemRecord *item, std::int32_t &uses) override
        {
            deduct_item_charge(user, item, uses, world_.content, world_.messages, world_,
                               static_cast<ItemChargeRuntime &>(room_));
        }

        SpellRecord *allocateSpell(std::int32_t n) override
        {
            return copies_.allocateSpell(static_cast<std::uint32_t>(n));
        }

        void freeSpell(SpellRecord *&spell) override
        {
            copies_.freeSpell(spell);
        }

        bool castNoTarget(SpellRecord &spell, int user, bool item) override
        {
            return room_.castNoTarget(&spell, user, item ? 1 : 0) != 0;
        }

        std::uint8_t castUserTarget(SpellRecord &spell, int user, int target, bool item, bool announce) override
        {
            return room_.castPlayerTarget(&spell, user, target, item ? 1 : 0, announce ? 1 : 0);
        }

        bool castMonsterTarget(SpellRecord &spell, int user, std::uint32_t target, bool item) override
        {
            return room_.castMonsterTarget(&spell, user, target, item);
        }

        std::uint32_t castItemTarget(SpellRecord &spell, int user, std::uint32_t target, bool item) override
        {
            return room_.castItemTarget(&spell, user, target, item);
        }

        void scheduleBackgroundExitUpdate(std::int32_t seconds) override
        {
            room_.scheduleBackgroundExitUpdate(seconds);
        }

        // Current host spr(name) policy, also used by the World-only item adapter.
        std::string displayItemName(const char *name) const override
        {
            return name;
        }

    private:
        RoomCommandAdapter &room_;
        WorldRuntime &world_;
        RoomNoTargetBindings copies_;
};

std::uint32_t RoomCommandAdapter::useCommand(PlayerRecord &player, std::int32_t code)
{
    RoomItemUseBindings bindings(*this, world_);
    return cmd_use(&player, code, bindings);
}

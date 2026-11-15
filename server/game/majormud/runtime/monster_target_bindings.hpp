// Included after the room and area bindings. All target/effect decisions remain
// in monster_cast; this bridge supplies the existing shared host services.
class RoomMonsterTargetBindings final : public MonsterTargetCastRuntime,
                                        public MonsterSpellDisplayRuntime,
                                        public TextVariableRuntime,
                                        public ExitInterruptionOutput
{
    public:
        RoomMonsterTargetBindings(RoomCommandAdapter &room, WorldRuntime &world) : room_(room), world_(world)
        {
        }

        int currentUser() const override
        {
            return room_.currentUser();
        }

        int terminalCount() const override
        {
            return room_.terminalCount();
        }

        PlayerRecord *get_player(int user) override
        {
            return room_.get_player(user);
        }

        const SpellRecord *get_spell_data(std::uint32_t n) override
        {
            return world_.content.get_spell_data(n);
        }

        const ItemRecord *get_item_data(std::uint32_t n) override
        {
            return world_.content.get_item_data(n);
        }

        RoomRecord *get_room_data(std::uint32_t room, std::uint32_t map) override
        {
            return world_.get_room_data(room, map);
        }

        std::int32_t genrdn(std::int32_t low, std::int32_t high) override
        {
            return room_.genrdn(low, high);
        }

        std::int32_t get_user_ability_value(std::uint32_t id, int user, const PlayerRecord *p, std::uint32_t fallback,
                                            std::int32_t *flags) override
        {
            return room_.get_user_ability_value(id, user, p, fallback, flags);
        }

        bool userHasAbility(std::uint32_t id, int user, const PlayerRecord *p) override
        {
            return room_.userHasAbility(id, user, p);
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

        void prf_prompt(int user) override
        {
            prfPrompt(user);
        }

        void tell_room(std::uint32_t map, std::uint32_t room, int a, int b, int c, std::uint8_t d, std::uint8_t e,
                       std::uint8_t f) override
        {
            room_.tell_room(map, room, a, b, c, d, e, f);
        }

        int findTextVariable(std::string_view name) override
        {
            return room_.findTextVariable(name);
        }

        std::uint32_t callTextVariable(int index) override
        {
            return room_.callTextVariable(index);
        }

        void stopUsersExit(int user) override
        {
            stop_users_exit(user, room_.display(), *this, *this);
        }

        void monsterDisplaySpellSuccess(int user, const SpellRecord &spell, const MonsterRecord &caster,
                                        const char *target, std::int32_t value) override
        {
            monster_display_spell_success(user, spell, caster, target, value, world_.content, world_.messages, *this);
        }

        std::uint32_t checkKillUser(PlayerRecord &p, int user) override
        {
            return room_.spellCombat().checkKillUser(p, user);
        }

        void distributeExperience(int user, std::uint32_t value, int target, std::uint32_t monster, std::uint32_t room,
                                  std::uint32_t map) override
        {
            room_.spellCombat().distributeExperience(user, value, target, monster, room, map);
        }

        void calculateSecondaryStats(int user, std::uint8_t mode) override
        {
            room_.calculateSecondaryStats(user, mode);
        }

        void terminatePlayerSpell(int user, PlayerRecord &p, const SpellRecord &s, std::int16_t value,
                                  bool expired) override
        {
            room_.terminatePlayerSpell(user, p, s, value, expired);
        }

        std::uint32_t generateMonster(std::uint32_t room, std::uint32_t map, std::int32_t owner, std::int32_t number,
                                      std::int32_t minimum, std::int32_t maximum, std::int32_t source,
                                      std::int32_t flag, bool fromSpell) override
        {
            return room_.generateMonster(room, map, owner, number, minimum, maximum, source, flag, fromSpell);
        }

        MonsterRecord *getMonsterForUpdate(std::uint32_t n) override
        {
            return room_.spellCombat().getMonsterForUpdate(n);
        }

        void removeArmour(int user, const char *name, bool force) override
        {
            room_.removeArmour(user, name, force);
        }

        void removeItemFromRoom(std::uint32_t room, std::uint32_t map, std::uint32_t number) override
        {
            room_.destroyRoomItem(room, map, number);
        }

        void performTextBlockAsSpecialCommand(int user, std::int32_t block) override
        {
            room_.performTextBlockAsSpecialCommand(user, block);
        }

        std::int32_t deathHealthThreshold() const override
        {
            return room_.deathHealthThreshold();
        }

        bool destinationMapAvailable(std::uint32_t map) override
        {
            return room_.addonAvailable(map);
        }

        void stopFollowing(int user, int follower) override
        {
            room_.stopFollowing(user, follower);
        }

        void setPlayerRoom(int user, std::uint32_t room, std::uint32_t map, bool skip) override
        {
            room_.setPlayerRoom(user, room, map, skip);
        }

        int monsterCastArea(MonsterRecord &caster, const KnownMonsterRecord &known, int profile, std::uint16_t spell,
                            std::int32_t level) override
        {
            RoomMonsterAreaBindings area(room_, world_);
            return monster_cast_area(&caster, &known, profile, spell, level, area);
        }

    private:
        RoomCommandAdapter &room_;
        WorldRuntime &world_;
};

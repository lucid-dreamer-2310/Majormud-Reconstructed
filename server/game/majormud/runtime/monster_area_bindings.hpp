// Included after RoomCommandAdapter and its shared spell bindings. Native area
// casting owns target selection, effects and call order; these are host services.
class RoomMonsterAreaBindings final : public MonsterAreaCastRuntime,
                                      public MonsterRoomDurationRuntime,
                                      public MonsterSpellDisplayRuntime
{
    public:
        RoomMonsterAreaBindings(RoomCommandAdapter &room, WorldRuntime &world)
            : room_(room), world_(world), targets_(room, world)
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

        const SpellRecord *get_spell_data(std::uint32_t number) override
        {
            return world_.content.get_spell_data(number);
        }

        RoomRecord *get_room_data(std::uint32_t room, std::uint32_t map) override
        {
            return world_.get_room_data(room, map);
        }

        std::int32_t genrdn(std::int32_t first, std::int32_t last) override
        {
            return room_.genrdn(first, last);
        }

        std::int32_t get_user_ability_value(std::uint32_t id, int user, const PlayerRecord *player,
                                            std::uint32_t fallback, std::int32_t *flags) override
        {
            return room_.get_user_ability_value(id, user, player, fallback, flags);
        }

        bool userHasAbility(std::uint32_t id, int user, const PlayerRecord *player) override
        {
            return room_.userHasAbility(id, user, player);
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

        void monsterDisplaySpellSuccess(int user, const SpellRecord &spell, const MonsterRecord &caster,
                                        const char *target, std::int32_t value) override
        {
            monster_display_spell_success(user, spell, caster, target, value, world_.content, world_.messages, *this);
        }

        int countValidMonsterTargets(const SpellRecord &spell, const MonsterRecord &caster, int &playerCount,
                                     int &monsterCount) override
        {
            return monster_count_valid_targets(&spell, &caster, &playerCount, &monsterCount, targets_.targets());
        }

        bool addMonsterDurationSpellToRoom(const SpellRecord &spell, std::int32_t value,
                                           const MonsterRecord &caster) override
        {
            return monster_add_duration_spell_to_room(&spell, value, &caster,
                                                      static_cast<MonsterRoomDurationRuntime &>(*this));
        }

        std::uint32_t checkKillUser(PlayerRecord &player, int user) override
        {
            return room_.spellCombat().checkKillUser(player, user);
        }

        void distributeExperience(int user, std::uint32_t value, int target, std::uint32_t monster, std::uint32_t room,
                                  std::uint32_t map) override
        {
            room_.spellCombat().distributeExperience(user, value, target, monster, room, map);
        }

        void knockPlayerDown(PlayerRecord &player) override
        {
            room_.knockPlayerDown(player);
        }

        void calculateSecondaryStats(int user, std::uint8_t mode) override
        {
            room_.calculateSecondaryStats(user, mode);
        }

        void terminatePlayerSpell(int user, PlayerRecord &player, const SpellRecord &spell, std::int16_t value,
                                  bool expired) override
        {
            room_.terminatePlayerSpell(user, player, spell, value, expired);
        }

        std::uint32_t generateMonster(std::uint32_t room, std::uint32_t map, std::int32_t owner, std::int32_t number,
                                      std::int32_t minimum, std::int32_t maximum, std::int32_t source,
                                      std::int32_t flag, bool fromSpell) override
        {
            return room_.generateMonster(room, map, owner, number, minimum, maximum, source, flag, fromSpell);
        }

        void removeItemFromRoom(std::uint32_t room, std::uint32_t map, std::uint32_t number) override
        {
            room_.destroyRoomItem(room, map, number);
        }

        void updateSelectedRoomUserStats() override
        {
            monster_update_room_users_stats(targets_.targets(), targets_);
        }

    private:
        RoomCommandAdapter &room_;
        WorldRuntime &world_;
        RoomNoTargetBindings targets_;
};

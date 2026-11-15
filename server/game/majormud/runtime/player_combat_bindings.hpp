// Included after the shared spell/item bindings in room_command_runtime.cpp.
// Native attack_user_user owns engagement, swings, procs and queue decisions.
class RoomPlayerCombatBindings final : public PlayerCombatResolutionRuntime
{
    public:
        RoomPlayerCombatBindings(RoomCommandAdapter &room, WorldRuntime &world)
            : room_(room), world_(world), spells_(room, world), items_(room, world)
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

        RoomRecord *get_room_data(std::uint32_t room, std::uint32_t map) override
        {
            return room_.get_room_data(room, map);
        }

        const SpellRecord *get_spell_data(std::uint32_t n) override
        {
            return world_.content.get_spell_data(n);
        }

        const RaceRecord *get_race_data(std::uint32_t n) override
        {
            return world_.content.get_race_data(n);
        }

        const ClassRecord *get_class_data(std::uint32_t n) override
        {
            return world_.content.get_class_data(n);
        }

        const ItemRecord *get_item_data(std::uint32_t n) override
        {
            return world_.content.get_item_data(n);
        }

        MessageRecord *getMessageData(std::uint32_t n) override
        {
            return world_.messages.get_message_data(n);
        }

        std::int32_t get_user_ability_value(std::uint32_t id, int user, const PlayerRecord *p, std::uint32_t secondary,
                                            std::int32_t *value) override
        {
            return room_.get_user_ability_value(id, user, p, secondary, value);
        }

        std::int32_t genrdn(std::int32_t low, std::int32_t high) override
        {
            return room_.genrdn(low, high);
        }

        std::int32_t combatRatingPenalty() const override
        {
            return nativeCombatRatingPenalty;
        }

        void shocst(std::string_view title, std::string_view message) override
        {
            room_.shocst(title, message);
        }

        void internalError(std::string_view message, int user) override
        {
            spells_.internalError(message, user);
        }

        std::uint8_t diagnosticMode(int user) const override
        {
            return room_.diagnosticMode(user);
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

        void tell_room(std::uint32_t map, std::uint32_t room, int a, int b, int c, std::uint8_t d, std::uint8_t e,
                       std::uint8_t f) override
        {
            room_.tell_room(map, room, a, b, c, d, e, f);
        }

        void prfPrompt(int user) override
        {
            room_.prfPrompt(user);
        }

        void displayAutocombatBroken(int user, bool announce) override
        {
            room_.displayAutocombatBroken(user, announce);
        }

        void stopUsersExit(int user) override
        {
            spells_.stopUsersExit(user);
        }

        bool checkConfusion(int user, PlayerRecord &player) override
        {
            return spells_.checkConfusion(user, player);
        }

        std::uint8_t addEvilPoints(int user, int target, std::int32_t points, std::uint8_t timer,
                                   std::uint8_t mode) override
        {
            // Preserve the byte-valued native result; the spell adapter exposes bool.
            RoomNoTargetBindings evil(room_, world_);
            return add_evil_points(user, target, points, timer, mode, world_.evil, evil);
        }

        std::uint32_t checkKillUser(PlayerRecord &player, int user) override
        {
            return room_.spellCombat().checkKillUser(player, user);
        }

        std::uint8_t usePlayerTarget(const ItemRecord &item, int user, int target, std::int32_t context) override
        {
            return use_player_target(&item, user, target, context, items_);
        }

        void distributeExperience(int user, std::uint32_t amount, int target, std::uint32_t monster, std::uint32_t room,
                                  std::uint32_t map) override
        {
            room_.spellCombat().distributeExperience(user, amount, target, monster, room, map);
        }

        void sendInjectedAttackNotice(int user, std::string_view attacker) override
        {
            // Original attack_user_user: preserve btuclo, CRSTG, prf/prompt, btuxmt,
            // clrprf and btucli order. Status 3 is not an input character.
            room_.clearTerminalOutput(user);
            room_.injectTerminalStatus(user, 3);
            room_.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]\x1b[[\x1b[0;33m| \b \b \b \b]");
            room_.append(attacker);
            room_.append(" moves to attack you!\r");
            room_.prfPrompt(user);
            room_.transmitCurrentOutputBuffer(user);
            room_.clrprf();
            room_.clearTerminalInput(user);
        }

    private:
        RoomCommandAdapter &room_;
        WorldRuntime &world_;
        RoomTargetSpellBindings spells_;
        RoomItemUseBindings items_;
};

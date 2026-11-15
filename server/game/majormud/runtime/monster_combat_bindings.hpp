// Included after MonsterCombatAdapter. Composition shares its death, fighter,
// output and record services without adding ambiguous fighter-base inheritance.
class MonsterUserCombatBindings final : public MonsterUserCombatResolutionRuntime,
                                        public TextVariableRuntime,
                                        public ExitInterruptionOutput,
                                        public ActionMessageOutput
{
    public:
        MonsterUserCombatBindings(MonsterCombatAdapter &common, WorldRuntime &world, RandomSource &random,
                                  PlayerCommandHost &host, std::string &output)
            : common_(common), world_(world), random_(random), host_(host), output_(output)
        {
        }

        int currentUser() const override
        {
            return common_.currentUser();
        }

        int terminalCount() const override
        {
            return common_.terminalCount();
        }

        HostUserView usroff(int user) override
        {
            return common_.usroff(user);
        }

        std::int32_t gameModule() const override
        {
            return common_.gameModule();
        }

        std::uint8_t runtimeState(int user) const override
        {
            return common_.runtimeState(user);
        }

        PlayerRecord *get_player(int user) override
        {
            return common_.get_player(user);
        }

        RoomRecord *get_room_data(std::uint32_t room, std::uint32_t map) override
        {
            return common_.get_room_data(room, map);
        }

        const MonsterRecord *get_monster_data(std::uint32_t n) override
        {
            return common_.get_monster_data(n);
        }

        const KnownMonsterRecord *get_known_monster_data(std::uint32_t n) override
        {
            return common_.get_known_monster_data(n);
        }

        MonsterRecord *getMonsterForUpdate(std::uint32_t n) override
        {
            return common_.getMonsterForUpdate(n);
        }

        const SpellRecord *get_spell_data(std::uint32_t n) override
        {
            return common_.get_spell_data(n);
        }

        const ItemRecord *get_item_data(std::uint32_t n) override
        {
            return common_.get_item_data(n);
        }

        const RaceRecord *get_race_data(std::uint32_t n) override
        {
            return common_.get_race_data(n);
        }

        const ClassRecord *get_class_data(std::uint32_t n) override
        {
            return common_.get_class_data(n);
        }

        MessageRecord *getMessageData(std::uint32_t n) override
        {
            return common_.getMessageData(n);
        }

        std::int32_t genrdn(std::int32_t low, std::int32_t high) override
        {
            return common_.genrdn(low, high);
        }

        std::int32_t get_user_ability_value(std::uint32_t id, int user, const PlayerRecord *p, std::uint32_t fallback,
                                            std::int32_t *flags) override
        {
            return common_.get_user_ability_value(id, user, p, fallback, flags);
        }

        std::int32_t combatRatingPenalty() const override
        {
            return common_.combatRatingPenalty();
        }

        void shocst(std::string_view title, std::string_view message) override
        {
            common_.shocst(title, message);
        }

        void internalError(std::string_view message, int user) override
        {
            common_.internalError(message, user);
        }

        std::uint8_t diagnosticMode(int user) const override
        {
            return common_.diagnosticMode(user);
        }

        std::int16_t sameto(const char *a, const char *b) override
        {
            return common_.sameto(a, b);
        }

        std::int16_t sameas(const char *a, const char *b) override
        {
            return common_.sameas(a, b);
        }

        const char *skpwrd(const char *s) override
        {
            return common_.skpwrd(s);
        }

        const char *skpwht(const char *s) override
        {
            return common_.skpwht(s);
        }

        void append(std::string_view text) override
        {
            common_.append(text);
        }

        void tell_user(int user) override
        {
            common_.tell_user(user);
        }

        void clrprf() override
        {
            common_.clrprf();
        }

        void prfPrompt(int user) override
        {
            common_.prfPrompt(user);
        }

        void prf_prompt(int user) override
        {
            prfPrompt(user);
        }

        void tell_room(std::uint32_t map, std::uint32_t room, int a, int b, int c, std::uint8_t d, std::uint8_t e,
                       std::uint8_t f) override
        {
            common_.tell_room(map, room, a, b, c, d, e, f);
        }

        void appendNameFormat(std::string_view pattern, const char *name) override
        {
            common_.appendItemFormat(pattern, name);
        }

        int findTextVariable(std::string_view name) override
        {
            return findHostTextVariable(world_, host_, name);
        }

        std::uint32_t callTextVariable(int index) override
        {
            return invokeHostTextVariable(host_, index);
        }

        void stopUsersExit(int user) override
        {
            stop_users_exit(user, *this, *this, *this);
        }

        bool checkMonsterConfusion(MonsterRecord &monster) override
        {
            return check_monster_confusion(&monster, *this, *this, *this, world_.messages, *this, *this);
        }

        int castMonsterAttack(MonsterRecord &monster, const KnownMonsterRecord &known, int profile, int user,
                              PlayerRecord &target, std::uint16_t spell) override
        {
            return castSharedMonsterUserSpell(world_, &monster, &known, profile, user, &target, spell, random_, host_,
                                              output_);
        }

        void selectRandomMonsterSpell(const KnownMonsterRecord &known, MonsterRecord &monster, int user,
                                      PlayerRecord &target) override
        {
            selectWorldMonsterSpell(world_, known, monster, user, target, random_, host_, output_);
        }

        std::uint32_t checkKillUser(PlayerRecord &p, int user) override
        {
            return common_.checkKillUser(p, user);
        }

        void distributeExperience(int user, std::uint32_t amount, int target, std::uint32_t monster, std::uint32_t room,
                                  std::uint32_t map) override
        {
            common_.distributeExperience(user, amount, target, monster, room, map);
        }

    private:
        MonsterCombatAdapter &common_;
        WorldRuntime &world_;
        RandomSource &random_;
        PlayerCommandHost &host_;
        std::string &output_;
};

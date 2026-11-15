// Included after RoomCommandAdapter, inside its implementation namespace.
// Composition retains the different native signatures for spell/room helpers.
class RoomNoTargetBindings final : public NoTargetCastRuntime,
                                   public DurationSpellRuntime,
                                   public EvilWarningRuntime,
                                   public StatRefreshRuntime,
                                   public SpellComponentRuntime,
                                   public ConfusionRuntime,
                                   public SillySpellRuntime,
                                   public LongTextOutput,
                                   public EvilPointRuntime
{
    public:
        RoomNoTargetBindings(RoomCommandAdapter &room, WorldRuntime &world) : room_(room), world_(world)
        {
        }

        ~RoomNoTargetBindings() override
        {
            for (const auto &entry : copies_)
            {
                auto *spell = entry.first;
                world_.freeSpellCopy(spell);
            }
        }

        TargetValidationRuntime &targets()
        {
            return static_cast<DurationSpellRuntime &>(*this);
        }

        UserAbilities &abilities()
        {
            return static_cast<CastSpellApplicationRuntime &>(*this);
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

        void tell_room(std::uint32_t map, std::uint32_t room, int a, int b, int c, std::uint8_t d, std::uint8_t e,
                       std::uint8_t f) override
        {
            room_.tell_room(map, room, a, b, c, d, e, f);
        }

        void tellRoom(std::uint32_t map, std::uint32_t room, int a, int b, int c, std::uint8_t d, std::uint8_t e,
                      std::uint8_t f) override
        {
            tell_room(map, room, a, b, c, d, e, f);
        }

        void prfPrompt(int user) override
        {
            room_.prfPrompt(user);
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

        bool userInGame(int user) override
        {
            return is_active_game_user(user, targets());
        }

        std::uint8_t diagnosticMode(int user) const override
        {
            return room_.diagnosticMode(user);
        }

        bool debugSpellApplications(int) const override
        {
            return false;
        }

        const char *abilityName(std::uint16_t ability) const override
        {
            return originalAbilityName(ability);
        }

        PlayerRecord *get_player(int user) override
        {
            return room_.get_player(user);
        }

        PlayerRecord *getPlayer(int user) override
        {
            return get_player(user);
        }

        RoomRecord *get_room_data(std::uint32_t room, std::uint32_t map) override
        {
            return world_.get_room_data(room, map);
        }

        RoomRecord *getRoomData(std::uint32_t room, std::uint32_t map) override
        {
            return get_room_data(room, map);
        }

        const MonsterRecord *get_monster_data(std::uint32_t n) override
        {
            return room_.spellCombat().get_monster_data(n);
        }

        MonsterRecord *get_monster_data_for_update(std::uint32_t n) override
        {
            return room_.spellCombat().getMonsterForUpdate(n);
        }

        MonsterRecord *getMonsterData(std::uint32_t n) override
        {
            return get_monster_data_for_update(n);
        }

        const KnownMonsterRecord *get_known_monster_data(std::uint32_t n) override
        {
            return world_.content.get_known_monster_data(n);
        }

        const KnownMonsterRecord *getKnownMonsterData(std::uint32_t n) override
        {
            return get_known_monster_data(n);
        }

        const ItemRecord *get_item_data(std::uint32_t n) override
        {
            return world_.content.get_item_data(n);
        }

        const ItemRecord *getItemData(std::uint32_t n) override
        {
            return get_item_data(n);
        }

        const SpellRecord *get_spell_data(std::uint32_t n) override
        {
            return world_.content.get_spell_data(n);
        }

        const SpellRecord *getSpellData(std::uint32_t n) override
        {
            return get_spell_data(n);
        }

        const RaceRecord *get_race_data(std::uint32_t n) override
        {
            return world_.content.get_race_data(n);
        }

        const ClassRecord *get_class_data(std::uint32_t n) override
        {
            return world_.content.get_class_data(n);
        }

        const ClassRecord *getClassData(std::uint32_t n) override
        {
            return get_class_data(n);
        }

        std::int16_t sameas(const char *a, const char *b) override
        {
            return room_.sameas(a, b);
        }

        std::int16_t sameto(const char *a, const char *b) override
        {
            return room_.sameto(a, b);
        }

        const char *skpwrd(const char *text) override
        {
            return room_.skpwrd(text);
        }

        const char *skpwht(const char *text) override
        {
            return room_.skpwht(text);
        }

        void copyString(char *target, const char *source) override
        {
            std::strcpy(target, source);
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

        std::int32_t getUserAbilityValue(std::uint32_t id, int user, const PlayerRecord *p, std::int32_t fallback,
                                         std::int32_t *flags) override
        {
            return get_user_ability_value(id, user, p, static_cast<std::uint32_t>(fallback), flags);
        }

        bool userHasAbility(std::uint32_t id, int user, const PlayerRecord *p) override
        {
            return room_.userHasAbility(id, user, p);
        }

        bool monsterHasAbility(std::uint32_t id, std::uint32_t n, const MonsterRecord *p,
                               const KnownMonsterRecord *known) override
        {
            if (!p)
            {
                throw NativeDependencyError("Native monster ability presence dereferences a null supplied monster");
            }
            return monster_has_ability(id, n, *p, known, targets(), world_.content, world_.content);
        }

        std::int32_t getMonsterAbilityValue(std::uint32_t id, std::uint32_t n, const MonsterRecord *p,
                                            const KnownMonsterRecord *known) override
        {
            return get_monster_ability_value(id, n, p, known, targets(), world_.content, world_.content);
        }

        std::int32_t getItemAbilityValue(std::uint32_t id, std::uint32_t n, const ItemRecord *p) override
        {
            return get_item_ability_value(id, n, p, world_.content);
        }

        bool itemHasAbility(std::uint32_t id, std::uint32_t n, const ItemRecord *p) override
        {
            return item_has_ability(id, n, p, world_.content);
        }

        bool spellHasAbility(std::uint32_t id, std::uint32_t n, const SpellRecord *p) override
        {
            return spell_has_ability(id, n, p, world_.content);
        }

        bool checkConfusion(int user, PlayerRecord *p) override
        {
            RecordDynamicPlayerStats dynamic(world_.content, world_.content, world_.content, world_.content);
            return check_confusion(user, p, dynamic, abilities(), world_.messages, targets(), *this,
                                   static_cast<NoTargetCastRuntime &>(*this));
        }

        void setEcho(int user, bool enabled) override
        {
            room_.setEcho(user, enabled);
        }

        void appendNameFormat(std::string_view f, const char *n) override
        {
            room_.appendNameFormat(f, n);
        }

        void clearSpellToldFlags() override
        {
            world_.roomSpells.told = {};
        }

        bool displayProtectedReason(const PlayerRecord *p) override
        {
            return display_protected_reason(p, world_, *this);
        }

        void displayLongText(std::uint32_t block, const char *suffix) override
        {
            room_.displayLongText(block, suffix);
        }

        void displayAutocombatBroken(int user, bool announce) override
        {
            room_.displayAutocombatBroken(user, announce);
        }

        void engageAutocombat(int user, int target, std::uint32_t monster, std::uint8_t mode,
                              std::uint32_t spell) override
        {
            engage_autocombat(user, target, static_cast<std::int32_t>(monster), mode, spell, room_.sharedCastCombat());
        }

        bool shouldGiveEvil(int user, int other) override
        {
            return should_give_evil(user, other, world_.evil.entries) != 0;
        }

        std::int32_t maximumHostileLevelDifference() const override
        {
            return room_.maximumHostileLevelDifference();
        }

        const EvilEntry *evilEntries() const override
        {
            return world_.evil.entries;
        }

        bool allowTypeFiveRoomTargeting() const override
        {
            return world_.deathSettings.arenaRescueEnabled;
        }

        bool privilegedUser(int user) const override
        {
            return room_.privilegedUser(user);
        }

        bool addEvilPoints(int user, int other, std::int32_t points, std::int32_t reason, bool mode) override
        {
            return add_evil_points(user, other, points, static_cast<std::uint8_t>(reason), mode ? 1 : 0, world_.evil,
                                   *this) != 0;
        }

        EvilEntry *allocateZeroed() override
        {
            return room_.allocateZeroed();
        }

        void release(EvilEntry *entry) override
        {
            room_.release(entry);
        }

        void updateAllowedWornItems(PlayerRecord &player, int user) override
        {
            room_.updateAllowedWornItems(player, user);
        }

        int countValidTargets(const SpellRecord *spell, PlayerRecord *caster, int *players, int *monsters, int user,
                              std::uint8_t *flags) override
        {
            return count_valid_targets(spell, *caster, players, monsters, user, flags, targets());
        }

        bool isValidTarget(const SpellRecord *spell, const PlayerRecord *caster, const PlayerRecord *target, int user,
                           int other, std::uint8_t *relationship) override
        {
            bool evil = false;
            const bool result = is_valid_target(spell, caster, target, user, other, &evil, targets());
            if (relationship)
            {
                *relationship = evil ? 1 : 0;
            }
            return result;
        }

        bool isValidTarget(const SpellRecord *spell, const PlayerRecord &caster, const PlayerRecord &target, int user,
                           int other, std::uint8_t &relationship) override
        {
            return isValidTarget(spell, &caster, &target, user, other, &relationship);
        }

        bool isValidMonsterTarget(const SpellRecord *spell, const PlayerRecord *caster, std::uint32_t monster,
                                  std::uint8_t *relationship, std::int32_t) override
        {
            bool owned = false;
            const bool result = is_valid_monster_target(spell, caster, monster, &owned, targets());
            if (relationship)
            {
                *relationship = owned ? 1 : 0;
            }
            return result;
        }

        bool addEvilWarningsToRoom(const SpellRecord *spell, int user, bool announce) override
        {
            return add_evil_warnings_to_room(spell, user, announce, *this);
        }

        bool itemOwnerLoggingEnabled() const override
        {
            return room_.itemOwnerLoggingEnabled();
        }

        void logItemOwner(std::string_view text) override
        {
            room_.logItemOwner(text);
        }

        void appendItemFormat(std::string_view f, const char *name) override
        {
            room_.appendItemFormat(f, name);
        }

        void appendPlayerItemFormat(std::string_view f, const char *p, const char *i) override
        {
            room_.appendPlayerItemFormat(f, p, i);
        }

        bool consumeSpellMaterialComponent(PlayerRecord *p, int user, const SpellRecord *spell,
                                           std::int32_t item) override
        {
            return consume_spell_material_component(*p, user, *spell, static_cast<std::uint32_t>(item), world_.content,
                                                    world_.messages, world_, *this);
        }

        std::int32_t getSpellRandomModifier(const SpellRecord *spell, const PlayerRecord *p) override
        {
            return get_spell_random_modifier(*spell, p, abilities());
        }

        std::int32_t applyCastingCostModifier(std::int32_t value, const PlayerRecord *p) override
        {
            return apply_casting_cost_modifier(value, p, abilities());
        }

        bool failureMessageAlreadyTold() const override
        {
            return room_.failureMessageAlreadyTold();
        }

        void displaySpellSuccess(int user, int target, const SpellRecord &spell, const PlayerRecord *p,
                                 const char *name, std::int32_t value) override
        {
            room_.displaySpellSuccess(user, target, spell, p, name, value);
        }

        void displaySpellSuccess(int user, int target, const SpellRecord *spell, const PlayerRecord *p,
                                 const char *name, std::int32_t value) override
        {
            displaySpellSuccess(user, target, *spell, p, name, value);
        }

        int addCastSpellToUser(int user, std::uint32_t n, std::int32_t rounds, std::int32_t value,
                               const SpellRecord *spell, int caster, const PlayerRecord *p, bool replace) override
        {
            return add_cast_spell_to_user(user, n, rounds, value, spell, caster, p, replace, targets(), *this);
        }

        void addDurationSpellToRoom(const SpellRecord *spell, std::int32_t value, int user) override
        {
            add_duration_spell_to_room(spell, value, user, *this);
        }

        void terminatePlayerSpell(int user, PlayerRecord *p, const SpellRecord *spell, std::int32_t value,
                                  bool expired) override
        {
            room_.terminatePlayerSpell(user, *p, *spell, static_cast<std::int16_t>(value), expired);
        }

        void terminateFirstDurationSixSpell(int user, PlayerRecord *p) override
        {
            terminate_first_duration_six_spell(user, p, world_.content, room_);
        }

        void calculateSecondaryStats(int user, std::uint8_t mode) override
        {
            room_.calculateSecondaryStats(user, mode);
        }

        void updateRoomUsersStats(const SpellRecord *spell, int user) override
        {
            update_room_users_stats(spell, user, targets(), *this);
        }

        void internalError(std::string_view message, int user) override
        {
            room_.reportInternalError(message, user);
        }

        void sillySpell(int user, const SpellRecord *spell, int mode) override
        {
            silly_spell(user, spell, static_cast<std::uint8_t>(mode), *this);
        }

        bool checkKillUser(PlayerRecord *p, int user) override
        {
            return room_.spellCombat().checkKillUser(*p, user) != 0;
        }

        bool checkKillMonster(MonsterRecord *p, int user) override
        {
            return room_.spellCombat().checkKillMonster(*p, user);
        }

        void knockPlayerDown(int user, PlayerRecord *p) override
        {
            knock_player_down(user, p, targets(), static_cast<RemoveArmourRuntime &>(room_));
        }

        void distributeExperience(int user, std::uint32_t amount, int target, std::uint32_t monster, std::uint32_t room,
                                  std::uint32_t map) override
        {
            room_.spellCombat().distributeExperience(user, amount, target, monster, room, map);
        }

        void killAutocombatAgainstMonster(std::uint32_t n) override
        {
            room_.spellCombat().killAutocombatAgainstMonster(n);
        }

        std::uint32_t generateMonster(std::uint32_t room, std::uint32_t map, std::int32_t group, std::uint32_t n,
                                      std::uint32_t min, std::uint32_t max, int source, std::uint8_t flag,
                                      bool bypass) override
        {
            return room_.generateMonster(room, map, group, static_cast<std::int32_t>(n), static_cast<std::int32_t>(min),
                                         static_cast<std::int32_t>(max), source, flag, bypass);
        }

        void removeArmour(int user, const char *name, bool force) override
        {
            room_.removeArmour(user, name, force);
        }

        void removeRoomItem(std::uint32_t room, std::uint32_t map, std::uint32_t item) override
        {
            room_.destroyRoomItem(room, map, item);
        }

        void performTextBlockAsSpecialCommand(int user, std::int32_t block) override
        {
            room_.performTextBlockAsSpecialCommand(user, block);
        }

        bool spellBashExits(int user, RoomRecord *room, std::int32_t chance) override
        {
            return bash_exits_with_spell(
                       user, room, chance, world_, world_.exits, static_cast<ExitActionRuntime &>(room_),
                       static_cast<SpellComponentRuntime &>(*this), static_cast<NoTargetCastRuntime &>(*this)) != 0;
        }

        bool addonEnabled(std::uint32_t map) override
        {
            return room_.addonAvailable(map);
        }

        void stopFollowing(int user, int follower) override
        {
            room_.stopFollowing(user, follower);
        }

        void setPlayerRoom(int user, std::uint32_t room, std::uint32_t map, std::uint8_t skip) override
        {
            set_player_room(user, room, map, skip, room_.display(), world_, room_.moveSettings().roomChange,
                            room_.moving());
        }

        SpellRecord *allocateSpell(std::uint32_t n) override
        {
            auto *spell = world_.allocateSpellCopy(n);
            if (!spell)
            {
                return nullptr;
            }
            try
            {
                copies_.emplace(spell, true);
            }
            catch (...)
            {
                world_.freeSpellCopy(spell);
                throw;
            }
            return spell;
        }

        void freeSpell(SpellRecord *&spell) override
        {
            copies_.erase(spell);
            world_.freeSpellCopy(spell);
        }

        std::int16_t readKnownMonsterResistance(const KnownMonsterRecord *known) override
        {
            if (!known)
            {
                throw NativeDependencyError("Native casting dereferences a null monster template at 00442780");
            }
            return known->magicResistanceAt70;
        }

        NoTargetCastFrameResidue nestedCastFrameResidue() override
        {
            return {};
        }

    private:
        RoomCommandAdapter &room_;
        WorldRuntime &world_;
        std::unordered_map<SpellRecord *, bool> copies_;
};

std::uint8_t RoomCommandAdapter::castNoTarget(const SpellRecord *spell, int user, std::uint8_t mode,
                                              NoTargetCastFrameResidue frame)
{
    RoomNoTargetBindings bindings(*this, world_);
    NoTargetCastSettings settings{world_.settings.combatRoomPolicy, world_.deathSettings.arenaRescueEnabled};

    struct Synchronize
    {
            RoomCommandAdapter &room;

            ~Synchronize()
            {
                room.synchronizeCombatFlags();
            }
    } synchronize{*this};

    try
    {
        return cast_no_target(spell, user, mode, frame, sharedCastCombat(), world_.noTargetSpells, settings, bindings);
    }
    catch (const NoTargetCastFrameUnavailable &error)
    {
        // Preserve all earlier output/mutations. Missing native stack bytes
        // are reported only when the original branch first reads that slot.
        throw NativeDependencyError(error.what());
    }
}

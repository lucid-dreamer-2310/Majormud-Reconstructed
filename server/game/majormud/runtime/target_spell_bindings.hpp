// Included after RoomNoTargetBindings inside room_command_runtime.cpp.
// Compose the existing room services while keeping each target engine's
// original resource, targeting, output and effect order in server/native.
class RoomTargetSpellBindings final : public PlayerTargetCastRuntime,
                                      public PlayerMonsterCastRuntime,
                                      public ItemTargetCastRuntime,
                                      public TextVariableRuntime,
                                      public ExitInterruptionOutput
{
    public:
        RoomTargetSpellBindings(RoomCommandAdapter &room, WorldRuntime &world)
            : room_(room), world_(world), common_(room, world)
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

        void prf_prompt(int user) override
        {
            prfPrompt(user);
        }

        void tell_room(std::uint32_t map, std::uint32_t room, int a, int b, int c, std::uint8_t d, std::uint8_t e,
                       std::uint8_t f) override
        {
            room_.tell_room(map, room, a, b, c, d, e, f);
        }

        PlayerRecord *get_player(int user) override
        {
            return room_.get_player(user);
        }

        RoomRecord *get_room_data(std::uint32_t room, std::uint32_t map) override
        {
            return room_.get_room_data(room, map);
        }

        const ClassRecord *get_class_data(std::uint32_t n) override
        {
            return world_.content.get_class_data(n);
        }

        const RaceRecord *get_race_data(std::uint32_t n) override
        {
            return world_.content.get_race_data(n);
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

        MonsterRecord *mutableMonsterData(std::uint32_t n) override
        {
            return room_.spellCombat().getMonsterForUpdate(n);
        }

        MonsterRecord *getMonsterForUpdate(std::uint32_t n) override
        {
            return mutableMonsterData(n);
        }

        ItemRecord *getItemForUpdate(std::uint32_t n) override
        {
            return room_.getItemForUpdate(n);
        }

        std::int32_t genrdn(std::int32_t low, std::int32_t high) override
        {
            return room_.genrdn(low, high);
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

        std::int32_t get_user_ability_value(std::uint32_t id, int user, const PlayerRecord *p, std::uint32_t secondary,
                                            std::int32_t *value) override
        {
            return room_.get_user_ability_value(id, user, p, secondary, value);
        }

        std::uint8_t diagnosticMode(int user) const override
        {
            return room_.diagnosticMode(user);
        }

        bool spellDiagnostics(int user) const override
        {
            return diagnosticMode(user) == 1;
        }

        bool removeItemFromRoomSlots(std::uint32_t roomNumber, std::uint32_t mapNumber,
                                     std::uint32_t itemNumber) override
        {
            ItemTargetCastRuntime &self = *this;
            return remove_item_from_room_slots(roomNumber, mapNumber, itemNumber, self, world_, self);
        }

        std::string_view abilityName(std::uint16_t ability) const override
        {
            if (ability >= originalAbilityNames.size())
            {
                throw NativeDependencyError("Original diagnostic ability-name pointer is invalid");
            }
            return originalAbilityNames[ability];
        }

        bool checkConfusion(int user, PlayerRecord &p) override
        {
            return common_.checkConfusion(user, &p);
        }

        void displayAutocombatBroken(int user, bool announce) override
        {
            room_.displayAutocombatBroken(user, announce);
        }

        bool autocombatBreakDisplayEnabled() const override
        {
            return room_.combatState().processing;
        }

        SpellToldFlags &spellToldFlags() override
        {
            return world_.roomSpells.told;
        }

        bool failureMessageAlreadyTold() const override
        {
            return room_.failureMessageAlreadyTold();
        }

        bool displayProtectedReason(const PlayerRecord &p) override
        {
            return common_.displayProtectedReason(&p);
        }

        bool hostilePlayerTargetAllowed(const PlayerRecord &caster, const PlayerRecord &target, int user,
                                        int other) override
        {
            return hostile_player_target_allowed(caster, target, user, other,
                                                 world_.settings.maximumHostileLevelDifference, world_.evil.entries);
        }

        bool addEvilPoints(int user, int target, std::int32_t points, std::uint8_t timer, bool option) override
        {
            return common_.addEvilPoints(user, target, points, timer, option);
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

        bool consumeSpellMaterialComponent(PlayerRecord &p, int user, const SpellRecord &s, std::uint32_t item) override
        {
            return consume_spell_material_component(p, user, s, item, world_.content, world_.messages, world_,
                                                    static_cast<PlayerMonsterCastRuntime &>(*this));
        }

        std::uint8_t castNoTarget(const SpellRecord *s, int user, std::uint8_t mode) override
        {
            return room_.castNoTarget(s, user, mode);
        }

        void btuclo(int user) override
        {
            room_.clearTerminalOutput(user);
        }

        void btuinj(int user, int status) override
        {
            room_.injectTerminalStatus(user, status);
        }

        void transmitCurrentOutputBuffer(int user) override
        {
            room_.transmitCurrentOutputBuffer(user);
        }

        void btucli(int user) override
        {
            room_.clearTerminalInput(user);
        }

        bool checkKillUser(PlayerRecord &p, int user) override
        {
            return room_.spellCombat().checkKillUser(p, user) != 0;
        }

        bool checkKillMonster(MonsterRecord &m, int user) override
        {
            return room_.spellCombat().checkKillMonster(m, user);
        }

        void knockPlayerDown(int user, PlayerRecord &p) override
        {
            common_.knockPlayerDown(user, &p);
        }

        void distributeExperience(int user, std::uint32_t value, int target, std::uint32_t monster, std::uint32_t room,
                                  std::uint32_t map) override
        {
            room_.spellCombat().distributeExperience(user, value, target, monster, room, map);
        }

        void killAutocombatAgainstMonster(std::uint32_t n) override
        {
            room_.spellCombat().killAutocombatAgainstMonster(n);
        }

        std::uint32_t generateMonster(std::uint32_t room, std::uint32_t map, std::int32_t owner, std::int32_t number,
                                      std::int32_t minimum, std::int32_t maximum, std::int32_t source,
                                      std::int32_t flag, bool spell) override
        {
            return room_.generateMonster(room, map, owner, number, minimum, maximum, source, flag, spell);
        }

        void terminatePlayerSpell(int user, PlayerRecord &p, const SpellRecord *s, std::int16_t value,
                                  bool expired) override
        {
            // The native callee accepts null after its second cache lookup.
            perform_spell_termination_player_upkeep(user, &p, s, value, expired, room_);
        }

        void terminateFirstDurationSixSpell(int user, PlayerRecord &p) override
        {
            common_.terminateFirstDurationSixSpell(user, &p);
        }

        void sillySpell(int user, const SpellRecord &s, int mode) override
        {
            common_.sillySpell(user, &s, mode);
        }

        void internalError(std::string_view message, int user) override
        {
            common_.internalError(message, user);
        }

        void calculateSecondaryStats(int user, std::uint8_t mode) override
        {
            room_.calculateSecondaryStats(user, mode);
        }

        void removeArmour(int user, const char *name, bool force) override
        {
            room_.removeArmour(user, name, force);
        }

        void unequipApplyItemAbilities(int user, PlayerRecord &p, const ItemRecord &item) override
        {
            unequip_apply_item_abilities(user, &p, &item);
        }

        bool removeInventoryItem(int user, std::uint32_t item, std::int32_t &uses, PlayerRecord *p) override
        {
            return remove_item_from_inventory(user, item, &uses, p, room_.display(), world_.content, world_,
                                              static_cast<ItemChargeRuntime &>(room_));
        }

        void removeRoomItem(std::uint32_t room, std::uint32_t map, std::uint32_t item) override
        {
            room_.destroyRoomItem(room, map, item);
        }

        void performTextBlockAsSpecialCommand(int user, std::int32_t block) override
        {
            room_.performTextBlockAsSpecialCommand(user, block);
        }

        bool destinationMapAvailable(std::uint32_t map) override
        {
            return room_.addonAvailable(map);
        }

        void stopFollowing(int user, int leader) override
        {
            room_.stopFollowing(user, leader);
        }

        void setPlayerRoom(int user, std::uint32_t room, std::uint32_t map, std::uint8_t skip) override
        {
            common_.setPlayerRoom(user, room, map, skip);
        }

        SpellRecord *allocateSpell(std::uint32_t n) override
        {
            return common_.allocateSpell(n);
        }

        SpellRecord *allocateSpell(std::int32_t n) override
        {
            return allocateSpell(static_cast<std::uint32_t>(n));
        }

        void freeSpell(SpellRecord *&s) override
        {
            common_.freeSpell(s);
        }

        char *protectedMonsterNameBuffer() override
        {
            return world_.protectedSpellMonsterName.data();
        }

        void displaySpellSuccess(int user, int target, const SpellRecord &s, const PlayerRecord *p, const char *name,
                                 std::int32_t value) override
        {
            room_.displaySpellSuccess(user, target, s, p, name, value);
        }

        void displayLongText(std::uint32_t block, const char *suffix) override
        {
            room_.displayLongText(block, suffix);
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

    private:
        RoomCommandAdapter &room_;
        WorldRuntime &world_;
        RoomNoTargetBindings common_;
};

std::uint8_t RoomCommandAdapter::castPlayerTarget(const SpellRecord *s, int user, int target, std::uint8_t mode,
                                                  std::uint8_t announce)
{
    RoomTargetSpellBindings bindings(*this, world_);
    const PlayerTargetCastSettings settings{world_.settings.combatRoomPolicy, world_.deathSettings.arenaRescueEnabled,
                                            world_.deathSettings.lethalHealthThreshold};
    return cast_user_target(s, user, target, mode, announce, sharedCastCombat(), world_.noTargetSpells, settings,
                            bindings);
}

bool RoomCommandAdapter::castMonsterTarget(const SpellRecord *s, int user, std::uint32_t target, bool item)
{
    RoomTargetSpellBindings bindings(*this, world_);
    const MonsterTargetCastSettings settings{world_.settings.combatRoomPolicy, world_.deathSettings.arenaRescueEnabled};
    return cast_monster_target(s, user, target, item, sharedCastCombat(), settings, world_.messages, world_, bindings);
}

std::uint32_t RoomCommandAdapter::castItemTarget(const SpellRecord *s, int user, std::uint32_t item, bool fromItem)
{
    RoomTargetSpellBindings bindings(*this, world_);
    return cast_item_target(s, user, item, fromItem, bindings);
}

class SharedCastCommandBindings final : public CastCommandRuntime
{
    public:
        SharedCastCommandBindings(RoomCommandAdapter &room, WorldRuntime &world) : room_(room), copies_(room, world)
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

        int argumentCount() const override
        {
            return room_.argumentCount();
        }

        char *argument(int index) override
        {
            return const_cast<char *>(room_.argument(index));
        }

        void rstrin() override
        {
            room_.rstrin();
        }

        void parsin() override
        {
            room_.parseArguments();
        }

        bool diagnosticMode(int user) const override
        {
            return room_.diagnosticMode(user) != 0;
        }

        bool userHasAbility(std::uint32_t id, const PlayerRecord &p) override
        {
            return room_.userHasAbility(id, -1, &p);
        }

        SpellRecord *allocGetSpellData(std::uint32_t n) override
        {
            return copies_.allocateSpell(n);
        }

        void freeSpellData(SpellRecord *&s) override
        {
            copies_.freeSpell(s);
        }

        bool isInsideAutocombat(int user) override
        {
            return room_.isInsideAutocombat(user);
        }

        void displayAutocombatBroken(int user, bool announce) override
        {
            room_.displayAutocombatBroken(user, announce);
        }

        void killAutocombat(int user, bool clamp) override
        {
            room_.killAutocombat(user, clamp);
        }

        bool restartAutocombat(int user, bool casting) override
        {
            Restart runtime(*this);
            return restart_autocombat(user, casting ? 1 : 0, room_.sharedCastCombat(), room_.display(),
                                      room_.targeting(), room_.targeting(), room_.targeting(), runtime);
        }

        std::uint32_t findActionTarget(std::uint32_t room, std::uint32_t map, char *query, std::uint32_t &type,
                                       std::uint32_t &auxiliary, int &ordinal, std::uint32_t flags) override
        {
            return find_action_target(room, map, query, &type, &auxiliary, &ordinal, flags, room_.spellCommandOptions(),
                                      room_.targeting());
        }

        void castNoTarget(SpellRecord *s, int user, bool item) override
        {
            room_.castNoTarget(s, user, item ? 1 : 0);
        }

        void castUserTarget(SpellRecord *s, int user, int target, bool item, bool announce) override
        {
            room_.castPlayerTarget(s, user, target, item ? 1 : 0, announce ? 1 : 0);
        }

        void castMonsterTarget(SpellRecord *s, int user, std::uint32_t target, bool item) override
        {
            room_.castMonsterTarget(s, user, target, item);
        }

        void castItemTarget(SpellRecord *s, int user, std::uint32_t target, bool item) override
        {
            room_.castItemTarget(s, user, target, item);
        }

    private:
        // The command's diagnostic flag is bool; CombatRuntime exposes the native
        // byte. Composition keeps those different interfaces intact.
        class Restart final : public CombatRuntime
        {
            public:
                explicit Restart(SharedCastCommandBindings &parent) : parent_(parent)
                {
                }

                int currentUser() const override
                {
                    return parent_.currentUser();
                }

                void append(std::string_view text) override
                {
                    parent_.append(text);
                }

                void tell_user(int user) override
                {
                    parent_.tell_user(user);
                }

                void display_autocombat_broken(int user, bool flag) override
                {
                    parent_.displayAutocombatBroken(user, flag);
                }

                bool diagnosticsEnabled() const override
                {
                    return false;
                }

                std::uint8_t diagnosticMode(int) const override
                {
                    return 0;
                }

                void curusr(int) override
                {
                    throw NativeDependencyError("Casting resumption diagnostic context is unbound");
                }

                void clear_statistics() override
                {
                    throw NativeDependencyError("Casting resumption diagnostics are unbound");
                }

                void display_buffer_statistics() override
                {
                    throw NativeDependencyError("Casting resumption diagnostics are unbound");
                }

                SpellRecord *alloc_get_spell_data(std::uint32_t n) override
                {
                    return parent_.allocGetSpellData(n);
                }

                void free_spell_data(SpellRecord *&s) override
                {
                    parent_.freeSpellData(s);
                }

                void attack_user_user(int, int, bool) override
                {
                    throw NativeDependencyError("Spell restart unexpectedly requested melee PvP");
                }

                void attack_user_monster(int, std::uint32_t) override
                {
                    throw NativeDependencyError("Spell restart unexpectedly requested melee combat");
                }

                void cast_user_target(SpellRecord *s, int user, int target, bool mode, bool announce) override
                {
                    parent_.castUserTarget(s, user, target, mode, announce);
                }

                void cast_monster_target(SpellRecord *s, int user, std::uint32_t target, bool mode) override
                {
                    parent_.castMonsterTarget(s, user, target, mode);
                }

                void cast_no_target(SpellRecord *s, int user, bool mode) override
                {
                    parent_.castNoTarget(s, user, mode);
                }

            private:
                SharedCastCommandBindings &parent_;
        };

        RoomCommandAdapter &room_;
        RoomNoTargetBindings copies_;
};

std::uint32_t RoomCommandAdapter::castCommand(PlayerRecord &player, std::uint32_t code, int offset)
{
    SharedCastCommandBindings bindings(*this, world_);
    CastCommandServices services{display(), world_.content, world_.content, targeting(),
                                 options_,  equipment_,     bindings};
    return cmd_cast(&player, code, offset, services);
}

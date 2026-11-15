// Internal adapters, included after WorldAdapter inside world_runtime.cpp.
// Full host callbacks use the shared room caster. The standalone fallback
// below admits only the two captured self-cast spells.
// Command parsing, refusal branches, and no-target item abilities use their
// reconstructed methods; unbound target/effect services remain explicit gaps.
class SelfSpellAdapter final : public NoTargetCastRuntime, public StatRefreshRuntime
{
    public:
        explicit SelfSpellAdapter(WorldAdapter &adapter) : a(adapter)
        {
        }

        [[noreturn]] static void unsupported(const char *operation)
        {
            throw NativeDependencyError(std::string("Spell adapter unavailable: ") + operation);
        }

        int currentUser() const override
        {
            return 0;
        }

        void append(std::string_view s) override
        {
            a.append(s);
        }

        void tell_user(int u) override
        {
            a.tell_user(u);
        }

        void clrprf() override
        {
            a.clrprf();
        }

        std::int32_t genrdn(std::int32_t low, std::int32_t high) override
        {
            return a.genrdn(low, high);
        }

        PlayerRecord *getPlayer(int user) override
        {
            return a.get_player(user);
        }

        const ClassRecord *getClassData(std::uint32_t number) override
        {
            return a.get_class_data(number);
        }

        RoomRecord *getRoomData(std::uint32_t room, std::uint32_t map) override
        {
            return a.get_room_data(room, map);
        }

        MonsterRecord *getMonsterData(std::uint32_t number) override
        {
            return nullptr;
        }

        const KnownMonsterRecord *getKnownMonsterData(std::uint32_t number) override
        {
            return nullptr;
        }

        const ItemRecord *getItemData(std::uint32_t number) override
        {
            return a.get_item_data(number);
        }

        const SpellRecord *getSpellData(std::uint32_t number) override
        {
            return a.get_spell_data(number);
        }

        int terminalCount() const override
        {
            return 1;
        }

        HostUserView usroff(int user) override
        {
            return a.usroff(user);
        }

        std::int32_t gameModule() const override
        {
            return a.gameModule();
        }

        std::uint8_t runtimeState(int user) const override
        {
            return a.runtimeState(user);
        }

        bool isValidTarget(const SpellRecord *spell, const PlayerRecord &source, const PlayerRecord &target,
                           int sourceUser, int targetUser, std::uint8_t &relationship) override
        {
            return isValidTarget(spell, &source, &target, sourceUser, targetUser, &relationship);
        }

        bool userInGame(int user) override
        {
            return user == 0;
        }

        std::uint8_t diagnosticMode(int user) const override
        {
            return 0;
        }

        const char *abilityName(std::uint16_t number) const override
        {
            return originalAbilityName(number);
        }

        bool checkConfusion(int user, PlayerRecord *player) override
        {
            if (player->flagsAt6F4 & 0x80)
            {
                unsupported("confusion");
            }
            return false;
        }

        void clearSpellToldFlags() override
        {
            a.told = {};
        }

        bool userHasAbility(std::uint32_t ability, int user, const PlayerRecord *player) override
        {
            return wccmmud::user_has_ability(ability, user, player, a.get(), a.w.content, a.w.content, a.w.content,
                                             a.w.content);
        }

        std::int32_t getUserAbilityValue(std::uint32_t ability, int user, const PlayerRecord *player,
                                         std::int32_t fallback, std::int32_t *flags) override
        {
            return a.get_user_ability_value(ability, user, player, fallback, flags);
        }

        bool monsterHasAbility(std::uint32_t ability, std::uint32_t number, const MonsterRecord *monster,
                               const KnownMonsterRecord *known) override
        {
            unsupported("monsterHasAbility");
        }

        std::int32_t getMonsterAbilityValue(std::uint32_t ability, std::uint32_t number, const MonsterRecord *monster,
                                            const KnownMonsterRecord *known) override
        {
            unsupported("getMonsterAbilityValue");
        }

        std::int32_t getItemAbilityValue(std::uint32_t ability, std::uint32_t number, const ItemRecord *item) override
        {
            return get_item_ability_value(ability, number, item, a.get());
        }

        bool itemHasAbility(std::uint32_t ability, std::uint32_t number, const ItemRecord *item) override
        {
            return item_has_ability(ability, number, item, a.get());
        }

        bool spellHasAbility(std::uint32_t ability, std::uint32_t number, const SpellRecord *spell) override
        {
            return spell_has_ability(ability, number, spell, a.w.content);
        }

        bool displayProtectedReason(const PlayerRecord *player) override
        {
            unsupported("displayProtectedReason");
        }

        void displayAutocombatBroken(int user, bool announce) override
        {
            a.displayAutocombatBroken(user, announce);
        }

        void engageAutocombat(int user, int targetUser, std::uint32_t targetMonster, std::uint8_t mode,
                              std::uint32_t spell) override
        {
            unsupported("engageAutocombat");
        }

        int countValidTargets(const SpellRecord *spell, PlayerRecord *caster, int *playerCount, int *monsterCount,
                              int user, std::uint8_t *flags) override
        {
            return count_valid_targets(spell, *caster, playerCount, monsterCount, user, flags, a);
        }

        bool isValidTarget(const SpellRecord *spell, const PlayerRecord *caster, const PlayerRecord *target,
                           int casterUser, int targetUser, std::uint8_t *givesEvil) override
        {
            bool evil = false;
            auto result = is_valid_target(spell, caster, target, casterUser, targetUser, &evil, a);
            if (givesEvil)
            {
                *givesEvil = evil;
            }
            return result;
        }

        bool isValidMonsterTarget(const SpellRecord *spell, const PlayerRecord *caster, std::uint32_t monster,
                                  std::uint8_t *ownedByOther, std::int32_t fifthArgument) override
        {
            unsupported("isValidMonsterTarget");
        }

        bool addEvilWarningsToRoom(const SpellRecord *spell, int user, bool announce) override
        {
            unsupported("addEvilWarningsToRoom");
        }

        bool consumeSpellMaterialComponent(PlayerRecord *caster, int user, const SpellRecord *spell,
                                           std::int32_t item) override
        {
            unsupported("consumeSpellMaterialComponent");
        }

        std::int32_t getSpellRandomModifier(const SpellRecord *spell, const PlayerRecord *target) override
        {
            unsupported("getSpellRandomModifier");
        }

        std::int32_t applyCastingCostModifier(std::int32_t value, const PlayerRecord *caster) override
        {
            return apply_casting_cost_modifier(value, caster, a.get());
        }

        void displaySpellSuccess(int casterUser, int targetUser, const SpellRecord *spell, const PlayerRecord *caster,
                                 const char *targetName, std::int32_t value) override
        {
            a.displaySpellSuccess(casterUser, targetUser, *spell, caster, targetName, value);
        }

        int addCastSpellToUser(int targetUser, std::uint32_t spellNumber, std::int32_t rounds, std::int32_t value,
                               const SpellRecord *spell, int casterUser, const PlayerRecord *caster,
                               bool replace) override
        {
            return add_cast_spell_to_user(targetUser, spellNumber, rounds, value, spell, casterUser, caster, replace,
                                          a.get(), a);
        }

        void addDurationSpellToRoom(const SpellRecord *spell, std::int32_t value, int user) override
        {
            unsupported("addDurationSpellToRoom");
        }

        void terminatePlayerSpell(int user, PlayerRecord *player, const SpellRecord *spell, std::int32_t value,
                                  bool expired) override
        {
            a.terminatePlayerSpell(user, *player, *spell, static_cast<std::int16_t>(value), expired);
        }

        void terminateFirstDurationSixSpell(int user, PlayerRecord *player) override
        {
            terminate_first_duration_six_spell(user, player, a.w.content, a);
        }

        void calculateSecondaryStats(int user, std::uint8_t mode) override
        {
            a.calculateSecondaryStats(user, mode);
        }

        void sillySpell(int user, const SpellRecord *spell, int mode) override
        {
            silly_spell(user, spell, static_cast<std::uint8_t>(mode), a);
        }

        bool checkKillUser(PlayerRecord *player, int user) override
        {
            return a.checkKillUser(*player, user);
        }

        bool checkKillMonster(MonsterRecord *monster, int user) override
        {
            unsupported("checkKillMonster");
        }

        void knockPlayerDown(int user, PlayerRecord *player) override
        {
            unsupported("knockPlayerDown");
        }

        void distributeExperience(int sourceUser, std::uint32_t amount, int targetUser, std::uint32_t targetMonster,
                                  std::uint32_t room, std::uint32_t map) override
        {
            unsupported("distributeExperience");
        }

        void killAutocombatAgainstMonster(std::uint32_t number) override
        {
            unsupported("killAutocombatAgainstMonster");
        }

        std::int16_t sameas(const char *first, const char *second) override
        {
            return a.sameas(first, second);
        }

        void copyString(char *destination, const char *source) override
        {
            std::strcpy(destination, source);
        }

        std::uint32_t generateMonster(std::uint32_t room, std::uint32_t map, std::int32_t group, std::uint32_t monster,
                                      std::uint32_t minimum, std::uint32_t maximum, int source, std::uint8_t flag,
                                      bool bypass) override
        {
            unsupported("generateMonster");
        }

        void removeArmour(int user, const char *name, bool force) override
        {
            unsupported("removeArmour");
        }

        void removeRoomItem(std::uint32_t room, std::uint32_t map, std::uint32_t itemNumber) override
        {
            unsupported("removeRoomItem");
        }

        void performTextBlockAsSpecialCommand(int user, std::int32_t block) override
        {
            unsupported("performTextBlockAsSpecialCommand");
        }

        bool spellBashExits(int user, RoomRecord *room, std::int32_t chance) override
        {
            unsupported("spellBashExits");
        }

        bool addonEnabled(std::uint32_t map) override
        {
            unsupported("addonEnabled");
        }

        void stopFollowing(int user, int leader) override
        {
            unsupported("stopFollowing");
        }

        void setPlayerRoom(int user, std::uint32_t room, std::uint32_t map, std::uint8_t skipEntryEffects) override
        {
            unsupported("setPlayerRoom");
        }

        void updateRoomUsersStats(const SpellRecord *spell, int user) override
        {
            update_room_users_stats(spell, user, a.get(), *this);
        }

        SpellRecord *allocateSpell(std::uint32_t number) override
        {
            return a.allocateSpell(static_cast<std::int32_t>(number));
        }

        void freeSpell(SpellRecord *&spell) override
        {
            a.freeSpell(spell);
        }

        void prfPrompt(int user) override
        {
            a.prfPrompt(user);
        }

        void tellRoom(std::uint32_t map, std::uint32_t room, int caster, int target, int kind, std::uint8_t flag1,
                      std::uint8_t flag2, std::uint8_t mask) override
        {
            a.tell_room(map, room, caster, target, kind, flag1, flag2, mask);
        }

        std::int16_t readKnownMonsterResistance(const KnownMonsterRecord *known) override
        {
            unsupported("readKnownMonsterResistance");
        }

        NoTargetCastFrameResidue nestedCastFrameResidue() override
        {
            unsupported("recursive spell frame");
        }

        bool cast(SpellRecord *spell, int user, bool fromItem = false)
        {
            if (a.commandCallbacks && a.commandCallbacks->noTargetCast)
            {
                if (!a.buffer.empty())
                {
                    a.tell_user(user);
                }
                return a.commandCallbacks->noTargetCast(a.out, spell, fromItem ? 1 : 0) != 0;
            }
            if (!spell)
            {
                return false;
            }
            if ((spell->number != 13 && spell->number != 129) || spell->typeAtC4 != 3 ||
                (spell->targetTypeAtCC != 1 && spell->targetTypeAtCC != 2) || spell->energyAtBC != 0 ||
                (a.p.flagsAt6F4 & 0x80))
            {
                unsupported("self-cast spell or casting state is outside captured paths");
            }
            for (auto id : spell->abilityIds)
            {
                if (id != 0 && id != 18 && id != 34 && id != 108 && id != 115 && id != 122)
                {
                    unsupported("unbound spell ability");
                }
            }
            // Both captured single-player restorative paths never read either
            // uninitialized area/monster frame slot. They are deliberately excluded.
            NoTargetCastFrameResidue unusedAreaFrame{};
            NoTargetCastState state;
            NoTargetCastSettings settings;
            settings.arenaCombatExemption = a.w.deathSettings.arenaRescueEnabled;
            AutocombatState combat(1);
            if (a.combat)
            {
                push_autocombat(user, combat);
            }
            return cast_no_target(spell, user, fromItem ? 1 : 0, unusedAreaFrame, combat, state, settings, *this) != 0;
        }

        WorldAdapter &a;
};

class SpellCommandAdapter final : public CastCommandRuntime
{
    public:
        explicit SpellCommandAdapter(WorldAdapter &adapter) : a(adapter)
        {
        }

        int currentUser() const override
        {
            return 0;
        }

        void append(std::string_view s) override
        {
            a.append(s);
        }

        void tell_user(int u) override
        {
            a.tell_user(u);
        }

        void clrprf() override
        {
            a.clrprf();
        }

        int argumentCount() const override
        {
            return a.argumentCount();
        }

        char *argument(int index) override
        {
            return const_cast<char *>(a.argument(index));
        }

        void rstrin() override
        {
            a.rstrin();
        }

        void parsin() override
        {
            a.parsin();
        }

        bool diagnosticMode(int) const override
        {
            return false;
        }

        bool userHasAbility(std::uint32_t id, const PlayerRecord &p) override
        {
            return a.userHasAbility(id, -1, &p);
        }

        SpellRecord *allocGetSpellData(std::uint32_t id) override
        {
            return a.allocateSpell(id);
        }

        void freeSpellData(SpellRecord *&s) override
        {
            a.freeSpell(s);
        }

        bool isInsideAutocombat(int) override
        {
            return a.combat;
        }

        void displayAutocombatBroken(int u, bool x) override
        {
            a.displayAutocombatBroken(u, x);
        }

        void killAutocombat(int u, bool x) override
        {
            a.killAutocombat(u, x);
        }

        bool restartAutocombat(int, bool) override
        {
            return false;
        }

        std::uint32_t findActionTarget(std::uint32_t, std::uint32_t, char *, std::uint32_t &, std::uint32_t &, int &,
                                       std::uint32_t) override
        {
            SelfSpellAdapter::unsupported("explicit spell target matching");
        }

        void castNoTarget(SpellRecord *s, int u, bool fromItem) override
        {
            SelfSpellAdapter(a).cast(s, u, fromItem);
        }

        void castUserTarget(SpellRecord *, int, int, bool, bool) override
        {
            SelfSpellAdapter::unsupported("player target");
        }

        void castMonsterTarget(SpellRecord *, int, std::uint32_t, bool) override
        {
            SelfSpellAdapter::unsupported("monster target");
        }

        void castItemTarget(SpellRecord *, int, std::uint32_t, bool) override
        {
            SelfSpellAdapter::unsupported("item target");
        }

        WorldAdapter &a;
};

class ItemUseCommandAdapter final : public UseCommandRuntime
{
    public:
        explicit ItemUseCommandAdapter(WorldAdapter &adapter) : a(adapter)
        {
        }

        int currentUser() const override
        {
            return 0;
        }

        void append(std::string_view s) override
        {
            a.append(s);
        }

        void tell_user(int u) override
        {
            a.tell_user(u);
        }

        void clrprf() override
        {
            a.clrprf();
        }

        const ItemRecord *get_item_data(std::uint32_t n) override
        {
            return a.get_item_data(n);
        }

        RoomRecord *get_room_data(std::uint32_t r, std::uint32_t m) override
        {
            return a.get_room_data(r, m);
        }

        std::int32_t argumentCount() const override
        {
            return a.argumentCount();
        }

        const char *argument(std::int32_t i) const override
        {
            return a.argument(i);
        }

        void rstrin() override
        {
            a.rstrin();
        }

        void parsin() override
        {
            a.parsin();
        }

        ItemRecord *findItemInInventory(int u, const char *q, std::int32_t &uses, std::int32_t &words,
                                        std::uint8_t &slot, std::int32_t &count, std::uint32_t flags) override
        {
            return a.findLightableInventoryItem(u, q, uses, words, slot, count, flags);
        }

        void terminateMultipleMatches(bool discard) override
        {
            terminate_multiple_matches(discard ? 1 : 0, a.options, a.get());
        }

        bool userCanUse(const PlayerRecord &p, const ItemRecord &i) override
        {
            return a.userCanUse(p, i);
        }

        std::uint32_t cmdLook(PlayerRecord &, std::int32_t) override
        {
            if (!a.commandCallbacks || !a.commandCallbacks->look)
            {
                throw NativeDependencyError("READ missing-item fallback needs the shared LOOK command adapter");
            }
            if (!a.buffer.empty())
            {
                a.tell_user(0);
            }
            return a.commandCallbacks->look(a.out);
        }

        std::uint32_t cmdLight(PlayerRecord &p, std::int32_t c) override
        {
            return cmd_light(&p, c, a.get(), a.options, a.light());
        }

        bool performSpecialCommand(int user, std::uint32_t block) override
        {
            return a.performSpecialCommand(user, block);
        }

        void prfPrompt(int u) override
        {
            a.prfPrompt(u);
        }

        std::int32_t parseCommand(std::int32_t &c, const char *t) override
        {
            return a.parseCommand(c, t);
        }

        std::uint32_t findActionTarget(std::uint32_t, std::uint32_t, const char *, std::uint32_t &, std::uint32_t &,
                                       std::int32_t &, std::uint32_t) override
        {
            SelfSpellAdapter::unsupported("item target");
        }

        bool diagnosticsEnabled(int) const override
        {
            return false;
        }

        bool useNoTarget(ItemRecord &i, int u, std::int32_t c) override
        {
            // The native helper applies HP, mana, light, scroll-learning, and key
            // abilities itself. Its nested cast callback retains the spell boundary.
            return a.useNoTarget(i, u, c);
        }

        bool usePlayerTarget(ItemRecord &, int, int, std::int32_t) override
        {
            SelfSpellAdapter::unsupported("item player target");
        }

        bool useMonsterTarget(ItemRecord &, int, std::uint32_t, std::int32_t) override
        {
            SelfSpellAdapter::unsupported("item monster target");
        }

        bool useItemTarget(ItemRecord &, int, std::uint32_t) override
        {
            SelfSpellAdapter::unsupported("item item target");
        }

        bool useSpellTarget(ItemRecord &, int, std::uint32_t) override
        {
            SelfSpellAdapter::unsupported("item spell target");
        }

        void deductItemCharge(int u, ItemRecord *i, std::int32_t &uses) override
        {
            deduct_item_charge(u, i, uses, a.get(), a.w.messages, a.w, static_cast<MediumCharacterRuntime &>(a));
        }

        WorldAdapter &a;
};

bool handleSpellCommands(WorldAdapter &a, int code, std::uint32_t &result)
{
    if (code == 0x1f || code == 0x6c)
    {
        SpellCommandAdapter command(a);
        CastCommandServices services{a.get(),     static_cast<TargetValidationRuntime &>(a),
                                     a.w.content, static_cast<UseNoTargetRuntime &>(a),
                                     a.options,   a.equipment,
                                     command};
        result = cmd_cast(&a.p, code, a.commandCallbacks ? a.commandCallbacks->castArgumentOffset : 1, services);
    }
    else if (code == 0x16 || code == 0x6e)
    {
        ItemUseCommandAdapter command(a);
        result = cmd_use(&a.p, code, command);
    }
    else if (code == 0x14 || code == 0x6b)
    {
        display_users_spells(0, code, a.get(), static_cast<TargetValidationRuntime &>(a), a.w.content, a);
        result = 1;
    }
    else
    {
        return false;
    }
    if (!a.buffer.empty())
    {
        a.tell_user(0);
    }
    return true;
}

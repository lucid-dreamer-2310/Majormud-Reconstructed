#include "load_player_methods.hpp"

#include "economy_methods.hpp"
#include "item_inventory_methods.hpp"
#include "support_methods.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>

namespace wccmmud
{
    namespace
    {

        constexpr std::string_view brightWhite = "\x1b[[\x1b[1;37m| \b \b \b \b]";

        std::int16_t signedWord(std::uint16_t value)
        {
            std::int16_t result;
            std::memcpy(&result, &value, sizeof result);
            return result;
        }

        void appendParts(BufferedGameOutput &output, std::initializer_list<std::string_view> parts)
        {
            for (const auto part : parts)
            {
                output.append(part);
            }
        }

        void appendPartsAndTell(BufferedGameOutput &output, int user, std::initializer_list<std::string_view> parts)
        {
            appendParts(output, parts);
            output.tell_user(user);
        }

        template <std::size_t Size>
        bool classLevelMatches(std::uint16_t classId, std::uint16_t level,
                               const std::array<std::pair<std::uint16_t, std::uint16_t>, Size> &gates)
        {
            return std::any_of(gates.begin(), gates.end(),
                               [&](const auto &gate) { return classId == gate.first && level >= gate.second; });
        }

        void removePrematureLegacyAbilities(PlayerRecord &player)
        {
            constexpr std::array<std::pair<std::uint16_t, std::uint16_t>, 6> ability32{
                {{1, 22}, {2, 20}, {3, 25}, {4, 27}, {11, 27}, {14, 22}}};
            constexpr std::array<std::pair<std::uint16_t, std::uint16_t>, 7> ability186{
                {{6, 25}, {7, 20}, {8, 20}, {9, 25}, {10, 25}, {14, 20}, {15, 27}}};
            constexpr std::array<std::pair<std::uint16_t, std::uint16_t>, 10> ability187{
                {{3, 27}, {4, 23}, {5, 20}, {6, 23}, {9, 27}, {10, 23}, {11, 23}, {12, 20}, {13, 20}, {14, 27}}};

            for (auto &ability : player.abilityIds)
            {
                const bool keep = (ability == 32 && classLevelMatches(player.classId, player.level, ability32)) ||
                                  (ability == 186 && classLevelMatches(player.classId, player.level, ability186)) ||
                                  (ability == 187 && classLevelMatches(player.classId, player.level, ability187));
                if ((ability == 32 || ability == 186 || ability == 187) && !keep)
                {
                    // Native clears only the ID. The parallel value remains stale.
                    ability = 0;
                }
            }
        }

        void clearTransientPartyStateImpl(PlayerRecord &player)
        {
            player.followingUserAt6AA = -1;
            std::fill(std::begin(player.groupMembersAt6AE), std::end(player.groupMembersAt6AE), -1);
            player.groupRankAt6AC = 0;
            player.queuedExitAt6F6 = -1;
        }

        void processDeferredNotificationsImpl(PlayerRecord &player, int user, BufferedGameOutput &output)
        {
            if ((player.flagsAt6F4 & 0x0020u) != 0)
            {
                appendPartsAndTell(output, user,
                                   {brightWhite, "\rLast time you were on, you disconnected while playing.\r",
                                    "The gods have punished you appropriately.\r"});
            }
            player.flagsAt6F4 = 0;
            player.flagsAt7C8 = 0;

            if ((player.flagsAt7D4 & 0x0200u) != 0)
            {
                player.flagsAt7D4 = static_cast<std::uint16_t>((player.flagsAt7D4 | 0x0100u) & 0xfdffu);
                appendPartsAndTell(output, user, {brightWhite, "You have been promoted to the rank of lieutenant.\n"});
            }
            if ((player.flagsAt7D4 & 0x0400u) != 0)
            {
                player.flagsAt7D4 = static_cast<std::uint16_t>(player.flagsAt7D4 & 0xfeffu & 0xfbffu);
                appendPartsAndTell(output, user, {brightWhite, "You have been demoted from the rank of lieutenant.\n"});
            }
            if ((player.flagsAt7D4 & 0x0800u) != 0)
            {
                player.flagsAt7D4 &= 0xf7ffu;
                appendPartsAndTell(output, user, {brightWhite, "Your ganghouse has been closed down!!\n"});
            }
            if ((player.flagsAt7D4 & 0x1000u) != 0)
            {
                player.flagsAt7D4 &= 0xefffu;
                appendPartsAndTell(output, user,
                                   {brightWhite, "Gang house items have dissappeared from your inventory!\n"});
            }
        }

        void validateActiveLightImpl(PlayerRecord &player, ItemRecords &items)
        {
            if (player.lightItemSlotAt6BA == -1)
            {
                return;
            }
            // TODO: fix (native behavior): every signed byte except -1 is used as an
            // unchecked inventory index. A corrupt negative or >=100 slot reads beyond
            // the 100-entry array before this routine can clear it.
            const auto slot = static_cast<std::int32_t>(player.lightItemSlotAt6BA);
            const auto *item = items.get_item_data(player.inventoryItems[slot]);
            if (!item || item->typeAt2F4 != 6)
            {
                player.lightItemSlotAt6BA = -1;
                player.itemEffectValueAt6B8 = 0;
                player.lightAtCC = 0;
            }
        }

        template <typename Lookup>
        void validateGangImpl(PlayerRecord &player, int user, Lookup lookup, BufferedGameOutput &output)
        {
            if (player.gangNameAt6C8[0] == '\0')
            {
                return;
            }
            auto *gang = lookup(player.gangNameAt6C8);
            if (!gang)
            {
                if ((player.flagsAt7D4 & 0x0100u) != 0)
                {
                    player.flagsAt7D4 &= 0xfeffu;
                    appendPartsAndTell(output, user,
                                       {brightWhite, "\rYou have been stripped of your rank as lieutenant!"});
                }
                output.append(brightWhite);
                output.append(std::string("\rYou are no longer in the gang ") + player.gangNameAt6C8 + ".\r");
                output.tell_user(user);
                player.gangNameAt6C8[0] = '\0';
                return;
            }
            if ((gang->flagsAt50 & 1u) == 0)
            {
                return;
            }
            if ((player.flagsAt7D4 & 0x0100u) != 0)
            {
                player.flagsAt7D4 &= 0xfeffu;
            }
            gang->members = static_cast<std::uint16_t>(gang->members - 1u);
            gang->dirty = 1;
            output.append(brightWhite);
            output.append(std::string("\rYour gang, ") + gang->displayName + ", has been disbanded!\r");
            output.tell_user(user);
            player.gangNameAt6C8[0] = '\0';
        }

        void repairVersionZeroStats(PlayerRecord &player)
        {
            if (player.recordVersionAt720 != 0)
            {
                return;
            }
            const auto cap = [](std::uint16_t &effective, std::uint16_t &base)
            {
                if (effective > 105)
                {
                    effective = base = 80;
                }
            };
            cap(player.effectiveHealth, player.health);
            cap(player.effectiveAgility, player.agility);
            cap(player.effectiveCharm, player.charm);
            cap(player.effectiveIntellect, player.intellect);
            cap(player.effectiveWillpower, player.willpower);
            cap(player.effectiveStrength, player.strength);
        }

        bool statsAreValid(const PlayerRecord &player, const RaceRecord *race)
        {
            if (!race)
            {
                return player.effectiveHealth >= 5 && player.effectiveHealth <= 120 && player.effectiveAgility >= 5 &&
                       player.effectiveAgility <= 120 && player.effectiveCharm >= 5 && player.effectiveCharm <= 120 &&
                       player.effectiveIntellect >= 5 && player.effectiveIntellect <= 120 &&
                       player.effectiveWillpower >= 5 && player.effectiveWillpower <= 120 &&
                       player.effectiveStrength >= 5 && player.effectiveStrength <= 150;
            }
            const auto within = [](std::uint16_t value, std::int16_t minimum, std::int16_t maximum)
            {
                const auto lower = std::max(5, static_cast<int>(minimum) - 30);
                const auto upper = static_cast<int>(maximum) + 50;
                return static_cast<int>(value) >= lower && static_cast<int>(value) <= upper;
            };
            return within(player.effectiveHealth, race->minimumHealth, race->maximumHealth) &&
                   within(player.effectiveAgility, race->minimumAgility, race->maximumAgility) &&
                   within(player.effectiveCharm, race->minimumCharm, race->maximumCharm) &&
                   within(player.effectiveIntellect, race->minimumIntellect, race->maximumIntellect) &&
                   within(player.effectiveWillpower, race->minimumWillpower, race->maximumWillpower) &&
                   within(player.effectiveStrength, race->minimumStrength, race->maximumStrength);
        }

        std::uint16_t characterPointIncrement(int level)
        {
            if (level <= 10)
            {
                return 10;
            }
            if (level <= 20)
            {
                return 15;
            }
            return static_cast<std::uint16_t>(((level - 1) / 10) * 5 + 10);
        }

        void addCharacterPointWithSignedHighWater(std::uint16_t &value, std::int16_t &highWater, std::uint16_t amount)
        {
            value = static_cast<std::uint16_t>(value + amount);
            const auto signedValue = signedWord(value);
            if (signedValue < highWater)
            {
                std::memcpy(&value, &highWater, sizeof value);
            }
            else
            {
                highWater = signedValue;
            }
        }

        void resetInvalidStats(PlayerRecord &player, int user, LoadPlayerServices services, LoadPlayerRuntime &runtime,
                               const LoadPlayerSettings &settings)
        {
            appendPartsAndTell(runtime, user,
                               {brightWhite, "\rYour stats have been reset due to an earlier bug.\r",
                                "Please TRAIN STATS as soon as possible to re-apply your CPs\r",
                                "(Unfortunately, if any spells were cast on you they will be terminated.\r"});
            player.flagsAt7C8 |= 0x0040u;
            player.roomNumber = player.legalScore < 40 ? settings.normalStartRoom : settings.evilStartRoom;
            player.mapNumber = 1;

            for (std::size_t slot = 0; slot < 10; ++slot)
            {
                if (player.activeSpells[slot] == 0)
                {
                    continue;
                }
                const auto defaultValue = player.activeSpellValues[slot];
                const auto *spell = runtime.get_spell_data(player.activeSpells[slot]);
                player.activeSpells[slot] = 0;
                player.activeSpellValues[slot] = 0;
                player.activeSpellRounds[slot] = 0;
                if (spell)
                {
                    runtime.loadTerminateSpell(user, &player, spell, defaultValue);
                }
            }

            runtime.loadRollStats(user, services);
            std::int16_t spendableHighWater = 0;
            std::int16_t totalHighWater = 0;
            for (int level = 2; level <= player.level; ++level)
            {
                const auto increment = characterPointIncrement(level);
                addCharacterPointWithSignedHighWater(player.characterPointsAt6E2, spendableHighWater, increment);
                addCharacterPointWithSignedHighWater(player.characterPointsAt6FA, totalHighWater, increment);
            }
        }

        void rebuildHitPointBonus(PlayerRecord &player, const ClassRecord *profession, RandomSource &random)
        {
            if (!profession)
            {
                return;
            }
            const auto maximumPerLevel = static_cast<std::int32_t>(signedWord(profession->maximumHitPoints));
            if (maximumPerLevel * static_cast<std::int32_t>(player.level) <
                static_cast<std::int32_t>(player.hitPointBonusAt724))
            {
                player.hitPointBonusAt724 = 0;
            }
            if (player.hitPointBonusAt724 != 0)
            {
                return;
            }

            player.hitPointBonusAt724 = static_cast<std::uint8_t>(profession->maximumHitPoints);
            std::uint8_t highWater = 0;
            for (int level = 1; level < player.level; ++level)
            {
                const auto upper = std::max(maximumPerLevel + 1, 0);
                const auto roll = static_cast<std::uint8_t>(random.genrdn(0, upper));
                player.hitPointBonusAt724 = static_cast<std::uint8_t>(player.hitPointBonusAt724 + roll);
                if (player.hitPointBonusAt724 < highWater)
                {
                    player.hitPointBonusAt724 = highWater;
                }
                else
                {
                    highWater = player.hitPointBonusAt724;
                }
            }
        }

        void rebuildTotalCharacterPoints(PlayerRecord &player, const RaceRecord *race)
        {
            if (!race)
            {
                return;
            }
            player.characterPointsAt6FA = race->startingCharacterPoints;
            for (int level = 2; level <= player.level; ++level)
            {
                player.characterPointsAt6FA =
                    static_cast<std::uint16_t>(player.characterPointsAt6FA + characterPointIncrement(level));
            }
        }

        bool migratePreSixEvilScore(PlayerRecord &player)
        {
            if (player.recordVersionAt720 >= 6)
            {
                return false;
            }
            const auto score = player.legalScore;
            if (score >= 400)
            {
                player.legalScore = 299;
            }
            else if (score >= 300)
            {
                player.legalScore = 209;
            }
            else if (score >= 200)
            {
                player.legalScore = 119;
            }
            else if (score >= 100)
            {
                player.legalScore = 79;
            }
            else if (score >= 60)
            {
                player.legalScore = 39;
            }
            else if (score >= 30)
            {
                player.legalScore = 29;
            }
            else
            {
                return false;
            }
            return true;
        }

        void clearCarriedCurrency(PlayerRecord &player)
        {
            player.copper = 0;
            player.silver = 0;
            player.gold = 0;
            player.platinum = 0;
            player.runic = 10;
        }

        void applyPreTenWealthTax(PlayerRecord &player, BankbookCache &bankbooks, LoadPlayerRuntime &runtime)
        {
            const int currentUser = runtime.currentUser();
            auto total = runtime.loadBankbookBalance(currentUser, bankbooks);
            bool taxed = false;
            if (total > 10000000u)
            {
                taxed = true;
                clearCarriedCurrency(player);
                runtime.loadRemoveBankbooks(currentUser, bankbooks);
            }
            else
            {
                if (player.runic > 10u)
                {
                    taxed = true;
                    clearCarriedCurrency(player);
                    runtime.loadRemoveBankbooks(currentUser, bankbooks);
                }
                const auto addIfUnsignedIncrease = [&](std::uint32_t contribution)
                {
                    const auto candidate = static_cast<std::uint32_t>(total + contribution);
                    if (total < candidate)
                    {
                        total = candidate;
                    }
                };
                addIfUnsignedIncrease(player.copper);
                addIfUnsignedIncrease(player.silver * 10u);
                addIfUnsignedIncrease(player.gold * 100u);
                addIfUnsignedIncrease(player.platinum * 10000u);
                addIfUnsignedIncrease(player.runic * 1000000u);

                if (total > 10000000u)
                {
                    taxed = true;
                    const auto trim = [&](std::uint32_t &amount, std::uint32_t unit)
                    {
                        while (amount != 0 && static_cast<std::uint32_t>(total - unit) >= 10000000u)
                        {
                            --amount;
                            total = static_cast<std::uint32_t>(total - unit);
                        }
                    };
                    trim(player.runic, 1000000u);
                    trim(player.platinum, 10000u);
                    trim(player.gold, 100u);
                    trim(player.silver, 10u);
                    trim(player.copper, 1u);
                }
            }
            if (taxed)
            {
                appendPartsAndTell(runtime, currentUser,
                                   {"The taxes in the realm seem to have hit you extraordinarily hard this time!\r"});
            }

            if (player.legalScore >= 30 && player.legalScore < 40)
            {
                player.legalScore = 29;
                appendPartsAndTell(runtime, currentUser,
                                   {"Your evil points have been adjusted to fit within the new system.\r"});
            }
        }

        void compactKnownSpells(PlayerRecord &player)
        {
            int firstEmpty = -1;
            for (int slot = 0; slot < 100; ++slot)
            {
                const auto previousEmpty = firstEmpty;
                if (player.knownSpells[slot] == 0)
                {
                    if (firstEmpty == -1)
                    {
                        firstEmpty = slot;
                    }
                }
                else if (firstEmpty != -1)
                {
                    player.knownSpells[firstEmpty] = player.knownSpells[slot];
                    player.knownSpells[slot] = 0;
                    firstEmpty = -1;
                    slot = previousEmpty;
                }
            }
        }

    } // namespace

    void clear_load_player_transient_party_state(PlayerRecord &player)
    {
        clearTransientPartyStateImpl(player);
    }

    void process_load_player_deferred_notifications(PlayerRecord &player, int user, BufferedGameOutput &output)
    {
        processDeferredNotificationsImpl(player, user, output);
    }

    void validate_load_player_active_light(PlayerRecord &player, ItemRecords &items)
    {
        validateActiveLightImpl(player, items);
    }

    void validate_load_player_gang(PlayerRecord &player, int user, GangCache &gangs, BufferedGameOutput &output)
    {
        validateGangImpl(
            player, user, [&](const char *name) { return gangs.get_gang_data(name); }, output);
    }

    void run_load_player_pre_stat_migration(PlayerRecord &player, int user, ClassRecords &classes, RaceRecords &races,
                                            ItemRecords &items, GangCache &gangs, BufferedGameOutput &output,
                                            LoadPlayerSettings settings)
    {
        if (!valid_race_number(player.raceId))
        {
            player.raceId = 10;
        }
        if (!valid_class_number(player.classId))
        {
            player.classId = 14;
        }
        removePrematureLegacyAbilities(player);

        if ((player.flagsAt7D4 & 0x2000u) == 0)
        {
            restructure_experience(&player);
        }
        lower_level_to_match_experience(player, classes, races);
        clear_load_player_transient_party_state(player);
        process_load_player_deferred_notifications(player, user, output);

        if (player.maximumPagesAt6FE == 0)
        {
            player.maximumPagesAt6FE = settings.defaultMessageLimit;
        }
        if (player.messageLimit2At702 == 0)
        {
            player.messageLimit2At702 = settings.defaultMessageLimit;
        }
        if (player.messageLimit4At703 == 0)
        {
            player.messageLimit4At703 = settings.defaultMessageLimit;
        }
        validate_load_player_active_light(player, items);
        validate_load_player_gang(player, user, gangs, output);
    }

    // 00415084. The function is primarily an in-place migration pipeline. The
    // sequence matters because several later migrations inspect fields rewritten
    // by earlier versions, and callbacks can observe the partially upgraded record.
    std::int16_t load_player(int user, LoadPlayerServices services, LoadPlayerRuntime &runtime,
                             LoadPlayerSettings settings)
    {
        auto *player = runtime.get_player(user);
        const bool account = runtime.hasAccountRecord(user); // uacoff runs before either test
        if (!player || !account)
        {
            return 0;
        }

        auto &scratch = runtime.playerRuntimeScratch(user);
        scratch.valueAt00 = 0;
        scratch.valueAt04 = 0;
        scratch.valueAt08 = 0;
        scratch.valueAt9C = 0;

        const auto lockResult = runtime.acquirePlayerLock(user, *player);
        if (lockResult == 0)
        {
            return 0;
        }

        if (!valid_race_number(player->raceId))
        {
            player->raceId = 10;
        }
        if (!valid_class_number(player->classId))
        {
            player->classId = 14;
        }
        removePrematureLegacyAbilities(*player);
        if ((player->flagsAt7D4 & 0x2000u) == 0)
        {
            restructure_experience(player);
        }
        runtime.loadReduceLevel(*player);
        clear_load_player_transient_party_state(*player);
        process_load_player_deferred_notifications(*player, user, runtime);
        if (player->maximumPagesAt6FE == 0)
        {
            player->maximumPagesAt6FE = settings.defaultMessageLimit;
        }
        if (player->messageLimit2At702 == 0)
        {
            player->messageLimit2At702 = settings.defaultMessageLimit;
        }
        if (player->messageLimit4At703 == 0)
        {
            player->messageLimit4At703 = settings.defaultMessageLimit;
        }
        validate_load_player_active_light(*player, runtime);
        validateGangImpl(
            *player, user, [&](const char *name) { return runtime.loadGangData(services.gangs, name); }, runtime);

        repairVersionZeroStats(*player);
        const auto *race = runtime.get_race_data(player->raceId);
        if (!statsAreValid(*player, race))
        {
            player->characterPointsAt6E2 = 0xffffu;
        }
        if (player->recordVersionAt720 < 22)
        {
            player->flagsAt7C8 |= 0x0040u;
            player->characterPointsAt6E2 = 0xffffu;
        }
        if (player->recordVersionAt720 < 20)
        {
            player->hitPointBonusAt724 = 0;
        }
        if (signedWord(player->characterPointsAt6E2) < 0)
        {
            resetInvalidStats(*player, user, services, runtime, settings);
        }

        const auto *profession = runtime.get_class_data(player->classId);
        rebuildHitPointBonus(*player, profession, runtime);
        if (player->recordVersionAt720 < 2)
        {
            player->runic = 0;
            player->gold = 0;
            player->platinum = 0;
            player->silver = 0;
            player->copper = 0;
        }
        race = runtime.get_race_data(player->raceId);
        rebuildTotalCharacterPoints(*player, race);

        if (static_cast<std::int32_t>(player->currentMana) > static_cast<std::int32_t>(player->maximumMana))
        {
            player->currentMana = static_cast<std::int16_t>(player->maximumMana);
        }
        if (signedWord(player->maximumHitPoints) < player->healthAtB0)
        {
            std::memcpy(&player->healthAtB0, &player->maximumHitPoints, sizeof player->healthAtB0);
        }

        runtime.loadSecondaryStats(user, services);
        runtime.loadUpdateWeight(*player, user, services);

        if (migratePreSixEvilScore(*player))
        {
            appendPartsAndTell(runtime, runtime.currentUser(),
                               {"Some of your evil points have been forgiven to help you avoid the\r",
                                "new punishment associated with being evil.\r"});
        }
        if (player->recordVersionAt720 < 4 && (player->legalScore > 30000 || player->legalScore < -10000))
        {
            player->legalScore = 300;
        }
        if (player->recordVersionAt720 < 5)
        {
            player->flagsAt700 |= 0x0400u;
        }
        if (player->recordVersionAt720 < 8)
        {
            player->sex = runtime.accountSex(user);
        }
        if (player->recordVersionAt720 < 10)
        {
            applyPreTenWealthTax(*player, services.bankbooks, runtime);
        }
        if (player->recordVersionAt720 < 11 && player->legalScore < -200)
        {
            player->legalScore = -200;
            appendPartsAndTell(runtime, runtime.currentUser(),
                               {"Your evil points have been adjusted to fit within the new system.\r",
                                "You will have to complete a quest to regain your Saint status.\r"});
        }

        runtime.loadConvertAbilities(player);
        if (player->recordVersionAt720 < 15)
        {
            player->messageLimit2At702 = 100;
            player->messageLimit4At703 = 100;
        }
        if (player->recordVersionAt720 < 16)
        {
            player->scriptFlags1To32At71C = 0;
        }
        if (player->recordVersionAt720 < 21)
        {
            player->raceChangeBaselineAt7DC = 0;
            player->flagsAt7D4 &= 0xff7fu;
        }
        if (player->recordVersionAt720 < 22)
        {
            player->permanentValueAt7E0 = 0;
            player->permanentValueAt7E2 = 0;
            player->scriptFlags33To64At460 = 0;
            std::memset(player->unknown464, 0, sizeof player->unknown464);
        }

        player->recordVersionAt720 = 22;
        player->stateAt7C4 = 0;
        scratch.valueAt00 &= 0xffffffdfu;
        player->publicValueAt7C6 = signedWord(runtime.today());
        player->flagsAt700 |= 0x2000u;
        if (player->colourModeAt7D0 >= 4)
        {
            player->colourModeAt7D0 = 0;
        }
        if (player->legalScore > 312)
        {
            player->legalScore = 312;
        }
        if (player->maximumKeysAt330 < 50)
        {
            player->maximumKeysAt330 = 50;
        }

        runtime.loadUpdateWornItems(*player, runtime.currentUser(), services);
        if (!runtime.addonIsAvailable(player->mapNumber))
        {
            player->roomNumber = settings.normalStartRoom;
            player->mapNumber = 1;
        }

        const auto title = runtime.loadClassTitle(player->classId, player->level, player->sex, services);
        // TODO: fix (native behavior): strcpy can overflow the 20-byte title field
        // when a class title text block supplies a longer string.
        std::strcpy(player->title, title.c_str());

        if ((player->flagsAt700 & 0x0080u) != 0)
        {
            player->flagsAt7D4 |= 0x0001u;
            player->flagsAt700 &= 0xff7fu;
        }
        if (player->statlineModeAt5F5 > 2)
        {
            runtime.loadPermanentStatline(*player, services);
        }

        if (player->raceId != 13)
        {
            for (std::size_t slot = 0; slot < 30; ++slot)
            {
                if (player->abilityIds[slot] != 57)
                {
                    continue;
                }
                player->abilityIds[slot] = 0;
                player->abilityValues[slot] = 0;
            }
        }
        compactKnownSpells(*player);
        if (player->livesRemaining == 1)
        {
            appendPartsAndTell(runtime, runtime.currentUser(), {"You feel your life-force ebbing.\r"});
        }
        return lockResult;
    }

    void LoadPlayerRuntime::loadReduceLevel(PlayerRecord &player)
    {
        lower_level_to_match_experience(player, *this, *this);
    }

    GangRecord *LoadPlayerRuntime::loadGangData(GangCache &gangs, const char *name)
    {
        return gangs.get_gang_data(name);
    }

    void LoadPlayerRuntime::loadTerminateSpell(int user, PlayerRecord *player, const SpellRecord *spell,
                                               std::int32_t defaultValue)
    {
        perform_spell_termination_player_upkeep(user, player, spell, defaultValue, true, *this);
    }

    void LoadPlayerRuntime::loadRollStats(int user, LoadPlayerServices &services)
    {
        roll_stats(user, *this, *this, *this, *this, *this, services.dynamicStats, services.textBlocks, *this);
    }

    void LoadPlayerRuntime::loadSecondaryStats(int user, LoadPlayerServices &services)
    {
        calculate_secondary_stats(user, 2, *this, *this, *this, *this, *this, services.dynamicStats);
    }

    void LoadPlayerRuntime::loadUpdateWeight(PlayerRecord &player, int user, LoadPlayerServices &services)
    {
        update_weight_carried(player, user, *this, *this, *this, services.database);
    }

    std::uint32_t LoadPlayerRuntime::loadBankbookBalance(int user, BankbookCache &bankbooks)
    {
        return get_users_bankbook_balance(user, *this, bankbooks);
    }

    void LoadPlayerRuntime::loadRemoveBankbooks(int user, BankbookCache &bankbooks)
    {
        remove_users_bankbooks(user, *this, bankbooks);
    }

    void LoadPlayerRuntime::loadConvertAbilities(PlayerRecord *player)
    {
        normalize_loaded_player_abilities(player, *this, *this, *this);
    }

    void LoadPlayerRuntime::loadUpdateWornItems(PlayerRecord &player, int user, LoadPlayerServices &services)
    {
        update_allowed_worn_items(player, user, *this, *this, *this, *this, *this, services.equipmentState, *this);
    }

    std::string LoadPlayerRuntime::loadClassTitle(std::uint32_t classId, std::int32_t level, std::uint8_t sex,
                                                  LoadPlayerServices &services)
    {
        return get_class_title(classId, level, sex, *this, services.textBlocks, *this);
    }

    void LoadPlayerRuntime::loadPermanentStatline(PlayerRecord &player, LoadPlayerServices &services)
    {
        load_saved_permanent_alias(player.bbsName, services.genericRecords, *this);
    }

} // namespace wccmmud

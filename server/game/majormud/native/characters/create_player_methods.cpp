#include "create_player_methods.hpp"

#include <cstring>

namespace wccmmud
{

    namespace
    {

        std::uint16_t lowWord(std::uint32_t value)
        {
            return static_cast<std::uint16_t>(value);
        }

        void storeSignedWord(std::int16_t &destination, std::uint16_t value)
        {
            std::memcpy(&destination, &value, sizeof value);
        }

    } // namespace

    // 00416234. This keeps the redundant stores that follow the full-record clear:
    // they expose the initialization order and exact defaults used by the DLL.
    void create_player(int user, GenericRecordStore &genericRecords, CreatePlayerRuntime &runtime,
                       NewPlayerDefaults defaults)
    {
        auto *player = runtime.get_player(user);
        const auto *account = runtime.accountName(user);
        if (!player || !account)
        {
            return;
        }

        std::memset(player, 0, sizeof *player);

        // TODO: fix (native behavior): both copies are unbounded strcpy calls. A
        // host account longer than the fixed record fields would overwrite data.
        std::strcpy(player->bbsName, account);
        std::strcpy(player->name, account);
        player->name[10] = '\0';

        player->raceId = 0;
        player->classId = 0;
        player->level = 1;
        player->legacyExperience = 0;

        player->intellect = 5;
        player->willpower = 5;
        player->strength = 5;
        player->health = 5;
        player->agility = 5;
        player->charm = 5;
        player->effectiveIntellect = 5;
        player->effectiveWillpower = 5;
        player->effectiveStrength = 5;
        player->effectiveHealth = 5;
        player->effectiveAgility = 5;
        player->effectiveCharm = 5;

        const auto initialHitPoints = lowWord(defaults.maximumHitPoints);
        player->maximumHitPoints = initialHitPoints;
        storeSignedWord(player->healthAtB0, initialHitPoints);

        player->weaponHand = 0;
        player->baseMaximumWeight = 500;
        player->carriedItemWeight = 0;
        player->runic = 0;
        player->gold = 0;
        player->platinum = 0;
        player->silver = 0;
        player->copper = 0;

        const auto initialEnergy = lowWord(defaults.energy);
        player->energyAtB6 = initialEnergy;
        player->energyAtB8 = initialEnergy;
        player->energyAtBA = initialEnergy;
        player->unknownAtBC = lowWord(defaults.unknownAtBC);
        player->spellStateAtBE = 0;
        player->magicResistance = 0;
        player->magicResistanceCopy = 0;
        player->mapNumber = 1;
        player->roomNumber = defaults.startingRoom;
        player->lightAtCC = 0;
        player->lightAt6BC = 0;
        player->spellCounterAtCE = 1000;
        player->spellCounterAtD0 = 1000;
        player->counterAtD2 = 0;
        player->toggleAtD4 = 0;
        player->colourModeAt7D0 = 0;
        player->hitPointBonusAt468 = 0;
        player->unknown46a[0] = 0;
        player->unknown46a[1] = 0;
        player->manaBonusAt46C = 0;
        player->unknown46e[0] = 0;
        player->unknown46e[1] = 0;
        player->unknown0d5[0] = 100;
        player->experienceRemainder = 0;
        player->experienceBillions = 0;

        for (int index = 0; index < 100; ++index)
        {
            player->inventoryItems[index] = 0;
        }
        for (int index = 0; index < 100; ++index)
        {
            player->inventoryUses[index] = -1;
        }

        player->maximumKeysAt330 = 50;
        for (int index = 0; index < 50; ++index)
        {
            player->keyItems[index] = 0;
            player->keyUses[index] = -2;
        }

        player->maximumKnownSpells = 100;
        for (int index = 0; index < 100; ++index)
        {
            player->knownSpells[index] = 0;
        }

        player->robberyRestrictionAt544 = 0;
        for (int index = 0; index < 6; ++index)
        {
            player->unknown545[index] = 0;
        }
        player->unknown545[7] = 0; // native word store at +0x54c
        player->unknown545[8] = 0;

        for (int index = 0; index < 20; ++index)
        {
            player->previousMaps[index] = 0;
            player->previousRooms[index] = 0;
        }

        player->groupIdAt5F2 = 0;
        player->roomDescriptionModeAt5F0 = 1;
        player->talkModeAt5F4 = 1;
        player->statlineModeAt5F5 = 2;
        player->movementBlockAt5F6 = 0;
        player->perception = 0;
        player->stealth = 0;
        player->martialArts = 0;
        player->thievery = 0;
        player->maximumMana = 0;
        player->currentMana = 0;
        player->spellCasting = 0;
        player->traps = 0;
        player->baseTraps = 0;
        player->picklocks = 0;
        player->tracking = 0;

        for (int index = 0; index < 20; ++index)
        {
            player->wornItems[index] = 0;
            player->wornItemUsesAt67C[index] = -1;
        }

        player->autoCombatGateAt6A4 = 1;
        player->livesRemaining = 9;
        player->aidRecoveryAt6A8 = 0;
        player->followingUserAt6AA = -1;
        player->groupRankAt6AC = 0;
        for (int index = 0; index < 5; ++index)
        {
            player->groupMembersAt6AE[index] = -1;
        }

        for (int index = 0; index < 10; ++index)
        {
            player->activeSpells[index] = 0;
            player->activeSpellValues[index] = 0;
            player->activeSpellRounds[index] = 0;
        }

        player->itemEffectValueAt6B8 = 0;
        player->lightItemSlotAt6BA = -1;
        player->flagsAt6F4 = 0;
        player->flagsAt7C8 = 0;
        player->queuedExitAt6F6 = -1;
        player->pagingEnabledAt6E1 = 1;
        player->editedAt6FC = 0;
        player->pageCountAt6FD = 0;
        player->messageCount2At704 = 0;
        player->messageCount4At705 = 0;
        player->maximumPagesAt6FE = 3;
        player->messageLimit2At702 = 3;
        player->messageLimit4At703 = 3;
        player->flagsAt700 = 0x10;
        player->flagsAt700 |= 0x400;
        std::strcpy(player->title, "Apprentice");

        auto &scratch = runtime.creationScratch(user);
        scratch.valueAt00 = 0;
        scratch.valueAt04 = 0;
        scratch.valueAt08 = 0;
        scratch.valueAt9C = 0;

        player->legalScore = runtime.savedEvilPoints(account, genericRecords);
        player->recordVersionAt720 = 22;
        for (int index = 0; index < 30; ++index)
        {
            player->abilityIds[index] = 0;
            player->abilityValues[index] = 0;
        }

        player->hitPointBonusAt724 = 0;
        player->characterLifeAt7C0 = 0;
        player->raceChangeBaselineAt7DC = 0;
        player->stateAt7C4 = 0;
        const auto creationDate = runtime.today();
        storeSignedWord(player->publicValueAt7C6, creationDate);
        runtime.updateWithPermanentInfo(*player, genericRecords);
        player->flagsAt7D4 |= 0x80;
        player->flagsAt7D4 |= 0x2000;
    }

} // namespace wccmmud

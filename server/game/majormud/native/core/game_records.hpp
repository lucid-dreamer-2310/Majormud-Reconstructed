#pragma once

#include <cstddef>
#include <cstdint>

namespace wccmmud
{

// Selected fields of logical records for this DLL version. Unknown bytes are
// deliberately retained. Load logical records through a database adapter;
// these structures must not be overlaid on physical Btrieve pages.
#pragma pack(push, 1)

    struct ItemRecord
    {
            std::uint32_t number; // +0x000
            std::int16_t unknown004;
            std::int16_t gameLimit; // +0x006
            std::uint8_t unknown008[0xad - 0x008];
            char name[30];             // +0xad, 29 bytes plus terminator
            char descriptionAt0CB[61]; // +0x0cb
            char descriptionAt108[61]; // +0x108; file name in file mode
            char descriptionAt145[61]; // +0x145; prefix in file mode
            char descriptionAt182[61]; // +0x182
            char descriptionAt1BF[61]; // +0x1bf
            char descriptionAt1FC[61]; // +0x1fc
            char descriptionAt239[61]; // +0x239
            char descriptionAt276[61]; // +0x276
            char descriptionAt2B3[61]; // +0x2b3
            std::uint16_t logicalOwnerCountAt2F0;
            std::uint16_t weightAt2F2;
            std::uint16_t typeAt2F4;
            std::uint16_t abilityIds[20]; // +0x2f6
            std::int16_t defaultUsesAt31E;
            std::uint16_t energyAdditionAt320;
            std::uint16_t baseCostAt322;
            std::uint16_t allowedClasses[10];
            std::uint16_t unknown338;
            std::uint16_t unknown33A;
            std::uint16_t unknown33C;
            std::uint16_t minimumHitAt33E;
            std::uint16_t maximumHitAt340;
            std::uint16_t armourRatingAt342;
            std::uint32_t allowedRaces[10]; // DWORD comparisons in DLL
            std::uint8_t unknown36c[0x394 - 0x36c];
            std::int16_t weaponType;
            std::int16_t armourType;
            std::uint8_t equipRequirementAt398;
            std::uint8_t unknown399;
            std::int16_t accuracyAt39A;
            std::uint16_t damageResistanceAt39C;
            std::int16_t visibilityAt39E;
            std::int16_t minimumStrengthAt3A0;
            std::uint8_t unknown3a2[0x3b0 - 0x3a2];
            std::uint32_t openRunicAt3B0;
            std::uint32_t openPlatinumAt3B4;
            std::uint32_t openGoldAt3B8;
            std::uint32_t openSilverAt3BC;
            std::uint32_t openCopperAt3C0;
            std::uint8_t unknown3c4[0x3de - 0x3c4];
            std::int16_t speedAt3DE;
            std::uint8_t dirtyAt3E0;
            std::uint8_t unknown3e1;
            std::int16_t abilityValues[20]; // +0x3e2
            std::uint8_t unknown40a[2];
            std::uint32_t hitMessageAt40C;
            std::uint32_t missMessageAt410;
            std::uint32_t longDescriptionTextAt414;
            std::uint32_t destructionMessageAt418;
            std::uint8_t unknown41c[0x428 - 0x41c];
            std::uint8_t nonDroppableAt428;
            std::uint8_t currencyIndexAt429;
            std::uint8_t retainAfterUsesAt42A;
            // Nightmare Redux's VB6 field map identifies +0x42b as ItemRec.Robable.
            std::uint8_t robableAt42B;
            std::uint8_t discardOnDisconnectAt42C;
            std::uint8_t unknown42d[0x430 - 0x42d];
    };

    struct SpellRecord
    {
            std::uint16_t number;
            char name[30];
            char description1[51];
            char description2[51];
            std::uint8_t unknown086[0xa2 - 0x86];
            std::int16_t durationLevelCapAtA2;
            std::uint8_t flagsAtA4;
            std::uint8_t unknown0a5[3];
            std::int16_t abilityValues[10]; // +0x0a8
            std::int16_t energyAtBC;
            std::uint16_t requiredLevel;
            std::int16_t minimumValueAtC0;
            std::int16_t maximumValueAtC2;
            std::uint16_t typeAtC4;
            std::int16_t resistanceTypeAtC6;
            std::int16_t difficultyAtC8;
            std::int16_t unknownAtCA;
            std::int16_t targetTypeAtCC;
            std::int16_t durationAtCE;
            std::int16_t modifierTypeAtD0;
            std::int16_t unknownAtD2;
            std::int16_t resistAbilityAtD4;
            std::uint16_t requiredMagicType;
            std::uint16_t abilityIds[10]; // +0x0d8
            std::uint32_t castMessageAtEC;
            std::int16_t manaAtF0;
            std::uint8_t maximumIncreaseAtF2;
            std::uint8_t levelsPerMaximumIncreaseAtF3;
            std::int16_t requiredMagicLevel;
            std::uint8_t minimumIncreaseAtF6;
            std::uint8_t levelsPerMinimumIncreaseAtF7;
            std::uint8_t durationIncreaseAtF8;
            std::uint8_t levelsPerDurationIncreaseAtF9;
            char shortName[6]; // five VB chars plus terminator
            std::uint8_t dirtyAt100;
            std::uint8_t unknown101[3];
    };

    struct ShopRecord
    {
            std::uint32_t number;
            char name[39]; // +0x004
            std::uint8_t unknown02b;
            char descriptionsAt2C[3][0x35];
            std::uint8_t unknown0cb;
            std::int16_t typeAtCC; // 7 = bank
            std::uint16_t minimumTrainingLevelAtCE;
            std::uint16_t maximumTrainingLevelAtD0;
            std::uint16_t markupPercentAtD2;
            std::uint8_t unknown0d4[2];
            std::uint16_t trainingClassAtD6;
            std::uint32_t itemIds[20]; // +0x0d8

            union
            {
                    std::uint16_t maximumStock[20]; // +0x128
                    // Gang shops reuse this forty-byte region for the leader's account.
                    char gangLeaderAccountAt128[40];
            };

            std::uint16_t currentStock[20];           // +0x150
            std::uint16_t restockIntervalMinutes[20]; // +0x178
            std::uint16_t restockAmounts[20];         // +0x1a0
            std::uint8_t restockChances[20];          // +0x1c8
            std::uint8_t dirtyAt1DC;
            std::uint8_t unknown1dd[0x1f8 - 0x1dd];
    };

    struct BankbookRecord
    {
            char bbsName[30]; // +0x00, account key
            std::int16_t unknown1;
            std::uint32_t shopNumber;  // +0x20
            std::uint32_t cash;        // +0x24
            std::uint32_t loanBalance; // +0x28, borrowed copper
            std::uint8_t dirty;        // +0x2c
            std::uint8_t unknown02d[0x4c - 0x2d];
    };

    struct GangRecord
    {
            char keyName[20];          // +0x00, uppercase lookup key
            char displayName[20];      // +0x14
            std::uint32_t experience;  // +0x28
            char leader[30];           // +0x2c
            std::uint16_t dateCreated; // +0x4a
            std::uint16_t unknown1;
            std::uint16_t members;   // +0x4e
            std::uint32_t flagsAt50; // bits 0/2 hide from top list
            std::uint8_t dirty;      // +0x54, first byte of VB unknown3
            std::uint8_t unknown055[3];
            std::uint32_t rollover;  // +0x58
            std::uint32_t rollTimes; // +0x5c
            std::uint8_t unknown060[160];
    };

    enum class ItemOwnerType : std::uint8_t
    {
        room = 0,
        user = 1,
        monster = 2
    };

    struct ItemOwnerRecord
    {
            std::uint32_t number;
            std::uint32_t itemNumber;
            ItemOwnerType ownerType;
            std::uint8_t unknown009[3];
            std::uint32_t mapNumber;
            std::uint32_t roomNumber;
            char userName[32];
            std::uint32_t monsterNumber;
            std::uint8_t unknown038[0x48 - 0x38];
    };

    struct RoomRecord
    {
            std::uint32_t mapNumber;
            std::uint32_t roomNumber;
            std::uint8_t unknown008[0x105 - 8];
            char descriptionAt105[0x13a - 0x105];
            char descriptionsAt13A[7][0x47];
            char ansiMapFileAt32B[13];
            std::uint32_t exitRooms[10];
            std::uint16_t exitTypes[10];
            std::uint32_t exitParameters[10];
            std::uint16_t exitStates[10];
            std::uint32_t exitVisibilityAt3B0[10];
            std::uint32_t exitMessages[10];
            std::uint32_t monsterIds[15];
            std::uint16_t roomType;
            std::uint8_t unknown43e[0x440 - 0x43e];
            std::uint32_t shopIdAt440;
            std::uint8_t unknown444[0x462 - 0x444];
            std::uint16_t generatorArgumentAt462;
            std::uint16_t levelOrGeneratorMaximumAt464;
            std::uint8_t unknown466[2];
            std::uint32_t generatorMonsterAt468;
            std::int16_t light; // +0x46c
            std::uint16_t gangShopKeyAbilityValueAt46E;
            std::uint32_t visibleItemIdsAt470[17];
            std::int16_t visibleItemUsesAt4B4[17];
            std::uint8_t unknown4d6[2];
            std::uint32_t hiddenItemIdsAt4D8[15];
            std::int16_t hiddenItemUsesAt514[15];
            std::uint8_t unknown532[2];
            std::uint32_t runicAt534;
            std::uint32_t platinumAt538;
            std::uint32_t goldAt53C;
            std::uint32_t silverAt540;
            std::uint32_t copperAt544;
            std::uint32_t hiddenRunicAt548;
            std::uint32_t hiddenPlatinumAt54C;
            std::uint32_t hiddenGoldAt550;
            std::uint32_t hiddenSilverAt554;
            std::uint32_t hiddenCopperAt558;
            std::uint32_t maximumRegenerationAt55C;
            std::uint16_t generatorOwnerAt560; // MonsterType/group selector
            std::uint16_t lastKilledMinutesAt562;
            std::uint32_t flagsAt564;
            std::uint32_t searchStateAt568;
            // Death and suicide relocation use +0x56c. Normal delayed logout uses
            // the separate field at +0x570.
            std::uint32_t returnRoomOnDeathAt56C;
            std::uint32_t returnRoomOnDisconnectAt570;
            std::int16_t visibleItemDuplicatesAt574[17];
            std::int16_t hiddenItemDuplicatesAt596[15];
            std::uint32_t specialCommandText;
            std::uint8_t unknown5b8[0x5bc - 0x5b8];
            std::int16_t regenerationDelayAt5BC;
            std::int16_t areaMaximumAt5BE;
            std::int16_t areaRecoveryStateAt5C0;
            std::uint8_t unknown5c2[2];
            std::uint32_t areaRecoveryRoomAt5C4;
            std::uint32_t entryMonsterAt5C8;
            std::uint32_t placedItemIdsAt5CC[10];
            std::uint32_t protectedReasonTextAt5F4;
            std::uint8_t dirty; // +0x5f8
            std::uint8_t unknown5f9;
            std::uint16_t picklockFailureSpellAt5FA;
            std::uint8_t unknown5fc[4];
            std::uint32_t spellAt600;
            std::uint8_t unknown604;
            std::uint8_t searcherCount; // +0x605
            std::uint8_t regenerationCountAt606;
            std::uint8_t unknown607;
    };

    struct RaceRecord
    {
            std::uint16_t number;
            char name[30]; // 29-byte VB6 name plus terminator
            std::uint16_t minimumIntellect, minimumWillpower, minimumStrength;
            std::uint16_t minimumHealth, minimumAgility, minimumCharm;
            std::int16_t hitPointBonus;
            std::uint8_t unknown02e[0x32 - 0x2e];
            std::uint16_t abilityIds[10];
            std::uint16_t startingCharacterPoints;
            std::int16_t abilityValues[10]; // +0x48
            std::uint8_t unknown05c[0x62 - 0x5c];
            std::int16_t experienceModifierAt62;
            std::uint8_t dirtyAt64;
            std::uint8_t unknown065;
            std::int16_t maximumIntellect, maximumWillpower, maximumStrength;
            std::int16_t maximumHealth, maximumAgility, maximumCharm;
            std::uint8_t unknown072[0x7e - 0x72];
    };

    struct ClassRecord
    {
            std::uint16_t number;
            char name[30];
            std::int16_t minimumHitPoints;
            std::uint16_t maximumHitPoints;
            std::int16_t experienceModifierAt24;
            std::uint8_t unknown026[0x2c - 0x26];
            std::uint16_t abilityIds[10];
            std::uint16_t magicType;
            std::int16_t magicLevel;
            std::int16_t weaponCategory;
            std::int16_t armourCategory;
            std::uint16_t combatAt48;
            std::int16_t abilityValues[10]; // +0x4a
            std::uint8_t unknown05e[6];
            std::uint32_t titleTextBlock;
            std::uint8_t dirtyAt68;
            std::uint8_t unknown069[0x9c - 0x69];
    };

    struct MonsterRecord
    {
            std::uint32_t number; // 0xffff marks an empty slot
            std::uint32_t templateId;
            std::uint32_t levelAt08;
            std::uint32_t mapNumber;  // +0x0c
            std::uint32_t roomNumber; // +0x10
            std::int16_t slowDrainAt14;
            std::uint16_t energyAt16;
            std::int16_t currentHealthAt18;
            char ownerName[30];
            std::uint32_t previousRoomsAt38[10];
            // Ten generated followers. Native summon ability 12 fills every empty
            // entry with the same newly generated monster number (it does not stop at
            // the first slot).
            std::uint32_t followerMonsterIdsAt60[10];
            std::uint32_t travelDestinationAt88;
            std::uint16_t templateValueAt8C;
            char name[30];
            std::uint32_t equipmentAtAC;
            std::uint32_t equipmentAtB0;
            std::uint32_t equipmentAtB4[10];
            std::int16_t equipmentUsesAtDC[10];
            std::uint32_t runicAtF0;
            std::uint32_t platinumAtF4;
            std::uint32_t goldAtF8;
            std::uint32_t silverAtFC;
            std::uint32_t copperAt100;
            std::int16_t maximumHealthAt104;
            std::int16_t stateAt106; // ownership/summon state
            std::int16_t followChanceAt108;
            std::int16_t armorAt10A;
            std::int16_t defenseRatingAt10C;
            std::uint8_t unknown10e[2];
            std::uint32_t experienceRewardAt110;
            std::uint16_t energyAt114;
            std::uint8_t attackBlockAt116;
            std::uint8_t unknown117[0x120 - 0x117];
            std::uint32_t generatedRoomAt120;
            std::uint8_t lostOwnerTicksAt124;
            std::uint8_t unknown125[3];
            std::uint32_t flagsAt128;
            std::uint16_t kindAt12C;
            std::uint16_t lastAttackerUserAt12E; // -1 between attack updates
            std::int16_t regenerationAt130;
            std::uint16_t slowStateAt132;
            std::uint16_t templateWordAt134;
            std::uint16_t templateWordAt136;
            std::uint8_t templateByteAt138;
            std::uint8_t unknown139[3];
            std::uint32_t templateDwordAt13C;
            std::uint8_t dirty;
            std::uint8_t unknown141[3];
            std::uint32_t slowUpdateStampAt144;
            std::int16_t movementRoleAt148; // 1 leader, 2 follower, 3 immobile
            std::uint16_t activeSpells[5];
            std::int16_t activeSpellValues[5]; // +0x154
            std::int16_t activeSpellRounds[5]; // +0x15e
            std::int16_t dazeRoundsAt168;
            std::uint16_t generatedTimeAt16A;
            std::uint8_t unknown16c[0x190 - 0x16c];
    };

    struct KnownMonsterRecord
    {
            std::uint32_t number;
            std::uint8_t unused004[0x36 - 4];
            char name[30];          // +0x36, VB Name plus terminator
            std::int16_t groupAt54; // VB MonsterRec.Group
            std::uint16_t unknown056;
            std::uint32_t levelAt58;      // VB ExpMulti field
            std::uint16_t generationAt5C; // VB Index field
            std::uint16_t unknown05e;
            std::uint32_t unknownAt60;
            std::uint32_t weaponNumberAt64;
            std::int16_t damageResistanceAt68;
            std::int16_t armorAt6A;
            std::int16_t followGroupAt6C;
            std::int16_t followAt6E;
            std::int16_t magicResistanceAt70;
            std::int16_t backstabDefenseAt72;
            std::uint32_t experienceAt74;
            std::int16_t maximumHitPointsAt78;
            std::uint16_t energyAt7A;
            std::int16_t hitPointRegenerationAt7C;
            std::uint16_t abilityIds[10];
            std::int16_t abilityValues[10]; // +0x92
            std::uint16_t gameLimitAtA6;
            std::uint16_t activeAtA8;
            std::uint16_t typeAtAA;
            std::uint8_t maximumFollowersAtAC;
            std::uint8_t undeadAtAD;
            std::uint16_t alignmentAtAE;
            std::uint16_t unknown0b0;
            std::uint8_t regenerationGroupAtB2;
            std::uint8_t unknown0b3;
            std::uint16_t dateKilledAtB4;
            std::uint16_t timeKilledAtB6;
            std::uint32_t movementMessageAtB8;
            std::uint32_t deathMessageAtBC;
            std::uint32_t itemNumbersAtC0[10];
            std::int16_t itemUsesAtE8[10];
            std::uint8_t itemDropPercentAtFC[10];
            std::uint8_t unknown106[2];
            std::uint32_t runicAt108;
            std::uint32_t platinumAt10C;
            std::uint32_t goldAt110;
            std::uint32_t silverAt114;
            std::uint32_t copperAt118;
            std::uint32_t questionTextAt11C;
            std::int16_t charmLevelAt120;
            std::uint16_t unknown122;
            std::uint32_t descriptionTextAt124;
            std::uint8_t attackTypesAt128[5];
            std::uint8_t unknown12d;

            union
            {
                    std::uint16_t attackAccuracyOrSpellAt12E[5];
                    std::uint16_t attackRatingsAt12E[5]; // compatibility name
            };

            std::uint8_t attackPercentAt138[5];
            std::uint8_t unknown13d;
            std::int16_t attackMinimumDamageAt13E[5];
            std::int16_t attackMaximumDamageAt148[5];
            std::uint16_t unknown152;
            std::uint32_t attackHitMessagesAt154[5];
            std::uint32_t attackDodgeMessagesAt168[5];
            std::uint32_t attackMissMessagesAt17C[5];
            std::int16_t attackEnergyAt190[5];
            std::uint16_t unknown19a;
            std::uint32_t randomEventTextAt19C;
            std::int16_t charmResistanceAt1A0;
            std::uint16_t unknown1a2;
            std::uint16_t attackHitSpellsAt1A4[5];
            std::uint16_t deathSpellAt1AE;
            std::uint16_t activeWordAt1B0;
            std::uint16_t activeWordAt1B2;
            std::uint8_t activeByteAt1B4;
            std::uint8_t unknown1b5[3];
            std::uint32_t activeDwordAt1B8;
            std::uint8_t dirtyAt1BC;
            std::uint8_t unknown1bd;
            std::uint16_t createSpellAt1BE;
            std::uint16_t spellIdsAt1C0[5];
            std::uint8_t spellThresholdsAt1CA[5];
            std::uint8_t spellLevelsAt1CF[5];
            char descriptionsAt1D4[4][0x47];
            std::uint8_t genderAt2F0;
            std::uint8_t unknown2f1[3];
    };

    struct FighterMessages
    {
            char hitToAttacker[82];
            char hitToDefender[82];
            char hitToRoom[92];
            char missToAttacker[82];
            char missToDefender[82];
            char missToRoom[88];
            char weaponName[32];
    };

    union FighterDetailArea
    {
            FighterMessages messages;
            std::uint8_t raw[0x21c];
    };

    // Temporary 0x24c-byte combat representation. The message area contains the
    // three hit strings, three miss strings, and the weapon name in native order.
    struct FighterView
    {
            std::int32_t attackRating;
            std::int32_t defenseRating;
            std::int32_t defenseBonus;
            std::int32_t armor;
            std::int32_t valueAt10;
            std::int32_t valueAt14;
            std::int32_t minimumDamage;
            std::int32_t maximumDamage;
            std::int32_t defensiveChanceAt20;
            std::int32_t unknownAt24;
            FighterDetailArea detailsAt28;
            std::int32_t criticalChance;
            std::int32_t attackerModifierAt248;
    };

    struct PlayerName
    {
            char first[11];
            char last[19];
    };

    struct PlayerRecord
    {
            char bbsName[30]; // account key; character name follows

            union
            {
                    char name[30];            // compatibility view from +0x01e
                    PlayerName characterName; // native FirstName/LastName split
            };

            std::uint32_t legacyExperience;     // +0x03c
            std::uint16_t activeSpells[10];     // +0x40
            std::int16_t activeSpellValues[10]; // +0x54
            std::int16_t activeSpellRounds[10]; // +0x68
            char title[20];
            std::uint16_t raceId;
            std::uint16_t classId;
            std::uint16_t level; // +0x94
            std::uint16_t intellect, willpower, strength, health, agility, charm;
            std::uint16_t effectiveIntellect, effectiveWillpower, effectiveStrength;
            std::uint16_t effectiveHealth, effectiveAgility, effectiveCharm;
            std::uint16_t maximumHitPoints; // +0xae
            std::int16_t healthAtB0;
            std::uint16_t baseMaximumWeight; // +0xb2
            std::uint16_t carriedItemWeight; // +0xb4
            std::uint16_t energyAtB6;        // Energy(0) in the VB6 map
            std::uint16_t energyAtB8;        // meanings still provisional
            std::uint16_t energyAtBA;
            std::uint16_t unknownAtBC; // initialized from dword_482cd4
            std::int16_t spellStateAtBE;
            std::uint16_t magicResistance;     // +0xc0
            std::uint16_t magicResistanceCopy; // +0xc2
            std::uint32_t mapNumber;           // +0x0c4
            std::uint32_t roomNumber;          // +0x0c8
            std::int16_t lightAtCC;
            std::int16_t spellCounterAtCE;
            std::int16_t spellCounterAtD0;
            std::int16_t counterAtD2;
            std::uint8_t toggleAtD4;
            std::uint8_t unknown0d5[0xd8 - 0xd5];
            std::uint32_t inventoryItems[100]; // +0xd8
            std::int16_t inventoryUses[100];   // +0x268
            std::uint8_t maximumKeysAt330;
            std::uint8_t unknown331[3];
            std::uint32_t keyItems[50]; // +0x334
            std::int16_t keyUses[50];   // +0x3fc
            std::uint32_t scriptFlags33To64At460;
            std::uint8_t unknown464[4];
            std::uint16_t hitPointBonusAt468;
            std::uint8_t unknown46a[2];
            std::uint16_t manaBonusAt46C;
            std::uint8_t unknown46e[2];
            std::uint32_t experienceBillions;  // +0x470
            std::uint32_t experienceRemainder; // +0x474
            std::uint8_t maximumKnownSpells;   // +0x478: BYTE, not a word
            std::uint8_t unknown479;
            std::uint16_t knownSpells[100]; // +0x47a
            std::int16_t legalScore;        // +0x542, evil/legal points
            std::int8_t robberyRestrictionAt544;
            std::uint8_t unknown545[0x550 - 0x545];
            std::uint32_t previousMaps[20];
            std::uint32_t previousRooms[20];
            std::uint8_t roomDescriptionModeAt5F0;
            std::uint8_t unknown5f1;
            std::uint16_t groupIdAt5F2;
            std::uint8_t talkModeAt5F4;
            std::uint8_t statlineModeAt5F5;
            std::uint8_t movementBlockAt5F6;
            std::uint8_t unknown5f7;
            std::uint16_t perception, stealth, martialArts, thievery;
            std::uint16_t maximumMana; // +0x600
            std::int16_t currentMana;
            std::uint16_t spellCasting, traps, baseTraps, picklocks;
            std::int16_t tracking;
            std::uint8_t unknown60e[2];
            std::uint32_t runic; // +0x610
            std::uint32_t platinum;
            std::uint32_t gold;
            std::uint32_t silver;
            std::uint32_t copper;
            std::uint32_t weaponHand; // +0x624, not wornItems[0]
            std::uint8_t unknown628[4];
            std::uint32_t wornItems[20]; // +0x62c
            std::int16_t wornItemUsesAt67C[20];
            std::uint16_t autoCombatGateAt6A4; // only native reads test nonzero
            std::int16_t livesRemaining;       // +0x6a6
            std::uint8_t aidRecoveryAt6A8;
            std::uint8_t unknown6a9;
            std::int16_t followingUserAt6AA; // -1 means not following
            std::uint8_t groupRankAt6AC;     // 0 none, 1 front, 2 back
            std::uint8_t unknown6ad;
            std::int16_t groupMembersAt6AE[5]; // -1 means empty
            std::int16_t itemEffectValueAt6B8;
            std::int8_t lightItemSlotAt6BA; // -1 means no active item light
            std::uint8_t delay;             // +0x6bb, wraps at 256
            std::int16_t lightAt6BC;
            std::uint8_t unknown6be[0x6c8 - 0x6be];
            char gangNameAt6C8[20]; // 19-byte VB string plus terminator
            std::uint8_t hairLengthAt6DC;
            std::uint8_t hairColorAt6DD;
            std::uint8_t appearanceByteAt6DE;
            std::uint8_t eyeColorAt6DF;
            std::uint8_t appearanceByteAt6E0;
            std::uint8_t pagingEnabledAt6E1;
            std::uint16_t characterPointsAt6E2;
            char suicidePasswordAt6E4[0x6f0 - 0x6e4];
            std::int32_t sneakBlockAt6F0;
            std::uint16_t flagsAt6F4;     // search 0x10, blind 0x1000
            std::int16_t queuedExitAt6F6; // -1 when no pending movement
            std::int16_t draggedUser;     // +0x6f8, -1 means none
            std::uint16_t characterPointsAt6FA;
            std::uint8_t editedAt6FC;
            std::uint8_t pageCountAt6FD;
            std::uint8_t maximumPagesAt6FE;
            std::uint8_t unknown6ff;
            std::uint16_t flagsAt700; // disconnect 0x2000, hide-from-topten 0x4000
            std::uint8_t messageLimit2At702;
            std::uint8_t messageLimit4At703;
            std::uint8_t messageCount2At704;
            std::uint8_t messageCount4At705;
            std::int16_t publicValueAt706;
            std::int16_t encumbrancePercent;
            std::uint16_t dynamicAt70A; // maximum of abilities 22, 105, 106 (signed)
            std::uint16_t dynamicAt70C; // ability 2
            std::uint16_t dynamicAt70E; // ability 4
            std::uint8_t baseMartialArts;
            std::uint8_t unknown711;
            std::int16_t savedHitPointsAt712;
            std::uint8_t unknown714[0x71c - 0x714];
            std::uint32_t scriptFlags1To32At71C;
            std::int16_t recordVersionAt720;
            std::uint8_t visibilityLevelAt722;
            std::uint8_t autocombatRoomChangeAt723;
            std::uint8_t hitPointBonusAt724;
            std::uint8_t unknown725[0x73a - 0x725];
            std::int16_t abilityIds[30];    // +0x73a, SIGNED in DLL
            std::int16_t abilityValues[30]; // +0x776
            std::uint8_t restTickCounterAt7B2;
            std::uint8_t unknown7b3;
            std::uint16_t martialArtsBonusAt7B4;
            std::uint16_t dynamicAt7B6; // ability 7
            std::uint16_t dynamicAt7B8; // ability 99
            std::uint16_t dynamicAt7BA; // ability 87, successive pairwise averaging
            std::uint16_t dynamicAt7BC; // ability 10
            std::uint16_t dynamicAt7BE; // ability 104
            std::uint32_t characterLifeAt7C0;
            std::uint8_t stateAt7C4;
            std::uint8_t unknown7c5;
            std::int16_t publicValueAt7C6;
            std::uint16_t flagsAt7C8; // meditation 0x0100, dazed 0x0200
            std::uint8_t unknown7ca[2];
            std::uint32_t validationScanPositionAt7CC;
            std::uint8_t colourModeAt7D0;
            std::uint8_t unknown7d1;
            std::uint16_t lastEvilPointSaveDateAt7D2;
            std::uint16_t flagsAt7D4;
            std::uint8_t sex;
            std::uint8_t unknown7d7;
            std::uint16_t dynamicAt7D8; // ability 123
            std::uint16_t dynamicAt7DA; // ability 145
            std::uint32_t raceChangeBaselineAt7DC;
            std::uint16_t permanentValueAt7E0;
            std::uint16_t permanentValueAt7E2;
            std::uint32_t protectionItemAt7E4;
            std::uint16_t protectionUsesAt7E8;
            std::int8_t dazeCountdownAt7EA;
            std::uint8_t meditationTickCounterAt7EB;
    };

#pragma pack(pop)

    static_assert(sizeof(ItemRecord) == 0x430);
    static_assert(sizeof(PlayerName) == 30);
    static_assert(offsetof(ItemRecord, logicalOwnerCountAt2F0) == 0x2f0);
    static_assert(offsetof(ItemRecord, nonDroppableAt428) == 0x428);
    static_assert(offsetof(ItemRecord, discardOnDisconnectAt42C) == 0x42c);
    static_assert(offsetof(ItemRecord, weightAt2F2) == 0x2f2);
    static_assert(offsetof(ItemRecord, gameLimit) == 0x006);
    static_assert(offsetof(ItemRecord, name) == 0xad);
    static_assert(offsetof(ItemRecord, descriptionAt0CB) == 0xcb);
    static_assert(offsetof(ItemRecord, descriptionAt108) == 0x108);
    static_assert(offsetof(ItemRecord, descriptionAt145) == 0x145);
    static_assert(offsetof(ItemRecord, descriptionAt182) == 0x182);
    static_assert(offsetof(ItemRecord, descriptionAt1BF) == 0x1bf);
    static_assert(offsetof(ItemRecord, descriptionAt1FC) == 0x1fc);
    static_assert(offsetof(ItemRecord, allowedClasses) == 0x324);
    static_assert(offsetof(ItemRecord, energyAdditionAt320) == 0x320);
    static_assert(offsetof(ItemRecord, minimumHitAt33E) == 0x33e);
    static_assert(offsetof(ItemRecord, maximumHitAt340) == 0x340);
    static_assert(offsetof(ItemRecord, armourRatingAt342) == 0x342);
    static_assert(offsetof(ItemRecord, allowedRaces) == 0x344);
    static_assert(offsetof(ItemRecord, weaponType) == 0x394);
    static_assert(offsetof(ItemRecord, armourType) == 0x396);
    static_assert(offsetof(ItemRecord, hitMessageAt40C) == 0x40c);
    static_assert(offsetof(ItemRecord, missMessageAt410) == 0x410);
    static_assert(offsetof(ItemRecord, longDescriptionTextAt414) == 0x414);
    static_assert(offsetof(ItemRecord, destructionMessageAt418) == 0x418);
    static_assert(offsetof(ItemRecord, retainAfterUsesAt42A) == 0x42a);
    static_assert(offsetof(ItemRecord, robableAt42B) == 0x42b);
    static_assert(offsetof(ItemRecord, typeAt2F4) == 0x2f4);
    static_assert(offsetof(ItemRecord, equipRequirementAt398) == 0x398);
    static_assert(offsetof(ItemRecord, accuracyAt39A) == 0x39a);
    static_assert(offsetof(ItemRecord, damageResistanceAt39C) == 0x39c);
    static_assert(offsetof(ItemRecord, speedAt3DE) == 0x3de);
    static_assert(offsetof(ItemRecord, abilityIds) == 0x2f6);
    static_assert(offsetof(ItemRecord, abilityValues) == 0x3e2);
    static_assert(offsetof(ItemRecord, dirtyAt3E0) == 0x3e0);
    static_assert(sizeof(SpellRecord) == 0x104);
    static_assert(offsetof(SpellRecord, name) == 2);
    static_assert(offsetof(SpellRecord, description1) == 0x20);
    static_assert(offsetof(SpellRecord, description2) == 0x53);
    static_assert(offsetof(SpellRecord, shortName) == 0xfa);
    static_assert(offsetof(SpellRecord, dirtyAt100) == 0x100);
    static_assert(offsetof(SpellRecord, requiredLevel) == 0xbe);
    static_assert(offsetof(SpellRecord, requiredMagicType) == 0xd6);
    static_assert(offsetof(SpellRecord, requiredMagicLevel) == 0xf4);
    static_assert(offsetof(SpellRecord, abilityValues) == 0xa8);
    static_assert(offsetof(SpellRecord, abilityIds) == 0xd8);
    static_assert(offsetof(SpellRecord, typeAtC4) == 0xc4);
    static_assert(offsetof(SpellRecord, flagsAtA4) == 0xa4);
    static_assert(offsetof(SpellRecord, targetTypeAtCC) == 0xcc);
    static_assert(offsetof(SpellRecord, minimumValueAtC0) == 0xc0);
    static_assert(offsetof(SpellRecord, maximumValueAtC2) == 0xc2);
    static_assert(offsetof(SpellRecord, durationAtCE) == 0xce);
    static_assert(offsetof(SpellRecord, modifierTypeAtD0) == 0xd0);
    static_assert(offsetof(SpellRecord, durationLevelCapAtA2) == 0xa2);
    static_assert(offsetof(SpellRecord, maximumIncreaseAtF2) == 0xf2);
    static_assert(offsetof(SpellRecord, levelsPerMaximumIncreaseAtF3) == 0xf3);
    static_assert(offsetof(SpellRecord, minimumIncreaseAtF6) == 0xf6);
    static_assert(offsetof(SpellRecord, levelsPerMinimumIncreaseAtF7) == 0xf7);
    static_assert(offsetof(MonsterRecord, followerMonsterIdsAt60) == 0x60);
    static_assert(offsetof(MonsterRecord, travelDestinationAt88) == 0x88);
    static_assert(sizeof(ClassRecord) == 0x9c);
    static_assert(offsetof(ClassRecord, combatAt48) == 0x48);
    static_assert(sizeof(ShopRecord) == 0x1f8);
    static_assert(offsetof(ShopRecord, name) == 0x004);
    static_assert(offsetof(ShopRecord, descriptionsAt2C) == 0x02c);
    static_assert(offsetof(ShopRecord, typeAtCC) == 0x0cc);
    static_assert(offsetof(ShopRecord, itemIds) == 0xd8);
    static_assert(offsetof(ShopRecord, currentStock) == 0x150);
    static_assert(offsetof(ShopRecord, restockIntervalMinutes) == 0x178);
    static_assert(offsetof(ShopRecord, restockAmounts) == 0x1a0);
    static_assert(offsetof(ShopRecord, restockChances) == 0x1c8);
    static_assert(offsetof(ShopRecord, gangLeaderAccountAt128) == 0x128);
    static_assert(offsetof(ShopRecord, dirtyAt1DC) == 0x1dc);
    static_assert(sizeof(BankbookRecord) == 0x4c);
    static_assert(offsetof(BankbookRecord, shopNumber) == 0x20);
    static_assert(offsetof(BankbookRecord, cash) == 0x24);
    static_assert(offsetof(BankbookRecord, loanBalance) == 0x28);
    static_assert(offsetof(BankbookRecord, dirty) == 0x2c);
    static_assert(sizeof(GangRecord) == 0x100);
    static_assert(offsetof(GangRecord, experience) == 0x28);
    static_assert(offsetof(GangRecord, leader) == 0x2c);
    static_assert(offsetof(GangRecord, flagsAt50) == 0x50);
    static_assert(offsetof(GangRecord, dirty) == 0x54);
    static_assert(sizeof(ItemOwnerRecord) == 0x48);
    static_assert(offsetof(ItemOwnerRecord, ownerType) == 8);
    static_assert(offsetof(ItemOwnerRecord, mapNumber) == 0x0c);
    static_assert(offsetof(ItemOwnerRecord, roomNumber) == 0x10);
    static_assert(offsetof(ItemOwnerRecord, userName) == 0x14);
    static_assert(offsetof(ItemOwnerRecord, monsterNumber) == 0x34);
    static_assert(sizeof(RoomRecord) == 0x608);
    static_assert(offsetof(RoomRecord, mapNumber) == 0);
    static_assert(offsetof(RoomRecord, roomNumber) == 4);
    static_assert(offsetof(RoomRecord, descriptionsAt13A) == 0x13a);
    static_assert(offsetof(RoomRecord, ansiMapFileAt32B) == 0x32b);
    static_assert(offsetof(RoomRecord, exitRooms) == 0x338);
    static_assert(offsetof(RoomRecord, exitTypes) == 0x360);
    static_assert(offsetof(RoomRecord, exitParameters) == 0x374);
    static_assert(offsetof(RoomRecord, exitStates) == 0x39c);
    static_assert(offsetof(RoomRecord, returnRoomOnDisconnectAt570) == 0x570);
    static_assert(offsetof(RoomRecord, returnRoomOnDeathAt56C) == 0x56c);
    static_assert(offsetof(RoomRecord, exitVisibilityAt3B0) == 0x3b0);
    static_assert(offsetof(RoomRecord, exitMessages) == 0x3d8);
    static_assert(offsetof(RoomRecord, roomType) == 0x43c);
    static_assert(offsetof(RoomRecord, shopIdAt440) == 0x440);
    static_assert(offsetof(RoomRecord, generatorArgumentAt462) == 0x462);
    static_assert(offsetof(RoomRecord, levelOrGeneratorMaximumAt464) == 0x464);
    static_assert(offsetof(RoomRecord, generatorMonsterAt468) == 0x468);
    static_assert(offsetof(RoomRecord, runicAt534) == 0x534);
    static_assert(offsetof(RoomRecord, copperAt544) == 0x544);
    static_assert(offsetof(RoomRecord, hiddenRunicAt548) == 0x548);
    static_assert(offsetof(RoomRecord, hiddenCopperAt558) == 0x558);
    static_assert(offsetof(RoomRecord, flagsAt564) == 0x564);
    static_assert(offsetof(RoomRecord, generatorOwnerAt560) == 0x560);
    static_assert(offsetof(RoomRecord, specialCommandText) == 0x5b4);
    static_assert(offsetof(RoomRecord, areaRecoveryStateAt5C0) == 0x5c0);
    static_assert(offsetof(RoomRecord, areaRecoveryRoomAt5C4) == 0x5c4);
    static_assert(offsetof(RoomRecord, entryMonsterAt5C8) == 0x5c8);
    static_assert(offsetof(RoomRecord, protectedReasonTextAt5F4) == 0x5f4);
    static_assert(offsetof(RoomRecord, spellAt600) == 0x600);
    static_assert(offsetof(RoomRecord, monsterIds) == 0x400);
    static_assert(offsetof(RoomRecord, light) == 0x46c);
    static_assert(offsetof(RoomRecord, searchStateAt568) == 0x568);
    static_assert(offsetof(RoomRecord, dirty) == 0x5f8);
    static_assert(offsetof(RoomRecord, picklockFailureSpellAt5FA) == 0x5fa);
    static_assert(offsetof(RoomRecord, searcherCount) == 0x605);
    static_assert(offsetof(RoomRecord, regenerationCountAt606) == 0x606);
    static_assert(sizeof(RaceRecord) == 0x7e);
    static_assert(offsetof(RaceRecord, name) == 2);
    static_assert(offsetof(RaceRecord, minimumIntellect) == 0x20);
    static_assert(offsetof(RaceRecord, startingCharacterPoints) == 0x46);
    static_assert(offsetof(RaceRecord, hitPointBonus) == 0x2c);
    static_assert(offsetof(RaceRecord, abilityIds) == 0x32);
    static_assert(offsetof(RaceRecord, abilityValues) == 0x48);
    static_assert(offsetof(RaceRecord, dirtyAt64) == 0x64);
    static_assert(offsetof(RaceRecord, experienceModifierAt62) == 0x62);
    static_assert(offsetof(RaceRecord, maximumIntellect) == 0x66);
    static_assert(offsetof(RaceRecord, maximumStrength) == 0x6a);
    static_assert(offsetof(RaceRecord, maximumCharm) == 0x70);
    static_assert(sizeof(ClassRecord) == 0x9c);
    static_assert(offsetof(ClassRecord, name) == 2);
    static_assert(offsetof(ClassRecord, maximumHitPoints) == 0x22);
    static_assert(offsetof(ClassRecord, experienceModifierAt24) == 0x24);
    static_assert(offsetof(ClassRecord, titleTextBlock) == 0x64);
    static_assert(offsetof(ClassRecord, minimumHitPoints) == 0x20);
    static_assert(offsetof(ClassRecord, magicType) == 0x40);
    static_assert(offsetof(ClassRecord, magicLevel) == 0x42);
    static_assert(offsetof(ClassRecord, weaponCategory) == 0x44);
    static_assert(offsetof(ClassRecord, armourCategory) == 0x46);
    static_assert(offsetof(ClassRecord, abilityIds) == 0x2c);
    static_assert(offsetof(ClassRecord, abilityValues) == 0x4a);
    static_assert(offsetof(ClassRecord, dirtyAt68) == 0x68);
    static_assert(sizeof(MonsterRecord) == 0x190);
    static_assert(offsetof(MonsterRecord, energyAt16) == 0x16);
    static_assert(offsetof(MonsterRecord, slowDrainAt14) == 0x14);
    static_assert(offsetof(MonsterRecord, levelAt08) == 0x08);
    static_assert(offsetof(MonsterRecord, currentHealthAt18) == 0x18);
    static_assert(offsetof(MonsterRecord, maximumHealthAt104) == 0x104);
    static_assert(offsetof(MonsterRecord, stateAt106) == 0x106);
    static_assert(offsetof(MonsterRecord, followChanceAt108) == 0x108);
    static_assert(offsetof(MonsterRecord, armorAt10A) == 0x10a);
    static_assert(offsetof(MonsterRecord, defenseRatingAt10C) == 0x10c);
    static_assert(offsetof(MonsterRecord, experienceRewardAt110) == 0x110);
    static_assert(offsetof(MonsterRecord, energyAt114) == 0x114);
    static_assert(offsetof(MonsterRecord, lastAttackerUserAt12E) == 0x12e);
    static_assert(offsetof(MonsterRecord, dirty) == 0x140);
    static_assert(offsetof(MonsterRecord, templateId) == 4);
    static_assert(offsetof(MonsterRecord, mapNumber) == 0x0c);
    static_assert(offsetof(MonsterRecord, roomNumber) == 0x10);
    static_assert(offsetof(MonsterRecord, ownerName) == 0x1a);
    static_assert(offsetof(MonsterRecord, previousRoomsAt38) == 0x38);
    static_assert(offsetof(MonsterRecord, travelDestinationAt88) == 0x88);
    static_assert(offsetof(MonsterRecord, templateValueAt8C) == 0x8c);
    static_assert(offsetof(MonsterRecord, name) == 0x8e);
    static_assert(offsetof(MonsterRecord, attackBlockAt116) == 0x116);
    static_assert(offsetof(MonsterRecord, flagsAt128) == 0x128);
    static_assert(offsetof(MonsterRecord, lostOwnerTicksAt124) == 0x124);
    static_assert(offsetof(MonsterRecord, generatedRoomAt120) == 0x120);
    static_assert(offsetof(MonsterRecord, kindAt12C) == 0x12c);
    static_assert(offsetof(MonsterRecord, regenerationAt130) == 0x130);
    static_assert(offsetof(MonsterRecord, slowStateAt132) == 0x132);
    static_assert(offsetof(MonsterRecord, templateWordAt134) == 0x134);
    static_assert(offsetof(MonsterRecord, templateWordAt136) == 0x136);
    static_assert(offsetof(MonsterRecord, templateByteAt138) == 0x138);
    static_assert(offsetof(MonsterRecord, templateDwordAt13C) == 0x13c);
    static_assert(offsetof(MonsterRecord, slowUpdateStampAt144) == 0x144);
    static_assert(offsetof(MonsterRecord, movementRoleAt148) == 0x148);
    static_assert(offsetof(MonsterRecord, equipmentAtAC) == 0xac);
    static_assert(offsetof(MonsterRecord, equipmentAtB0) == 0xb0);
    static_assert(offsetof(MonsterRecord, equipmentAtB4) == 0xb4);
    static_assert(offsetof(MonsterRecord, equipmentUsesAtDC) == 0xdc);
    static_assert(offsetof(MonsterRecord, runicAtF0) == 0xf0);
    static_assert(offsetof(MonsterRecord, copperAt100) == 0x100);
    static_assert(offsetof(MonsterRecord, activeSpells) == 0x14a);
    static_assert(offsetof(MonsterRecord, activeSpellValues) == 0x154);
    static_assert(offsetof(MonsterRecord, activeSpellRounds) == 0x15e);
    static_assert(offsetof(MonsterRecord, dazeRoundsAt168) == 0x168);
    static_assert(offsetof(MonsterRecord, generatedTimeAt16A) == 0x16a);
    static_assert(sizeof(KnownMonsterRecord) == 0x2f4);
    static_assert(offsetof(KnownMonsterRecord, number) == 0);
    static_assert(offsetof(KnownMonsterRecord, name) == 0x36);
    static_assert(offsetof(KnownMonsterRecord, groupAt54) == 0x54);
    static_assert(offsetof(KnownMonsterRecord, levelAt58) == 0x58);
    static_assert(offsetof(KnownMonsterRecord, generationAt5C) == 0x5c);
    static_assert(offsetof(KnownMonsterRecord, maximumHitPointsAt78) == 0x78);
    static_assert(offsetof(KnownMonsterRecord, backstabDefenseAt72) == 0x72);
    static_assert(offsetof(KnownMonsterRecord, attackAccuracyOrSpellAt12E) == 0x12e);
    static_assert(offsetof(KnownMonsterRecord, attackRatingsAt12E) == 0x12e);
    static_assert(offsetof(KnownMonsterRecord, attackMinimumDamageAt13E) == 0x13e);
    static_assert(offsetof(KnownMonsterRecord, attackMaximumDamageAt148) == 0x148);
    static_assert(offsetof(KnownMonsterRecord, attackEnergyAt190) == 0x190);
    static_assert(offsetof(KnownMonsterRecord, alignmentAtAE) == 0xae);
    static_assert(offsetof(KnownMonsterRecord, questionTextAt11C) == 0x11c);
    static_assert(offsetof(KnownMonsterRecord, randomEventTextAt19C) == 0x19c);
    static_assert(offsetof(KnownMonsterRecord, deathSpellAt1AE) == 0x1ae);
    static_assert(offsetof(KnownMonsterRecord, activeWordAt1B0) == 0x1b0);
    static_assert(offsetof(KnownMonsterRecord, activeWordAt1B2) == 0x1b2);
    static_assert(offsetof(KnownMonsterRecord, activeByteAt1B4) == 0x1b4);
    static_assert(offsetof(KnownMonsterRecord, activeDwordAt1B8) == 0x1b8);
    static_assert(offsetof(KnownMonsterRecord, dirtyAt1BC) == 0x1bc);
    static_assert(offsetof(KnownMonsterRecord, createSpellAt1BE) == 0x1be);
    static_assert(offsetof(KnownMonsterRecord, spellIdsAt1C0) == 0x1c0);
    static_assert(offsetof(KnownMonsterRecord, spellThresholdsAt1CA) == 0x1ca);
    static_assert(offsetof(KnownMonsterRecord, spellLevelsAt1CF) == 0x1cf);
    static_assert(offsetof(KnownMonsterRecord, abilityIds) == 0x7e);
    static_assert(offsetof(KnownMonsterRecord, abilityValues) == 0x92);
    static_assert(offsetof(KnownMonsterRecord, descriptionsAt1D4) == 0x1d4);
    static_assert(offsetof(KnownMonsterRecord, genderAt2F0) == 0x2f0);
    static_assert(sizeof(FighterView) == 0x24c);
    static_assert(offsetof(FighterView, minimumDamage) == 0x18);
    static_assert(offsetof(FighterView, maximumDamage) == 0x1c);
    static_assert(offsetof(FighterView, defensiveChanceAt20) == 0x20);
    static_assert(offsetof(FighterView, unknownAt24) == 0x24);
    static_assert(offsetof(FighterView, detailsAt28) == 0x28);
    static_assert(offsetof(FighterMessages, hitToDefender) == 0x52);
    static_assert(offsetof(FighterMessages, hitToRoom) == 0xa4);
    static_assert(offsetof(FighterMessages, missToAttacker) == 0x100);
    static_assert(offsetof(FighterMessages, missToDefender) == 0x152);
    static_assert(offsetof(FighterMessages, missToRoom) == 0x1a4);
    static_assert(offsetof(FighterMessages, weaponName) == 0x1fc);
    static_assert(offsetof(FighterView, criticalChance) == 0x244);
    static_assert(offsetof(FighterView, attackerModifierAt248) == 0x248);
    static_assert(sizeof(PlayerRecord) == 0x7ec);
    static_assert(offsetof(PlayerRecord, title) == 0x7c);
    static_assert(offsetof(PlayerRecord, activeSpellRounds) == 0x68);
    static_assert(offsetof(PlayerRecord, characterPointsAt6E2) == 0x6e2);
    static_assert(offsetof(PlayerRecord, characterPointsAt6FA) == 0x6fa);
    static_assert(offsetof(PlayerRecord, sex) == 0x7d6);
    static_assert(offsetof(PlayerRecord, movementBlockAt5F6) == 0x5f6);
    static_assert(offsetof(PlayerRecord, roomDescriptionModeAt5F0) == 0x5f0);
    static_assert(offsetof(PlayerRecord, groupIdAt5F2) == 0x5f2);
    static_assert(offsetof(PlayerRecord, talkModeAt5F4) == 0x5f4);
    static_assert(offsetof(PlayerRecord, statlineModeAt5F5) == 0x5f5);
    static_assert(offsetof(PlayerRecord, toggleAtD4) == 0xd4);
    static_assert(offsetof(PlayerRecord, previousMaps) == 0x550);
    static_assert(offsetof(PlayerRecord, previousRooms) == 0x5a0);
    static_assert(offsetof(PlayerRecord, savedHitPointsAt712) == 0x712);
    static_assert(offsetof(PlayerRecord, autocombatRoomChangeAt723) == 0x723);
    static_assert(offsetof(PlayerRecord, legalScore) == 0x542);
    static_assert(offsetof(PlayerRecord, lastEvilPointSaveDateAt7D2) == 0x7d2);
    static_assert(offsetof(PlayerRecord, robberyRestrictionAt544) == 0x544);
    static_assert(offsetof(PlayerRecord, level) == 0x94);
    static_assert(offsetof(PlayerRecord, health) == 0x9c);
    static_assert(offsetof(PlayerRecord, effectiveIntellect) == 0xa2);
    static_assert(offsetof(PlayerRecord, effectiveWillpower) == 0xa4);
    static_assert(offsetof(PlayerRecord, effectiveStrength) == 0xa6);
    static_assert(offsetof(PlayerRecord, effectiveAgility) == 0xaa);
    static_assert(offsetof(PlayerRecord, effectiveCharm) == 0xac);
    static_assert(offsetof(PlayerRecord, maximumHitPoints) == 0xae);
    static_assert(offsetof(PlayerRecord, magicResistance) == 0xc0);
    static_assert(offsetof(PlayerRecord, spellStateAtBE) == 0xbe);
    static_assert(offsetof(PlayerRecord, spellCounterAtCE) == 0xce);
    static_assert(offsetof(PlayerRecord, spellCounterAtD0) == 0xd0);
    static_assert(offsetof(PlayerRecord, counterAtD2) == 0xd2);
    static_assert(offsetof(PlayerRecord, hitPointBonusAt468) == 0x468);
    static_assert(offsetof(PlayerRecord, manaBonusAt46C) == 0x46c);
    static_assert(offsetof(PlayerRecord, perception) == 0x5f8);
    static_assert(offsetof(PlayerRecord, stealth) == 0x5fa);
    static_assert(offsetof(PlayerRecord, martialArts) == 0x5fc);
    static_assert(offsetof(PlayerRecord, thievery) == 0x5fe);
    static_assert(offsetof(PlayerRecord, maximumMana) == 0x600);
    static_assert(offsetof(PlayerRecord, currentMana) == 0x602);
    static_assert(offsetof(PlayerRecord, spellCasting) == 0x604);
    static_assert(offsetof(PlayerRecord, traps) == 0x606);
    static_assert(offsetof(PlayerRecord, baseTraps) == 0x608);
    static_assert(offsetof(PlayerRecord, picklocks) == 0x60a);
    static_assert(offsetof(PlayerRecord, tracking) == 0x60c);
    static_assert(offsetof(PlayerRecord, baseMartialArts) == 0x710);
    static_assert(offsetof(PlayerRecord, hitPointBonusAt724) == 0x724);
    static_assert(offsetof(PlayerRecord, martialArtsBonusAt7B4) == 0x7b4);
    static_assert(offsetof(PlayerRecord, dynamicAt70A) == 0x70a);
    static_assert(offsetof(PlayerRecord, dynamicAt70C) == 0x70c);
    static_assert(offsetof(PlayerRecord, dynamicAt70E) == 0x70e);
    static_assert(offsetof(PlayerRecord, dynamicAt7B6) == 0x7b6);
    static_assert(offsetof(PlayerRecord, dynamicAt7B8) == 0x7b8);
    static_assert(offsetof(PlayerRecord, dynamicAt7BA) == 0x7ba);
    static_assert(offsetof(PlayerRecord, dynamicAt7BC) == 0x7bc);
    static_assert(offsetof(PlayerRecord, dynamicAt7BE) == 0x7be);
    static_assert(offsetof(PlayerRecord, flagsAt7C8) == 0x7c8);
    static_assert(offsetof(PlayerRecord, restTickCounterAt7B2) == 0x7b2);
    static_assert(offsetof(PlayerRecord, dazeCountdownAt7EA) == 0x7ea);
    static_assert(offsetof(PlayerRecord, meditationTickCounterAt7EB) == 0x7eb);
    static_assert(offsetof(PlayerRecord, recordVersionAt720) == 0x720);
    static_assert(offsetof(PlayerRecord, raceChangeBaselineAt7DC) == 0x7dc);
    static_assert(offsetof(PlayerRecord, dynamicAt7D8) == 0x7d8);
    static_assert(offsetof(PlayerRecord, dynamicAt7DA) == 0x7da);
    static_assert(offsetof(PlayerRecord, name) == 0x1e);
    static_assert(offsetof(PlayerRecord, bbsName) == 0);
    static_assert(offsetof(PlayerRecord, protectionItemAt7E4) == 0x7e4);
    static_assert(offsetof(PlayerRecord, protectionUsesAt7E8) == 0x7e8);
    static_assert(offsetof(PlayerRecord, activeSpells) == 0x40);
    static_assert(offsetof(PlayerRecord, activeSpellValues) == 0x54);
    static_assert(offsetof(PlayerRecord, raceId) == 0x90);
    static_assert(offsetof(PlayerRecord, classId) == 0x92);
    static_assert(offsetof(PlayerRecord, inventoryItems) == 0xd8);
    static_assert(offsetof(PlayerRecord, inventoryUses) == 0x268);
    static_assert(offsetof(PlayerRecord, maximumKeysAt330) == 0x330);
    static_assert(offsetof(PlayerRecord, keyItems) == 0x334);
    static_assert(offsetof(PlayerRecord, keyUses) == 0x3fc);
    static_assert(offsetof(PlayerRecord, abilityIds) == 0x73a);
    static_assert(offsetof(PlayerRecord, abilityValues) == 0x776);
    static_assert(offsetof(PlayerRecord, healthAtB0) == 0xb0);
    static_assert(offsetof(PlayerRecord, baseMaximumWeight) == 0xb2);
    static_assert(offsetof(PlayerRecord, carriedItemWeight) == 0xb4);
    static_assert(offsetof(PlayerRecord, maximumKnownSpells) == 0x478);
    static_assert(offsetof(PlayerRecord, sneakBlockAt6F0) == 0x6f0);
    static_assert(offsetof(PlayerRecord, encumbrancePercent) == 0x708);
    static_assert(offsetof(PlayerRecord, mapNumber) == 0xc4);
    static_assert(offsetof(PlayerRecord, roomNumber) == 0xc8);
    static_assert(offsetof(PlayerRecord, lightAtCC) == 0xcc);
    static_assert(offsetof(PlayerRecord, lightAt6BC) == 0x6bc);
    static_assert(offsetof(PlayerRecord, flagsAt6F4) == 0x6f4);
    static_assert(offsetof(PlayerRecord, itemEffectValueAt6B8) == 0x6b8);
    static_assert(offsetof(PlayerRecord, queuedExitAt6F6) == 0x6f6);
    static_assert(offsetof(PlayerRecord, draggedUser) == 0x6f8);
    static_assert(offsetof(PlayerRecord, flagsAt700) == 0x700);
    static_assert(offsetof(PlayerRecord, editedAt6FC) == 0x6fc);
    static_assert(offsetof(PlayerRecord, messageLimit2At702) == 0x702);
    static_assert(offsetof(PlayerRecord, messageLimit4At703) == 0x703);
    static_assert(offsetof(PlayerRecord, messageCount2At704) == 0x704);
    static_assert(offsetof(PlayerRecord, messageCount4At705) == 0x705);
    static_assert(offsetof(PlayerRecord, suicidePasswordAt6E4) == 0x6e4);
    static_assert(offsetof(PlayerRecord, legacyExperience) == 0x3c);
    static_assert(offsetof(PlayerRecord, energyAtB6) == 0xb6);
    static_assert(offsetof(PlayerRecord, energyAtB8) == 0xb8);
    static_assert(offsetof(PlayerRecord, energyAtBA) == 0xba);
    static_assert(offsetof(PlayerRecord, unknownAtBC) == 0xbc);
    static_assert(offsetof(PlayerRecord, experienceBillions) == 0x470);
    static_assert(offsetof(PlayerRecord, experienceRemainder) == 0x474);
    static_assert(offsetof(PlayerRecord, knownSpells) == 0x47a);
    static_assert(offsetof(PlayerRecord, runic) == 0x610);
    static_assert(offsetof(PlayerRecord, wornItems) == 0x62c);
    static_assert(offsetof(PlayerRecord, wornItemUsesAt67C) == 0x67c);
    static_assert(offsetof(PlayerRecord, delay) == 0x6bb);
    static_assert(offsetof(PlayerRecord, lightItemSlotAt6BA) == 0x6ba);
    static_assert(offsetof(PlayerRecord, gangNameAt6C8) == 0x6c8);
    static_assert(offsetof(PlayerRecord, livesRemaining) == 0x6a6);
    static_assert(offsetof(PlayerRecord, autoCombatGateAt6A4) == 0x6a4);
    static_assert(offsetof(PlayerRecord, aidRecoveryAt6A8) == 0x6a8);
    static_assert(offsetof(PlayerRecord, followingUserAt6AA) == 0x6aa);
    static_assert(offsetof(PlayerRecord, groupRankAt6AC) == 0x6ac);
    static_assert(offsetof(PlayerRecord, groupMembersAt6AE) == 0x6ae);
    static_assert(offsetof(PlayerRecord, hairLengthAt6DC) == 0x6dc);
    static_assert(offsetof(PlayerRecord, pagingEnabledAt6E1) == 0x6e1);
    static_assert(offsetof(PlayerRecord, pageCountAt6FD) == 0x6fd);
    static_assert(offsetof(PlayerRecord, maximumPagesAt6FE) == 0x6fe);
    static_assert(offsetof(PlayerRecord, publicValueAt706) == 0x706);
    static_assert(offsetof(PlayerRecord, characterLifeAt7C0) == 0x7c0);
    static_assert(offsetof(PlayerRecord, publicValueAt7C6) == 0x7c6);
    static_assert(offsetof(PlayerRecord, validationScanPositionAt7CC) == 0x7cc);
    static_assert(offsetof(PlayerRecord, scriptFlags33To64At460) == 0x460);
    static_assert(offsetof(PlayerRecord, scriptFlags1To32At71C) == 0x71c);
    static_assert(offsetof(PlayerRecord, stateAt7C4) == 0x7c4);
    static_assert(offsetof(PlayerRecord, flagsAt7D4) == 0x7d4);
    static_assert(offsetof(PlayerRecord, colourModeAt7D0) == 0x7d0);
    static_assert(offsetof(PlayerRecord, visibilityLevelAt722) == 0x722);
    static_assert(offsetof(PlayerRecord, permanentValueAt7E0) == 0x7e0);
    static_assert(offsetof(PlayerRecord, permanentValueAt7E2) == 0x7e2);
    static_assert(offsetof(ItemRecord, defaultUsesAt31E) == 0x31e);
    static_assert(offsetof(ItemRecord, baseCostAt322) == 0x322);
    static_assert(offsetof(ItemRecord, armourRatingAt342) == 0x342);
    static_assert(offsetof(ItemRecord, damageResistanceAt39C) == 0x39c);
    static_assert(offsetof(ItemRecord, visibilityAt39E) == 0x39e);
    static_assert(offsetof(ItemRecord, openRunicAt3B0) == 0x3b0);
    static_assert(offsetof(ItemRecord, openCopperAt3C0) == 0x3c0);
    static_assert(offsetof(ItemRecord, currencyIndexAt429) == 0x429);
    static_assert(offsetof(ItemRecord, minimumStrengthAt3A0) == 0x3a0);
    static_assert(offsetof(RoomRecord, visibleItemIdsAt470) == 0x470);
    static_assert(offsetof(RoomRecord, gangShopKeyAbilityValueAt46E) == 0x46e);
    static_assert(offsetof(ShopRecord, markupPercentAtD2) == 0xd2);
    static_assert(offsetof(ShopRecord, trainingClassAtD6) == 0xd6);
    static_assert(offsetof(RoomRecord, visibleItemUsesAt4B4) == 0x4b4);
    static_assert(offsetof(RoomRecord, hiddenItemIdsAt4D8) == 0x4d8);
    static_assert(offsetof(RoomRecord, hiddenItemUsesAt514) == 0x514);
    static_assert(offsetof(RoomRecord, visibleItemDuplicatesAt574) == 0x574);
    static_assert(offsetof(RoomRecord, hiddenItemDuplicatesAt596) == 0x596);
    static_assert(offsetof(RoomRecord, specialCommandText) == 0x5b4);
    static_assert(offsetof(RoomRecord, dirty) == 0x5f8);

} // namespace wccmmud

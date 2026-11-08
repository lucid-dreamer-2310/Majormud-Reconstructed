#pragma once

#include "auxiliary_caches.hpp"
#include "character_methods.hpp"
#include "create_player_methods.hpp"
#include "equipment_methods.hpp"
#include "experience_level_methods.hpp"
#include "persistent_info.hpp"
#include "spell_effect_methods.hpp"

#include <cstdint>

namespace wccmmud
{

struct LoadPlayerSettings
{
        std::uint32_t normalStartRoom = 0x88d; // DAT_00482cfc after init
        std::uint32_t evilStartRoom = 0x8e;    // DAT_00482d00 after init
        std::uint8_t defaultMessageLimit = 1;  // DAT_00482d2c
};

struct LoadPlayerServices
{
        DynamicPlayerStats &dynamicStats;
        TextBlockTable &textBlocks;
        GenericRecordStore &genericRecords;
        BankbookCache &bankbooks;
        GangCache &gangs;
        RecordDatabase &database;
        EquipmentUseState &equipmentState;
};

class LoadPlayerRuntime : public PlayerRecords,
                          public SpellRecords,
                          public RaceRecords,
                          public ClassRecords,
                          public ItemRecords,
                          public UserAbilities,
                          public CharacterRuntime,
                          public SpellUpkeepRuntime,
                          public BufferedGameOutput,
                          public PermanentAliasTarget
{
    public:
        // Semantic boundary for dfaSetBlk(player), dfaAcqLock(player, uacoff(user),
        // 0, 5, 0), and dfaRstBlk. Return the original signed AX result.
        virtual std::int16_t acquirePlayerLock(int user, PlayerRecord &player) = 0;
        virtual bool hasAccountRecord(int user) const = 0;
        virtual PlayerCreationScratch &playerRuntimeScratch(int user) = 0;
        virtual std::uint16_t today() = 0;
        virtual bool addonIsAvailable(std::uint32_t mapNumber) = 0;
};

// Original load_player's reset of following, party slots/rank, and queued
// movement before processing deferred notices.
void clear_load_player_transient_party_state(PlayerRecord &player);

// Original load_player's notification step after transient party clearing.
// Also used by the standalone login boundary until its full native/WG load
// pipeline can be hosted.
void process_load_player_deferred_notifications(PlayerRecord &player, int user, BufferedGameOutput &output);

// Native load_player's item-backed active-light check before gang validation.
void validate_load_player_active_light(PlayerRecord &player, ItemRecords &items);

// Native load_player's gang existence/disband check after active-light
// validation, reused by the standalone account login boundary.
void validate_load_player_gang(PlayerRecord &player, int user, GangCache &gangs, BufferedGameOutput &output);

// The original load_player sequence after record acquisition and before
// version/stat migration. Shared with the standalone account boundary.
void run_load_player_pre_stat_migration(PlayerRecord &player, int user, ClassRecords &classes, RaceRecords &races,
                                        ItemRecords &items, GangCache &gangs, BufferedGameOutput &output,
                                        LoadPlayerSettings settings = {});

// 00415084, exported as _load_player. Zero means the player/account lookup or
// Btrieve lock failed; otherwise the exact dfaAcqLock AX value is returned.
std::int16_t load_player(int user, LoadPlayerServices services, LoadPlayerRuntime &runtime,
                         LoadPlayerSettings settings = {});

} // namespace wccmmud

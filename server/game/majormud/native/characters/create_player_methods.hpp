#pragma once

#include "persistent_info.hpp"

#include <cstddef>
#include <cstdint>

namespace wccmmud
{

    // These values are stored in DWORD globals by init__wccmmud. create_player
    // reads only the low word of the first three globals.
    struct NewPlayerDefaults
    {
            std::uint32_t maximumHitPoints = 20;
            std::uint32_t energy = 1000;
            std::uint32_t unknownAtBC = 125;
            std::uint32_t startingRoom = 0x85c;
    };

#pragma pack(push, 1)

    struct PlayerCreationScratch
    {
            std::uint32_t valueAt00;
            std::uint32_t valueAt04;
            std::uint32_t valueAt08;
            std::uint8_t unknown0c[0x9c - 0x0c];
            std::uint32_t valueAt9C;
            std::uint8_t unknownA0[0xc0 - 0xa0];
    };

#pragma pack(pop)

    static_assert(sizeof(PlayerCreationScratch) == 0xc0);
    static_assert(offsetof(PlayerCreationScratch, valueAt9C) == 0x9c);

    class CreatePlayerRuntime : public PlayerRecords, public PermanentInfoRuntime
    {
        public:
            // Semantic adapter for uacoff(user). The returned pointer may be null and
            // must remain valid for the duration of create_player.
            virtual const char *accountName(int user) = 0;
            virtual PlayerCreationScratch &creationScratch(int user) = 0;

            // Verified children reached through this runtime by default; the original-DLL runner records them.
            virtual std::int16_t savedEvilPoints(const char *account, GenericRecordStore &genericRecords)
            {
                return get_saved_evil_points(account, genericRecords);
            }

            virtual void updateWithPermanentInfo(PlayerRecord &player, GenericRecordStore &genericRecords)
            {
                update_user_with_permanent_info(&player, genericRecords, *this);
            }
    };

    // 0x00416234, exported as _create_player.
    void create_player(int user, GenericRecordStore &genericRecords, CreatePlayerRuntime &runtime,
                       NewPlayerDefaults defaults = {});

} // namespace wccmmud

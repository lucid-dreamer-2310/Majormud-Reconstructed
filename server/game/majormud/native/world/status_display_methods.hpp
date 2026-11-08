#pragma once

#include "equipment_methods.hpp"
#include "record_caches.hpp"

namespace wccmmud
{

class StatusDisplayRuntime : public BufferedGameOutput,
                             public PlayerRecords,
                             public SpellRecords,
                             public RaceRecords,
                             public ClassRecords,
                             public ItemRecords,
                             public UserAbilities
{
    public:
        // Per-terminal runtime byte +0: nonzero enables value/round spell details.
        virtual bool detailedSpellStatus(int user) const = 0;
};

void show_status(int playerUser, MessageCache &messages, RecordDatabase &database, StatusDisplayRuntime &runtime);

} // namespace wccmmud

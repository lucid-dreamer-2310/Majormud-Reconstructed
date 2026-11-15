#pragma once

#include "command_methods.hpp"
#include "game_records.hpp"

namespace wccmmud
{

    class ShopSyncRuntime : public BufferedGameOutput
    {
        public:
            // Native DAT_0048be18 suppresses the wait/flush pair when nonzero.
            virtual bool suppressWaitCycle() const = 0;
            virtual void prfWaitCycle() = 0;
    };

    // Recovered name for FUN_0045c847. Copies changed logical Btrieve fields
    // from source to destination and marks destination dirty.
    void synchronize_shop_record(const ShopRecord *source, ShopRecord *destination, ShopSyncRuntime &runtime);

} // namespace wccmmud

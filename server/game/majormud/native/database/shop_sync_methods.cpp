#include "shop_sync_methods.hpp"

#include <cstring>

namespace wccmmud
{
    namespace
    {

        void copyChanged(char *destination, const char *source, ShopRecord &record)
        {
            if (std::strcmp(source, destination) == 0)
            {
                return;
            }
            std::strcpy(destination, source); // native strings are NUL-terminated
            record.dirtyAt1DC = 1;
        }

    } // namespace

    // 0045c847. Type 11 is the gang-shop overlay and is excluded on both sides.
    void synchronize_shop_record(const ShopRecord *source, ShopRecord *destination, ShopSyncRuntime &runtime)
    {
        if (!source || !destination || source->typeAtCC == 11 || destination->typeAtCC == 11)
        {
            return;
        }

        copyChanged(destination->name, source->name, *destination);
        for (int text = 0; text < 3; ++text)
        {
            copyChanged(destination->descriptionsAt2C[text], source->descriptionsAt2C[text], *destination);
        }

        if (source->minimumTrainingLevelAtCE != destination->minimumTrainingLevelAtCE ||
            source->maximumTrainingLevelAtD0 != destination->maximumTrainingLevelAtD0 ||
            source->markupPercentAtD2 != destination->markupPercentAtD2 ||
            source->unknown0d4[0] != destination->unknown0d4[0] ||
            source->unknown0d4[1] != destination->unknown0d4[1] ||
            source->trainingClassAtD6 != destination->trainingClassAtD6)
        {
            destination->minimumTrainingLevelAtCE = source->minimumTrainingLevelAtCE;
            destination->maximumTrainingLevelAtD0 = source->maximumTrainingLevelAtD0;
            destination->markupPercentAtD2 = source->markupPercentAtD2;
            destination->unknown0d4[0] = source->unknown0d4[0];
            destination->unknown0d4[1] = source->unknown0d4[1];
            destination->trainingClassAtD6 = source->trainingClassAtD6;
            destination->dirtyAt1DC = 1;
        }
        if (source->typeAtCC != destination->typeAtCC)
        {
            destination->typeAtCC = source->typeAtCC;
            destination->dirtyAt1DC = 1;
            for (int slot = 0; slot < 20; ++slot)
            {
                destination->itemIds[slot] = source->itemIds[slot];
                destination->maximumStock[slot] = source->maximumStock[slot];
                destination->currentStock[slot] = source->currentStock[slot];
                destination->restockIntervalMinutes[slot] = source->restockIntervalMinutes[slot];
                destination->restockAmounts[slot] = source->restockAmounts[slot];
                destination->restockChances[slot] = source->restockChances[slot];
            }
        }
        for (int slot = 0; slot < 20; ++slot)
        {
            if (source->itemIds[slot] != destination->itemIds[slot])
            {
                destination->itemIds[slot] = source->itemIds[slot];
                destination->currentStock[slot] = source->currentStock[slot];
                destination->dirtyAt1DC = 1;
            }
            if (source->maximumStock[slot] != destination->maximumStock[slot])
            {
                destination->maximumStock[slot] = source->maximumStock[slot];
                destination->dirtyAt1DC = 1;
            }
            if (source->restockIntervalMinutes[slot] != destination->restockIntervalMinutes[slot])
            {
                destination->restockIntervalMinutes[slot] = source->restockIntervalMinutes[slot];
                destination->dirtyAt1DC = 1;
            }
            if (source->restockAmounts[slot] != destination->restockAmounts[slot])
            {
                destination->restockAmounts[slot] = source->restockAmounts[slot];
                destination->dirtyAt1DC = 1;
            }
            if (source->restockChances[slot] != destination->restockChances[slot])
            {
                destination->restockChances[slot] = source->restockChances[slot];
                destination->dirtyAt1DC = 1;
            }
        }
        if (!runtime.suppressWaitCycle())
        {
            runtime.prfWaitCycle();
            runtime.tell_user(runtime.currentUser());
        }
    }

} // namespace wccmmud

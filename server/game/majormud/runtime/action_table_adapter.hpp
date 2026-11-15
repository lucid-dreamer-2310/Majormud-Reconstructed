#pragma once

#include "action_helpers.hpp"
#include "world_runtime.hpp"

namespace wccmmud::runtime
{

    // The same converted WCCACTS2 records feed HELP ACTIONS and action execution.
    class ActionTableAdapter final : public ActionTable
    {
        public:
            explicit ActionTableAdapter(WorldRuntime &world) : world_(world)
            {
            }

            bool first(ActionRecord &record) override
            {
                position_ = 0;
                return load(record);
            }

            bool next(ActionRecord &record) override
            {
                ++position_;
                return load(record);
            }

            bool loadByName(const char *name, ActionRecord &record) override
            {
                for (const auto &row : world_.actionRecords)
                {
                    if (world_.sameas(name, row.name) != 0)
                    {
                        record = row;
                        return true;
                    }
                }
                return false;
            }

        private:
            bool load(ActionRecord &record)
            {
                if (position_ >= world_.actionRecords.size())
                {
                    return false;
                }
                record = world_.actionRecords[position_];
                return true;
            }

            WorldRuntime &world_;
            std::size_t position_ = 0;
    };

} // namespace wccmmud::runtime

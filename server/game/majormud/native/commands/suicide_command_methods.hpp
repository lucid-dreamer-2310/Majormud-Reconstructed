#pragma once

#include "quit_command_methods.hpp"

#include <cstddef>
#include <cstdint>

namespace wccmmud
{

    class SuicideCommandRuntime : public CommitSuicideRuntime
    {
        public:
            virtual int argumentCount() const = 0;
            virtual const char *argument(std::size_t index) const = 0;
            virtual std::uint8_t tournamentMode() const = 0;
            virtual bool blockSuicideInType5Rooms() const = 0;
            virtual ItemDisposalState &suicideItemDisposalState() = 0;
            virtual const CommitSuicideSettings &suicideSettings() const = 0;
            virtual void setHostSubstate(int user, std::int32_t substate) = 0;
            virtual void enableSecretEcho(char mask, std::size_t maximumLength) = 0;
            // 0046e968, reached from cmd_suicide; the default runs commit_suicide with this runtime's state.
            virtual std::uint32_t commitSuicide(int user);
    };

    std::uint32_t cmd_suicide(PlayerRecord &player, std::int32_t commandMode, RoomRecords &rooms, TextPrimitives &text,
                              SuicideCommandRuntime &runtime);

} // namespace wccmmud

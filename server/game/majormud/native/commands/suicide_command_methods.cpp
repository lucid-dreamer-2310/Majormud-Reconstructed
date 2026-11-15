#include "suicide_command_methods.hpp"

namespace wccmmud
{

    // 004692be. commandMode 0x31 is the alternate immediate-reroll entry path.
    std::uint32_t cmd_suicide(PlayerRecord &player, std::int32_t commandMode, RoomRecords &rooms, TextPrimitives &text,
                              SuicideCommandRuntime &runtime)
    {
        const int user = runtime.currentUser();
        if (runtime.tournamentMode() == 2)
        {
            runtime.append("You may not suicide or reroll during a tournament.\r");
            runtime.tell_user(user);
            return 1;
        }

        const int arguments = runtime.argumentCount();
        if (arguments > 2 || (commandMode == 0x31 && arguments != 1))
        {
            return 0;
        }

        const auto *room = rooms.get_room_data(player.roomNumber, player.mapNumber);
        if (room && room->roomType == 5 && runtime.blockSuicideInType5Rooms())
        {
            runtime.append("You may not suicide or reroll in this room!\r");
            runtime.tell_user(user);
            return 1;
        }

        player.flagsAt6F4 &= 0xfffdU;
        player.flagsAt6F4 &= 0xfffbU;
        player.flagsAt6F4 &= 0xfffeU;
        player.movementBlockAt5F6 = 0;
        if ((arguments == 2 && ljnsame(runtime.argument(1), "now", text) != 0) || commandMode == 0x31)
        {
            player.flagsAt6F4 |= 0x0001U;
        }

        if (player.suicidePasswordAt6E4[0] == '\0')
        {
            if (runtime.commitSuicide(user) == 0)
            {
                return 1;
            }
            runtime.setHostSubstate(user, 0x38);
        }
        else
        {
            runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]");
            runtime.append("Enter your suicide password:");
            runtime.tell_user(user);
            runtime.enableSecretEcho('*', 8);
            runtime.setHostSubstate(user, 0x86);
        }
        return 2;
    }

    std::uint32_t SuicideCommandRuntime::commitSuicide(int user)
    {
        return commit_suicide(user, suicideItemDisposalState(), suicideSettings(), *this);
    }

} // namespace wccmmud

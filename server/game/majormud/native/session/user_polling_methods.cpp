#include "user_polling_methods.hpp"

#include <algorithm>
#include <cstring>

namespace wccmmud
{

    // 00402aaa. One callback pumps character input, monster work, scheduled buffer
    // saving, and at most one incremental user listing in native priority order.
    void ljngame_user_polling_routine(UserPollingState &state, UserPollingRuntime &runtime)
    {
        const auto period = static_cast<std::int32_t>(static_cast<std::uint32_t>(std::max(state.savePeriodBase, 1)) *
                                                      static_cast<std::uint32_t>(state.savePeriodMultiplier));
        runtime.serviceHost(13);
        if ((runtime.pollingEntry(runtime.currentUser()).flags & 0x10u) != 0)
        {
            runtime.handleCharInput(runtime.currentUser());
        }

        if ((state.tick & 1) != 0)
        {
            runtime.slowUpdateNextMonster();
            runtime.fastUpdateNextMonster();
            runtime.mediumUpdateNextMonster();
        }
        const auto tickBits = static_cast<std::uint32_t>(state.tick) + 1u;
        std::memcpy(&state.tick, &tickBits, sizeof state.tick);
        if (state.tick >= period)
        {
            runtime.saveNextBuffer();
            state.tick = 0;
        }
        runtime.servicePeriod(period);
        runtime.serviceHost(13);

        // Each report boundary may change WG usrnum. Re-read its current entry,
        // as the original does after bankbook/spell/prompt/send callbacks.
        const auto entry = [&]() -> UserPollingEntry & { return runtime.pollingEntry(runtime.currentUser()); };
        if ((entry().flags & 0x01u) != 0)
        {
            runtime.displayNextTopTen();
        }
        else if ((entry().flags & 0x04u) != 0)
        {
            runtime.displayNextGangMember();
        }
        else if ((entry().flags & 0x02u) != 0)
        {
            runtime.displayNextTopTenGang();
        }
        else if ((entry().flags & 0x08u) != 0)
        {
            runtime.displayNextReportedUser();
        }
        else if ((entry().flags & 0x40u) != 0)
        {
            switch (entry().stage)
            {
            case 0:
                entry().stage = 1;
                runtime.displayUsersBankbooks(entry().target);
                runtime.displayUsersSpells(entry().target, 0x14);
                runtime.displayUsersSpells(entry().target, 0x6b);
                break;
            case 1:
                entry().stage = 2;
                runtime.displayProfile(entry().target);
                break;
            case 2:
                entry().stage = 3;
                // 00402ca2 pushes entry +8, independently of the recipient.
                runtime.displayPlayerAbilities(entry().target);
                break;
            case 3:
            {
                runtime.prfPrompt(runtime.currentUser());
                runtime.tell_user(runtime.currentUser());
                entry().stage = 0;
                entry().target = 0;
                entry().flags &= ~0x40u;
                runtime.completeHostInput(runtime.currentUser(), 0, 0x13);
                break;
            }
            default:
                break;
            }
        }
        runtime.serviceHost(11);
    }

} // namespace wccmmud

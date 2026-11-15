#pragma once

#include "action_helpers.hpp"

namespace wccmmud
{

    class ConfusionRuntime : public ActionMessageOutput, public TerminalEcho
    {
    };

    bool check_confusion(int user, PlayerRecord *player, DynamicPlayerStats &dynamic, UserAbilities &abilities,
                         MessageCache &messages, PlayerRecords &players, ConfusionRuntime &runtime,
                         RandomSource &random);

    class AutocombatDisplayRuntime : public RoomBroadcast
    {
        public:
            virtual int maximumTerminalNumber() const = 0;
            virtual void updateTopList(int user) = 0;
            virtual void prf_prompt(int user) = 0;
            virtual void appendNameFormat(std::string_view format, const char *name) = 0;
    };

    void display_autocombat_broken(int user, bool announceToRoom, PlayerRecords &players,
                                   AutocombatDisplayRuntime &runtime);

    void validate_auto_combat(int user, AutocombatState &state, PlayerRecords &players, MonsterRecords &monsters,
                              AutocombatDisplayRuntime &runtime);

} // namespace wccmmud

#pragma once

#include "command_methods.hpp"
#include "game_methods.hpp"
#include "record_caches.hpp"

namespace wccmmud
{

void remove_from_group(int user, PlayerRecords &players, GameSessions &sessions);
bool add_to_group(int user, int otherUser, bool mergeExisting, PlayerRecords &players, BufferedGameOutput &output);

class UserRankRuntime : public PlayerRecords, public GameSessions, public BufferedGameOutput
{
};
void change_user_rank(int user, int rank, UserRankRuntime &runtime);

class PartyDisplayRuntime : public PlayerRecords,
                            public GameSessions,
                            public ClassRecords,
                            public RecordDatabase,
                            public BufferedGameOutput
{
};
void display_party(int user, PartyDisplayRuntime &runtime);

std::int32_t get_user_number(const char *query, bool exact, GameSessions &sessions, PlayerRecords &players,
                             TextPrimitives &text, MultipleOptions &options, BufferedGameOutput &output);

} // namespace wccmmud

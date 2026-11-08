#pragma once

#include "character_methods.hpp"

#include <cstdint>

namespace wccmmud
{

class ShareCurrencyRuntime : public RoomBroadcast, public PlayerRecords, public GameSessions
{
    public:
        virtual void savePlayer(int user) = 0;
        virtual void prfPrompt(int user) = 0;
        virtual void internalError(int user, const char *method) = 0;
};

std::uint32_t share_currency(int user, std::uint32_t amount, std::int32_t currency, bool withRoom,
                             const CurrencyNames &names, ShareCurrencyRuntime &runtime);

} // namespace wccmmud

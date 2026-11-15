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

            // Verified child, separable so a controlled check can record it; the default calls the production method.
            virtual bool activeGameUser(int user)
            {
                return is_active_game_user(user, *this);
            }
    };

    std::uint32_t share_currency(int user, std::uint32_t amount, std::int32_t currency, bool withRoom,
                                 const CurrencyNames &names, ShareCurrencyRuntime &runtime);

} // namespace wccmmud

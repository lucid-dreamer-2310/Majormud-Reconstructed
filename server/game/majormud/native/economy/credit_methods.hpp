#pragma once

#include "command_methods.hpp"
#include "game_methods.hpp"

#include <cstdint>

namespace wccmmud
{

    class ExemptCreditRuntime : public PlayerRecords, public BufferedGameOutput
    {
        public:
            virtual bool isPresentGameUser(int user) const = 0;
            virtual bool isActiveGameUser(int user) const = 0;
            virtual bool loadStoredPlayerForCredits(int user, PlayerRecord &player) = 0;
            virtual std::int32_t exemptCreditCharge() const = 0;
            virtual std::int32_t freeExemptMinutes() const = 0;
            virtual bool hasCreditExemptionKey() const = 0;
            virtual bool hasOperatorCreditKey() const = 0;
            virtual bool deductCredits(int user, std::int32_t amount, bool option1, bool option2) = 0;
            virtual void savePlayer(int user) = 0;
            virtual void exitFullscreen(int user) = 0;
            virtual void handleExpiredInactiveUser(int user, int restoreCurrentUser, const char *syntheticInput) = 0;
            virtual void stopPolling(int user) = 0;
            virtual void scheduleCreditDisconnect(int user) = 0;
            virtual bool departureAnnouncementSuppressed(int user) const = 0;
            virtual void tellGame(int excludedUser) = 0;
            virtual void rebuildActiveUserList() = 0;
    };

    void deduct_exempt_credits(int user, ExemptCreditRuntime &runtime);

} // namespace wccmmud

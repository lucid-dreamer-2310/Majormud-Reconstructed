#pragma once

#include "equipment_methods.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace wccmmud
{

    struct PublicUserInfo
    {
            std::string bbsName;
            std::string firstName;
            std::string lastName;
            std::string title;
            std::string gangName;
            std::string raceName;
            std::string className;
            std::uint32_t level = 0;
            std::string hairLength;
            std::string hairColor;
            std::uint8_t appearanceByteAt6DE = 0;
            std::string eyeColor;
            std::uint8_t appearanceByteAt6E0 = 0;
            std::uint8_t sex = 0;
            std::string legalCategory;
            std::int32_t valueAt706 = 0;
            std::uint32_t characterLife = 0;
            std::int32_t valueAt7C6 = 0;
            std::int32_t livesRemaining = 0;
            std::uint32_t wealthInCopper = 0;
    };

    class PublicPlayerStore
    {
        public:
            virtual ~PublicPlayerStore() = default;
            virtual void selectPlayerTable() = 0;
            // Mirrors dfaAcqLock(record, key, key 1, operation, 0).
            virtual int acquireByName(PlayerRecord &record, std::string_view key, int operation) = 0;
            virtual bool sameName(std::string_view stored, std::string_view requested) const = 0;
            virtual void resetTable() = 0;
    };

    // Recovered semantic name for FUN_00473bb3.
    int query_public_player_name(PlayerRecord &record, std::string_view name, PublicPlayerStore &store);

    int retrieve_public_userinfo(std::string &characterName, PublicUserInfo *result, PublicPlayerStore &store,
                                 RaceRecords &races, ClassRecords &classes, CurrencyRates rates = {});

    class PublicUserRuntime : public PlayerRecords
    {
        public:
            virtual bool loadPlayer(int user) = 0;
            virtual void clearPlayer(int user) = 0;
    };

    int retrieve_public_usrnum_userinfo(int user, PublicUserInfo *result, PublicUserRuntime &users,
                                        PublicPlayerStore &store, RaceRecords &races, ClassRecords &classes,
                                        CurrencyRates rates = {});

} // namespace wccmmud

#include "public_user_info.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <cstdint>

namespace wccmmud
{
    namespace
    {

        std::string bounded(const char *text, std::size_t maximum)
        {
            const auto *end = std::find(text, text + maximum, '\0');
            return {text, static_cast<std::size_t>(end - text)};
        }

        int nativeAcquireStatus(int value)
        {
            // The DLL consumes only AX, then sign-extends it before each branch.
            const auto low = static_cast<std::uint32_t>(value) & 0xffffu;
            return low < 0x8000u ? static_cast<int>(low) : static_cast<int>(low) - 0x10000;
        }

        template <typename Values> std::string_view indexed(const Values &values, std::uint8_t index)
        {
            return index < values.size() ? values[index] : std::string_view{};
        }

        constexpr std::array<std::string_view, 6> hairLengths = {"none", "short",        "shoulder-length",
                                                                 "long", "waist-length", "ankle-length"};
        constexpr std::array<std::string_view, 10> hairColors = {"black",      "white",  "silver", "red",  "brown",
                                                                 "dark-brown", "blonde", "green",  "blue", "grey"};
        constexpr std::array<std::string_view, 17> eyeColors = {
            "black",      "crimson",    "yellow",       "pale-blue",    "sea-blue",   "dark-blue",
            "grey-blue",  "slate-grey", "bright-green", "forest-green", "pale-green", "chesnut-brown",
            "dark-brown", "hazel",      "violet",       "lavender",     "golden"};
        constexpr std::array<std::string_view, 8> legalCategories = {"Neutral", "Seedy", "Outlaw", "Criminal",
                                                                     "Villain", "FIEND", "Good",   "Saint"};

        void populate_public_info(const PlayerRecord &player, PublicUserInfo &result, RaceRecords &races,
                                  ClassRecords &classes, CurrencyRates rates)
        {
            // Stock calls race/class at 00473D68/00473D78 before the output
            // memset at 00473D89. Adapters can observe that ordering.
            const auto *race = races.get_race_data(player.raceId);
            const auto *playerClass = classes.get_class_data(player.classId);
            result = {};
            result.bbsName = bounded(player.bbsName, 30);
            result.firstName = bounded(player.name, 10);
            result.lastName = bounded(player.name + 11, 18);
            result.title = bounded(player.title, 20);
            result.gangName = bounded(player.gangNameAt6C8, 19);
            if (race)
            {
                result.raceName = bounded(race->name, 30);
            }
            if (playerClass)
            {
                result.className = bounded(playerClass->name, 30);
            }

            result.level = player.level;
            result.hairLength = indexed(hairLengths, player.hairLengthAt6DC);
            result.hairColor = indexed(hairColors, player.hairColorAt6DD);
            result.appearanceByteAt6DE = player.appearanceByteAt6DE;
            result.eyeColor = indexed(eyeColors, player.eyeColorAt6DF);
            result.appearanceByteAt6E0 = player.appearanceByteAt6E0;
            result.sex = player.sex;
            result.legalCategory = static_cast<std::uint8_t>(player.robberyRestrictionAt544) == 0xf6
                                       ? "Lawful"
                                       : std::string(indexed(legalCategories, get_legal_level(player.legalScore)));
            result.valueAt706 = player.publicValueAt706;
            result.characterLife = player.characterLifeAt7C0;
            result.valueAt7C6 = player.publicValueAt7C6;
            result.livesRemaining = player.livesRemaining;
            result.wealthInCopper =
                convert_currency({player.runic, player.platinum, player.gold, player.silver, player.copper}, rates);
        }

    } // namespace

    // 00473bb3 (FUN_00473bb3).
    int query_public_player_name(PlayerRecord &record, std::string_view name, PublicPlayerStore &store)
    {
        int status = nativeAcquireStatus(store.acquireByName(record, name, 5));
        if (status == 0)
        {
            status = nativeAcquireStatus(store.acquireByName(record, name, 8));
            if (status == 1 && !store.sameName(record.name, name))
            {
                status = 0;
            }
        }
        if (status == 0)
        {
            status = nativeAcquireStatus(store.acquireByName(record, name, 0x0a));
            if (status == 1 && !store.sameName(record.name, name))
            {
                status = 0;
            }
        }
        return status;
    }

    // 00473c39.
    int retrieve_public_userinfo(std::string &characterName, PublicUserInfo *result, PublicPlayerStore &store,
                                 RaceRecords &races, ClassRecords &classes, CurrencyRates rates)
    {
        if (!result || characterName.size() > 10)
        {
            return 0;
        }

        PlayerRecord player{};
        std::string candidate = characterName;
        store.selectPlayerTable();
        int status = query_public_player_name(player, candidate, store);

        for (std::size_t index = 0; status == 0 && index < candidate.size(); ++index)
        {
            candidate[index] = static_cast<char>(std::toupper(static_cast<unsigned char>(candidate[index])));
            status = query_public_player_name(player, candidate, store);
        }
        for (std::size_t index = 1; status == 0 && index < candidate.size(); ++index)
        {
            candidate[index] = static_cast<char>(std::tolower(static_cast<unsigned char>(candidate[index])));
            status = query_public_player_name(player, candidate, store);
        }

        if (status == 1)
        {
            characterName = bounded(player.name, 10);
            populate_public_info(player, *result, races, classes, rates);
        }
        store.resetTable();
        return status;
    }

    // 00473b57.
    int retrieve_public_usrnum_userinfo(int user, PublicUserInfo *result, PublicUserRuntime &users,
                                        PublicPlayerStore &store, RaceRecords &races, ClassRecords &classes,
                                        CurrencyRates rates)
    {
        auto *player = users.get_player(user);
        if (!player)
        {
            return 0;
        }

        bool loadedTemporarily = false;
        if (player->bbsName[0] == '\0')
        {
            if (!users.loadPlayer(user))
            {
                return 0;
            }
            loadedTemporarily = true;
        }

        int status = 0;
        if (player->name[0] != '\0')
        {
            // Native passes the full NUL-terminated name at +0x1e. The child
            // rejects lengths above ten and writes its canonical result back.
            std::string name = bounded(player->name, sizeof player->name);
            status = retrieve_public_userinfo(name, result, store, races, classes, rates);
            if (status == 1)
            {
                std::strcpy(player->name, name.c_str());
            }
        }
        if (loadedTemporarily)
        {
            users.clearPlayer(user);
        }
        return status;
    }

} // namespace wccmmud

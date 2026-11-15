#include "player_listing_methods.hpp"

#include "equipment_methods.hpp"
#include "utility_methods.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <vector>

namespace wccmmud
{
    namespace
    {

        constexpr auto clearWhite = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                    "\x1b[[\x1b[0;37;40m| \b \b \b \b \b]";
        constexpr auto clearBrightWhite = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                          "\x1b[[\x1b[1;37m| \b \b \b \b]";
        constexpr auto clearLine = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr auto magenta = "\x1b[[\x1b[0;35m| \b \b \b \b]";
        constexpr auto cyan = "\x1b[[\x1b[36m| \b \b \b]";

        std::string boundedName(const char *text, std::size_t capacity)
        {
            const auto *end = std::find(text, text + capacity, '\0');
            return std::string(text, end);
        }

        struct KeyCount
        {
                std::uint32_t item = 0;
                std::string name;
                std::uint32_t count = 0;
        };

        constexpr std::array<std::string_view, 8> legalNames{"Neutral", "Seedy", "Outlaw", "Criminal",
                                                             "Villain", "FIEND", "Good",   "Saint"};
        constexpr std::array<std::string_view, 8> legalColours{
            "\x1b[[\x1b[36m| \b \b \b]",      "\x1b[[\x1b[37m| \b \b \b]",      "\x1b[[\x1b[31m| \b \b \b]",
            "\x1b[[\x1b[33m| \b \b \b]",      "\x1b[[\x1b[1;33m| \b \b \b \b]", "\x1b[[\x1b[1;31m| \b \b \b \b]",
            "\x1b[[\x1b[1;37m| \b \b \b \b]", "\x1b[[\x1b[1;37m| \b \b \b \b]"};

        template <typename... Args>
        void appendListingFormat(BufferedGameOutput &output, const char *format, Args... args)
        {
            std::array<char, 512> buffer{};
            std::snprintf(buffer.data(), buffer.size(), format, args...);
            output.append(buffer.data());
        }

        std::string scanFullName(const PlayerRecord &player)
        {
            const auto first = boundedName(player.characterName.first, sizeof player.characterName.first);
            const auto last = boundedName(player.characterName.last, sizeof player.characterName.last);
            // 00482f8b is "%s %s", including the separator for a blank surname.
            return first + " " + last;
        }

        std::string scanLegalName(const PlayerRecord &player, const UserScanRuntime &runtime)
        {
            if (player.robberyRestrictionAt544 == -10 && runtime.lawfulOverrideEnabled())
            {
                return "Lawful";
            }
            return std::string(legalNames[get_legal_level(player.legalScore)]);
        }

        std::string editedText(const PlayerRecord &player)
        {
            // 00483464 is one space, not an empty string. Fantasy rows do not pad
            // this marker; the Technical/sysop precision columns conceal the difference.
            return player.editedAt6FC == 0 ? std::string(" ") : std::string("EDITED");
        }

        std::string scanSignedDword(std::uint32_t bits)
        {
            // WG spr("%ld") consumes a signed 32-bit long, including high-bit values.
            const auto value =
                bits <= 0x7fffffffu ? static_cast<std::int64_t>(bits) : static_cast<std::int64_t>(bits) - 0x100000000LL;
            return std::to_string(value);
        }

    } // namespace

    // 0043a2d9. The outer loop follows the runtime display ordinal rather than
    // terminal number, so scanOrder remains an explicit host adapter operation.
    void display_scan_of_users(std::uint8_t mode, UserScanRuntime &runtime)
    {
        const int viewer = runtime.currentUser();
        const auto *viewerPlayer = runtime.get_player(viewer);
        const bool extendedOrdinary = viewerPlayer && (viewerPlayer->flagsAt700 & 0x0800u) != 0;

        constexpr auto cyan = "\x1b[[\x1b[36m| \b \b \b]";
        constexpr auto white = "\x1b[[\x1b[37m| \b \b \b]";
        constexpr auto green = "\x1b[[\x1b[32m| \b \b \b]";
        constexpr auto yellow = "\x1b[[\x1b[33m| \b \b \b]";
        constexpr auto magenta = "\x1b[[\x1b[35m| \b \b \b]";
        constexpr auto dark = "\x1b[[\x1b[1;30m| \b \b \b \b]";
        constexpr auto normal = "\x1b[[\x1b[0m| \b \b \b]";
        constexpr auto brightYellow = "\x1b[[\x1b[1;33m| \b \b \b \b]";
        constexpr auto nameGreen = "\x1b[[\x1b[0;32m| \b \b \b \b]";
        constexpr auto gangYellow = "\x1b[[\x1b[0;33m| \b \b \b \b]";

        bool headerPending = true;
        int displayedUsers = 0;
        for (int ordinal = 0; ordinal < runtime.terminalCount(); ++ordinal)
        {
            int terminal = -1;
            for (int candidate = 0; candidate < runtime.terminalCount(); ++candidate)
            {
                if (runtime.scanOrder(candidate) == ordinal)
                {
                    terminal = candidate;
                    break;
                }
            }
            if (terminal < 0 || !is_active_game_user(terminal, runtime))
            {
                continue;
            }

            const auto *player = runtime.get_player(terminal);
            if (!player)
            {
                runtime.append("ERROR in users!\r");
                runtime.tell_user(viewer);
                continue;
            }
            if (headerPending && (!runtime.hiddenFromOrdinaryScan(terminal) || mode != 0))
            {
                runtime.append(clearLine); // 00483e93 has no color suffix.
                if (mode != 0)
                {
                    appendListingFormat(runtime,
                                        "%s%-16.16s %s%-20.20s %s%-4.4s%s%10.10s "
                                        "%s%-9.9s %s%-6.6s\r",
                                        magenta, "Userid", green, "Name", cyan, "Bcst", yellow, "Room/Map", white,
                                        "Evil", magenta, "");
                    runtime.append(dark);
                    runtime.append("=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-"
                                   "=-=-=-=-=-=-=-=-=-=\r");
                    runtime.append(normal);
                }
                else if (extendedOrdinary)
                {
                    appendListingFormat(runtime,
                                        "%s%-15.15s %s%-20.20s   %s%-10.10s %s%-19.19s "
                                        "%s%-6.6s\r",
                                        magenta, "Title", green, "Name", cyan, "Reputation", yellow, "Gang/Guild",
                                        white, "");
                    runtime.append(dark);
                    runtime.append("=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-"
                                   "=-=-=-=-=-=-=-=\r");
                    runtime.append(normal);
                }
                else
                {
                    runtime.append(brightYellow);
                    runtime.append("         Current Adventurers\r");
                    runtime.append(dark);
                    runtime.append("         ===================\r\r");
                    runtime.append(normal);
                }
                runtime.tell_user(viewer);
                headerPending = false;
            }

            if (mode != 0)
            {
                const auto name = scanFullName(*player);
                const auto edit = editedText(*player);
                const char combat = runtime.isInsideAutocombat(terminal) ? 'A' : ' ';
                const auto room = scanSignedDword(player->roomNumber);
                const auto map = scanSignedDword(player->mapNumber);
                const auto legal = std::to_string(player->legalScore);
                // MOVSX at 0043a586 sign-extends the broadcast group word.
                const auto group =
                    static_cast<int>(player->groupIdAt5F2) - (player->groupIdAt5F2 >= 0x8000u ? 0x10000 : 0);
                appendListingFormat(runtime,
                                    "%s%-16.16s %s%-20.20s %s%-4d %s%5.5s/%-3.3s "
                                    "%s%-6.6s %c %s%-6.6s\r",
                                    magenta, player->bbsName, green, name.c_str(), cyan, group, yellow, room.c_str(),
                                    map.c_str(), white, legal.c_str(), combat, magenta, edit.c_str());
                if (mode == 2)
                {
                    runtime.displayEvilTimers(*player, terminal);
                }
                ++displayedUsers;
            }
            else if (!runtime.hiddenFromOrdinaryScan(terminal))
            {
                const auto name = scanFullName(*player);
                const auto edit = editedText(*player);
                const auto legalLevel = get_legal_level(player->legalScore);
                const auto legal = scanLegalName(*player, runtime);
                const auto gang = boundedName(player->gangNameAt6C8, sizeof player->gangNameAt6C8);
                if (extendedOrdinary)
                {
                    const char g = (player->flagsAt7D4 & 0x0002u) != 0 ? 'g' : ' ';
                    const char a = (player->flagsAt7D4 & 0x0004u) != 0 ? 'a' : ' ';
                    appendListingFormat(runtime,
                                        "%s%-15.15s %s%-20.20s%c%c %.*s%-10.10s "
                                        "%s%-19.19s %s%-6.6s\r",
                                        magenta, player->title, green, name.c_str(), g, a,
                                        static_cast<int>(legalColours[legalLevel].size()),
                                        legalColours[legalLevel].data(), legal.c_str(), gangYellow,
                                        gang.empty() ? "None" : gang.c_str(), white, edit.c_str());
                }
                else
                {
                    // The native producer rebuild_active_user_order supplies 5..29.
                    const auto width = runtime.ordinaryNameWidth();
                    std::array<char, 32> nameColumn{};
                    std::snprintf(nameColumn.data(), nameColumn.size(), "%-*.*s", width, width, name.c_str());
                    if (legalLevel != 0)
                    {
                        appendListingFormat(runtime, "%.*s%8.8s ", static_cast<int>(legalColours[legalLevel].size()),
                                            legalColours[legalLevel].data(), legal.c_str());
                    }
                    else
                    {
                        runtime.append("         ");
                    }
                    appendListingFormat(runtime, "%s%s  %c  %s%s%s ", nameGreen, nameColumn.data(),
                                        (player->flagsAt7D4 & 0x0002u) != 0 ? 'x' : '-', magenta, player->title, green);
                    if (!gang.empty())
                    {
                        runtime.append(" of ");
                        runtime.append(yellow);
                        runtime.append(gang);
                        runtime.append(" ");
                    }
                    else
                    {
                        runtime.append(" "); // 00484d98 is the no-gang suffix.
                    }
                    runtime.append(white);
                    runtime.append(edit);
                    runtime.append("\r");
                }
            }
            runtime.tell_user(viewer);
        }

        if (headerPending)
        {
            runtime.append("\r");
            runtime.append(magenta);
            runtime.append("There are no users in the game at the moment.\r");
        }
        else
        {
            if (mode != 0)
            {
                runtime.append("\rThere are " + std::to_string(displayedUsers) + " users in the game.\r");
            }
            runtime.append("\r");
        }
        runtime.tell_user(viewer);
    }

    // 0043a910. The native 64-byte linked nodes are only an aggregation detail.
    // New unique keys are prepended, so the displayed order is the reverse of
    // their first occurrence in the player's fixed fifty-slot key array.
    void display_users_keys(int playerUser, PlayerRecords &players, ItemRecords &items, BufferedGameOutput &output)
    {
        const auto *player = players.get_player(playerUser);
        if (!player)
        {
            return;
        }

        std::vector<KeyCount> keys;
        for (const auto itemId : player->keyItems)
        {
            if (itemId == 0)
            {
                continue;
            }
            const auto *item = items.get_item_data(itemId);
            if (!item)
            {
                continue;
            }

            const auto match =
                std::find_if(keys.begin(), keys.end(), [itemId](const KeyCount &key) { return key.item == itemId; });
            if (match != keys.end())
            {
                ++match->count;
            }
            else
            {
                keys.insert(keys.begin(), {itemId, boundedName(item->name, sizeof item->name), 1});
            }
        }

        output.append(clearWhite);
        if (keys.empty())
        {
            output.append("You have no keys");
        }
        else
        {
            output.append("You have the following keys: ");
            for (std::size_t index = 0; index < keys.size(); ++index)
            {
                const auto &key = keys[index];
                if (key.count > 1)
                {
                    output.append(" " + std::to_string(key.count) + " " + key.name + "s");
                }
                else
                {
                    output.append(" " + key.name);
                }
                if (index + 1 < keys.size())
                {
                    output.append(",");
                }
            }
        }
        output.append(".\r");
        output.tell_user(output.currentUser());
    }

    // 0043ac7f. Command 0x14 is SPELLS and 0x6b is POWERS. Every other command
    // follows the spell-side class gate but uses the powers labels, matching the
    // native branch structure.
    void display_users_spells(int playerUser, std::int32_t command, PlayerRecords &players, ClassRecords &classes,
                              SpellRecords &spells, PlayerListingRuntime &runtime)
    {
        auto *player = players.get_player(playerUser);
        if (!player)
        {
            return;
        }
        const auto *profession = classes.get_class_data(player->classId);
        if (!profession)
        {
            return;
        }

        const bool powersCommand = command == 0x6b;
        if ((!powersCommand && profession->magicType == 5) || (powersCommand && profession->magicType != 5))
        {
            runtime.append(clearLine);
            runtime.append(powersCommand ? "You may not list your powers. You are not KAI! You must list your spells.\r"
                                         : "You may not list your spells. You are KAI! You must list your powers.\r");
            runtime.tell_user(runtime.currentUser());
            runtime.resetMessageBlock();
            return;
        }

        sort_spell_list(player, spells);
        std::uint32_t displayed = 0;
        for (std::uint32_t index = 0; index < player->maximumKnownSpells; ++index)
        {
            auto &spellId = player->knownSpells[index];
            if (spellId == 0)
            {
                continue;
            }
            const auto *spell = spells.get_spell_data(spellId);
            if (!spell)
            {
                spellId = 0;
                continue;
            }

            if (displayed == 0)
            {
                runtime.append(clearBrightWhite);
                runtime.append(std::string("You have the following ") + (command == 0x14 ? "spells:\r" : "powers:\r"));
                // 0043ADB2 path: one prf("%sLevel %4.4s Short Spell Name\r", ...).
                runtime.append(std::string(magenta) + "Level " + (command == 0x14 ? "Mana" : "Kai ") +
                               " Short Spell Name\r");
                runtime.append(cyan);
            }

            char row[80]{};
            std::snprintf(row, sizeof row, "%3u   %-4d %4.4s  %-30.30s\r", static_cast<unsigned>(spell->requiredLevel),
                          static_cast<int>(spell->manaAtF0), spell->shortName, spell->name);
            runtime.append(row);
            ++displayed;
        }

        if (displayed == 0)
        {
            runtime.append(std::string("You have no ") + (command == 0x14 ? "spells.\r" : "powers.\r"));
        }
        else
        {
            runtime.append("\r");
        }
        runtime.tell_user(runtime.currentUser());
    }

} // namespace wccmmud

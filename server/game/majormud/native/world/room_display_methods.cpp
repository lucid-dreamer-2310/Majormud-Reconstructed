#include "room_display_methods.hpp"

#include <array>
#include <string>
#include <string_view>

namespace wccmmud
{
    namespace
    {

        constexpr auto kClearLine = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr auto kCyan = "\x1b[[\x1b[1;36m| \b \b \b \b]";
        constexpr auto kRed = "\x1b[[\x1b[1;31m| \b \b \b \b]";
        constexpr auto kWhite = "\x1b[[\x1b[0;37m| \b \b \b \b]";
        constexpr auto kReset = "\x1b[[\x1b[0m| \b \b \b]";
        constexpr auto kAlsoHere = "Also here: ";
        constexpr auto kHidden = "(Hidden)";
        constexpr auto kStar = "*";
        constexpr auto kEmpty = "";
        constexpr auto kComma = ", ";
        constexpr auto kRoomWarning = "NOTE: This room is *not* a death-free zone right now!\r";
        constexpr auto kCombatWarning = "Treat this room as you would any other combat zone.\r";
        constexpr auto kCharmed = " (Charmed)";

        // Exact 16-entry pointer tables at 0048f090 (normal) and 0048f100 (bright).
        // Entries that point into the middle of another literal deliberately retain
        // that suffix instead of replacing it with an assumed colour.
        constexpr auto kDarkMagenta = "\x1b[[\x1b[0;35m| \b \b \b \b]";
        constexpr auto kDarkGreen = "\x1b[[\x1b[0;32m| \b \b \b \b]";
        constexpr auto kBrightMagenta = "\x1b[[\x1b[1;35m| \b \b \b \b]";
        constexpr auto kLightGray = "\x1b[[\x1b[0;37m| \b \b \b \b]";
        constexpr auto kDarkCyan = "\x1b[[\x1b[0;36m| \b \b \b \b]";
        constexpr auto kBrightCyan = "\x1b[[\x1b[1;36m| \b \b \b \b]";
        constexpr auto kBrightWhite = "\x1b[[\x1b[1;37m| \b \b \b \b]";
        constexpr auto kBrightRed = "\x1b[[\x1b[1;31m| \b \b \b \b]";
        constexpr auto kDarkRed = "\x1b[[\x1b[0;31m| \b \b \b \b]";
        constexpr auto kBlackOnBrightWhite = "\x1b[[\x1b[0;30m| \b \b \b \b]\x1b[[\x1b[47m| \b \b \b]";
        constexpr auto kBlackBackground = "\x1b[[\x1b[40m| \b \b \b]";

        constexpr std::array<std::string_view, 16> kNormalNameColours{
            {kDarkMagenta, kDarkGreen, kBrightMagenta, kDarkMagenta, kLightGray, kLightGray, kDarkCyan, kDarkCyan,
             std::string_view(kDarkCyan + 0x14), std::string_view(kDarkCyan + 0x14), kBrightCyan, kBrightCyan,
             kBrightWhite, kBrightWhite, kLightGray, kLightGray}};
        constexpr std::array<std::string_view, 16> kBrightNameColours{
            {kBrightMagenta, std::string_view(kBrightWhite + 0x14), std::string_view(kBrightWhite + 0x14),
             kBrightMagenta, kBrightRed, kDarkRed, kBlackOnBrightWhite, kBrightRed,
             std::string_view(kBlackOnBrightWhite + 0x24), std::string_view(kBlackOnBrightWhite + 0x24),
             kBlackBackground, std::string_view(kBlackBackground + 0x10), kDarkGreen, kDarkGreen,
             std::string_view(kBlackBackground + 0x10), kDarkGreen}};

        std::string_view cString(const char *text)
        {
            return std::string_view(text);
        }

        std::string joinedName(const PlayerRecord &other, std::string_view evil, std::string_view extra,
                               std::string_view hidden)
        {
            std::string text;
            text.reserve(cString(other.name).size() + evil.size() + extra.size() + hidden.size() + 2);
            text.append(cString(other.name));
            text.append(evil);
            text.append(extra);
            text.append(hidden);
            return text;
        }

        void appendOtherUser(int viewerNumber, const PlayerRecord &viewer, int otherNumber, const PlayerRecord &other,
                             std::uint8_t &listingCount, RoomDisplayRuntime &runtime)
        {
            if (listingCount == 0)
            {
                runtime.append(kNormalNameColours[viewer.colourModeAt7D0]);
                runtime.append(kAlsoHere);
                runtime.append(kBrightNameColours[viewer.colourModeAt7D0]);
            }

            std::string_view hidden;
            if (other.movementBlockAt5F6 == 0)
            {
                hidden = kEmpty;
            }
            else
            {
                hidden = kHidden;
            }

            // Both native branches pass the empty pointer for this format argument.
            // Keep the flag read and the original two-way control flow.
            std::string_view emptyExtra;
            if ((other.flagsAt6F4 & 0x04) != 0)
            {
                emptyExtra = kEmpty;
            }
            else
            {
                emptyExtra = kEmpty;
            }

            std::string_view evil;
            if (runtime.alreadyEvil(viewerNumber, otherNumber) == 0 &&
                runtime.alreadyEvil(otherNumber, viewerNumber) == 0 && other.legalScore < 0x28)
            {
                evil = kEmpty;
            }
            else if (runtime.displayEvilStar(otherNumber, viewerNumber))
            {
                evil = kStar;
            }

            if (listingCount == 0)
            {
                runtime.append(joinedName(other, evil, emptyExtra, hidden));
            }
            else
            {
                std::string line(kComma);
                line.append(joinedName(other, evil, emptyExtra, hidden));
                runtime.append(line);
            }
            listingCount = static_cast<std::uint8_t>(listingCount + 1u);
        }

        void appendMonsterName(const MonsterRecord &monster, const PlayerRecord &viewer, RoomDisplayRuntime &runtime)
        {
            runtime.append(cString(monster.name));
            if ((monster.flagsAt128 & 1u) != 0 && runtime.sameas(monster.ownerName, viewer.name) != 0)
            {
                runtime.append(kCharmed);
            }
            runtime.append(kReset);
        }

    } // namespace

    bool RoomDisplayRuntime::canSeeRoom(int user, const PlayerRecord *player, std::int32_t *light,
                                        std::string_view *description)
    {
        return can_see(user, player, light, description, *this, *this, *this, *this, *this);
    }

    void RoomDisplayRuntime::displayLongRoom(RoomRecord *room)
    {
        display_LONG_room_desc(room, *this);
    }

    void RoomDisplayRuntime::displayRoomItems(int user, RoomRecord *room)
    {
        RoomItemDisplayContext context{
            *this, *this, *this, *this, *this, currencyNames(), configuredRunicCurrencyName(), roomItemDisplayScratch(),
            *this, *this, *this};
        display_items_in_room(user, room, 1, 0, context);
    }

    void RoomDisplayRuntime::displayVisibleRoomExits(int user, RoomRecord *room)
    {
        VisibleExitDisplayContext context{*this, *this, messageCache(), *this, *this};
        display_visible_exits(user, room, 0, context);
    }

    void RoomDisplayRuntime::displayAdjacentMovement(PlayerRecord *player, RoomRecord *room, int excludedExit)
    {
        display_movement(player, room, excludedExit, *this, *this, *this);
    }

    bool RoomDisplayRuntime::activeGameUser(int user)
    {
        return is_active_game_user(user, *this);
    }

    std::uint8_t RoomDisplayRuntime::alreadyEvil(int user, int otherUser)
    {
        return already_evil(user, otherUser, evilEntries());
    }

    bool RoomDisplayRuntime::displayEvilStar(int user, int otherUser)
    {
        return display_evil_star(user, otherUser, evilEntries());
    }

    void display_room_desc(int user, std::uint8_t includeLongDescription, std::uint8_t peekMode, int excludedExit,
                           const RoomDisplaySettings &settings, RoomDisplayRuntime &runtime)
    {
        auto *player = runtime.get_player(user);
        std::uint8_t listingCount = 0;
        if (!player)
        {
            return;
        }

        const auto roomNumber = player->roomNumber;
        const auto mapNumber = player->mapNumber;
        auto *room = runtime.get_room_data(roomNumber, mapNumber);
        if (!room)
        {
            const auto message = runtime.formatInvalidRoomDiagnostic(roomNumber, mapNumber);
            runtime.internalError(message, user);
            player->mapNumber = 1;
            player->roomNumber = settings.defaultMapAfterInvalidRoom;
            return;
        }

        runtime.append(kClearLine);
        if (runtime.roomDebugEnabled(user))
        {
            runtime.appendRoomDebugLine(*room);
        }

        std::int32_t light;
        std::string_view lightDescription;
        if (!runtime.canSeeRoom(user, player, &light, &lightDescription))
        {
            return;
        }

        if (room->roomNumber != roomNumber || room->mapNumber != mapNumber)
        {
            room = runtime.get_room_data(roomNumber, mapNumber);
        }

        runtime.setTerminalTextSwitch(user, 0x4f);
        runtime.append(kCyan);
        if (runtime.sameas(room->descriptionsAt13A[0], "FILE DESCRIPTION") == 0 ||
            room->descriptionsAt13A[1][0] == '\0')
        {
            runtime.appendStringCarriageReturn(room->descriptionAt105);
            runtime.tell_user(user);
        }
        else
        {
            runtime.displayDescFromFile(room->descriptionsAt13A[1], room->descriptionsAt13A[2], true);
            runtime.clrprf();
        }

        if (settings.deathFreeRoomPolicy == 0 && room->roomType == 5)
        {
            runtime.append(kClearLine);
            runtime.append(kRed);
            runtime.append(kRoomWarning);
            runtime.append(kCombatWarning);
            runtime.append(kCyan);
            runtime.tell_user(user);
        }

        if (includeLongDescription != 0)
        {
            runtime.displayLongRoom(room);
            runtime.tell_user(user);
        }

        runtime.displayRoomItems(user, room);
        runtime.clrprf();
        runtime.setTerminalTextSwitch(user, 0x4f);

        for (int otherNumber = 0; otherNumber < runtime.terminalCount(); ++otherNumber)
        {
            if (!runtime.activeGameUser(otherNumber))
            {
                continue;
            }
            if (otherNumber == user)
            {
                continue;
            }
            auto *other = runtime.get_player(otherNumber);
            if (!other)
            {
                continue;
            }
            if (other->roomNumber != roomNumber || other->mapNumber != mapNumber)
            {
                continue;
            }
            if (other->movementBlockAt5F6 != 0 && (player->flagsAt6F4 & 0x2000) == 0)
            {
                continue;
            }
            appendOtherUser(user, *player, otherNumber, *other, listingCount, runtime);
        }

        for (std::size_t slot = 0; slot < 15; ++slot)
        {
            const auto monsterNumber = room->monsterIds[slot];
            if (monsterNumber == 0)
            {
                continue;
            }

            const auto *foundMonster = runtime.get_monster_data(monsterNumber);
            if (!foundMonster)
            {
                if (runtime.monsterErrorDiagnosticsEnabled())
                {
                    const auto message = runtime.formatMissingMonsterDiagnostic(
                        monsterNumber, roomNumber, mapNumber, settings.diagnosticSuffix, static_cast<int>(slot));
                    runtime.internalError(message, user);
                }
                room->dirty = 1;
                room->monsterIds[slot] = 0;
                continue;
            }
            auto *monster = const_cast<MonsterRecord *>(foundMonster);

            if (monster->roomNumber == roomNumber && monster->mapNumber == mapNumber)
            {
                listingCount = static_cast<std::uint8_t>(listingCount + 1u);
                if (listingCount < 2)
                {
                    runtime.append(kNormalNameColours[player->colourModeAt7D0]);
                    runtime.append(kAlsoHere);
                    listingCount = static_cast<std::uint8_t>(listingCount + 1u);
                }
                else
                {
                    runtime.append(kBrightNameColours[player->colourModeAt7D0]);
                    runtime.append(kComma);
                }

                switch (monster->stateAt106)
                {
                case 0:
                case 3:
                    runtime.append(kDarkCyan);
                    break;
                case 4:
                    if (player->legalScore < 0x28)
                    {
                        runtime.append(kWhite);
                    }
                    else
                    {
                        runtime.append(kBrightNameColours[player->colourModeAt7D0]);
                    }
                    break;
                case 6:
                    if (player->legalScore < 0x28)
                    {
                        runtime.append(kBrightNameColours[player->colourModeAt7D0]);
                    }
                    else
                    {
                        runtime.append(kWhite);
                    }
                    break;
                default:
                    runtime.append(kBrightNameColours[player->colourModeAt7D0]);
                    break;
                }

                appendMonsterName(*monster, *player, runtime);
                continue;
            }

            bool listedInItsRecordedRoom = false;
            auto *recordedRoom = runtime.get_room_data(monster->roomNumber, monster->mapNumber);
            if (recordedRoom)
            {
                int recordedSlot = 0;
                do
                {
                    if (recordedRoom->monsterIds[recordedSlot] == monsterNumber)
                    {
                        listedInItsRecordedRoom = true;
                    }
                    ++recordedSlot;
                } while (recordedSlot < 15);
            }

            room = runtime.get_room_data(roomNumber, mapNumber);
            if (listedInItsRecordedRoom)
            {
                if (runtime.monsterErrorDiagnosticsEnabled())
                {
                    const auto message = runtime.formatMonsterRoomDiagnostic(
                        monsterNumber, monster->templateId, monster->name, monster->roomNumber, monster->mapNumber,
                        roomNumber, mapNumber, static_cast<std::int32_t>(settings.diagnosticSuffix));
                    runtime.internalError(message, user);
                }
                room->dirty = 1;
                room->monsterIds[slot] = 0;
            }
            else
            {
                monster->roomNumber = roomNumber;
                monster->mapNumber = mapNumber;
                monster->dirty = 1;
            }
        }

        if (listingCount != 0)
        {
            runtime.append(kNormalNameColours[player->colourModeAt7D0]);
            runtime.append(".\r");
            runtime.append(kReset);
            runtime.tell_user(user);
            runtime.clrprf();
        }

        runtime.displayVisibleRoomExits(user, room);
        if (peekMode == 0)
        {
            if (light < 0)
            {
                runtime.append(kWhite);
                runtime.appendDarknessLine(lightDescription.data());
            }
            if (excludedExit != -1)
            {
                runtime.displayAdjacentMovement(player, room, excludedExit);
            }
        }
        else if (light < 0)
        {
            runtime.append(kWhite);
            runtime.appendDarknessLine(lightDescription.data());
        }

        runtime.tell_user(user);
        runtime.setTerminalTextSwitch(user, 0);
    }

} // namespace wccmmud

#include "visible_exit_display_methods.hpp"

#include "character_methods.hpp"
#include "direction_aliases.hpp"

#include <array>
#include <cstddef>

namespace wccmmud
{
    namespace
    {

        constexpr std::array<std::string_view, 4> kExitHeaderColours{
            {"\x1b[[\x1b[0;32m| \b \b \b \b]", "\x1b[[\x1b[0;33m| \b \b \b \b]", "\x1b[[\x1b[0;32m| \b \b \b \b]",
             "\x1b[[\x1b[0;32m| \b \b \b \b]"}};

        struct ExitText
        {
                const char *messageDirection;
                const char *secretFallback;
                const char *openDoor;
                const char *closedDoor;
                const char *openGate;
                const char *closedGate;
                const char *openTrapDoor;
                const char *closedTrapDoor;
        };

        constexpr std::array<ExitText, 10> kExitText{
            {{"north", "Secret passage north", "open door north", "closed door north", "open gate north",
              "closed gate north", nullptr, nullptr},
             {"south", "secret passage south", "open door south", "closed door south", "open gate south",
              "closed gate south", nullptr, nullptr},
             {"east", "secret passage East", "open door east", "closed door east", "open gate east", "closed gate east",
              nullptr, nullptr},
             {"west", "secret passage west", "open door west", "closed door west", "open gate west", "closed gate west",
              nullptr, nullptr},
             {"northeast", "secret passage northeast", "open door northeast", "closed door northeast",
              "open gate northeast", "closed gate northeast", nullptr, nullptr},
             {"northwest", "secret passage northwest", "open door northwest", "closed door northwest",
              "open gate northwest", "closed gate northwest", nullptr, nullptr},
             {"southeast", "secret passage southeast", "open door southeast", "closed door southeast",
              "open gate southeast", "closed gate southeast", nullptr, nullptr},
             {"southwest", "secret passage southwest", "open door southwest", "closed door southwest",
              "open gate southwest", "closed gate southwest", nullptr, nullptr},
             {"above", "secret passage above", nullptr, nullptr, nullptr, nullptr, "open trap door above",
              "closed trap door above"},
             {"below", "secret passage below", nullptr, nullptr, nullptr, nullptr, "open trap door below",
              "closed trap door below"}}};

        void append(const char *text, BufferedGameOutput &output)
        {
            output.append(text);
        }

        void appendExitText(std::size_t direction, const RoomRecord &room, VisibleExitDisplayContext &context)
        {
            const auto type = room.exitTypes[direction];
            const auto &text = kExitText[direction];

            if (type == 2)
            {
                const bool closed = room.exitStates[direction] != 0;
                if (direction < 8)
                {
                    append(closed ? text.closedDoor : text.openDoor, context.output);
                }
                else
                {
                    append(closed ? text.closedTrapDoor : text.openTrapDoor, context.output);
                }
            }
            else if (type == 6)
            {
                const auto messageNumber = room.exitMessages[direction];
                auto *message = messageNumber == 0 ? nullptr : context.messages.get_message_data(messageNumber);
                if (!message)
                {
                    append(text.secretFallback, context.output);
                }
                else
                {
                    context.formatting.prfExitMessageLine(message->line1, text.messageDirection);
                }
            }
            else if (type == 7)
            {
                const bool closed = room.exitParameters[direction] != 0;
                if (direction < 8)
                {
                    append(closed ? text.closedDoor : text.openDoor, context.output);
                }
                else
                {
                    append(closed ? text.closedTrapDoor : text.openTrapDoor, context.output);
                }
            }
            else if (type == 11)
            {
                const bool closed = room.exitParameters[direction] != 0;
                if (direction < 8)
                {
                    append(closed ? text.closedGate : text.openGate, context.output);
                }
                else
                {
                    append(closed ? text.closedTrapDoor : text.openTrapDoor, context.output);
                }
            }
            else
            {
                append(direction_name(direction), context.output);
            }
        }

    } // namespace

    void display_visible_exits(int user, RoomRecord *room, std::uint8_t sendOutput, VisibleExitDisplayContext &context)
    {
        int visibleCount = 0;
        auto *player = context.players.get_player(user);
        if (!player)
        {
            return;
        }
        if (!room)
        {
            room = context.rooms.get_room_data(player->roomNumber, player->mapNumber);
        }
        if (!room)
        {
            return;
        }

        // The DLL directly indexes a four-entry pointer table by this byte, with
        // no range check. Keep the unchecked index; valid player records use 0-3.
        context.output.append(kExitHeaderColours[player->colourModeAt7D0]);
        context.output.append("Obvious exits: ");

        for (std::size_t direction = 0; direction < 10; ++direction)
        {
            if (!visible_exit(*room, direction))
            {
                continue;
            }
            if (visibleCount != 0)
            {
                context.output.append(", ");
            }
            ++visibleCount;
            appendExitText(direction, *room, context);
        }

        if (visibleCount == 0)
        {
            context.output.append("NONE!!!\r");
        }
        else
        {
            context.output.append("\r");
        }

        if (sendOutput != 0)
        {
            context.output.tell_user(user);
        }
    }

} // namespace wccmmud

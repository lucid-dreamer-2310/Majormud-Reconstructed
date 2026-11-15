#include "exit_updates.hpp"
#include "direction_aliases.hpp"

#include <array>
#include <new>

namespace wccmmud
{

    // 0044f3d4. The native allocator obtains sixty zeroed 20-byte nodes at once.
    ExitUpdateEntry *allocate_exit_update(ExitUpdateQueue &queue)
    {
        if (!queue.freeList)
        {
            auto block = std::unique_ptr<ExitUpdateEntry[]>(new (std::nothrow) ExitUpdateEntry[60]{});
            if (!block)
            {
                return nullptr;
            }
            for (std::size_t index = 0; index + 1 < 60; ++index)
            {
                block[index].next = &block[index + 1];
            }
            auto *first = block.get();
            queue.allocations.push_back(std::move(block));
            queue.freeList = first;
        }
        auto *result = queue.freeList;
        queue.freeList = result->next;
        result->next = nullptr;
        return result;
    }

    // 0044f444.
    void recycle_exit_update(ExitUpdateEntry *entry, ExitUpdateQueue &queue)
    {
        if (!entry)
        {
            return;
        }
        entry->next = queue.freeList;
        queue.freeList = entry;
    }

    // 0044fa1d. Multiple updates for the same exit are allowed and retain FIFO
    // order. The scheduled delay uses the full argument even though the node keeps
    // only its low signed byte for the later countdown.
    void add_exit_to_list(std::uint32_t room, std::uint32_t map, std::uint32_t exit, std::int32_t countdown,
                          ExitUpdateQueue &queue, ExitUpdateScheduler &scheduler)
    {
        auto *entry = allocate_exit_update(queue);
        if (!entry)
        {
            return;
        }
        entry->room = room;
        entry->map = map;
        entry->exit = exit;
        entry->countdown = static_cast<std::int8_t>(countdown);
        entry->next = nullptr;
        if (queue.head)
        {
            queue.tail->next = entry;
        }
        else
        {
            queue.head = entry;
        }
        queue.tail = entry;
        // 0044FA6E uses a 32-bit IMUL. Multiply as unsigned bits so C++ cannot
        // treat overflow as undefined, then interpret the wrapped result signed.
        const auto delayBits = static_cast<std::uint32_t>(queue.tickInterval) * static_cast<std::uint32_t>(countdown);
        const auto delay = delayBits <= 0x7fffffffu
                               ? static_cast<std::int32_t>(delayBits)
                               : static_cast<std::int32_t>(static_cast<std::int64_t>(delayBits) - 0x100000000ll);
        scheduler.scheduleBackgroundExitUpdate(delay);
    }

    // 0044f45e. Process one queue head, requeueing a still-live countdown at the
    // tail before recycling the old node exactly as the native linked list does.
    void background_update_exits(ExitUpdateQueue &queue, MessageCache &messages, ExitBackgroundRuntime &runtime)
    {
        auto *current = queue.head;
        if (!current)
        {
            return;
        }

        const auto decremented = static_cast<std::uint8_t>(static_cast<std::uint8_t>(current->countdown) - 1u);
        current->countdown = static_cast<std::int8_t>(decremented);

        constexpr auto clearBrightWhite = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                          "\x1b[[\x1b[1;37m| \b \b \b \b]";

        if (current->countdown != 0)
        {
            add_exit_to_list(current->room, current->map, current->exit, decremented, queue, runtime);
        }
        else if (current->exit < kDirectionCount)
        {
            auto *room = runtime.get_room_data(current->room, current->map);
            if (room)
            {
                const auto exit = static_cast<std::size_t>(current->exit);
                const auto announceLock = [&](std::string_view object)
                {
                    runtime.append(clearBrightWhite);
                    runtime.append("The ");
                    runtime.append(object);
                    runtime.append(" to the ");
                    runtime.append(direction_name(exit));
                    runtime.append(" just locked!\r");
                    runtime.tell_room(room->mapNumber, room->roomNumber, -1, -1, 0, 1, 1, 0xff);
                };

                switch (room->exitTypes[exit])
                {
                case 2:
                    if (room->exitStates[exit] != 2)
                    {
                        room->exitStates[exit] = 2;
                        room->dirty = 1;
                        announceLock("door");
                    }
                    break;
                case 6:
                {
                    const auto lowParameter = static_cast<std::uint8_t>(room->exitParameters[exit]);
                    if ((lowParameter & 0x04u) != 0)
                    {
                        room->exitParameters[exit] = 2;
                        room->dirty = 1;
                    }
                    else if ((lowParameter & 0x08u) != 0)
                    {
                        const auto state = static_cast<std::int16_t>(room->exitStates[exit]);
                        const int magnitude = state < 0 ? -state : state;
                        if (magnitude >= 1 && magnitude <= 10)
                        {
                            room->exitParameters[exit] = (1u << (magnitude + 4)) - 0x10u;
                            room->dirty = 1;
                        }
                    }
                    break;
                }
                case 7:
                    if (static_cast<std::int16_t>(room->exitStates[exit]) < 1 && room->exitParameters[exit] != 2)
                    {
                        room->exitParameters[exit] = 2;
                        room->dirty = 1;
                        announceLock("door");
                    }
                    break;
                case 9:
                case 24:
                {
                    const auto state = static_cast<std::int16_t>(room->exitStates[exit]);
                    if (state == 1)
                    {
                        room->exitStates[exit] = 0;
                        room->dirty = 1;
                    }
                    else if (state == 4)
                    {
                        room->exitStates[exit] = 3;
                        room->dirty = 1;
                    }
                    break;
                }
                case 11:
                    if (static_cast<std::int16_t>(room->exitStates[exit]) < 1 && room->exitParameters[exit] != 2)
                    {
                        room->exitParameters[exit] = 2;
                        room->dirty = 1;
                        announceLock("gate");
                    }
                    break;
                case 16:
                {
                    const auto *message = messages.get_message_data(room->exitParameters[exit]);
                    const bool closing = room->exitVisibilityAt3B0[exit] == 0;
                    room->exitVisibilityAt3B0[exit] = closing ? 2u : 0u;
                    room->dirty = 1;
                    runtime.append(clearBrightWhite);
                    if (message)
                    {
                        runtime.appendDirectionFormat(message_line(*message, closing ? 2 : 1), direction_name(exit));
                    }
                    else
                    {
                        runtime.append("The exit to the ");
                        runtime.append(direction_name(exit));
                        runtime.append(closing ? " just closed!" : " just opened!");
                    }
                    runtime.append("\r");
                    runtime.tell_room(room->mapNumber, room->roomNumber, -1, -1, 0, 1, 1, 0xff);
                    add_exit_to_list(room->roomNumber, room->mapNumber, static_cast<std::uint32_t>(exit),
                                     static_cast<std::int16_t>(room->exitStates[exit]), queue, runtime);
                    break;
                }
                default:
                    break;
                }
            }
        }

        queue.head = current->next;
        recycle_exit_update(current, queue);
        if (!queue.head)
        {
            queue.tail = nullptr;
        }
    }

} // namespace wccmmud

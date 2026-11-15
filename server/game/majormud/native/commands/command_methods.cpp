#include "command_methods.hpp"

#include <cstring>
#include <new>
#include <string>
#include <utility>

namespace wccmmud
{

    // 00450d82: zeroed blocks of 40 nodes; reused text is deliberately not cleared.
    PendingCommand *allocate_pending_command(PendingCommands &state)
    {
        if (!state.freeList)
        {
            try
            {
                auto allocation = std::make_unique<PendingCommand[]>(40);
                for (std::size_t i = 0; i < 39; ++i)
                {
                    allocation[i].next = &allocation[i + 1];
                }
                auto *first = allocation.get();
                state.allocations.push_back(std::move(allocation));
                state.freeList = first;
            }
            catch (const std::bad_alloc &)
            {
                return nullptr;
            }
        }
        auto *command = state.freeList;
        state.freeList = command->next;
        command->next = nullptr;
        return command;
    }

    // 00450e0a: returns storage to a LIFO free list, not to the OS allocator.
    void recycle_pending_command(PendingCommand *command, PendingCommands &state)
    {
        if (!command)
        {
            return;
        }
        command->next = state.freeList;
        state.freeList = command;
    }

    // 00450d5e: only AL is the boolean return; upper EAX bits are incidental.
    bool commands_pending(int user, const PendingCommands &state)
    {
        return state.heads.at(static_cast<std::size_t>(user)) != nullptr;
    }

    // 00450e27.
    void cleanup_pending_commands(int user, PendingCommands &state)
    {
        auto &head = state.heads.at(static_cast<std::size_t>(user));
        while (head)
        {
            auto *command = head;
            head = command->next;
            recycle_pending_command(command, state);
        }
    }

    // 00450fa1: restore original input before saving at most 254 text bytes.
    void add_delayed_command(PendingCommands &state, PendingCommandRuntime &runtime)
    {
        auto *command = allocate_pending_command(state);
        if (!command)
        {
            return;
        }
        runtime.rstrin();
        std::strncpy(command->text, runtime.input(), 254);
        command->text[254] = '\0';
        command->next = nullptr;
        auto &head = state.heads.at(static_cast<std::size_t>(runtime.currentUser()));
        if (!head)
        {
            head = command;
            return;
        }
        auto *tail = head;
        int linksTraversed = 0;
        while (tail->next)
        {
            tail = tail->next;
            ++linksTraversed;
            if (linksTraversed == 8)
            {
                runtime.append("Why don't you slow down for a few seconds?\r");
                runtime.tell_user(runtime.currentUser());
            }
            if (linksTraversed >= 12)
            {
                runtime.append("You are typing too quickly - command ignored\r");
                runtime.tell_user(runtime.currentUser());
                recycle_pending_command(command, state);
                return;
            }
        }
        tail->next = command;
    }

    // 00450e7f: dequeue and recycle BEFORE executing. The executed command can
    // enqueue or clear more work; the final empty check must observe those changes.
    void execute_pending_command(int user, PendingCommands &state, PendingCommandRuntime &runtime)
    {
        const int previousUser = runtime.currentUser();
        auto &head = state.heads.at(static_cast<std::size_t>(user));
        if (!head)
        {
            runtime.echonu(user);
            return;
        }
        auto *next = head->next;
        runtime.setInput(head->text);
        recycle_pending_command(head, state);
        head = next;
        runtime.curusr(user);
        runtime.append(std::string(runtime.input()) + '\r');
        runtime.tell_user(user);
        if (runtime.diagnosticsEnabled(user))
        {
            runtime.append(std::string("Pend: ") + runtime.input() + '\r');
            runtime.tell_user(user);
        }
        runtime.parsin();
        runtime.execute_input(true);
        runtime.curusr(previousUser);
        if (!commands_pending(user, state))
        {
            runtime.echonu(user);
        }
    }

    // 0046997c.
    void reset_multiple_options(MultipleOptions &state)
    {
        state.count = 0;
    }

    // 00469984: preserve the original BBS terminal-format sequences and CR bytes.
    std::int32_t add_multiple_option(const char *option, MultipleOptions &state, BufferedGameOutput &output)
    {
        if (state.count == 0)
        {
            output.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]\x1b[[\x1b[1;31m| \b \b \b \b]");
            output.append("Please be more specific.  You could have meant any of these:\r");
            output.append("\x1b[[\x1b[0;37m| \b \b \b \b]");
        }
        ++state.count;
        output.append(std::string("-- ") + option + '\r');
        return state.count <= 0x7fffffffU ? static_cast<std::int32_t>(state.count)
                                          : -1 - static_cast<std::int32_t>(0xffffffffU - state.count);
    }

    // 004699ce: return the supplied byte, not a normalized boolean.
    std::uint8_t terminate_multiple_matches(std::uint8_t discard, MultipleOptions &state, BufferedGameOutput &output)
    {
        if (discard != 0)
        {
            output.clrprf();
        }
        else
        {
            output.tell_user(output.currentUser());
        }
        state.count = 0;
        return discard;
    }

    // 0043e3cc. The flags' individual meanings remain unresolved.
    void clear_spell_told_flags(SpellToldFlags &state)
    {
        state.at485964 = 0;
        state.at485965 = 0;
    }

} // namespace wccmmud

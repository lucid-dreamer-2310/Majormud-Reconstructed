#include "forget_methods.hpp"

#include <algorithm>
#include <cstring>
#include <new>
#include <string>
#include <utility>

namespace wccmmud
{

    // 00476138: entry must be nonnull and detached from the active list.
    void recycle_forget_entry(ForgetEntry *entry, ForgetLists &state)
    {
        entry->next = state.freeList;
        state.freeList = entry;
    }

    // 0047614e: reused names are not cleared; only the next pointer is reset.
    ForgetEntry *allocate_forget_entry(ForgetLists &state)
    {
        if (state.freeList)
        {
            auto *entry = state.freeList;
            state.freeList = entry->next;
            entry->next = nullptr;
            return entry;
        }
        try
        {
            auto allocation = std::make_unique<ForgetEntry>();
            auto *entry = allocation.get();
            state.allocations.push_back(std::move(allocation));
            return entry;
        }
        catch (const std::bad_alloc &)
        {
            return nullptr;
        }
    }

    // 0047617b: traversal order is newest-first. Always flush to the given user.
    void display_forget_list(int user, const ForgetLists &state, BufferedGameOutput &output)
    {
        const auto *entry = state.heads.at(static_cast<std::size_t>(user));
        output.append(entry ? "Forgotten Users:\r" : "You have not forgotten any users.\r");
        for (; entry; entry = entry->next)
        {
            output.append(std::string(entry->name) + '\r');
        }
        output.tell_user(user);
    }

    // 004761d8: remove the first sameas match; otherwise prepend, capped at
    // max(20, terminalCount). Recycled entries remain available across users.
    void toggle_forgotten_user(int user, const char *name, ForgetLists &state, TextPrimitives &text,
                               ForgetRuntime &runtime)
    {
        auto &head = state.heads.at(static_cast<std::size_t>(user));
        auto **link = &head;
        int count = 0;
        while (*link)
        {
            if (text.sameas((*link)->name, name) != 0)
            {
                // 00476208 reloads *link after sameas; callbacks can replace it.
                auto *entry = *link;
                *link = entry->next;
                recycle_forget_entry(entry, state);
                runtime.append(std::string("You have no longer forgotten ") + name + '\n');
                runtime.tell_user(user);
                return;
            }
            ++count;
            // 00476235 also advances from the reloaded node on a miss.
            link = &(*link)->next;
        }
        if (count >= std::max(20, runtime.terminalCount()))
        {
            runtime.append("Your forget list is too long.\r");
            runtime.tell_user(user);
            return;
        }
        auto *entry = allocate_forget_entry(state);
        if (!entry)
        {
            return; // silent allocation failure, just as in the DLL
        }
        std::strcpy(entry->name, name);
        entry->next = head;
        head = entry;
        runtime.append(std::string("You have now forgotten ") + name + '\n');
        runtime.tell_user(user);
    }

    // 004762d4: handled=true even if adding fails or the list is already full.
    bool cmd_forget(int user, ForgetLists &state, TextPrimitives &text, ForgetRuntime &runtime)
    {
        if (runtime.argumentCount() == 1)
        {
            display_forget_list(user, state, runtime);
            return true;
        }
        runtime.rstrin();
        if (std::strlen(runtime.argument(1)) >= 11)
        {
            return false;
        }
        toggle_forgotten_user(user, runtime.argument(1), state, text, runtime);
        return true;
    }

    // 0047632a: return every node to the shared pool, preserving LIFO order.
    void clear_forget_list(int user, ForgetLists &state)
    {
        auto &head = state.heads.at(static_cast<std::size_t>(user));
        while (head)
        {
            auto *next = head->next;
            recycle_forget_entry(head, state);
            head = next;
        }
    }

    // 0047638f: no player lookup for an empty list. Match the other player's
    // name at +0x1e through the imported sameas primitive, not a guessed matcher.
    bool is_user_forgotten(int user, int otherUser, const ForgetLists &state, PlayerRecords &players,
                           TextPrimitives &text)
    {
        const auto *entry = state.heads.at(static_cast<std::size_t>(user));
        if (!entry)
        {
            return false;
        }
        const auto *other = players.get_player(otherUser);
        if (!other)
        {
            return false;
        }
        for (; entry; entry = entry->next)
        {
            if (text.sameas(entry->name, other->name) != 0)
            {
                return true;
            }
        }
        return false;
    }

} // namespace wccmmud

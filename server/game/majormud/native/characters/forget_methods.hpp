#pragma once

#include "command_methods.hpp"
#include "game_methods.hpp"

namespace wccmmud
{

    // DLL node: 12 name bytes followed by a 32-bit link. Semantic native pointers
    // are wider on 64-bit hosts, so this is not a binary overlay.
    struct ForgetEntry
    {
            char name[12]{};
            ForgetEntry *next = nullptr;
    };

    struct ForgetLists
    {
            explicit ForgetLists(std::size_t users) : heads(users, nullptr)
            {
            }

            std::vector<ForgetEntry *> heads; // runtime entry user*0xc0 +0xa0
            ForgetEntry *freeList = nullptr;  // DLL 00490624
            std::vector<std::unique_ptr<ForgetEntry>> allocations;
    };

    class ForgetRuntime : public BufferedGameOutput
    {
        public:
            virtual int terminalCount() const = 0;
            virtual int argumentCount() const = 0;
            virtual void rstrin() = 0;
            // Valid NUL-terminated BBS argument after rstrin. Argument 1 must exist
            // whenever argumentCount != 1, as required by the original call path.
            virtual const char *argument(std::size_t index) const = 0;
    };

    // Recovered names for FUN_00476138, FUN_0047614e, FUN_0047617b, FUN_004761d8.
    void recycle_forget_entry(ForgetEntry *entry, ForgetLists &state);
    ForgetEntry *allocate_forget_entry(ForgetLists &state);
    void display_forget_list(int user, const ForgetLists &state, BufferedGameOutput &output);
    // name must be NUL-terminated and at most 10 bytes, as enforced by cmd_forget.
    void toggle_forgotten_user(int user, const char *name, ForgetLists &state, TextPrimitives &text,
                               ForgetRuntime &runtime);
    bool cmd_forget(int user, ForgetLists &state, TextPrimitives &text, ForgetRuntime &runtime);
    void clear_forget_list(int user, ForgetLists &state);
    bool is_user_forgotten(int user, int otherUser, const ForgetLists &state, PlayerRecords &players,
                           TextPrimitives &text);

} // namespace wccmmud

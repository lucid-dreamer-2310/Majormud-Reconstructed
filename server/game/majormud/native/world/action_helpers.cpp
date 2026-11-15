#include "action_helpers.hpp"

#include "player_methods.hpp"
#include "runtime_helpers.hpp"

#include <array>
#include <cstring>
#include <initializer_list>
#include <string>

namespace wccmmud
{
    namespace
    {
        constexpr auto clearLine = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]";
        constexpr std::array<std::string_view, 4> actionColours{
            "\x1b[[\x1b[0;32m| \b \b \b \b]", "\x1b[[\x1b[0;32m| \b \b \b \b]", "\x1b[[\x1b[0;32m| \b \b \b \b]",
            "\x1b[[\x1b[0;32m| \b \b \b \b]"};

        void stopActionChain(char *&next)
        {
            if (next)
            {
                next[-1] = ':';
            }
            next = nullptr;
        }

        const char *argumentAfter(const char *token, ActionPrimitives &text)
        {
            return text.skpwht(text.skpwrd(token));
        }

        std::string actionName(const ActionRecord &record)
        {
            const auto *bytes = reinterpret_cast<const char *>(&record);
            std::size_t length = 0;
            while (length < 30 && bytes[length] != '\0')
            {
                ++length;
            }
            while (length != 0)
            {
                const auto value = static_cast<unsigned char>(bytes[length - 1]);
                if (value != ' ' && value != '\t' && value != '\r' && value != '\n' && value != '\f' && value != '\v')
                {
                    break;
                }
                --length;
            }
            return std::string(bytes, length);
        }

        void clearActionMovementState(PlayerRecord &player)
        {
            player.movementBlockAt5F6 = 0;
            player.flagsAt6F4 &= static_cast<std::uint16_t>(~0x0004u);
        }

        std::string substitutedActionText(const char *source, const PlayerRecord &actor, int user, const char *extra,
                                          ActionCommandRuntime &runtime)
        {
            return runtime.substituteActionText(source, actor, user, extra);
        }

        void appendLiteralActionText(const char *source, const PlayerRecord &actor, int user, const char *extra,
                                     ActionCommandRuntime &runtime)
        {
            // prf("%s\r", text): one prf.
            runtime.append(substitutedActionText(source, actor, user, extra, runtime) + "\r");
        }

        // strcpy(recbuf, spr(text, ...)); then the prefixes (colour, line clear); then prf("%s\r", recbuf): the line
        // is built before its prefixes are printed.
        void appendFormattedActionText(const char *source, const PlayerRecord &actor, int user, const char *extra,
                                       std::initializer_list<std::string_view> arguments, ActionCommandRuntime &runtime,
                                       std::initializer_list<std::string_view> prefixes = {})
        {
            const auto format = substitutedActionText(source, actor, user, extra, runtime);
            const auto line = runtime.formatActionText(format, std::vector<std::string_view>(arguments)) + "\r";
            for (const auto prefix : prefixes)
            {
                runtime.append(prefix);
            }
            runtime.append(line);
        }

        void appendActionColour(const PlayerRecord &viewer, ActionCommandRuntime &runtime)
        {
            runtime.append(actionColours[viewer.colourModeAt7D0]);
        }

        void finishActorAction(int user, ActionCommandRuntime &runtime)
        {
            runtime.prfPrompt(user);
            runtime.tell_user(user);
        }
    } // namespace

    // 00460288. The DLL counts records, allocates that many 36-byte entries, then
    // starts a second database pass to populate them. Its global count is not
    // cleared on repeat calls, so later passes can leave zeroed trailing entries.
    void initialize_ljngame_actions(ActionNameIndex &index, ActionTable &table)
    {
        ActionRecord record{};
        auto count = index.entries.size();
        if (table.first(record))
        {
            do
            {
                ++count;
            } while (table.next(record));
        }
        if (count == 0)
        {
            return;
        }

        index.entries.assign(count, ActionNameEntry{});
        if (!table.first(record))
        {
            return;
        }
        std::size_t position = 0;
        do
        {
            index.entries[position++] = {actionName(record), record.flagsAt38E};
        } while (position < count && table.next(record));
    }

    std::int32_t ActionNameIndex::count() const
    {
        if (observedCount)
        {
            return *observedCount;
        }
        const auto bits = static_cast<std::uint32_t>(entries.size());
        return bits <= 0x7fffffffu ? static_cast<std::int32_t>(bits)
                                   : static_cast<std::int32_t>(static_cast<std::int64_t>(bits) - 0x100000000LL);
    }

    // 004603db. Names are separated by spaces, followed by one carriage return.
    void display_list_of_actions(const ActionNameIndex &index, ActionListOutput &output)
    {
        output.setTerminalMode(output.currentUser(), 0x4f);
        for (std::int32_t position = 0; position < index.count(); ++position)
        {
            output.appendActionName(index.entries[static_cast<std::size_t>(position)].name.c_str());
        }
        output.append("\r");
        output.tell_user(output.currentUser());
        output.setTerminalMode(output.currentUser(), 0);
    }

    // 00460443. The result is the cached flag value, while destination receives a
    // fresh database record. A failed load continues scanning later cached names.
    std::int32_t find_mud_action(const char *query, ActionRecord &destination, const ActionNameIndex &index,
                                 ActionTable &table, TextPrimitives &text)
    {
        for (std::int32_t position = 0; position < index.count(); ++position)
        {
            const auto slot = static_cast<std::size_t>(position);
            if (text.sameas(query, index.entries[slot].name.c_str()) == 0)
            {
                continue;
            }
            table.selectActionBlock();
            const bool loaded = table.loadByName(index.entries[slot].name.c_str(), destination);
            table.restoreActionBlock();
            if (loaded)
            {
                return index.entries[slot].flags;
            }
        }
        return 0;
    }

    // 004604c7. Dispatch one WCCACTS2 emote using the action's cached flag mask,
    // the shared target resolver and the record's audience-specific templates.
    std::uint32_t handle_ljn_actions(const ActionNameIndex &index, ActionTable &table, MultipleOptions &options,
                                     ActionCommandRuntime &runtime)
    {
        const int user = runtime.currentUser();
        auto *actor = runtime.get_player(user);
        if (runtime.argumentCount() == 0 || !actor || (actor->flagsAt700 & 0x0200u) != 0)
        {
            return 0;
        }

        auto *command = runtime.argument(0);
        const auto *followingWord = runtime.skpwrd(command);
        char saved = '\0';
        if (followingWord)
        {
            auto *separator = const_cast<char *>(followingWord);
            saved = *separator;
            *separator = '\0';
        }

        ActionRecord action{};
        const auto signedFlags = runtime.findMudAction(command, action, index, table);

        if (followingWord)
        {
            *const_cast<char *>(followingWord) = saved;
        }
        const auto flags = static_cast<std::uint32_t>(signedFlags);

        if (runtime.argumentCount() < 2)
        {
            if ((flags & 1u) == 0)
            {
                return 0;
            }
            clearActionMovementState(*actor);

            appendActionColour(*actor, runtime);
            appendLiteralActionText(action.singleToUser, *actor, user, nullptr, runtime);
            runtime.prfPrompt(user);
            runtime.tell_user(user);

            runtime.append(clearLine);
            appendFormattedActionText(action.singleToRoom, *actor, user, nullptr,
                                      {actor->name, possessive_pronoun(user, runtime), ""}, runtime);
            runtime.tell_room(actor->mapNumber, actor->roomNumber, user, -1, 0, 0, 1, 0x0c);
            return 1;
        }

        std::uint32_t targetMask = 0;
        if ((flags & 0x02u) != 0)
        {
            targetMask |= 0x02u;
        }
        if ((flags & 0x04u) != 0)
        {
            targetMask |= 0x01u;
        }
        if ((flags & 0x08u) != 0)
        {
            targetMask |= 0x04u;
        }
        if ((flags & 0x10u) != 0)
        {
            targetMask |= 0x10u;
        }
        if ((flags & 0x20u) != 0)
        {
            targetMask |= 0xf017u;
        }

        std::uint32_t targetType = 0;
        std::uint32_t auxiliary = 0;
        int matchCount = 0;
        auto target = runtime.findActionTarget(actor->roomNumber, actor->mapNumber, runtime.argument(1), &targetType,
                                               &auxiliary, &matchCount, targetMask, options);
        runtime.terminateMultipleMatches(options);
        if ((targetType & 0x20u) != 0)
        {
            return 0;
        }

        if (targetType == 0)
        {
            if ((flags & 0x02u) == 0 || h_ljnsame(runtime.argument(1), actor->name, runtime) == 0)
            {
                return 0;
            }
            target = static_cast<std::uint32_t>(user);
            targetType = 1;
        }

        switch (targetType)
        {
        case 1:
        {
            if ((flags & 0x02u) == 0)
            {
                return 0;
            }
            auto *targetPlayer = runtime.get_player(static_cast<int>(target));
            if (!targetPlayer)
            {
                return 0;
            }
            if (static_cast<int>(target) != user &&
                (targetPlayer->movementBlockAt5F6 != 0 || (targetPlayer->flagsAt6F4 & 0x0004u) != 0))
            {
                return 0;
            }
            clearActionMovementState(*actor);

            appendFormattedActionText(action.userToUser, *actor, user, targetPlayer->name, {targetPlayer->name, ""},
                                      runtime, {actionColours[actor->colourModeAt7D0]});
            finishActorAction(user, runtime);
            appendFormattedActionText(action.userToOtherUser, *actor, user, targetPlayer->name, {actor->name, ""},
                                      runtime, {clearLine, actionColours[targetPlayer->colourModeAt7D0]});
            runtime.prfPrompt(static_cast<int>(target));
            runtime.tell_user(static_cast<int>(target));

            runtime.append(clearLine);
            appendFormattedActionText(action.userToRoom, *actor, user, targetPlayer->name,
                                      {actor->name, targetPlayer->name, ""}, runtime);
            runtime.tell_room(actor->mapNumber, actor->roomNumber, user, static_cast<int>(target), 0, 0, 1, 0x0c);
            return 1;
        }
        case 2:
        {
            if ((flags & 0x04u) == 0)
            {
                return 0;
            }
            const auto *monster = runtime.get_monster_data(target);
            if (!monster)
            {
                return 0;
            }
            clearActionMovementState(*actor);

            appendFormattedActionText(action.monsterToUser, *actor, user, monster->name, {monster->name, ""}, runtime,
                                      {actionColours[actor->colourModeAt7D0]});
            finishActorAction(user, runtime);
            appendFormattedActionText(action.monsterToRoom, *actor, user, monster->name,
                                      {actor->name, monster->name, ""}, runtime, {clearLine});
            runtime.tell_room(actor->mapNumber, actor->roomNumber, user, -1, 0, 0, 1, 0x0c);
            return 1;
        }
        case 4:
        {
            if ((flags & 0x10u) == 0)
            {
                return 0;
            }
            const auto *item = runtime.get_item_data(target);
            if (!item)
            {
                return 0;
            }
            clearActionMovementState(*actor);

            appendFormattedActionText(action.floorItemToUser, *actor, user, item->name, {item->name, ""}, runtime,
                                      {actionColours[actor->colourModeAt7D0]});
            finishActorAction(user, runtime);
            appendFormattedActionText(action.floorItemToRoom, *actor, user, item->name, {actor->name, item->name, ""},
                                      runtime, {clearLine});
            runtime.tell_room(actor->mapNumber, actor->roomNumber, user, -1, 0, 0, 1, 0x0c);
            return 1;
        }
        case 8:
        {
            if ((flags & 0x08u) == 0)
            {
                return 0;
            }
            const auto *item = runtime.get_item_data(target);
            if (!item)
            {
                return 0;
            }
            clearActionMovementState(*actor);

            appendFormattedActionText(action.inventoryToUser, *actor, user, item->name, {item->name, ""}, runtime,
                                      {actionColours[actor->colourModeAt7D0]});
            finishActorAction(user, runtime);
            appendFormattedActionText(action.inventoryToRoom, *actor, user, item->name,
                                      {actor->name, possessive_pronoun(user, runtime), item->name, ""}, runtime,
                                      {clearLine});
            runtime.tell_room(actor->mapNumber, actor->roomNumber, user, -1, 0, 0, 1, 0x0c);
            return 1;
        }
        default:
            return 0;
        }
    }

    std::int32_t ActionCommandRuntime::findMudAction(const char *query, ActionRecord &destination,
                                                     const ActionNameIndex &index, ActionTable &table)
    {
        return find_mud_action(query, destination, index, table, *this);
    }

    std::uint32_t ActionCommandRuntime::findActionTarget(std::uint32_t room, std::uint32_t map, char *query,
                                                         std::uint32_t *targetType, std::uint32_t *auxiliary,
                                                         int *matchCount, std::uint32_t flags, MultipleOptions &options)
    {
        return find_action_target(room, map, query, targetType, auxiliary, matchCount, flags, options, *this);
    }

    void ActionCommandRuntime::terminateMultipleMatches(MultipleOptions &options)
    {
        terminate_multiple_matches(1, options, *this);
    }

    std::string ActionCommandRuntime::substituteActionText(const char *source, const PlayerRecord &actor, int user,
                                                           const char *extra)
    {
        return substitute_string(source, actor, user, extra, *this, *this, *this, {}, experienceTrace());
    }

    // 0046cd17: fixed special-command text block 1510 (0x5e6).
    void perform_sysop_text_block(int user, TextBlockTable &blocks, ActionExecutor &actions, CommandTrace *trace)
    {
        (void)perform_text_block_as_special_command(user, 0x5e6, blocks, actions, trace);
    }

    // 0046f360: player line is literal; bystander line formats the player's name.
    // Message line 3 is not read, and this helper makes no random call.
    void display_action_message(std::uint32_t message, int user, const PlayerRecord *player, MessageCache &messages,
                                ActionMessageOutput &output)
    {
        const auto *record = messages.get_message_data(message);
        if (!record)
        {
            return;
        }
        if (record->line1[0] != '\0')
        {
            output.append(clearLine);
            output.append(std::string(message_line(*record, 1)) + '\r');
            output.tell_user(user);
        }
        if (record->line2[0] != '\0' && player)
        {
            output.append(clearLine);
            output.appendNameFormat(message_line(*record, 2), player->name);
            output.append("\r");
            output.tell_room(player->mapNumber, player->roomNumber, user, -1, 0, 1, 1, 0xff);
        }
    }

    // 0046f887. Named destinations use fixed map/room ranges. The host RNG's
    // endpoint convention is kept by the runtime adapter.
    std::uint8_t action_teleport(int user, PlayerRecord &player, const char *command, char *&next,
                                 ActionPrimitives &text, ActionTeleportRuntime &runtime)
    {
        if (!command)
        {
            return 1;
        }
        std::int32_t room = 0;
        std::int32_t map = 0;
        const auto is = [&](const char *name) { return text.sameto(name, command) != 0; };
        const auto range = [&](int first, int last) { return runtime.lngrnd(first, last); };
        const auto split = [&](int first1, int last1, int first2, int last2)
        { return runtime.genrdn(1, 3) == 2 ? range(first2, last2) : range(first1, last1); };

        if (is("teleport_silvermere"))
        {
            map = 1;
            const auto area = runtime.genrdn(1, 18);
            switch (area)
            {
            case 2:
                room = range(0x0c, 0x25);
                break;
            case 3:
                room = range(0x2d, 0x3e);
                break;
            case 4:
                room = range(0x42, 0x6c);
                break;
            case 5:
                room = range(0x70, 0x74);
                break;
            case 6:
                room = range(0x75, 0x81);
                break;
            case 7:
                room = range(0x82, 0x8d);
                break;
            case 8:
                room = range(0x8f, 0x92);
                break;
            case 9:
                room = range(0xb8, 0xbf);
                break;
            case 10:
                room = range(0xcf, 0xe6);
                break;
            case 11:
                room = range(0xe7, 0xee);
                break;
            case 12:
                room = range(0xf0, 0x100);
                break;
            case 13:
                room = range(0x12d, 0x130);
                break;
            case 14:
                room = range(0x158, 0x15c);
                break;
            case 15:
                room = range(0x18a, 0x18d);
                break;
            case 16:
                room = range(0x1b5, 0x1bd);
                break;
            case 17:
                room = range(0x3f5, 0x3f8);
                break;
            default:
                room = range(3, 10);
                break;
            }
        }
        else if (is("teleport_sewers"))
        {
            map = 1;
            room = split(0x223, 0x2e1, 0x2ef, 0x32f);
        }
        else if (is("teleport_slumsewers"))
        {
            map = 1;
            room = range(0x35b, 0x3f2);
        }
        else if (is("teleport_slums"))
        {
            map = 1;
            room = range(0x430, 0x4cf);
        }
        else if (is("teleport_darkwood"))
        {
            map = 1;
            room = split(0x574, 0x589, 0x66f, 0x6d6);
        }
        else if (is("teleport_eldergrove"))
        {
            map = 7;
            room = range(0x15, 0x85);
        }
        else if (is("teleport_labyrinth"))
        {
            map = 1;
            room = range(0x724, 0x83a);
        }
        else if (is("teleport_blackcaverns"))
        {
            map = 1;
            room = range(0x5aa, 0x663);
        }
        else if (is("teleport_fungushazy"))
        {
            map = 7;
            room = range(0x9c, 0x2d9);
        }
        else if (is("teleport_crackedlava"))
        {
            map = 7;
            room = range(0x2dc, 0x3ee);
        }
        else if (is("teleport_blackfortress"))
        {
            map = 7;
            room = split(0x495, 0x4c1, 0x4c7, 0x504);
        }
        else if (is("teleport_obsidian"))
        {
            map = 7;
            room = range(0x509, 0x54e);
        }
        else
        {
            const char *roomText = argumentAfter(command, text);
            if (roomText)
            {
                room = text.atol(roomText);
                const char *mapText = argumentAfter(roomText, text);
                if (mapText)
                {
                    map = text.atol(mapText);
                }
            }
        }

        if (room != 0 && map != 0)
        {
            player.draggedUser = -1;
            runtime.stopFollowing(user, -1);
            runtime.setPlayerRoom(user, static_cast<std::uint32_t>(room), static_cast<std::uint32_t>(map));
            if (player.roomNumber != static_cast<std::uint32_t>(room) ||
                player.mapNumber != static_cast<std::uint32_t>(map))
            {
                stopActionChain(next);
                return 2;
            }
        }
        return 1;
    }

    // 0046fdda. The DLL restarts tokenization at command for the operation and for
    // a failure message. With ordinary numeric syntax this compares "set" etc.
    // against the numeric tail, so valid flag actions silently do nothing. Keep
    // the otherwise reachable controlled-service branches and their bank alias.
    std::uint8_t action_player_flag(int user, PlayerRecord &player, const char *command, char *&next,
                                    ActionPrimitives &text, MessageCache &messages, ActionMessageOutput &output)
    {
        if (!command)
        {
            return 1;
        }
        const char *numberText = argumentAfter(command, text);
        if (!numberText)
        {
            return 1;
        }
        const auto number = text.atol(numberText);
        if (number < 1 || number > 64)
        {
            stopActionChain(next);
            return 2;
        }
        const auto bit = std::uint32_t{1} << ((number - 1) & 31);
        auto &selected = number <= 32 ? player.scriptFlags1To32At71C : player.scriptFlags33To64At460;
        const char *operation = argumentAfter(command, text);
        if (text.sameto("set", operation) != 0)
        {
            selected |= bit;
        }
        else
        {
            const auto flagIsSet = [&]
            {
                const bool lowSet = number <= 32 && (player.scriptFlags1To32At71C & bit) != 0;
                const bool highSet = (player.scriptFlags33To64At460 & bit) != 0;
                return lowSet || highSet;
            };
            const bool check = text.sameto("check", operation) != 0;
            bool failed = check && !flagIsSet();
            if (!check)
            {
                const bool test = text.sameto("test", operation) != 0;
                failed = test && flagIsSet();
                if (!test && text.sameto("clear", operation) != 0)
                {
                    selected &= ~bit;
                }
            }
            if (failed)
            {
                const char *messageText = argumentAfter(command, text);
                if (messageText)
                {
                    display_action_message(static_cast<std::uint32_t>(text.atol(messageText)), user, &player, messages,
                                           output);
                }
                stopActionChain(next);
                return 2;
            }
        }
        return 1;
    }

    // 0046f3fa.
    std::uint8_t action_deduct_copper(int user, const PlayerRecord *player, const char *command, char *&next,
                                      ActionPrimitives &text, PlayerRecords &players, MessageCache &messages,
                                      ActionMessageOutput &output, const CurrencyNames &names, CurrencyRates rates)
    {
        const char *amountText = text.skpwht(text.skpwrd(command));
        if (!amountText)
        {
            return 1;
        }
        Currency requested{};
        requested.copper = static_cast<std::uint32_t>(text.atol(amountText));
        if (check_currency(user, requested, players, rates))
        {
            deduct_currency(user, requested, false, players, output, names, rates);
            return 1;
        }

        const char *messageText = text.skpwht(text.skpwrd(amountText));
        if (messageText)
        {
            display_action_message(static_cast<std::uint32_t>(text.atol(messageText)), user, player, messages, output);
        }
        if (next)
        {
            next[-1] = ':';
        }
        next = nullptr;
        return 2;
    }

    // 00470116. Only a resolved current room can make this condition fail; a
    // missing room silently leaves the action chain running.
    std::uint8_t action_check_monster_template(int user, const PlayerRecord &player, const char *command, char *&next,
                                               ActionPrimitives &text, RoomRecords &rooms, MonsterRecords &monsters,
                                               MessageCache &messages, ActionMessageOutput &output)
    {
        const char *templateText = text.skpwht(text.skpwrd(command));
        if (!templateText)
        {
            return 1;
        }
        const auto templateId = static_cast<std::uint32_t>(text.atol(templateText));
        const auto *room = rooms.get_room_data(player.roomNumber, player.mapNumber);
        if (!room)
        {
            return 1;
        }

        bool found = false;
        for (const auto number : room->monsterIds)
        {
            if (number == 0)
            {
                continue;
            }
            const auto *monster = monsters.get_monster_data(number);
            if (monster && monster->templateId == templateId)
            {
                found = true;
            }
        }
        if (found)
        {
            return 1;
        }

        const char *messageText = text.skpwht(text.skpwrd(templateText));
        if (messageText)
        {
            display_action_message(static_cast<std::uint32_t>(text.atol(messageText)), user, &player, messages, output);
        }
        if (next)
        {
            next[-1] = ':';
        }
        next = nullptr;
        return 2;
    }

    // 0046f4a5: checks ACTIVE spells, not the player's learned-spell list.
    std::uint8_t action_checkspell(int user, const PlayerRecord &player, const char *command, char *&next,
                                   ActionPrimitives &text, TextBlockTable &blocks, ActionExecutor &actions)
    {
        auto *remaining = next;
        std::uint8_t result = 1;
        if (const auto *argument = argumentAfter(command, text))
        {
            const auto id = static_cast<std::uint32_t>(text.atol(argument));
            bool found = false;
            for (const auto active : player.activeSpells)
            {
                if (active == id)
                {
                    found = true; // zero also compares; no empty-slot skip
                }
            }
            if (!found)
            {
                if (const auto *fallback = argumentAfter(argument, text))
                {
                    perform_text_block_as_special_command(user, static_cast<std::uint32_t>(text.atol(fallback)), blocks,
                                                          actions);
                }
                // The fallback runs BEFORE restoring the caller's colon.
                stopActionChain(remaining);
                result = 2;
            }
        }
        next = remaining;
        return result;
    }

    // 0046fff6: already-known spells silently succeed; scan all 100 slots,
    // independently of maximumKnownSpells. Eligibility/add failures stop the chain.
    std::uint8_t action_learnspell(int user, const PlayerRecord &player, const char *command, char *&next,
                                   ActionPrimitives &text, PlayerRecords &players, SpellRecords &spells,
                                   ClassRecords &classes, EquipmentUseState &state, BufferedGameOutput &output)
    {
        auto *remaining = next;
        std::uint8_t result = 1;
        if (const auto *argument = argumentAfter(command, text))
        {
            const auto id = static_cast<std::uint32_t>(text.atol(argument));
            const auto *spell = spells.get_spell_data(id); // lookup even for ID zero
            if (id == 0 || !spell)
            {
                stopActionChain(remaining);
                result = 2;
            }
            else
            {
                bool known = false;
                for (const auto entry : player.knownSpells)
                {
                    if (entry == id)
                    {
                        known = true;
                        break;
                    }
                }
                if (!known)
                {
                    output.append(clearLine);
                    if (!user_can_use_spell(&player, spell, classes, spells, state, output) ||
                        !add_spell_to_spellbook(user, id, players))
                    {
                        output.append("You don't know what to do with this!\r");
                        stopActionChain(remaining);
                        result = 2;
                    }
                    else
                    {
                        output.append(std::string("You learn the spell ") + spell->name + ".\r");
                    }
                    output.tell_user(user);
                }
            }
        }
        next = remaining;
        return result;
    }

    // 0046f53a: randomized failure runs a text block; fixed-threshold failure
    // displays a message. In both cases restore the colon BEFORE the callback.
    std::uint8_t action_testskill(int user, const PlayerRecord &player, const char *command, char *&next,
                                  std::uint8_t mode, ActionPrimitives &text, TextBlockTable &blocks,
                                  ActionExecutor &actions, MessageCache &messages, ActionMessageOutput &output,
                                  RandomSource &random)
    {
        auto *remaining = next;
        std::uint8_t result = 1;
        if (const auto *skill = argumentAfter(command, text))
        {
            const auto is = [&](const char *name) { return text.sameto(name, skill) != 0; };
            const auto signedSkill = [](std::uint16_t bits) -> std::int32_t
            { return bits < 0x8000 ? static_cast<std::int32_t>(bits) : static_cast<std::int32_t>(bits) - 65536; };
            std::int32_t maximumRoll = 150;
            std::int32_t value;
            if (is("agility"))
            {
                value = player.effectiveAgility;
            }
            else if (is("strength"))
            {
                value = player.effectiveStrength;
            }
            else if (is("intellect"))
            {
                value = player.effectiveIntellect;
            }
            else if (is("wisdom"))
            {
                value = player.effectiveWillpower;
            }
            else if (is("health"))
            {
                value = player.effectiveHealth;
            }
            else if (is("charm"))
            {
                value = player.effectiveCharm;
            }
            else if (is("spellcasting"))
            {
                maximumRoll = 175;
                value = signedSkill(player.spellCasting);
            }
            else if (is("perception"))
            {
                maximumRoll = 110;
                value = signedSkill(player.perception);
            }
            else if (is("stealth"))
            {
                maximumRoll = 175;
                value = signedSkill(player.stealth);
            }
            else if (is("thievery"))
            {
                maximumRoll = 175;
                value = signedSkill(player.thievery);
            }
            else if (is("traps"))
            {
                maximumRoll = 175;
                value = signedSkill(player.traps);
            }
            else if (is("picklocks"))
            {
                maximumRoll = 175;
                value = signedSkill(player.picklocks);
            }
            else if (is("tracking"))
            {
                maximumRoll = 175;
                value = signedSkill(player.tracking);
            }
            else if (is("magicresistance"))
            {
                value = player.magicResistanceCopy;
            }
            else if (is("current_hp"))
            {
                maximumRoll = 100;
                value = player.healthAtB0;
            }
            else
            {
                maximumRoll = 100;
                value = 0;
            }
            const auto *firstArgument = argumentAfter(skill, text);
            auto first = text.atol(firstArgument); // DLL requires this numeric argument
            const auto *secondArgument = argumentAfter(firstArgument, text);
            if (mode != 0)
            {
                if (secondArgument)
                {
                    const auto message = static_cast<std::uint32_t>(text.atol(secondArgument));
                    if (value < first)
                    {
                        stopActionChain(remaining);
                        result = 2;
                        display_action_message(message, user, &player, messages, output);
                    }
                }
            }
            else
            {
                const auto fallback = static_cast<std::uint32_t>(secondArgument ? text.atol(secondArgument) : first);
                if (!secondArgument)
                {
                    first = 0;
                }
                const auto sum =
                    static_cast<std::uint32_t>(random.genrdn(0, maximumRoll)) + static_cast<std::uint32_t>(first);
                const auto threshold = sum <= 0x7fffffffU ? static_cast<std::int32_t>(sum)
                                                          : -1 - static_cast<std::int32_t>(0xffffffffU - sum);
                if (value < threshold)
                {
                    stopActionChain(remaining);
                    result = 2;
                    perform_text_block_as_special_command(user, fallback, blocks, actions);
                }
            }
        }
        next = remaining;
        return result;
    }

    // 00471c02: one RNG call for the whole block, strict threshold comparison,
    // first matching line wins. A threshold is cumulative, not a separate weight.
    std::uint8_t perform_random_text_block(int user, std::uint32_t blockNumber, TextBlockTable &blocks,
                                           ActionExecutor &actions, InputMatcher &input, ActionPrimitives &text,
                                           RandomSource &random)
    {
        auto *record = acquire_text_block_buffer(blocks.textBlockBuffers());

        struct ReturnBuffer
        {
                TextBlockRecord *&record;
                TextBlockBufferPool &pool;

                ~ReturnBuffer()
                {
                    release_text_block_buffer(record, pool);
                }
        } returned{record, blocks.textBlockBuffers()};

        const auto roll = random.genrdn(0, 100);
        input.reset(); // rstrin, after the random call
        if (!record)
        {
            return 0;
        }
        for (std::uint16_t part = 0; part < 50; ++part)
        {
            if (!get_text_block_into(blocks, blockNumber, part, record))
            {
                break;
            }
            if (record->number != blockNumber)
            {
                break;
            }
            char *threshold = record->encodedText;
            char *colon = std::strchr(threshold, ':');
            while (colon)
            {
                *colon = '\0';
                char *action = colon + 1;
                if (roll < text.atol(threshold))
                {
                    if (auto *newline = std::strchr(action, '\n'))
                    {
                        *newline = '\0';
                    }
                    return actions.performMatchedActionBuffer(user, action);
                }
                char *nextLine = action;
                while (*nextLine != '\0' && *nextLine != '\n')
                {
                    ++nextLine;
                }
                if (*nextLine != '\0')
                {
                    ++nextLine;
                }
                threshold = nextLine;
                // strchr may span a malformed line without a colon, as in DLL.
                colon = std::strchr(threshold, ':');
            }
        }
        return 0;
    }

} // namespace wccmmud

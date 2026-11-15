#include "game_runtime.hpp"

#include "command_methods.hpp"
#include "game_methods.hpp"
#include "monster_runtime.hpp"
#include "native_dependency.hpp"

#include <charconv>
#include <cstdint>
#include <cstring>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

namespace wccmmud::runtime
{
    namespace
    {

        bool parseUnsigned(const std::string &text, std::uint64_t maximum, std::uint64_t &value)
        {
            if (text.empty())
            {
                return false;
            }
            const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
            return result.ec == std::errc{} && result.ptr == text.data() + text.size() && value <= maximum;
        }

        class TestPlayerRecords final : public PlayerRecords
        {
            public:
                explicit TestPlayerRecords(PlayerRecord &player) : player_(player)
                {
                }

                PlayerRecord *get_player(int user) override
                {
                    return user == 0 ? &player_ : nullptr;
                }

            private:
                PlayerRecord &player_;
        };

    } // namespace

    // Host-only fixture setup. This prefix is intercepted before the recovered
    // dispatcher only when the local host explicitly enables test commands.
    void GameRuntime::handleTestCommand(Session &session, const std::string &line)
    {
        std::istringstream input(line);
        std::vector<std::string> args;
        for (std::string word; input >> word;)
        {
            args.push_back(lowercase(word));
        }
        if (args.empty())
        {
            return;
        }
        const auto help = [&]
        {
            session.output +=
                "\r\nLocal test commands:\r\n"
                "  @test active-user-index    (read shared native index)\r\n"
                "  @test game-mode <0..2>     (set post-startup mode fixture)\r\n"
                "  @test teleport <map> <room>\r\n"
                "  @test item <item-id> [count]\r\n"
                "  @test spell <spell-id>       (add known spell)\r\n"
                "  @test monster <template-id>  (or @test npc)\r\n"
                "  @test follower <instance-id> <0..100> (set owned movement fixture)\r\n"
                "  @test monsterhp <instance-id> <1..32767> (set current monster HP)\r\n"
                "  @test gold <amount>         (add gold crowns)\r\n"
                "  @test currency <0..4> <amount> (add a denomination)\r\n"
                "  @test alignment <-32768..32767> (set legal/alignment score)\r\n"
                "  @test level <level>         (set level and refresh stats)\r\n"
                "  @test hp <0..32767> [max:1..32767] (set current/optional maximum HP)\r\n"
                "  @test sex <M|F|N>         (set native sex byte for pronoun fixtures)\r\n"
                "  @test mana <0..32767> [max:1..32767] (set current/optional maximum mana)\r\n"
                "  @test poison <0..32767> [hp:0..32767] (set illness fixture)\r\n"
                "  @test xp <total>            (set total experience)\r\n"
                "  @test legacy-xp <legacy> <billions> <remainder> (clear migration flag)\r\n"
                "  @test diagnostic <0..3> <sysop:0..1> [extended:0..1] [native-gate:0..1] (set debug fixture)\r\n"
                "  @test sysop-mode <0..2>     (set native SYSOP mode fixture)\r\n"
                "  @test reset-key <key>       (grant session key and set SYS_RESET_ROOMS)\r\n"
                "  @test restock <shop-id> <slot:0..19> <stock:0..65535> (mark existing queue entry due)\r\n"
                "  @test fullscreen <0..1>     (set native player output flag)\r\n"
                "  @test status                (show fixture state)\r\n"
                "  @test combat                (show native combat state)\r\n";
        };
        const auto bad = [&](const char *syntax) { session.output += std::string("Syntax: ") + syntax + "\r\n"; };
        const auto finish = [&]
        {
            applyNative(session);
            appendPrompt(session);
        };
        if (args.size() == 1 || args[1] == "help")
        {
            help();
            appendPrompt(session);
            return;
        }
        syncNative(session);
        auto &player = session.character->native;
        std::uint64_t first = 0, second = 0, third = 0, nativeGate = 0;
        try
        {
            if (args[1] == "sex" && args.size() == 3 && (args[2] == "m" || args[2] == "f" || args[2] == "n"))
            {
                player.sex = args[2] == "m" ? 'M' : args[2] == "f" ? 'F' : 0;
                session.output += "[Test] Native sex byte set to ";
                session.output += args[2] == "n" ? "N" : args[2] == "m" ? "M" : "F";
                session.output += ".\r\n";
            }
            else if (args[1] == "game-mode" && args.size() == 3 && parseUnsigned(args[2], 2, first))
            {
                world_->ini.tournamentPlay = static_cast<std::uint8_t>(first);
                world_->settings.combatRoomPolicy = static_cast<std::uint8_t>(first);
                world_->evil.gameMode = static_cast<std::uint8_t>(first);
                world_->evil.restrictedLifestyleRules = first != 2 && world_->settings.restrictedLifestyleRules;
                session.output +=
                    "[Test] Post-startup game mode=" + std::to_string(world_->settings.combatRoomPolicy) + ".\r\n";
            }
            else if (args[1] == "active-user-index" && args.size() == 2)
            {
                const auto &index = nativeBackgroundHost_.users;
                session.output +=
                    "[Test] Active user index width=" + std::to_string(index.displayNameWidth) + " slots=";
                for (std::size_t slot = 0; slot < index.sortedPositions.size(); ++slot)
                {
                    if (slot)
                    {
                        session.output += ',';
                    }
                    session.output += std::to_string(index.sortedPositions[slot]);
                }
                session.output += "\r\n";
            }
            else if (args[1] == "diagnostic" && (args.size() >= 4 && args.size() <= 6) &&
                     parseUnsigned(args[2], 3, first) && parseUnsigned(args[3], 1, second) &&
                     (args.size() == 4 || parseUnsigned(args[4], 1, third)) &&
                     (args.size() < 6 || parseUnsigned(args[5], 1, nativeGate)))
            {
                session.commandState.access.diagnosticAt00 = static_cast<std::uint8_t>(first);
                session.commandState.access.sysopAt01 = static_cast<std::uint8_t>(second);
                if (args.size() >= 5)
                {
                    world_->sysop.extendedDiagnostics = static_cast<std::uint8_t>(third);
                }
                if (args.size() == 6)
                {
                    world_->sysop.diagnosticGate = nativeGate ? 0x4e : 0;
                }
                session.output += "[Test] Diagnostic mode=" + args[2] + " sysop=" + args[3] + ".\r\n";
            }
            else if (args[1] == "sysop-mode" && args.size() == 3 && parseUnsigned(args[2], 2, first))
            {
                world_->sysop.runtimeMode = static_cast<std::int32_t>(first);
                session.output += "[Test] Native SYSOP runtime mode=" + args[2] + ".\r\n";
            }
            else if (args[1] == "reset-key" && args.size() == 3 && !args[2].empty() &&
                     args[2].size() < world_->ini.sysResetRooms.size())
            {
                world_->ini.sysResetRooms.fill('\0');
                std::memcpy(world_->ini.sysResetRooms.data(), args[2].data(), args[2].size());
                session.testKeys.insert(args[2]);
                session.output += "[Test] Granted session key for SYS_RESET_ROOMS.\r\n";
            }
            else if (args[1] == "restock" && args.size() == 5 && parseUnsigned(args[2], UINT32_MAX, first) &&
                     parseUnsigned(args[3], 19, second) && parseUnsigned(args[4], UINT16_MAX, third))
            {
                auto *shop = world_->get_shop_data(static_cast<std::uint32_t>(first));
                unsigned marked = 0;
                if (shop)
                {
                    for (auto *node = world_->restocks.head; node; node = node->next)
                    {
                        if (node->shop != first || node->slot != second)
                        {
                            continue;
                        }
                        node->dueDate = node->dueTime = 0;
                        ++marked;
                    }
                    if (marked)
                    {
                        // Fixture setup only; no stock is added here. The next
                        // native scheduled pass must perform the chance/add/cap.
                        shop->currentStock[second] = static_cast<std::uint16_t>(third);
                        shop->dirtyAt1DC = 1;
                    }
                }
                session.output += marked ? "[Test] Marked " + std::to_string(marked) +
                                               " restock entries due; shop=" + args[2] + " slot=" + args[3] +
                                               " stock=" + args[4] + ".\r\n"
                                         : "[Test] No pending restock entry for that shop and slot.\r\n";
            }
            else if (args[1] == "fullscreen" && args.size() == 3 && parseUnsigned(args[2], 1, first))
            {
                player.flagsAt7D4 = (player.flagsAt7D4 & ~0x10u) | (first ? 0x10u : 0u);
                session.output += "[Test] Native fullscreen output=" + args[2] + ".\r\n";
            }
            else if (args[1] == "status" && args.size() == 2)
            {
                session.output +=
                    "[Test] map=" + std::to_string(player.mapNumber) + " room=" + std::to_string(player.roomNumber) +
                    " level=" + std::to_string(player.level) + " xp=" +
                    std::to_string(static_cast<std::uint64_t>(player.experienceBillions) * 1'000'000'000ull +
                                   player.experienceRemainder) +
                    " alignment=" + std::to_string(player.legalScore) + " gold=" + std::to_string(player.gold) + "\r\n";
            }
            else if (args[1] == "combat" && args.size() == 2)
            {
                const auto slot = static_cast<std::size_t>(session.nativeSlot);
                const auto &entry = nativeCombat_.users.at(slot);
                session.output +=
                    "[Test] queued=" + std::to_string(is_inside_autocombat(session.nativeSlot, nativeCombat_)) +
                    " target_user=" + std::to_string(entry.targetUser) +
                    " target_monster=" + std::to_string(entry.targetMonster) +
                    " saved_type=" + std::to_string(entry.attackType) +
                    " current_type=" + std::to_string(session.attack.attackTypeAt4877E4) +
                    " energy=" + std::to_string(player.energyAtBA) + "/" + std::to_string(player.energyAtB8) +
                    " hidden=" + std::to_string(player.movementBlockAt5F6) +
                    " sneaking=" + std::to_string((player.flagsAt6F4 & 0x0004u) != 0) +
                    " delay=" + std::to_string(player.delay) + "\r\n";
            }
            else if ((args[1] == "teleport" || args[1] == "goto") && args.size() == 4 &&
                     parseUnsigned(args[2], INT32_MAX, first) && first != 0 &&
                     parseUnsigned(args[3], INT32_MAX, second) && second != 0)
            {
                // Fixture destinations use the same live records as ordinary LOOK.
                // A logical insertion need not exist in the imported content catalog.
                const auto *destination =
                    world_->get_room_data(static_cast<std::uint32_t>(second), static_cast<std::uint32_t>(first));
                if (!destination)
                {
                    session.output += "[Test] No room with that map and room ID.\r\n";
                }
                else
                {
                    world_->leave(player);
                    auto &pending = session.commandState.pending;
                    if (pending.heads.size() <= static_cast<std::size_t>(session.nativeSlot))
                    {
                        pending.heads.resize(static_cast<std::size_t>(session.nativeSlot) + 1);
                    }
                    cleanup_pending_commands(session.nativeSlot, pending);
                    player.mapNumber = static_cast<std::uint32_t>(first);
                    player.roomNumber = static_cast<std::uint32_t>(second);
                    player.queuedExitAt6F6 = -1;
                    player.delay = 0;
                    player.flagsAt6F4 &= static_cast<std::uint16_t>(~0x040cu);
                    player.draggedUser = -1;
                    player.followingUserAt6AA = -1;
                    session.fighting = false;
                    clear_autocombat_info(session.nativeSlot, nativeCombat_);
                    session.resting = false;
                    session.output += "[Test] Teleported to map " + args[2] + ", room " + args[3] + ".\r\n";
                    applyNative(session);
                    handleCommand(session, "look");
                    return;
                }
            }
            else if (args[1] == "item" && (args.size() == 3 || args.size() == 4) &&
                     parseUnsigned(args[2], INT32_MAX, first) && first != 0 &&
                     (args.size() == 3 || (parseUnsigned(args[3], 20, second) && second != 0)))
            {
                const auto *item = data_.item(static_cast<std::int32_t>(first));
                if (!item)
                {
                    session.output += "[Test] No item with that ID.\r\n";
                }
                else
                {
                    const auto count = args.size() == 4 ? second : 1;
                    std::uint64_t added = 0;
                    for (; added < count; ++added)
                    {
                        std::string raw;
                        if (!world_->grantTestItem(player, static_cast<std::uint32_t>(first), *this, session.fighting,
                                                   raw))
                        {
                            if (!raw.empty())
                            {
                                for (const char byte : raw)
                                {
                                    session.output += byte == '\r' ? "\r\n" : std::string(1, byte);
                                }
                            }
                            break;
                        }
                    }
                    if (added != 0)
                    {
                        player.editedAt6FC = 1;
                    }
                    session.output +=
                        "[Test] Added " + std::to_string(added) + " x " + item->name + " (item " + args[2] + ").\r\n";
                }
            }
            else if ((args[1] == "monster" || args[1] == "npc") && args.size() == 3 &&
                     parseUnsigned(args[2], INT32_MAX, first) && first != 0)
            {
                const auto *monster = data_.monster(static_cast<std::int32_t>(first));
                if (!monster)
                {
                    session.output += "[Test] No monster/NPC template with that ID.\r\n";
                }
                else
                {
                    auto host = commandHost(session);
                    const auto activeId =
                        generateWorldMonster(*world_, *this, host, player.roomNumber, player.mapNumber, 0,
                                             static_cast<std::uint32_t>(first), 0, 32767, -1, 1, true);
                    session.output += activeId == 0 ? "[Test] Monster generation returned no instance.\r\n"
                                                    : "[Test] Summoned " + monster->name + " (template " + args[2] +
                                                          ", instance " + std::to_string(activeId) + ").\r\n";
                }
            }
            else if (args[1] == "monsterhp" && args.size() == 4 && parseUnsigned(args[2], UINT32_MAX, first) &&
                     first != 0 && parseUnsigned(args[3], 32767, second) && second != 0)
            {
                auto *monster = world_->activeMonsterForUpdate(static_cast<std::uint32_t>(first));
                if (!monster || monster->mapNumber != player.mapNumber || monster->roomNumber != player.roomNumber)
                {
                    session.output += "[Test] No active monster with that ID in this room.\r\n";
                }
                else
                {
                    // Setup only. A subsequent native attack must perform damage,
                    // death effects, loot and removal; this command never kills.
                    monster->currentHealthAt18 = static_cast<std::int16_t>(second);
                    monster->dirty = 1;
                    session.output += "[Test] Monster instance " + args[2] + " current HP=" + args[3] + ".\r\n";
                }
            }
            else if (args[1] == "follower" && args.size() == 4 && parseUnsigned(args[2], UINT32_MAX, first) &&
                     first != 0 && parseUnsigned(args[3], 100, second))
            {
                auto *monster = world_->activeMonsterForUpdate(static_cast<std::uint32_t>(first));
                if (!monster || monster->mapNumber != player.mapNumber || monster->roomNumber != player.roomNumber)
                {
                    session.output += "[Test] No active monster with that ID in this room.\r\n";
                }
                else
                {
                    // Explicit setup only: native following still checks owner,
                    // chance, abilities, role and exit/destination admission.
                    std::strncpy(monster->ownerName, player.name, sizeof monster->ownerName - 1);
                    monster->ownerName[sizeof monster->ownerName - 1] = '\0';
                    monster->followChanceAt108 = static_cast<std::int16_t>(second);
                    monster->stateAt106 = 0;
                    monster->attackBlockAt116 = 1;
                    monster->kindAt12C = 0x26;
                    monster->movementRoleAt148 = 0;
                    monster->dirty = 1;
                    session.output += "[Test] Follower instance " + args[2] + " owner=" + monster->ownerName +
                                      " chance=" + args[3] + " state=0 attack-block=1 kind=38 role=0.\r\n";
                }
            }
            else if (args[1] == "spell" && args.size() == 3 && parseUnsigned(args[2], UINT16_MAX, first) && first != 0)
            {
                const auto *spell = data_.spell(static_cast<std::int32_t>(first));
                if (!spell)
                {
                    session.output += "[Test] No spell with that ID.\r\n";
                }
                else
                {
                    TestPlayerRecords players(player);
                    if (add_spell_to_spellbook(0, static_cast<std::uint32_t>(first), players))
                    {
                        player.editedAt6FC = 1;
                        session.output += "[Test] Learned " + spell->name + " (spell " + args[2] + ").\r\n";
                    }
                    else
                    {
                        session.output += "[Test] Spell already known or spellbook full.\r\n";
                    }
                }
            }
            else if (args[1] == "currency" && args.size() == 4 && parseUnsigned(args[2], 4, first) &&
                     parseUnsigned(args[3], UINT32_MAX, second) && second != 0)
            {
                std::uint32_t *balances[]{&player.copper, &player.silver, &player.gold, &player.platinum,
                                          &player.runic};
                auto &balance = *balances[first];
                if (second > UINT32_MAX - balance)
                {
                    session.output += "[Test] Currency total would overflow.\r\n";
                }
                else
                {
                    balance += static_cast<std::uint32_t>(second);
                    player.editedAt6FC = 1;
                    session.output += "[Test] Added " + args[3] + " " + world_->currencyNames().plural[first] +
                                      "; total " + std::to_string(balance) + ".\r\n";
                }
            }
            else if (args[1] == "gold" && args.size() == 3 && parseUnsigned(args[2], UINT32_MAX, first) && first != 0)
            {
                if (first > UINT32_MAX - player.gold)
                {
                    session.output += "[Test] Gold total would overflow.\r\n";
                }
                else
                {
                    player.gold += static_cast<std::uint32_t>(first);
                    player.editedAt6FC = 1;
                    session.output +=
                        "[Test] Added " + args[2] + " gold crowns; total " + std::to_string(player.gold) + ".\r\n";
                }
            }
            else if (args[1] == "alignment" && args.size() == 3)
            {
                std::int64_t score = 0;
                const auto parsed = std::from_chars(args[2].data(), args[2].data() + args[2].size(), score);
                if (parsed.ec != std::errc{} || parsed.ptr != args[2].data() + args[2].size() || score < INT16_MIN ||
                    score > INT16_MAX)
                {
                    bad("@test alignment <-32768..32767>");
                }
                else
                {
                    player.legalScore = static_cast<std::int16_t>(score);
                    player.editedAt6FC = 1;
                    session.output += "[Test] Alignment score set to " + std::to_string(score) + ".\r\n";
                }
            }
            else if (args[1] == "level" && args.size() == 3 && parseUnsigned(args[2], 255, first) && first != 0)
            {
                player.level = static_cast<std::uint16_t>(first);
                refreshNativePlayer(data_, player, 0);
                refreshNativeClassTitle(data_, player);
                player.editedAt6FC = 1;
                session.output += "[Test] Level set to " + args[2] + "; secondary stats and resources refreshed.\r\n";
                rebuildRankings();
            }
            else if (args[1] == "hp" && (args.size() == 3 || args.size() == 4) &&
                     parseUnsigned(args[2], INT16_MAX, first) &&
                     (args.size() == 3 ||
                      (parseUnsigned(args[3], INT16_MAX, second) && second != 0 && first <= second)))
            {
                player.healthAtB0 = static_cast<std::int16_t>(first);
                if (args.size() == 4)
                {
                    player.maximumHitPoints = static_cast<std::uint16_t>(second);
                }
                player.editedAt6FC = 1;
                session.output += "[Test] Current HP set to " + args[2] +
                                  (args.size() == 4 ? "; maximum HP set to " + args[3] : "") + ".\r\n";
            }
            else if (args[1] == "mana" && (args.size() == 3 || args.size() == 4) &&
                     parseUnsigned(args[2], INT16_MAX, first) &&
                     (args.size() == 3 ||
                      (parseUnsigned(args[3], INT16_MAX, second) && second != 0 && first <= second)))
            {
                player.currentMana = static_cast<std::int16_t>(first);
                if (args.size() == 4)
                {
                    player.maximumMana = static_cast<std::uint16_t>(second);
                }
                player.editedAt6FC = 1;
                session.output += "[Test] Current mana set to " + args[2] +
                                  (args.size() == 4 ? "; maximum mana set to " + args[3] : "") + ".\r\n";
            }
            else if (args[1] == "poison" && (args.size() == 3 || args.size() == 4) &&
                     parseUnsigned(args[2], INT16_MAX, first) &&
                     (args.size() == 3 || parseUnsigned(args[3], INT16_MAX, second)))
            {
                player.spellStateAtBE = static_cast<std::int16_t>(first);
                if (args.size() == 4)
                {
                    player.healthAtB0 = static_cast<std::int16_t>(second);
                }
                player.editedAt6FC = 1;
                session.output += "[Test] Illness set to " + args[2] +
                                  (args.size() == 4 ? "; current HP set to " + args[3] : "") + ".\r\n";
            }
            else if ((args[1] == "xp" || args[1] == "exp") && args.size() == 3 &&
                     parseUnsigned(args[2], 4'294'967'295'999'999'999ull, first))
            {
                player.experienceBillions = static_cast<std::uint32_t>(first / 1'000'000'000ull);
                player.experienceRemainder = static_cast<std::uint32_t>(first % 1'000'000'000ull);
                player.legacyExperience = static_cast<std::uint32_t>(first);
                player.flagsAt7D4 |= 0x2000u;
                player.editedAt6FC = 1;
                session.output += "[Test] Total experience set to " + args[2] + ".\r\n";
                rebuildRankings();
            }
            else if (args[1] == "legacy-xp" && args.size() == 5 && parseUnsigned(args[2], UINT32_MAX, first) &&
                     parseUnsigned(args[3], UINT32_MAX, second) && parseUnsigned(args[4], UINT32_MAX, third))
            {
                player.legacyExperience = static_cast<std::uint32_t>(first);
                player.experienceBillions = static_cast<std::uint32_t>(second);
                player.experienceRemainder = static_cast<std::uint32_t>(third);
                player.flagsAt7D4 &= ~0x2000u;
                player.editedAt6FC = 1;
                session.output += "[Test] Legacy experience fixture set.\r\n";
            }
            else
            {
                if (args[1] == "teleport" || args[1] == "goto")
                {
                    bad("@test teleport <map> <room>");
                }
                else if (args[1] == "item")
                {
                    bad("@test item <item-id> [count: 1..20]");
                }
                else if (args[1] == "spell")
                {
                    bad("@test spell <spell-id>");
                }
                else if (args[1] == "restock")
                {
                    bad("@test restock <shop-id> <slot:0..19> <stock:0..65535>");
                }
                else if (args[1] == "follower")
                {
                    bad("@test follower <instance-id> <0..100>");
                }
                else if (args[1] == "monsterhp")
                {
                    bad("@test monsterhp <instance-id> <1..32767>");
                }
                else if (args[1] == "monster" || args[1] == "npc")
                {
                    bad("@test monster <template-id>");
                }
                else if (args[1] == "gold")
                {
                    bad("@test gold <amount>");
                }
                else if (args[1] == "currency")
                {
                    bad("@test currency <0..4> <amount>");
                }
                else if (args[1] == "alignment")
                {
                    bad("@test alignment <-32768..32767>");
                }
                else if (args[1] == "level")
                {
                    bad("@test level <1..255>");
                }
                else if (args[1] == "hp")
                {
                    bad("@test hp <0..32767> [max:1..32767; current <= max]");
                }
                else if (args[1] == "mana")
                {
                    bad("@test mana <0..32767> [max:1..32767; current <= max]");
                }
                else if (args[1] == "poison")
                {
                    bad("@test poison <0..32767> [hp:0..32767]");
                }
                else if (args[1] == "xp" || args[1] == "exp")
                {
                    bad("@test xp <total>");
                }
                else if (args[1] == "legacy-xp")
                {
                    bad("@test legacy-xp <legacy> <billions> <remainder>");
                }
                else if (args[1] == "diagnostic")
                {
                    bad("@test diagnostic <0..3> <sysop:0..1> [extended:0..1] [native-gate:0..1]");
                }
                else if (args[1] == "sysop-mode")
                {
                    bad("@test sysop-mode <0..2>");
                }
                else if (args[1] == "reset-key")
                {
                    bad("@test reset-key <1..15 character key>");
                }
                else
                {
                    help();
                }
            }
        }
        catch (const std::exception &error)
        {
            session.output += "[Test] Setup stopped: " + std::string(error.what()) + "\r\n";
        }
        finish();
    }

} // namespace wccmmud::runtime

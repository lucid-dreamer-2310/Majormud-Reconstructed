#include "player_methods.hpp"
#include "character_methods.hpp"
#include "runtime_helpers.hpp"
#include "record_caches.hpp"

#include <cstring>
#include <stdexcept>
#include <string>

namespace wccmmud
{

    PlayerBuffer::PlayerBuffer(int terminalCount, PlayerBufferDiagnostics &diagnostics)
        : terminalCount_(terminalCount), diagnostics_(diagnostics),
          records_(static_cast<std::size_t>(terminalCount < 0 ? 0 : terminalCount) + 1)
    {
        if (terminalCount < 0)
        {
            throw std::invalid_argument("terminalCount must not be negative");
        }
    }

    // 004320d9: the <= comparison is confirmed in IDA. The original alcblok call
    // allocates only terminalCount records, so its accepted final index is unsafe.
    PlayerRecord *PlayerBuffer::get_player(int user)
    {
        if (user >= 0 && user <= terminalCount_)
        {
            return &records_[static_cast<std::size_t>(user)];
        }
        diagnostics_.invalidPlayerIndex(user, terminalCount_);
        return nullptr;
    }

    // 00431423.
    void clear_player(int user, PlayerRecords &players, PlayerBufferDiagnostics &diagnostics)
    {
        auto *player = players.get_player(user);
        if (player)
        {
            std::memset(player, 0, sizeof(*player));
            return;
        }
        diagnostics.showConstant("Error with a player", "Player NULL");
    }

    // 0043167a: reread live nterms after every clear; the guard slot is excluded.
    void clear_players_to_null(const int &terminalCount, PlayerRecords &players, PlayerBufferDiagnostics &diagnostics)
    {
        for (int user = 0; user < terminalCount; ++user)
        {
            clear_player(user, players, diagnostics);
        }
    }

    // 004733f4. This only appends to the shared output buffer; callers decide when
    // to transmit it. The leading control sequence erases the previous prompt.
    void prf_prompt(int user, PromptRuntime &runtime)
    {
        const auto *player = runtime.get_player(user);
        if (!player || (runtime.usroff(user).flagsAt02 & 0x80u) != 0)
        {
            return;
        }

        static constexpr std::array<std::string_view, 4> primary{
            "\x1b[[\x1b[0;37m| \b \b \b \b]", "\x1b[[\x1b[0;37m| \b \b \b \b]", "\x1b[[\x1b[0;36m| \b \b \b \b]",
            "\x1b[[\x1b[0;36m| \b \b \b \b]"};
        static constexpr std::array<std::string_view, 4> secondary{"", "", "\x1b[[\x1b[1;36m| \b \b \b \b]",
                                                                   "\x1b[[\x1b[1;36m| \b \b \b \b]"};
        const auto style = static_cast<std::size_t>(player->colourModeAt7D0);

        runtime.append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]");
        runtime.append(primary.at(style));
        if (player->statlineModeAt5F5 == 0)
        {
            runtime.append(">");
        }
        else if (player->statlineModeAt5F5 <= 2)
        {
            const std::string_view state = (player->flagsAt6F4 & 0x0400u) != 0   ? " (Resting) "
                                           : (player->flagsAt7C8 & 0x0100u) != 0 ? " (Meditating) "
                                                                                 : "";
            const auto hpColour =
                get_hp_colour(player->healthAtB0, static_cast<std::int16_t>(player->maximumHitPoints), style);
            if (player->maximumMana == 0)
            {
                runtime.append("[HP=");
                runtime.append(hpColour);
                runtime.append(std::to_string(player->healthAtB0));
                runtime.append(primary.at(style));
                runtime.append(state);
                runtime.append("]:");
            }
            else if (const auto *profession = runtime.get_class_data(player->classId))
            {
                runtime.append("[HP=");
                runtime.append(hpColour);
                runtime.append(std::to_string(player->healthAtB0));
                runtime.append(primary.at(style));
                runtime.append(profession->magicType == 5 ? "/KAI=" : "/MA=");
                runtime.append(secondary.at(style));
                runtime.append(std::to_string(player->currentMana));
                runtime.append(primary.at(style));
                runtime.append("]:");
                runtime.append(state);
            }

            if (runtime.showPromptDiagnostics(user))
            {
                runtime.append("{Energy=");
                runtime.append(std::to_string(player->energyAtBA));
                runtime.append(" ");
                if ((player->flagsAt6F4 & 0x0004u) != 0)
                {
                    runtime.append("Snk ");
                }
                if ((player->flagsAt6F4 & 0x0040u) != 0)
                {
                    runtime.append("JstEnt ");
                }
                if (player->movementBlockAt5F6 != 0)
                {
                    runtime.append("Hdn ");
                }
                runtime.append("}:");
            }
        }
        else
        {
            const std::string source(runtime.customStatline(user));
            runtime.append(substitute_string(source.c_str(), *player, user, nullptr, runtime, runtime, runtime, {},
                                             runtime.experienceTrace()));
        }
        runtime.append("\x01");
    }

    std::uint8_t get_talk_mode(int user, PlayerRecords &players)
    {
        const auto *player = players.get_player(user);
        return player ? player->talkModeAt5F4 : 0;
    }

    void set_talk_mode(int user, std::uint8_t mode, PlayerRecords &players)
    {
        if (auto *player = players.get_player(user))
        {
            player->talkModeAt5F4 = mode;
        }
    }

    std::uint32_t get_player_map(int user, PlayerRecords &players)
    {
        const auto *player = players.get_player(user);
        return player ? player->mapNumber : 1;
    }

    std::uint8_t toggle_player_byte_at_d4(int user, PlayerRecords &players)
    {
        auto *player = players.get_player(user);
        if (!player)
        {
            return 0;
        }
        player->toggleAtD4 = player->toggleAtD4 == 0 ? 1 : 0;
        return player->toggleAtD4;
    }

    void set_group_id(int user, std::uint8_t group, PlayerRecords &players)
    {
        if (auto *player = players.get_player(user))
        {
            player->groupIdAt5F2 = group;
        }
    }

    std::uint8_t get_group_id(int user, PlayerRecords &players)
    {
        const auto *player = players.get_player(user);
        return player ? static_cast<std::uint8_t>(player->groupIdAt5F2) : 0;
    }

    void set_statline_mode(int user, std::uint8_t mode, PlayerRecords &players)
    {
        if (auto *player = players.get_player(user))
        {
            player->statlineModeAt5F5 = mode;
        }
    }

    std::uint8_t get_statline_mode(int user, PlayerRecords &players)
    {
        // 00416e14 dereferences get_player without a null check. The native
        // caller contract requires a live player, as for room-description mode.
        const auto *player = players.get_player(user);
        return player->statlineModeAt5F5;
    }

    void set_room_description_mode(std::uint8_t mode, int user, PlayerRecords &players)
    {
        // 00416e28 has no null guard after get_player, unlike the adjacent
        // statline setter. Its callers must supply a live player.
        auto *player = players.get_player(user);
        player->roomDescriptionModeAt5F0 = mode;
    }

    std::uint8_t get_room_description_mode(int user, PlayerRecords &players)
    {
        const auto *player = players.get_player(user);
        return player->roomDescriptionModeAt5F0;
    }

    // 00416cfb. The native Btrieve query only verifies that the race key exists.
    bool set_player_race_if_valid(int user, std::uint16_t race, PlayerRecords &players, RecordDatabase &database)
    {
        auto *player = players.get_player(user);
        database.dfaSetBlk(RecordTable::race);
        RaceRecord record{};
        const bool found = player && database.dfaAcqLock(&record, sizeof record, &race, sizeof race, 0, 5, 0);
        if (found)
        {
            player->raceId = race;
        }
        database.dfaRstBlk();
        return found;
    }

    // 00416d5a.
    bool set_player_class_if_valid(int user, std::uint16_t profession, PlayerRecords &players, RecordDatabase &database)
    {
        auto *player = players.get_player(user);
        database.dfaSetBlk(RecordTable::profession);
        ClassRecord record{};
        const bool found =
            player && database.dfaAcqLock(&record, sizeof record, &profession, sizeof profession, 0, 5, 0);
        if (found)
        {
            player->classId = profession;
        }
        database.dfaRstBlk();
        return found;
    }

    // 0046c507. Ability 160 is deliberately rejected. If corrupt data contains
    // duplicate ability IDs, the DLL increments every duplicate slot.
    bool add_player_ability_value(PlayerRecord *player, std::int16_t ability, std::int16_t value)
    {
        if (!player || ability == 0x00a0)
        {
            return false;
        }
        bool found = false;
        for (std::size_t slot = 0; slot < 30; ++slot)
        {
            if (player->abilityIds[slot] != ability)
            {
                continue;
            }
            found = true;
            player->abilityValues[slot] = static_cast<std::int16_t>(
                static_cast<std::uint16_t>(player->abilityValues[slot]) + static_cast<std::uint16_t>(value));
        }
        if (found)
        {
            return true;
        }
        for (std::size_t slot = 0; slot < 30; ++slot)
        {
            if (player->abilityIds[slot] != 0)
            {
                continue;
            }
            player->abilityIds[slot] = ability;
            player->abilityValues[slot] = value;
            return true;
        }
        return false;
    }

    // 0043cf83.
    void display_player_abilities(int user, PlayerRecords &players, BufferedGameOutput &output)
    {
        const auto *player = players.get_player(user);
        if (!player)
        {
            return;
        }
        output.append("User abilities: ");
        bool any = false;
        for (std::size_t slot = 0; slot < 30; ++slot)
        {
            if (player->abilityIds[slot] == 0)
            {
                continue;
            }
            output.append(std::to_string(player->abilityIds[slot]) + "(" + std::to_string(player->abilityValues[slot]) +
                          ") ");
            any = true;
        }
        if (!any)
        {
            output.append("Nothing special");
        }
        output.append("\r");
        output.tell_user(output.currentUser());
    }

    const char *subject_pronoun_capitalized(int user, PlayerRecords &players)
    {
        const auto *player = players.get_player(user);
        if (!player)
        {
            return "He";
        }
        const auto sex = static_cast<char>(player->sex);
        return sex == 'F' ? "She" : sex == 'M' ? "He" : "It";
    }

    const char *subject_pronoun(int user, PlayerRecords &players)
    {
        const auto *player = players.get_player(user);
        if (!player)
        {
            return "He";
        }
        const auto sex = static_cast<char>(player->sex);
        return sex == 'F' ? "she" : sex == 'M' ? "he" : "it";
    }

    const char *object_pronoun(int user, PlayerRecords &players)
    {
        const auto *player = players.get_player(user);
        if (!player)
        {
            return "He";
        }
        const auto sex = static_cast<char>(player->sex);
        return sex == 'F' ? "her" : sex == 'M' ? "him" : "it";
    }

    const char *possessive_pronoun(int user, PlayerRecords &players)
    {
        const auto *player = players.get_player(user);
        if (!player)
        {
            return "He";
        }
        const auto sex = static_cast<char>(player->sex);
        return sex == 'F' ? "her" : sex == 'M' ? "his" : "its";
    }

    // 0046c4b1: findtvar returns -1 when the named host text variable is absent.
    std::uint32_t invoke_text_variable(std::string_view name, TextVariableRuntime &runtime)
    {
        const int index = runtime.findTextVariable(name);
        return index == -1 ? 0 : runtime.callTextVariable(index);
    }

    // 0046c4d9.
    void pause_fullscreen_user(TextVariableRuntime &runtime)
    {
        (void)invoke_text_variable("PAUSE_FU", runtime);
        (void)invoke_text_variable("FU_PAUSE", runtime);
    }

    // 0046c4f0.
    void unpause_fullscreen_user(TextVariableRuntime &runtime)
    {
        (void)invoke_text_variable("UNPAUSE_FU", runtime);
        (void)invoke_text_variable("FU_UNPAUSE", runtime);
    }

    // 00420548.
    void stop_users_exit(int user, PlayerRecords &players, TextVariableRuntime &textVariables,
                         ExitInterruptionOutput &output)
    {
        auto *player = players.get_player(user);
        if (!player || (player->flagsAt6F4 & 0x0008U) == 0)
        {
            return;
        }
        unpause_fullscreen_user(textVariables);
        player->flagsAt6F4 &= 0xfff7U;
        player->delay = 0;
        output.append("Your meditation has been interrupted - you may not exit now!\r");
        output.prf_prompt(user);
        output.tell_user(user);
    }

} // namespace wccmmud

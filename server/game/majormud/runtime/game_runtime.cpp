#include "game_runtime.hpp"
#include "terminal_delivery_runtime.hpp"
#include "direction_aliases.hpp"
#include "host_date.hpp"
#include "restock_runtime.hpp"
#include "recovery_preload_runtime.hpp"

#include "character_methods.hpp"
#include "character_stat_editor.hpp"
#include "character_stat_screen.hpp"
#include "character_stat_validation.hpp"
#include "economy_methods.hpp"
#include "inventory_runtime.hpp"
#include "item_description_runtime.hpp"
#include "monster_description_runtime.hpp"
#include "main_command_parser.hpp"
#include "player_methods.hpp"
#include "room_description_runtime.hpp"
#include "room_item_runtime.hpp"
#include "room_command_runtime.hpp"
#include "native_dependency.hpp"
#include "existing_stat_editor_runtime.hpp"
#include "progression_command_runtime.hpp"
#include "shop_runtime.hpp"
#include "simple_command_methods.hpp"
#include "social_runtime.hpp"
#include "status_runtime.hpp"
#include "runtime_helpers.hpp"
#include "command_input_runtime.hpp"
#include "combat_command_runtime.hpp"
#include "monster_runtime.hpp"
#include "autoplay_runtime.hpp"
#include "misc_methods.hpp"
#include "lifecycle_command_runtime.hpp"
#include "logging_methods.hpp"
#include "mail_runtime.hpp"
#include "persistent_info.hpp"
#include "session_entry_text.hpp"
#include "quarter4_command_runtime.hpp"
#include "related_methods.hpp"
#include "stored_player_table.hpp"
#include "command_input.hpp"
#include "main_menu_runtime.hpp"
#include "character_input_methods.hpp"

#include <algorithm>
#include <charconv>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <limits>
#include <sstream>

namespace wccmmud::runtime
{
namespace
{

class StartupPlayerBuffer final : public PlayerRecords, public PlayerBufferDiagnostics
{
    public:
        StartupPlayerBuffer(WorldRuntime &world, const std::vector<std::unique_ptr<PlayerRecord>> &records,
                            int &currentUser)
            : world_(world)
        {
            host_.currentUser.bind(currentUser);
            host_.peers.resize(records.size());
            for (std::size_t slot = 0; slot < records.size(); ++slot)
            {
                host_.peers[slot].allocatedSlot = records[slot].get();
            }
        }
        PlayerRecord *get_player(int user) override
        {
            return lookupNativePlayerSlot(
                host_, user, [this](std::string_view text, int recipient) { world_.internal_error(text, recipient); });
        }
        void invalidPlayerIndex(int user, int) override
        {
            (void)get_player(user);
        }
        void showConstant(std::string_view title, std::string_view text) override
        {
            world_.shocst(title, text);
        }

    private:
        WorldRuntime &world_;
        PlayerCommandHost host_;
};

class LocalPermanentInfoRuntime final : public PermanentInfoRuntime
{
    public:
        explicit LocalPermanentInfoRuntime(PlayerCommandState &state) : state_(state)
        {
        }
        std::uint16_t today() override
        {
            const std::time_t now = std::time(nullptr);
            const auto *date = std::localtime(&now);
            if (!date)
            {
                throw NativeDependencyError("Host packed-date conversion failed");
            }
            return packHostDate(*date);
        }
        void setCurrentUserAlias(std::string_view alias) override
        {
            state_.userAlias = alias;
        }
        void setCurrentUserDailyValue(std::uint8_t value) override
        {
            state_.userDailyValue = value;
        }

    private:
        PlayerCommandState &state_;
};

template <std::size_t Size> void copyPlayerName(char (&field)[Size], std::string_view name)
{
    std::memset(field, 0, sizeof field);
    std::memcpy(field, name.data(), std::min(name.size(), Size - 1));
}

constexpr std::string_view kReset = "\x1b[0m";
constexpr std::string_view kHeading = "\x1b[1;36m";
// Editor order matches edit_character_stats and finish_character_stat_editor.
// CharacterProfile and RaceDefinition use the DAT record's attribute order.
constexpr std::array<std::size_t, 6> kEditorStatIndices{{2, 0, 1, 4, 3, 5}};
constexpr std::array<std::string_view, 6> kEditorStatLabels{{
    "Strength",
    "Intellect",
    "Willpower",
    "Agility",
    "Health",
    "Charm",
}};
constexpr std::array<std::string_view, 6> kEditorStatCommands{{
    "strength",
    "intellect",
    "willpower",
    "agility",
    "health",
    "charm",
}};
constexpr std::array<int, 12> kEditorFields{{
    0,
    1,
    4,
    5,
    6,
    7,
    8,
    9,
    10,
    11,
    12,
    13,
}};
constexpr std::array<std::string_view, 3> kEditorExitChoices{{"SAVE", "EDIT", "QUIT"}};

int nextEditorField(int current, int direction)
{
    const auto found = std::find(kEditorFields.begin(), kEditorFields.end(), current);
    const auto index = found == kEditorFields.end() ? 0 : static_cast<int>(found - kEditorFields.begin());
    return kEditorFields[(index + direction + static_cast<int>(kEditorFields.size())) %
                         static_cast<int>(kEditorFields.size())];
}
// Choices and order come from the DLL's characterEditorDefinition at module
// initialization. Keep the original "Chesnut" spelling for its eye choice.
constexpr std::array<std::string_view, 6> kHairLengthChoices{{
    "None",
    "Short",
    "Shoulder-Length",
    "Long",
    "Waist-length",
    "Ankle-Length",
}};
constexpr std::array<std::string_view, 10> kHairColorChoices{{
    "Black",
    "White",
    "Silver",
    "Red",
    "Brown",
    "Dark-Brown",
    "Blonde",
    "Green",
    "Blue",
    "Grey",
}};
constexpr std::array<std::string_view, 17> kEyeColorChoices{{
    "Black",
    "Crimson",
    "Yellow",
    "Pale-Blue",
    "Sea-Blue",
    "Dark-Blue",
    "Grey-Blue",
    "Slate-Grey",
    "Bright-Green",
    "Forest-Green",
    "Pale-Green",
    "Chesnut-Brown",
    "Dark-Brown",
    "Hazel",
    "Violet",
    "Lavender",
    "Golden",
}};

std::int32_t editorStatIndex(std::string_view command)
{
    if (command == "str" || command == "strength")
    {
        return 0;
    }
    if (command == "int" || command == "intellect")
    {
        return 1;
    }
    if (command == "wil" || command == "wis" || command == "wisdom" || command == "willpower")
    {
        return 2;
    }
    if (command == "agi" || command == "agility")
    {
        return 3;
    }
    if (command == "hea" || command == "health")
    {
        return 4;
    }
    if (command == "cha" || command == "charm")
    {
        return 5;
    }
    return -1;
}

std::uint32_t characterPointsUsed(const RaceDefinition &race, const std::array<std::int16_t, 6> &stats)
{
    std::uint32_t total = 0;
    for (std::size_t index = 0; index < stats.size(); ++index)
    {
        total += wccmmud::stat_amount_used(race.minimumStats[index], stats[index]);
    }
    return total;
}

void uppercaseFirst(std::string &value)
{
    if (!value.empty())
    {
        value[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(value[0])));
    }
}

class RuntimePromptAdapter final : public wccmmud::PromptRuntime, public wccmmud::ExperienceTrace
{
    public:
        RuntimePromptAdapter(WorldRuntime &world, wccmmud::PlayerRecord &player, const wccmmud::ClassRecord &profession,
                             const DatStore *data = nullptr, std::string_view custom = {}, bool diagnostics = false)
            : world_(world), player_(player), profession_(profession), data_(data), custom_(custom),
              diagnostics_(diagnostics)
        {
        }

        int currentUser() const override
        {
            return 0;
        }
        void append(std::string_view value) override
        {
            raw_.append(value);
        }
        void tell_user(int) override
        {
        }
        void clrprf() override
        {
            raw_.clear();
        }
        int terminalCount() const override
        {
            return 1;
        }
        wccmmud::HostUserView usroff(int) override
        {
            return {};
        }
        std::int32_t gameModule() const override
        {
            return 0;
        }
        std::uint8_t runtimeState(int) const override
        {
            return 0;
        }
        wccmmud::PlayerRecord *get_player(int user) override
        {
            return user == 0 ? &player_ : nullptr;
        }
        const wccmmud::RaceRecord *get_race_data(std::uint32_t number) override
        {
            if (!data_ || !data_->copyRecord(number, race_))
            {
                return nullptr;
            }
            return &race_;
        }
        const wccmmud::ClassRecord *get_class_data(std::uint32_t number) override
        {
            return number == profession_.number ? &profession_ : nullptr;
        }
        bool showPromptDiagnostics(int) const override
        {
            return diagnostics_;
        }
        std::string_view customStatline(int) const override
        {
            return custom_;
        }
        wccmmud::ExperienceTrace *experienceTrace() override
        {
            return this;
        }
        void begin() override
        {
            open_mm_log(world_.nativeLog, world_.nativeLogRuntime);
        }
        void end() override
        {
            close_mm_log(world_.nativeLog, world_.nativeLogRuntime);
        }
        const std::string &raw() const
        {
            return raw_;
        }

    private:
        WorldRuntime &world_;
        wccmmud::PlayerRecord &player_;
        const wccmmud::ClassRecord &profession_;
        const DatStore *data_;
        std::string_view custom_;
        bool diagnostics_;
        RaceRecord race_{};
        std::string raw_;
};

// Recovered output uses WGSERVER control wrappers and mixed CR/LF endings.
// Forward printable text and embedded SGR/cursor controls to TCP clients.
std::string terminalText(std::string_view native)
{
    std::string result;
    for (std::size_t index = 0; index < native.size();)
    {
        if (native.compare(index, 3, "\x1b[[") == 0)
        {
            const auto end = native.find(']', index + 3);
            if (end == std::string_view::npos)
            {
                break;
            }
            const auto wrapper = native.substr(index + 3, end - index - 3);
            for (std::size_t cursor = 0; cursor + 2 < wrapper.size(); ++cursor)
            {
                if (wrapper[cursor] != '\x1b' || wrapper[cursor + 1] != '[')
                {
                    continue;
                }
                const auto start = cursor;
                cursor += 2;
                while (cursor < wrapper.size() &&
                       ((wrapper[cursor] >= '0' && wrapper[cursor] <= '9') || wrapper[cursor] == ';'))
                {
                    ++cursor;
                }
                if (cursor < wrapper.size() &&
                    (wrapper[cursor] == 'm' || wrapper[cursor] == 'D' || wrapper[cursor] == 'K'))
                {
                    result.append(wrapper.substr(start, cursor - start + 1));
                }
            }
            index = end + 1;
        }
        else if (native[index] == '\x01')
        {
            ++index;
        }
        else if (native[index] == '\r')
        {
            result += "\r\n";
            ++index;
            if (index < native.size() && native[index] == '\n')
            {
                ++index;
            }
        }
        else if (native[index] == '\n')
        {
            result += "\r\n";
            ++index;
        }
        else
        {
            result.push_back(native[index++]);
        }
    }
    return result;
}

// GALGSBL _btuxmt (0040317a) rewrites the last space on a physical line to
// CR when its printable-column count reaches the width set by _btutsw. The
// host transport expands that CR to CR/LF. Keep the operation at the host
// boundary: the DLL's PRF bytes and call order remain untouched.
std::string wrapTerminalWords(std::string text, int width)
{
    if (width <= 0)
    {
        return text;
    }
    std::size_t priorSpace = std::string::npos;
    int column = 0;
    int spaceColumn = 0;
    for (std::size_t index = 0; index < text.size(); ++index)
    {
        const auto byte = static_cast<unsigned char>(text[index]);
        if (byte == '\x1b' && index + 1 < text.size() && text[index + 1] == '[')
        {
            index += 2;
            while (index < text.size() &&
                   (static_cast<unsigned char>(text[index]) < 0x40 || static_cast<unsigned char>(text[index]) > 0x7e))
            {
                ++index;
            }
            if (index == text.size())
            {
                break;
            }
            continue;
        }
        if (byte == '\r' || byte == '\n')
        {
            column = 0;
            priorSpace = std::string::npos;
            continue;
        }
        if (byte == '\b')
        {
            if (column > 0)
            {
                --column;
            }
            continue;
        }
        if (byte < 0x20 || byte == 0x7f)
        {
            continue;
        }
        if (column >= width && priorSpace != std::string::npos)
        {
            text.replace(priorSpace, 1, "\r\n");
            ++index;
            column -= spaceColumn + 1;
            priorSpace = std::string::npos;
        }
        if (byte == ' ')
        {
            priorSpace = index;
            spaceColumn = column;
        }
        ++column;
    }
    return text;
}

std::string terminalPrompt(std::string_view native)
{
    return terminalText(native) + "\x1b[0m ";
}

std::size_t helpPageBreak(std::string_view output, int lines)
{
    // TODO: WG counts physical terminal rows, including wrapping and cursor
    // controls. The local HELP catalog uses explicit CR/LF rows at width 79.
    std::size_t cursor = 0;
    for (int line = 0; line < lines; ++line)
    {
        cursor = output.find('\n', cursor);
        if (cursor == std::string_view::npos)
        {
            return cursor;
        }
        ++cursor;
    }
    return cursor < output.size() ? cursor : std::string_view::npos;
}

} // namespace

bool GameRuntime::initialize(const WccmmudConfig &config, std::string &error,
                             const std::filesystem::path *activeRecoveryMarker)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (!config.dat_directory_utf8 || config.dat_directory_utf8[0] == '\0')
    {
        error = "dat_directory_utf8 (converted SQLite directory) is required";
        return false;
    }
    const auto *statePath = std::getenv("WCCMMUD_PLAYER_STATE_DIR");
    playerStateDirectory_ = std::filesystem::absolute(statePath && *statePath ? std::filesystem::u8path(statePath)
                                                                              : std::filesystem::path("state"))
                                .lexically_normal();
    // The standalone host keeps its working files beside its checkpoint. The
    // original uses a CWD-relative WCCRECOV.FLG (004026cd/0040270b).
    recoveryMarkerPath_ = playerStateDirectory_ / "WCCRECOV.FLG";
    const bool markerAlreadyPresent = std::filesystem::exists(recoveryMarkerPath_);
    const bool staleRecoveryMarker =
        markerAlreadyPresent && (!activeRecoveryMarker || *activeRecoveryMarker != recoveryMarkerPath_);
    if (staleRecoveryMarker && !std::filesystem::exists(playerStateDirectory_ / "runtime.state"))
    {
        error = "WCCRECOV.FLG indicates an unclean stop without a local world checkpoint";
        return false;
    }
    if (!data_.load(std::filesystem::u8path(config.dat_directory_utf8), error))
    {
        return false;
    }

    moduleClock_.reset();   // Its state borrows the previous world's background.
    updateSession_.reset(); // Its borrowed world belongs to the previous run.
    liveCleanPreload_ = false;
    updateCompletedPendingCheckpoint_ = false;
    world_ = std::make_unique<WorldRuntime>(data_);
    world_->reportInternalError = [this](std::string_view message, int user)
    {
        // Cache saves report with user -1. The standalone server may run
        // without WG's simple-mail service; retain an in-memory diagnostic
        // while preserving the native reset/return path in that configuration.
        if (!mailService_.send)
        {
            world_->operatorNotices.emplace_back("Internal Error: " + std::string(message));
            return;
        }
        // Do not call commandHost() here: it synchronizes player records and
        // can overwrite a caller's in-flight native mutations.
        PlayerCommandHost host;
        host.currentUser.bind(nativeCurrentUser_);
        host.mailServerNumber = mailServerNumber_;
        host.mailCopyRecipient = mailCopyRecipient_;
        host.mailCopySuppressed = mailService_.copy_suppressed != 0;
        host.today = []
        {
            const std::time_t instant = std::time(nullptr);
            const auto *date = std::localtime(&instant);
            if (!date)
            {
                throw NativeDependencyError("Host packed-date conversion failed");
            }
            return packHostDate(*date);
        };
        host.now = []
        {
            const std::time_t instant = std::time(nullptr);
            const auto *time = std::localtime(&instant);
            if (!time)
            {
                throw NativeDependencyError("Host packed-time conversion failed");
            }
            return packHostTime(*time);
        };
        host.sendSimpleMail = [this](SimpleMailMessage &mail, const char *body, const char *attachment)
        {
            return mailService_.send(mailService_.context, reinterpret_cast<std::uint8_t *>(&mail), sizeof(mail), body,
                                     attachment);
        };
        MailInputScope input(host, world_->hostInput);
        std::string output;
        const std::string text(message);
        reportNativeInternalError(*world_, user, text.c_str(), host, output);
    };
    // init__wccmmud (00401aaa) reloads native settings before opening the
    // main log, including when wccmmud.ini is absent.
    world_->reloadMudIni();
    open_mm_log(world_->nativeLog, world_->nativeLogRuntime);
    reset_direction_aliases();
    random_.seed(config.random_seed == 0 ? 0x4d4d5544u : config.random_seed);
    moduleIntervals_ = {};
    moduleIntervals_.medium = static_cast<std::int32_t>(world_->settings.mediumSeconds);
    moduleIntervals_.slow = static_cast<std::int32_t>(world_->settings.slowSeconds);
    moduleIntervals_.energy = static_cast<std::int32_t>(world_->settings.energySeconds);
    moduleIntervals_.inactivity = world_->settings.inactivitySeconds;
    backgroundSaveDelay_ = world_->settings.bufferSaveSeconds;
    // WG and the DLL schedule whole seconds. Round a standalone test override
    // upward rather than silently truncating it to zero.
    if (config.combat_tick_milliseconds != 0)
    {
        moduleIntervals_.energy = static_cast<std::int32_t>(
            std::max<std::uint64_t>(1, (static_cast<std::uint64_t>(config.combat_tick_milliseconds) + 999) / 1000));
    }
    testCommandsEnabled_ = config.structure_size >= sizeof(WccmmudConfig) && config.local_test_commands != 0;
    for (auto &[id, session] : sessions_)
    {
        releaseCharacterBytes(session);
    }
    sessions_.clear();
    nativeCurrentUser_ = 0;
    // The standalone host learns more terminal slots as clients connect. Its
    // initial WG-style allocation is one reserved slot, before world restore.
    constexpr int startupTerminalCount = 1;
    rankings_ = TopTenList{};
    rankings_.terminalScratchAt493DE0[0] = 100;
    vacantPlayerSlots_.clear();
    vacantPlayerSlots_.push_back(std::make_unique<PlayerRecord>());
    StartupPlayerBuffer startupPlayers(*world_, vacantPlayerSlots_, nativeCurrentUser_);
    world_->initializeNativeBuffers(startupTerminalCount, startupPlayers, startupPlayers);
    init_autocombat(nativeCombat_, startupTerminalCount);
    shuffle_mappings(static_cast<int>(nativeCombat_.users.size()), world_->background.shuffledUsers, *this);
    nativeBackgroundHost_ = {};
    worldTickOutput_.clear();
    gangInvitations_ = {};
    nameValidation_ = {};
    nameValidationWaitPhase_ = 0;
    characters_.clear();
    playerStore_ = std::make_unique<PlayerStore>(playerStateDirectory_);
    world_->hostNotice = [this](std::string_view title, std::string_view detail)
    { writeOperatorLog(std::string(title) + ": " + std::string(detail) + "\r\n"); };
    world_->restore(playerStore_->worldState(), staleRecoveryMarker ? WorldRuntime::RestoreMode::pendingRecoveryScan
                                                                    : WorldRuntime::RestoreMode::strict);
    if (staleRecoveryMarker)
    {
        // The saved world remains unavailable to players until all native
        // recovery stages finish. Validate the result with the ordinary strict
        // loader before replacing the old atomic checkpoint.
        backgroundSaveDelay_ = runStartupRecoveryPreload(*world_, *this);
        auto repaired = world_->snapshot();
        WorldRuntime validated(data_);
        validated.restore(repaired);
        playerStore_->checkpoint(std::move(repaired));
        // A later live SYSOP INITIALIZE still needs a retained update owner.
        updateSession_ = std::make_unique<StartupUpdateSession>(*world_);
    }
    // Clean startup writes the native marker after initial data setup. The
    // existing stale marker already guards a recovered checkpoint; retaining
    // it avoids a second fallible write after atomic replacement. Orderly
    // finalization removes it later.
    if (!staleRecoveryMarker)
    {
        std::ofstream marker(recoveryMarkerPath_, std::ios::out | std::ios::trunc);
        marker.exceptions(std::ios::badbit | std::ios::failbit);
        marker << "MajorMUD Recovery required\n";
        marker.close();
    }
    std::int32_t initialPreloadDelay = 0;
    if (!staleRecoveryMarker)
    {
        try
        {
            try
            {
                updateSession_ = std::make_unique<StartupUpdateSession>(*world_);
                liveCleanPreload_ = updateSession_->pending();
                if (liveCleanPreload_)
                {
                    initialPreloadDelay = openLiveCleanPreload(*world_, *this, *updateSession_);
                }
                else
                {
                    backgroundSaveDelay_ = runStartupCleanPreload(*world_, *this);
                }
            }
            catch (const std::exception &failure)
            {
                throw NativeDependencyError(std::string("Live clean preload opening: ") + failure.what());
            }
        }
        catch (...)
        {
            // A refused clean scan never entered service. Do not strand a
            // newly created marker when this host has no checkpoint to repair.
            // A marker owned by an active predecessor remains its property.
            if (!markerAlreadyPresent)
            {
                std::error_code ignored;
                std::filesystem::remove(recoveryMarkerPath_, ignored);
            }
            throw;
        }
    }
    stateSaveAccumulator_ = 0;
    world_->prompt = [this](PlayerRecord &player)
    {
        const auto *profession = world_->content.get_class_data(player.classId);
        if (!profession)
        {
            throw std::runtime_error("Missing prompt class record");
        }
        const auto found = characters_.find(lowercase(player.bbsName));
        bool diagnostics = false;
        bool matchedSession = false;
        for (const auto &[id, session] : sessions_)
        {
            if (session.state == LoginState::playing && session.character && &session.character->native == &player)
            {
                // A shared character can have two TCP sessions. Without a
                // terminal ID this fallback cannot select either one's DEBUG.
                if (matchedSession)
                {
                    diagnostics = false;
                    break;
                }
                matchedSession = true;
                const auto &access = session.commandState.access;
                diagnostics = access.sysopAt01 != 0 && access.diagnosticAt00 != 0;
            }
        }
        RuntimePromptAdapter output(*world_, player, *profession, &data_,
                                    found == characters_.end() ? std::string{} : found->second->customStatline,
                                    diagnostics);
        wccmmud::prf_prompt(0, output);
        return output.raw();
    };
    world_->updateRanking = [this](PlayerRecord &player)
    {
        class Lookup final : public PlayerRecords
        {
            public:
                explicit Lookup(PlayerRecord &player) : player_(player)
                {
                }
                PlayerRecord *get_player(int user) override
                {
                    return user == 0 ? &player_ : nullptr;
                }

            private:
                PlayerRecord &player_;
        } lookup(player);
        update_top_list(0, rankings_, lookup);
    };
    auto storedPlayers = playerStore_->players();
    for (auto &stored : storedPlayers)
    {
        auto character = std::make_shared<CharacterProfile>();
        character->native = stored.player;
        character->nativeReady = true;
        character->native.delay = 0;
        character->native.queuedExitAt6F6 = -1;
        character->native.flagsAt6F4 &= ~0x0008u;
        character->native.followingUserAt6AA = -1;
        character->native.groupRankAt6AC = 0;
        std::fill(std::begin(character->native.groupMembersAt6AE), std::end(character->native.groupMembersAt6AE), -1);
        character->native.draggedUser = -1;
        character->native.flagsAt6F4 &= ~2u;
        refreshNativeClassTitle(data_, character->native);
        character->customStatline = stored.customStatline;
        Session view;
        view.character = character;
        applyNative(view);
        characters_[lowercase(character->account)] = character;
    }
    // Stock init calls reload__wccmmud -> update_edit before generate_top_list.
    // This host loads its player table later than the native option reload;
    // run the scan once here, after records are available and before generation.
    class StartupEditScan final : public TopTenPlayerScan
    {
        public:
            explicit StartupEditScan(const std::vector<StoredRuntimePlayer> &records)
            {
                for (const auto &stored : records)
                {
                    ordered_.push_back(&stored.player);
                }
            }
            std::int32_t playerRecordCount() override
            {
                return static_cast<std::int32_t>(ordered_.size());
            }
            bool beginPlayerNameOrder() override
            {
                position_ = 0;
                std::sort(ordered_.begin(), ordered_.end(),
                          [](const auto *left, const auto *right)
                          { return std::strcmp(left->bbsName, right->bbsName) < 0; });
                return !ordered_.empty();
            }
            std::uint32_t absolutePlayerPosition() override
            {
                return static_cast<std::uint32_t>(position_ + 1);
            }
            void lockCurrentPlayerAt(std::uint32_t position, PlayerRecord &target) override
            {
                target = *ordered_.at(static_cast<std::size_t>(position - 1));
            }
            void loadCurrentPlayer(PlayerRecord &target) override
            {
                target = *ordered_.at(position_);
            }
            void advancePlayerPosition() override
            {
                ++position_;
            }

        private:
            std::vector<const PlayerRecord *> ordered_;
            std::size_t position_ = 0;
    } editScan(storedPlayers);
    update_edit(rankings_, editScan);
    rebuildRankings();
    moduleClock_ = std::make_unique<ModuleClock>(
        world_->background, [this](ModuleScheduledTask task, KickCallback self) { dispatchModuleTask(task, self); },
        [this] { worldTickOutput_.clear(); });
    moduleClock_->initialize(moduleIntervals_);
    // The stock stage-zero callback arms a continuation while players may already
    // enter; stage four schedules the first background save later.
    if (liveCleanPreload_)
    {
        moduleClock_->scheduleModuleTask(initialPreloadDelay, ModuleScheduledTask::preloadAndGenerateBuffers);
    }
    else
    {
        moduleClock_->scheduleModuleTask(backgroundSaveDelay_, ModuleScheduledTask::backgroundSaveBuffers);
    }
    initialized_ = true;
    return true;
}

void GameRuntime::checkpoint()
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (initialized_)
    {
        saveRuntimeState();
    }
}

void GameRuntime::shutdown(bool retainRecoveryMarker)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (initialized_)
    {
        // The native final-room root saves buffers before closing its handles.
        // Keep the host's atomic checkpoint gate before applying its marker
        // removal and log-close effects, so a failed checkpoint can retry.
        const auto effects = world_->prepareFinalRoom(retainRecoveryMarker, recoveryMarkerPath_);
        saveRuntimeState(false);
        if (effects.removeRecoveryMarker)
        {
            std::filesystem::remove(recoveryMarkerPath_);
        }
        if (effects.closeMudLog)
        {
            close_mm_log(world_->nativeLog, world_->nativeLogRuntime);
        }
    }
    else if (world_)
    {
        close_mm_log(world_->nativeLog, world_->nativeLogRuntime);
    }
    for (auto &[id, session] : sessions_)
    {
        releaseCharacterBytes(session);
    }
    sessions_.clear();
    vacantPlayerSlots_.clear();
    characters_.clear();
    moduleClock_.reset();
    updateSession_.reset();
    liveCleanPreload_ = false;
    updateCompletedPendingCheckpoint_ = false;
    initialized_ = false;
}

bool GameRuntime::connect(std::uint32_t sessionId)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (!initialized_ || sessions_.find(sessionId) != sessions_.end())
    {
        return false;
    }

    Session session{};
    session.id = sessionId;
    // Reserve WG slot zero; active player slots are positive and never
    // renumbered when the set of connected sessions changes.
    session.nativeSlot = 1;
    while (std::any_of(sessions_.begin(), sessions_.end(),
                       [&](const auto &entry) { return entry.second.nativeSlot == session.nativeSlot; }))
    {
        ++session.nativeSlot;
    }
    // Native follow/drag/party fields store signed WORD terminal indices.
    if (session.nativeSlot > std::numeric_limits<std::int16_t>::max())
    {
        return false;
    }
    // The DLL initializes dword_493DE0[terminal] to 100 at module startup.
    // This standalone host learns additional terminal slots when they connect.
    if (static_cast<std::size_t>(session.nativeSlot) < rankings_.terminalScratchAt493DE0.size())
    {
        rankings_.terminalScratchAt493DE0[session.nativeSlot] = 100;
    }
    if (static_cast<std::size_t>(session.nativeSlot) < vacantPlayerSlots_.size() &&
        vacantPlayerSlots_[session.nativeSlot])
    {
        *vacantPlayerSlots_[session.nativeSlot] = PlayerRecord{};
    }
    session.output = "\x1b[2J\x1b[H";
    session.output += kHeading;
    session.output += "MajorMUD V1.11p reconstruction runtime\r\n";
    session.output += kReset;
    const auto stats = data_.statistics();
    session.output += "Loaded " + std::to_string(stats.filesLoaded) + " game-data tables (" +
                      std::to_string(stats.rooms) + " rooms, " + std::to_string(stats.items) + " items, " +
                      std::to_string(stats.monsters) + " monsters).\r\n\r\n";
    session.output += "Account name: ";
    sessions_.emplace(sessionId, std::move(session));
    return true;
}

void GameRuntime::disconnect(std::uint32_t sessionId)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto found = sessions_.find(sessionId);
    // Both original disconnect paths clear the per-terminal FORGET list before
    // cleanup, save, and leave callbacks can observe or interrupt the session.
    if (found != sessions_.end() && world_ && found->second.nativeSlot >= 0 &&
        static_cast<std::size_t>(found->second.nativeSlot) < world_->forgottenUsers.heads.size())
    {
        clear_forget_list(found->second.nativeSlot, world_->forgottenUsers);
    }
    if (found != sessions_.end() && found->second.character && found->second.character->nativeReady &&
        found->second.state != LoginState::validatingName && found->second.state != LoginState::rename)
    {
        auto &session = found->second;
        auto host = commandHost(session);
        // Invoke the recovered gate and ordered cleanup while the terminal and
        // peers are still addressable. Target records alone do not clear queues.
        cleanupSharedUser(*world_, host.currentUser, *this, host);
        detachRoomUser(*world_, host.currentUser, *this, host);
        if (session.state == LoginState::playing)
        {
            syncNative(session);
            if (characters_.count(lowercase(session.character->account)))
            {
                playerStore_->save(session.character->native, session.commandState.customStatline);
            }
        }
        world_->leave(session.character->native);
    }
    if (found != sessions_.end() && found->second.nativeSlot >= 0 &&
        static_cast<std::size_t>(found->second.nativeSlot) < nativeCombat_.users.size())
    {
        clear_autocombat_info(found->second.nativeSlot, nativeCombat_);
    }
    const int vacatedSlot = found != sessions_.end() ? found->second.nativeSlot : -1;
    if (found != sessions_.end())
    {
        releaseCharacterBytes(found->second);
    }
    sessions_.erase(sessionId);
    if (vacatedSlot >= 0 && static_cast<std::size_t>(vacatedSlot) < rankings_.terminalScratchAt493DE0.size())
    {
        rankings_.terminalScratchAt493DE0[vacatedSlot] = 100;
    }
    if (vacatedSlot >= 0 && static_cast<std::size_t>(vacatedSlot) < vacantPlayerSlots_.size() &&
        vacantPlayerSlots_[vacatedSlot])
    {
        *vacantPlayerSlots_[vacatedSlot] = PlayerRecord{};
    }
    if (initialized_)
    {
        saveRuntimeState();
    }
}

void GameRuntime::writeOperatorLog(std::string_view line)
{
    std::ofstream log(playerStateDirectory_ / "sysop.log", std::ios::binary | std::ios::app);
    if (!log)
    {
        throw NativeDependencyError("Cannot open local SYSOP command log");
    }
    log.write(line.data(), static_cast<std::streamsize>(line.size()));
    if (!log)
    {
        throw NativeDependencyError("Cannot write local SYSOP command log");
    }
}

bool GameRuntime::submitLine(std::uint32_t sessionId, std::string line)
{
    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = sessions_.find(sessionId);
    if (!initialized_ || found == sessions_.end())
    {
        return false;
    }
    return submitLineLocked(found->second, std::move(line));
}

bool GameRuntime::submitLineLocked(Session &session, std::string line)
{
    if (session.commandState.fileListing)
    {
        auto host = commandHost(&session, true);
        continueSharedReleaseListing(line, host);
        return true;
    }
    if (!session.helpPageRemainder.empty())
    {
        // WG hpkrou ignores XOFF/XON while an ordinary ANSI page is paused.
        if (line.size() == 1 && (line[0] == '\x13' || line[0] == '\x11'))
        {
            return true;
        }
        // WG's btuxnf pager accepts a bare key. Q abandons the pending body
        // and echoes the key; the module caller supplies its return text.
        if (line.size() == 1 && (line[0] == 'q' || line[0] == 'Q'))
        {
            session.helpPageRemainder.clear();
            session.helpPagePrompt.clear();
            session.helpPageRows = 0;
            session.output += line + "\r\n";
            if (!session.helpPageAbortText.empty())
            {
                session.output += session.helpPageAbortText;
                session.helpPageAbortText.clear();
            }
            else
            {
                appendPrompt(session);
                appendPrompt(session);
            }
        }
        else if (line.size() == 1 && (line[0] == 'n' || line[0] == 'N'))
        {
            // hpkrou returns 2: release this request's entire remaining body.
            session.output.append(session.helpPagePrompt.size(), '\b');
            session.output += session.helpPageRemainder;
            session.helpPageRemainder.clear();
            session.helpPagePrompt.clear();
            session.helpPageRows = 0;
            session.helpPageAbortText.clear();
        }
        else
        {
            releaseHelpPage(session);
        }
        return true;
    }
    if (line.size() > 1024)
    {
        line.resize(1024);
    }
    line = trim(std::move(line));
    const auto secretLimit = session.commandState.secretInputMaximumLength;
    if (secretLimit && line.size() > secretLimit)
    {
        line.resize(secretLimit);
    }
    const auto outputStart = session.output.size();
    const auto helpPagingBefore = session.commandState.helpPagingSequence;
    session.helpPageAbortText.clear();
    if (session.state == LoginState::playing)
    {
        const auto folded = lowercase(line);
        if (testCommandsEnabled_ && (folded == "@test" || folded.rfind("@test ", 0) == 0))
        {
            handleTestCommand(session, line);
        }
        else
        {
            handleCommand(session, line);
        }
    }
    else if (session.state != LoginState::closing)
    {
        handleLogin(session, line);
    }
    if (session.commandState.helpPagingSequence != helpPagingBefore)
    {
        stageHelpPage(session, outputStart);
    }
    finishPendingFinalRerolls();
    saveRuntimeState();
    return true;
}

void GameRuntime::releaseCharacterBytes(Session &session)
{
    if (session.byteInput.buffer)
    {
        release_fixed_buffer_256(session.byteInput.buffer, byteBufferPool_);
        session.byteInput.buffer = nullptr;
    }
    session.byteQueue.clear();
    session.byteHostInput.clear();
    session.byteInput.length = 0;
    session.byteInput.escapeState = 0;
}

void GameRuntime::processCharacterBytes(Session &session)
{
    if (session.inputTrigger != 20 || session.state != LoginState::playing)
    {
        return;
    }

    // The original polling callback enters 004088EC only while its per-user
    // fullscreen bit is set. Keep the transport trigger and native bit separate.
    if ((session.commandState.fullscreen.flagsAt00 & 0x10u) == 0)
    {
        return;
    }
    class Adapter final : public CharacterInputRuntime
    {
        public:
            Adapter(Session &session, std::function<void()> dispatch)
                : session_(session), dispatch_(std::move(dispatch))
            {
            }
            int currentUser() const override
            {
                return session_.nativeSlot;
            }
            CharacterInputEntry &inputEntry(int) override
            {
                return session_.byteInput;
            }
            int bytesWaiting(int) override
            {
                return static_cast<int>(std::min<std::size_t>(
                    session_.byteQueue.size(), static_cast<std::size_t>(std::numeric_limits<int>::max())));
            }
            std::uint8_t readByte(int) override
            {
                const auto byte = session_.byteQueue.front();
                session_.byteQueue.pop_front();
                return byte;
            }
            void transmit(int, std::string_view bytes) override
            {
                session_.output.append(bytes.data(), bytes.size());
            }
            void clearPrintBuffer() override
            {
                // The native shared print buffer is empty at this host boundary.
            }
            void setHostInput(const char *line) override
            {
                session_.byteHostInput = line;
            }
            void parseHostInput() override
            {
                // handleCommand calls the reconstructed command parser once below.
            }
            void dispatchGameInput() override
            {
                dispatch_();
            }

        private:
            Session &session_;
            std::function<void()> dispatch_;
    } adapter(session, [this, &session] { submitLineLocked(session, session.byteHostInput); });
    session.byteInput.flags = session.commandState.fullscreen.flagsAt00;
    handle_CHAR_input(session.nativeSlot, byteBufferPool_, adapter);
    // The handler clears this bit only on buffer-allocation failure. Dispatch
    // can itself leave fullscreen mode, so do not restore the entry snapshot.
    if ((session.byteInput.flags & 0x10u) == 0)
    {
        session.commandState.fullscreen.flagsAt00 &= ~0x10u;
    }
}

bool GameRuntime::submitBytes(std::uint32_t sessionId, const std::uint8_t *bytes, std::uint32_t length)
{
    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = sessions_.find(sessionId);
    if (!initialized_ || found == sessions_.end() || (length && !bytes))
    {
        return false;
    }
    auto &session = found->second;
    if (session.inputTrigger != 20)
    {
        return false;
    }
    for (std::uint32_t index = 0; index < length; ++index)
    {
        session.byteQueue.push_back(bytes[index]);
    }
    return true;
}

void GameRuntime::update(std::uint32_t elapsedMilliseconds)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (!initialized_)
    {
        return;
    }
    world_->tick(elapsedMilliseconds, *this);
    // One transport call gives the DLL one system-cycle opportunity. WG timer
    // debt is consumed afterward; private kicks advance only in background_fast.
    moduleClock_->update(elapsedMilliseconds, [this] { pollGameSessions(); });
    finishPendingFinalRerolls();
    // The standalone checkpoint is a host durability policy, independent of
    // the DLL's background_other character-save callback.
    stateSaveAccumulator_ += elapsedMilliseconds;
    if (stateSaveAccumulator_ >= world_->slowMilliseconds)
    {
        stateSaveAccumulator_ %= world_->slowMilliseconds;
        saveRuntimeState();
    }
}

void GameRuntime::pollGameSessions()
{
    for (auto &[id, session] : sessions_)
    {
        if (session.state == LoginState::mainMenu && session.commandState.host.pollingCallbackAt48 == 0x0045f7d3u)
        {
            auto host = commandHost(&session, true);
            try
            {
                pollSharedUserXref(*world_, host);
            }
            catch (const NativeDependencyError &error)
            {
                session.output += "\r\n[Reconstruction gap] " + std::string(error.what()) + "\r\n";
                session.commandState.host.pollingCallbackAt48 = 0;
            }
            continue;
        }
        if (session.state == LoginState::validatingName && session.character)
        {
            try
            {
                pollNameValidation(session);
            }
            catch (const NativeDependencyError &error)
            {
                session.output += "\r\n[Reconstruction gap] " + std::string(error.what()) + "\r\n";
                session.state = LoginState::rename;
                session.commandState.host.pollingCallbackAt48 = 0;
            }
            // The newly installed game-user callback gets a later WG poll.
            continue;
        }
        if (session.state != LoginState::playing || !session.character)
        {
            continue;
        }
        syncNative(session);
        auto &native = session.character->native;
        if (session.commandState.host.pollingCallbackAt48 != 0)
        {
            auto host = commandHost(session);
            try
            {
                pollPlayerCommands(*world_, native, *this, session.fighting, session.attack, host);
            }
            catch (const NativeDependencyError &error)
            {
                session.output += "\r\n[Reconstruction gap] " + std::string(error.what()) + "\r\n";
            }
            applyBackgroundPlayers();
            if (updateCompletedPendingCheckpoint_)
            {
                saveRuntimeState();
                updateCompletedPendingCheckpoint_ = false;
            }
        }
    }
}

void GameRuntime::dispatchModuleTask(ModuleScheduledTask task, KickCallback self)
{
    const auto pendingAtEntry = task == ModuleScheduledTask::backgroundFast ? moduleClock_->pendingHostCount(self)
                                                                            : moduleClock_->pendingPrivateCount(self);
    try
    {
        auto host = commandHost();
        auto services = backgroundServices();
        auto updates =
            makeWorldBackgroundRuntime(*world_, *this, host, nativeBackgroundHost_, services, worldTickOutput_);
        switch (task)
        {
        case ModuleScheduledTask::backgroundFast:
            background_fast(moduleIntervals_.fast, self, world_->background, world_->monsterCache, *updates);
            break;
        case ModuleScheduledTask::backgroundMonsterCreate:
            runWorldMonsterCreationCallback(*world_, *this, host, *updates, moduleIntervals_.monsterCreate, self);
            break;
        case ModuleScheduledTask::backgroundOther:
            background_other(moduleIntervals_.other, self, world_->background, *updates);
            break;
        case ModuleScheduledTask::backgroundSlow:
            runWorldSlowCallback(*world_, *this, host, *updates, moduleIntervals_.slow, self, worldTickOutput_);
            break;
        case ModuleScheduledTask::backgroundMedium:
            background_medium(moduleIntervals_.medium, self, world_->background, world_->monsterCache, *updates);
            break;
        case ModuleScheduledTask::backgroundEnergy:
            if (world_->background.shuffledUsers.size() != host.peers.size())
            {
                shuffle_mappings(static_cast<int>(host.peers.size()), world_->background.shuffledUsers, *this);
            }
            runWorldEnergyCallback(*world_, *this, host, world_->background.shuffledUsers, moduleIntervals_.energy,
                                   self, world_->background.kicks, worldTickOutput_);
            break;
        case ModuleScheduledTask::backgroundInactivity:
            background_inactivity(moduleIntervals_.inactivity, self, world_->background, *updates);
            break;
        case ModuleScheduledTask::backgroundSaveBuffers:
            background_save_buffers(backgroundSaveDelay_, self, world_->background, *updates);
            break;
        case ModuleScheduledTask::preloadAndGenerateBuffers:
            if (!updateSession_)
            {
                throw NativeDependencyError("Live preload update owner is missing");
            }
            world_->preloadState.hostCycleReady = (moduleClock_->systemCycle().flags & 1u) != 0;
            {
                const bool updateWasActive = updateSession_->active();
                runLivePreloadCallback(
                    *world_, *this, world_->preloadState, host, *updateSession_,
                    [this](std::int32_t delay)
                    { moduleClock_->scheduleModuleTask(delay, ModuleScheduledTask::preloadAndGenerateBuffers); },
                    [this](std::int32_t delay)
                    {
                        backgroundSaveDelay_ = delay;
                        moduleClock_->scheduleModuleTask(delay, ModuleScheduledTask::backgroundSaveBuffers);
                    });
                if (updateWasActive && !updateSession_->active())
                {
                    updateCompletedPendingCheckpoint_ = true;
                }
            }
            if (updateCompletedPendingCheckpoint_)
            {
                saveRuntimeState();
                updateCompletedPendingCheckpoint_ = false;
            }
            break;
        }
    }
    catch (const std::exception &error)
    {
        // A host failure must neither replay this system cycle nor silently
        // discard a recurring timer. Avoid a duplicate if the callback had
        // already reached its native rearm before the failure.
        if (task == ModuleScheduledTask::backgroundFast)
        {
            moduleClock_->recoverFailedFast(moduleIntervals_.fast, self, pendingAtEntry);
        }
        else if (task != ModuleScheduledTask::preloadAndGenerateBuffers)
        {
            std::int32_t delay = moduleIntervals_.inactivity;
            switch (task)
            {
            case ModuleScheduledTask::backgroundMonsterCreate:
                delay = moduleIntervals_.monsterCreate;
                break;
            case ModuleScheduledTask::backgroundOther:
                delay = moduleIntervals_.other;
                break;
            case ModuleScheduledTask::backgroundSlow:
                delay = moduleIntervals_.slow;
                break;
            case ModuleScheduledTask::backgroundMedium:
                delay = moduleIntervals_.medium;
                break;
            case ModuleScheduledTask::backgroundEnergy:
                delay = moduleIntervals_.energy;
                break;
            case ModuleScheduledTask::backgroundSaveBuffers:
                delay = backgroundSaveDelay_;
                break;
            default:
                break;
            }
            moduleClock_->recoverFailedPrivate(delay, self, pendingAtEntry);
        }
        writeOperatorLog(std::string("Module callback: ") + error.what());
    }
    applyBackgroundPlayers();
}
std::size_t GameRuntime::readOutput(std::uint32_t sessionId, char *destination, std::size_t capacity)
{
    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = sessions_.find(sessionId);
    if (found == sessions_.end() || !destination || capacity == 0)
    {
        return 0;
    }
    const auto count = std::min(capacity, found->second.output.size());
    std::memcpy(destination, found->second.output.data(), count);
    found->second.output.erase(0, count);
    return count;
}

void GameRuntime::stageHelpPage(Session &session, std::size_t outputStart)
{
    const auto &pager = session.commandState.pagination;
    if (pager.first != 0 || pager.second != -19 || pager.third <= 0 || pager.prompt.empty() ||
        outputStart > session.output.size())
    {
        return;
    }
    const auto body = std::string_view(session.output).substr(outputStart);
    const auto boundary = helpPageBreak(body, pager.third);
    if (boundary == std::string_view::npos)
    {
        session.helpPageAbortText.clear();
        return;
    }
    session.helpPageRemainder = std::string(body.substr(boundary));
    session.helpPagePrompt = pager.prompt;
    session.helpPageRows = pager.third;
    session.output.resize(outputStart + boundary);
    session.output += session.helpPagePrompt;
}

void GameRuntime::releaseHelpPage(Session &session)
{
    session.output.append(session.helpPagePrompt.size(), '\b');
    auto &remainder = session.helpPageRemainder;
    const auto boundary = helpPageBreak(remainder, session.helpPageRows);
    if (boundary == std::string_view::npos)
    {
        session.output += remainder;
        remainder.clear();
        session.helpPagePrompt.clear();
        session.helpPageRows = 0;
        session.helpPageAbortText.clear();
    }
    else
    {
        session.output.append(remainder, 0, boundary);
        remainder.erase(0, boundary);
        session.output += session.helpPagePrompt;
    }
}

int GameRuntime::sessionState(std::uint32_t sessionId) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = sessions_.find(sessionId);
    if (found == sessions_.end())
    {
        return 0;
    }
    return found->second.state == LoginState::closing ? 2 : 1;
}

int GameRuntime::inputMode(std::uint32_t sessionId) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = sessions_.find(sessionId);
    if (found == sessions_.end())
    {
        return 0;
    }
    if (found->second.inputTrigger == 20)
    {
        return 4;
    }
    if (!found->second.helpPageRemainder.empty() || found->second.commandState.fileListing)
    {
        return 3;
    }
    if (found->second.state == LoginState::password)
    {
        return 1;
    }
    if (found->second.state == LoginState::statEditor)
    {
        return 2;
    }
    if (found->second.state == LoginState::playing && !found->second.commandState.echo)
    {
        return 1;
    }
    return 0;
}

void GameRuntime::setTerminalControlHandler(wccmmud_terminal_control_handler handler, void *context)
{
    std::lock_guard<std::mutex> lock(mutex_);
    terminalControl_ = handler;
    terminalControlContext_ = handler ? context : nullptr;
}

DatStatistics GameRuntime::statistics() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return data_.statistics();
}

std::int32_t GameRuntime::genrdn(std::int32_t first, std::int32_t second)
{
    return random_.genrdn(first, second);
}

void GameRuntime::handleLogin(Session &session, const std::string &line)
{
    switch (session.state)
    {
    case LoginState::account:
        if (line.empty())
        {
            session.output += "Account name: ";
            return;
        }
        session.account = lowercase(line.substr(0, 29));
        session.commandState.userAlias = session.account;
        session.commandState.userDailyValue = 0;
        session.output += "Password: ";
        session.state = LoginState::password;
        return;

    case LoginState::password:
    {
        const auto found = characters_.find(session.account);
        if (found != characters_.end())
        {
            session.character = found->second;
            auto host = commandHost(&session, true);
            if (loadSharedPlayer(*world_, session.nativeSlot, *this, host) == 0)
            {
                throw NativeDependencyError("Saved player record could not be loaded");
            }
            session.character->native.delay = 0;
            applyNative(session);
            beginGamePolling(session);
            // 00406ef4 establishes active local state even after a menu/cancel.
            session.commandState.host.substateAt1C = 0x82;
            session.state = LoginState::playing;
            // Full native account/key/capacity/FSD entry remains unbound here.
            session.character->native.flagsAt700 |= 0x2000u;
            session.commandState.customStatline = session.character->customStatline;
            session.output += "\r\nWelcome back, " + session.character->name + ".\r\n";
            // 00406f00..00406f3e: mode is a BYTE, tournament marker a WORD.
            if (world_->settings.combatRoomPolicy == 2)
            {
                session.output += terminalText(session_entry_text::tournamentEnabled);
                if (session.character->native.publicValueAt706 == 0)
                {
                    session.character->native.mapNumber = 1;
                    session.character->native.roomNumber = 0xe0;
                    // Rendering builds a peer view from the host profile.
                    applyNative(session);
                }
            }
            showRoom(session);
            appendPrompt(session);
            std::string pending;
            if ((session.commandState.host.flagsAt00 & 0x4000u) == 0)
            {
                pending = session_entry_text::erasePrompt;
                announceRealmEntry(session, session.character->native.name, pending);
            }
            // 00406fbd: check_kill_user(nullptr, actual user), after the notice
            // and before the final alphabetical index refresh.
            auto deathHost = commandHost(&session, true);
            (void)checkLifecycleDeath(*world_, session.nativeSlot, *this, deathHost);
            applyBackgroundPlayers();
            // 00406fca refreshes after the ordinary accepted-entry output.
            rebuildSharedUserIndex(session, pending);
            if (session.commandState.finalReroll)
            {
                finishFinalReroll(session);
                session.commandState.host.substateAt1C = 0x38;
            }
        }
        else
        {
            // TODO(native parity): WGSERVER owns account authentication. This
            // harness accepts the password at the transport boundary until the
            // host account ABI is reconstructed.
            session.output += "\r\nNo character exists for that account. "
                              "Create a new character? (Y/N): ";
            session.state = LoginState::createAnswer;
        }
        return;
    }

    case LoginState::createAnswer:
        if (line.empty() || (line[0] != 'y' && line[0] != 'Y'))
        {
            session.output += "Character creation cancelled.\r\nAccount name: ";
            session.account.clear();
            session.state = LoginState::account;
            return;
        }
        session.output += "Character name: ";
        session.state = LoginState::characterName;
        return;

    case LoginState::rename:
    {
        const auto word = line.substr(0, line.find(' '));
        if (word.empty())
        {
            session.output += session_entry_text::newNamePrompt;
            return;
        }
        if (lowercase(word) == session_entry_text::exitKeyword)
        {
            session.character.reset();
            session.account.clear();
            session.state = LoginState::account;
            session.commandState.host.substateAt1C = 0x38;
            session.output += "\r\nCharacter creation cancelled.\r\nAccount name: ";
            return;
        }
        if (word.size() > 10)
        {
            session.output += terminalText(session_entry_text::nameTooLong);
            session.output += session_entry_text::tryAnotherName;
            return;
        }
        std::array<char, 16> commandName{};
        std::copy(word.begin(), word.end(), commandName.begin());
        std::int32_t parsedCommand = 0;
        if (wccmmud::parse_command(parsedCommand, commandName.data()) != 0)
        {
            session.output += terminalText(session_entry_text::nameIsCommand);
            session.output += session_entry_text::tryAnotherName;
            return;
        }
        if (!std::all_of(word.begin(), word.end(), [](unsigned char ch) { return std::isalpha(ch) != 0; }))
        {
            session.output += terminalText(session_entry_text::brightRed);
            session.output += terminalText(session_entry_text::invalidName);
            session.output += session_entry_text::tryAnotherName;
            return;
        }
        session.character->givenName = word;
        uppercaseFirst(session.character->givenName);
        session.character->name = session.character->givenName;
        if (!session.character->familyName.empty())
        {
            session.character->name += " " + session.character->familyName;
        }
        copyPlayerName(session.character->native.characterName.first, session.character->givenName);
        beginNameValidation(session);
        return;
    }

    case LoginState::validatingName:
        return; // WG owns input until the polling callback changes substate.

    case LoginState::characterName:
    {
        if (line.empty())
        {
            session.output += "Enter a given name.\r\nCharacter name: ";
            return;
        }
        session.character = std::make_shared<CharacterProfile>();
        session.character->account = session.account;
        session.character->name = line;
        const auto separator = session.character->name.find(' ');
        session.character->givenName = session.character->name.substr(0, separator);
        if (separator != std::string::npos)
        {
            session.character->familyName = trim(session.character->name.substr(separator + 1));
        }
        // Original create_player (00416234) loads this generic profile before
        // the character editor opens. Let the new editor start with its saved
        // appearance and experience while the submitted name remains editable.
        auto &seed = session.character->native;
        copyPlayerName(seed.bbsName, session.account);
        LocalPermanentInfoRuntime permanent(session.commandState);
        session.character->rerollProfileLoaded = update_user_with_permanent_info(&seed, *playerStore_, permanent);
        if (session.character->rerollProfileLoaded)
        {
            clamp_character_appearance(seed);
            session.character->experience =
                static_cast<std::uint64_t>(seed.experienceBillions) * 1'000'000'000ull + seed.experienceRemainder;
            session.character->hairLength = seed.hairLengthAt6DC;
            session.character->hairColor = seed.hairColorAt6DD;
            session.character->eyeColor = seed.eyeColorAt6DF;
            session.character->statlineMode = seed.statlineModeAt5F5;
            session.character->roomDescriptionMode = seed.roomDescriptionModeAt5F0;
        }
        showRaceMenu(session);
        session.state = LoginState::race;
        return;
    }

    case LoginState::race:
    {
        int selected = 0;
        try
        {
            selected = std::stoi(line);
        }
        catch (...)
        {
            selected = 0;
        }
        if (!data_.race(static_cast<std::int16_t>(selected)))
        {
            for (const auto *race : data_.races())
            {
                if (matches(line, race->name))
                {
                    selected = race->number;
                }
            }
        }
        if (!data_.race(static_cast<std::int16_t>(selected)))
        {
            session.output += "Choose a listed race: ";
            return;
        }
        session.character->race = static_cast<std::int16_t>(selected);
        showClassMenu(session);
        session.state = LoginState::characterClass;
        return;
    }

    case LoginState::characterClass:
    {
        int selected = 0;
        try
        {
            selected = std::stoi(line);
        }
        catch (...)
        {
            selected = 0;
        }
        if (!data_.characterClass(static_cast<std::int16_t>(selected)))
        {
            for (const auto *characterClass : data_.classes())
            {
                if (matches(line, characterClass->name))
                {
                    selected = characterClass->number;
                }
            }
        }
        if (!data_.characterClass(static_cast<std::int16_t>(selected)))
        {
            session.output += "Choose a listed class: ";
            return;
        }
        session.character->characterClass = static_cast<std::int16_t>(selected);
        const auto *race = data_.race(session.character->race);
        if (!race)
        {
            return;
        }
        session.character->stats = race->minimumStats;
        session.character->characterPointsRemaining = race->startingCharacterPoints;
        saveInitialCharacterPointsScratch(session.nativeSlot, session.character->characterPointsRemaining);
        session.editorSelection = 0;
        session.editorExitChoice = 0;
        session.state = LoginState::statEditor;
        showStatEditor(session);
        return;
    }

    case LoginState::mainMenu:
    {
        auto host = commandHost(&session, true);
        try
        {
            if (handleSharedMainMenuInput(*world_, line, *this, host) == 0)
            {
                session.state = LoginState::closing;
                session.nativeMenuFlow = false;
            }
        }
        catch (const NativeDependencyError &error)
        {
            session.output += std::string("\r\n[Reconstruction gap] ") + error.what() + "\r\n";
        }
        if (session.character && session.character->native.bbsName[0])
        {
            applyNative(session);
        }
        return;
    }
    case LoginState::statEditor:
        handleStatEditor(session, line);
        return;

    case LoginState::playing:
    case LoginState::closing:
        return;
    }
}

void GameRuntime::showStatEditor(Session &session, std::string_view notice)
{
    const auto *race = data_.race(session.character->race);
    const auto *characterClass = data_.characterClass(session.character->characterClass);
    if (!race)
    {
        return;
    }
    const CharacterStatScreenView view{
        session.character->givenName,
        session.character->familyName,
        race->name,
        characterClass ? std::string_view(characterClass->name) : std::string_view("Adventurer"),
        session.editingExistingStats ? session.editorMinimumStats : race->minimumStats,
        race->maximumStats,
        session.character->stats,
        kHairLengthChoices[session.character->hairLength],
        kHairColorChoices[session.character->hairColor],
        kEyeColorChoices[session.character->eyeColor],
        session.character->characterPointsRemaining,
        session.editorSelection,
        kEditorExitChoices[session.editorExitChoice],
    };
    session.output += renderCharacterStatScreen(view);
    if (!notice.empty())
    {
        session.output.append(notice.data(), notice.size());
        session.output += "\r\n";
    }
    session.output += "Stat: ";
}

void GameRuntime::handleStatEditor(Session &session, const std::string &submitted)
{
    const auto *race = data_.race(session.character->race);
    if (!race)
    {
        return;
    }
    // The TCP host prefixes a buffered field with CSI A when Up/Back-tab
    // commits it. Validation failures retain the field; accepted edits move
    // backward. Ordinary line/API submissions continue to advance.
    const bool backward = submitted.compare(0, 3, "\x1b[A") == 0;
    const auto line = backward ? submitted.substr(3) : submitted;
    const int commitDirection = backward ? -1 : 1;
    const auto &minimumStats = session.editingExistingStats ? session.editorMinimumStats : race->minimumStats;
    const auto budget = session.editingExistingStats ? session.editorPointBudget : race->startingCharacterPoints;
    const auto validate = [&](int field, std::string &value, int failureSelection = -1)
    {
        RaceRecord nativeRace{};
        if (!data_.copyRecord(static_cast<std::uint32_t>(race->number), nativeRace))
        {
            showStatEditor(session, "Race record is unavailable.");
            return false;
        }
        std::string error;
        if (!validateStatEditorField(nativeRace, minimumStats, session.character->stats, budget, field, value, error,
                                     world_->ini.blankLastNameAllowed != 0))
        {
            if (failureSelection >= 0)
            {
                session.editorSelection = failureSelection;
            }
            // Original FSD reports a rejected field with an error and bell;
            // the CP display helper is not called and the form stays in place.
            // This line-oriented host retains its prompt without repainting
            // the unchanged chart.
            session.output += error;
            session.output += '\a';
            session.output += "\r\nStat: ";
            return false;
        }
        return true;
    };
    auto [command, argument] = splitCommand(line);
    if (session.editorSelection == 13 && argument.empty())
    {
        if (command == "s")
        {
            command = "save";
        }
        else if (command == "e")
        {
            command = "edit";
        }
        else if (command == "q")
        {
            command = "quit";
        }
    }
    const auto nextField = [&](int field, int direction)
    {
        int next = nextEditorField(field, direction);
        if (session.editingExistingStats && next == 0)
        {
            next = nextEditorField(next, direction);
        }
        return next;
    };
    const auto finishExisting = [&](bool save)
    {
        ExistingStatForm form{session.character->stats, session.character->familyName, session.character->hairLength,
                              session.character->hairColor, session.character->eyeColor};
        // Keep form drafts separate from the live native record until ljndun.
        applyNative(session);
        auto host = commandHost(session);
        session.state = LoginState::playing;
        session.output += "\x1b[2J\x1b[H";
        try
        {
            finishExistingStatEditor(*world_, session.character->native, form, save, *this, host);
        }
        catch (const NativeDependencyError &error)
        {
            session.output += "\r\n[Reconstruction gap] " + std::string(error.what()) + "\r\n";
        }
        session.editingExistingStats = false;
        applyNative(session);
        if (session.commandState.host.substateAt1C == 0x38)
        {
            session.state = LoginState::closing;
        }
    };
    if (command == "next" || command == "tab")
    {
        session.editorSelection = nextField(session.editorSelection, 1);
        showStatEditor(session);
        return;
    }
    if (command == "prev" || command == "previous")
    {
        session.editorSelection = nextField(session.editorSelection, -1);
        showStatEditor(session);
        return;
    }
    if (command.empty())
    {
        if (session.editorSelection == 13)
        {
            command = lowercase(std::string(kEditorExitChoices[session.editorExitChoice]));
        }
        else
        {
            session.editorSelection = nextField(session.editorSelection, commitDirection);
            showStatEditor(session);
            return;
        }
    }
    if (command == "edit" && session.editorSelection == 13)
    {
        session.editorSelection = session.editingExistingStats ? 1 : 0;
        showStatEditor(session);
        return;
    }
    if (command == "space" && session.editorSelection == 13)
    {
        session.editorExitChoice = (session.editorExitChoice + 1) % kEditorExitChoices.size();
        showStatEditor(session);
        return;
    }
    const bool cycleAppearance = command == "space";
    if (command == "space" && session.editorSelection >= 10 && session.editorSelection <= 12)
    {
        command = session.editorSelection == 10 ? "hairlen" : session.editorSelection == 11 ? "haircolor" : "eyecolor";
        argument = "next";
    }
    if (command == "space")
    {
        showStatEditor(session);
        return;
    }
    const bool explicitField = command == "given" || command == "family" || command == "hairlen" ||
                               command == "hairlength" || command == "haircolor" || command == "haircolour" ||
                               command == "eyecolor" || command == "eyecolour" || editorStatIndex(command) >= 0;
    if (command != "save" && command != "exit" && command != "cancel" && command != "quit" && command != "help" &&
        command != "reset" && command != "show" && command != "stats" && !explicitField)
    {
        if (session.editorSelection == 0)
        {
            command = "given";
            argument = line;
        }
        else if (session.editorSelection == 1)
        {
            command = "family";
            argument = line;
        }
        else if (session.editorSelection >= 4 && session.editorSelection <= 9)
        {
            command = std::string(kEditorStatCommands[static_cast<std::size_t>(session.editorSelection - 4)]);
            argument = line;
        }
        else if (session.editorSelection >= 10 && session.editorSelection <= 12)
        {
            command = session.editorSelection == 10   ? "hairlen"
                      : session.editorSelection == 11 ? "haircolor"
                                                      : "eyecolor";
            argument = line;
        }
    }
    if (command == "show" || command == "stats")
    {
        showStatEditor(session);
        return;
    }
    if (command == "help")
    {
        showStatEditor(session, "GIVEN/FAMILY name; STR/INT/WIL/AGI/HEA/CHA value; "
                                "HAIRLEN/HAIRCOLOR/EYECOLOR choice; Tab/arrow selects; "
                                "Space cycles; RESET, SAVE, EXIT.");
        return;
    }
    if (command == "save")
    {
        if (!validate(0, session.character->givenName, 0))
        {
            return;
        }
        // The recovered INI byte controls both the creation and training form.
        if (!validate(1, session.character->familyName, 1))
        {
            return;
        }
        if (session.editingExistingStats)
        {
            finishExisting(true);
            return;
        }
        // The native new-character save rejects given names recognized by
        // parse_command before its later player/monster name scan. Pad the
        // input because the recovered BORROW branch reads through byte 8.
        std::array<char, 16> commandName{};
        std::copy(session.character->givenName.begin(), session.character->givenName.end(), commandName.begin());
        std::int32_t parsedCommand = 0;
        if (wccmmud::parse_command(parsedCommand, commandName.data()) != 0)
        {
            session.editorSelection = 0;
            showStatEditor(session, "That given name is already in use.");
            return;
        }
        // Native player/known-monster collisions are deferred to 00402d12.
        uppercaseFirst(session.character->givenName);
        uppercaseFirst(session.character->familyName);
        session.character->name = session.character->givenName;
        if (!session.character->familyName.empty())
        {
            session.character->name += " " + session.character->familyName;
        }
        session.output += "\x1b[2J\x1b[H";
        finishCharacterCreation(session);
        return;
    }
    if (command == "cancel" || command == "exit" || command == "quit")
    {
        if (session.editingExistingStats)
        {
            finishExisting(false);
            return;
        }
        session.character.reset();
        if (session.nativeMenuFlow)
        {
            session.state = LoginState::mainMenu;
            session.commandState.host.substateAt1C = 0x38;
            auto host = commandHost(&session, true);
            std::string output;
            displaySharedMainMenu(*world_, session.nativeSlot, host, output);
            host.emit(session.nativeSlot, output);
            return;
        }
        session.account.clear();
        session.state = LoginState::account;
        session.output += "\x1b[2J\x1b[HCharacter creation cancelled.\r\n"
                          "Account name: ";
        return;
    }
    if (command == "reset")
    {
        session.character->stats = session.editingExistingStats ? session.editorMinimumStats : race->minimumStats;
        session.character->characterPointsRemaining =
            session.editingExistingStats
                ? static_cast<std::uint16_t>(session.editorPointBudget -
                                             characterPointsUsed(*race, session.character->stats))
                : race->startingCharacterPoints;
        showStatEditor(session);
        return;
    }

    if (command == "given" || command == "family")
    {
        if (command == "given" && session.editingExistingStats)
        {
            showStatEditor(session, "Given Name is read-only when training stats.");
            return;
        }
        if (!validate(command == "given" ? 0 : 1, argument))
        {
            return;
        }
        if (command == "given")
        {
            session.character->givenName = argument;
            uppercaseFirst(session.character->givenName);
            session.editorSelection = nextField(0, commitDirection);
        }
        else
        {
            session.character->familyName = argument;
            uppercaseFirst(session.character->familyName);
            session.editorSelection = nextField(1, commitDirection);
        }
        session.character->name = session.character->givenName;
        if (!session.character->familyName.empty())
        {
            session.character->name += " " + session.character->familyName;
        }
        showStatEditor(session);
        return;
    }

    const auto setAppearance = [&](std::uint8_t &selected, const auto &choices, int field)
    {
        const auto wanted = lowercase(argument);
        if (wanted.empty() || wanted == "next" || wanted == "space")
        {
            selected = static_cast<std::uint8_t>((selected + 1) % choices.size());
        }
        else
        {
            const auto found =
                std::find_if(choices.begin(), choices.end(),
                             [&](std::string_view choice) { return lowercase(std::string(choice)) == wanted; });
            if (found == choices.end())
            {
                showStatEditor(session, "Choose a listed appearance value or NEXT.");
                return;
            }
            selected = static_cast<std::uint8_t>(found - choices.begin());
        }
        session.editorSelection = cycleAppearance ? field : nextField(field, commitDirection);
        showStatEditor(session);
    };
    if (command == "hairlen" || command == "hairlength")
    {
        setAppearance(session.character->hairLength, kHairLengthChoices, 10);
        return;
    }
    if (command == "haircolor" || command == "haircolour")
    {
        setAppearance(session.character->hairColor, kHairColorChoices, 11);
        return;
    }
    if (command == "eyecolor" || command == "eyecolour")
    {
        setAppearance(session.character->eyeColor, kEyeColorChoices, 12);
        return;
    }

    const auto editor = editorStatIndex(command);
    if (editor < 0)
    {
        showStatEditor(session, "Unknown field. Enter HELP for commands.");
        return;
    }
    std::int32_t proposed = 0;
    const auto parsed = std::from_chars(argument.data(), argument.data() + argument.size(), proposed);
    if (argument.empty() || parsed.ec != std::errc{} || parsed.ptr != argument.data() + argument.size())
    {
        showStatEditor(session, "Enter a whole number, for example STR 50.");
        return;
    }
    const auto index = kEditorStatIndices[static_cast<std::size_t>(editor)];
    if (!validate(6 + editor * 3, argument))
    {
        return;
    }
    auto candidate = session.character->stats;
    candidate[index] = static_cast<std::int16_t>(proposed);
    const auto used = characterPointsUsed(*race, candidate);
    session.character->stats = candidate;
    session.character->characterPointsRemaining = static_cast<std::uint16_t>(budget - used);
    session.editorSelection = nextField(editor + 4, commitDirection);
    showStatEditor(session, std::string(kEditorStatLabels[editor]) + " is now " + std::to_string(proposed) + ". " +
                                std::to_string(session.character->characterPointsRemaining) + " CP remaining.");
}

void GameRuntime::finishCharacterCreation(Session &session)
{
    const auto resources = initialResources(data_, makeStatusView(*session.character));
    if (!resources)
    {
        showStatEditor(session, "Race or class records are unavailable.");
        return;
    }
    session.character->maximumHitPoints = resources->maximumHitPoints;
    session.character->hitPoints = resources->hitPoints;
    session.character->maximumMana = resources->maximumMana;
    session.character->currentMana = resources->currentMana;
    session.character->map = 1;
    session.character->room = 2140;
    // Do not let the pending draft reject itself in the persistent table.
    syncNative(session);
    beginNameValidation(session);
    // ljndun 00404871 refreshes after scheduling validation, before returning
    // to WG. The draft is still inactive and must not enter the sorted list.
    std::string pending;
    rebuildSharedUserIndex(session, pending);
}

void GameRuntime::showRaceMenu(Session &session)
{
    session.output += "\r\nChoose a race:\r\n";
    for (const auto *race : data_.races())
    {
        session.output += "  " + std::to_string(race->number) + ") " + race->name + "\r\n";
    }
    session.output += "Race: ";
}

void GameRuntime::showClassMenu(Session &session)
{
    session.output += "\r\nChoose a class:\r\n";
    for (const auto *characterClass : data_.classes())
    {
        session.output += "  " + std::to_string(characterClass->number) + ") " + characterClass->name + "\r\n";
    }
    session.output += "Class: ";
}

void GameRuntime::syncNative(Session &session)
{
    if (session.commandState.finalReroll)
    {
        return; // Keep native clear_player bytes intact until retirement.
    }
    world_->broadcast = [this, sourceId = session.id](std::uint32_t map, std::uint32_t room, std::string_view message,
                                                      bool includeSource)
    {
        for (auto &[id, other] : sessions_)
        {
            if ((includeSource || id != sourceId) && other.character && other.state == LoginState::playing &&
                other.character->map == static_cast<int>(map) && other.character->room == static_cast<int>(room))
            {
                other.output += terminalText(message);
            }
        }
    };
    auto &c = *session.character;
    const bool newCharacter = !c.nativeReady;
    c.native = buildRuntimePlayer(data_, makeStatusView(c));
    if (newCharacter)
    {
        // create_player loads the evil and permanent generic rows before the
        // editor. Restore their native fields to the fully initialized local
        // record, then apply the name and appearance selected in this editor.
        c.native.legalScore = get_saved_evil_points(c.native.bbsName, *playerStore_);
        if (c.rerollProfileLoaded)
        {
            LocalPermanentInfoRuntime permanent(session.commandState);
            (void)update_user_with_permanent_info(&c.native, *playerStore_, permanent);
            copyPlayerName(c.native.characterName.first, c.givenName);
            copyPlayerName(c.native.characterName.last, c.familyName);
            c.native.hairLengthAt6DC = c.hairLength;
            c.native.hairColorAt6DD = c.hairColor;
            c.native.eyeColorAt6DF = c.eyeColor;
            c.native.flagsAt7D4 |= 0x2080u;
        }
        refreshNativeClassTitle(data_, c.native);
    }
    c.native.mapNumber = c.map;
    c.native.roomNumber = c.room;
    c.native.statlineModeAt5F5 = c.statlineMode;
    c.native.roomDescriptionModeAt5F0 = c.roomDescriptionMode;
    c.nativeReady = true;
}

void GameRuntime::applyNative(Session &session)
{
    if (session.commandState.finalReroll)
    {
        return; // Retire the host profile at the outer callback boundary.
    }
    auto &c = *session.character;
    auto &p = c.native;
    c.hitPoints = p.healthAtB0;
    c.maximumHitPoints = p.maximumHitPoints;
    c.currentMana = p.currentMana;
    c.maximumMana = p.maximumMana;
    c.level = p.level;
    c.account = p.bbsName;
    c.givenName = p.characterName.first;
    c.familyName = p.characterName.last;
    c.name = c.givenName + (c.familyName.empty() ? "" : " " + c.familyName);
    c.race = p.raceId;
    c.characterClass = p.classId;
    c.characterPointsRemaining = p.characterPointsAt6E2;
    c.hairLength = p.hairLengthAt6DC;
    c.hairColor = p.hairColorAt6DD;
    c.eyeColor = p.eyeColorAt6DF;
    if (!session.commandState.customStatline.empty() || session.state == LoginState::playing)
    {
        c.customStatline = session.commandState.customStatline;
    }
    c.statlineMode = p.statlineModeAt5F5;
    c.roomDescriptionMode = p.roomDescriptionModeAt5F0;
    c.stats = {static_cast<std::int16_t>(p.intellect), static_cast<std::int16_t>(p.willpower),
               static_cast<std::int16_t>(p.strength),  static_cast<std::int16_t>(p.health),
               static_cast<std::int16_t>(p.agility),   static_cast<std::int16_t>(p.charm)};
    session.resting = (p.flagsAt6F4 & 0x0400u) != 0;
    c.map = p.mapNumber;
    c.room = p.roomNumber;
    c.copper = static_cast<std::int32_t>(convert_currency({p.runic, p.platinum, p.gold, p.silver, p.copper}));
    c.weapon = p.weaponHand;
    c.inventory.clear();
    c.wornItems.clear();
    for (auto item : p.inventoryItems)
    {
        if (item)
        {
            c.inventory.push_back(item);
        }
    }
    for (auto item : p.wornItems)
    {
        if (item)
        {
            c.wornItems.push_back(item);
        }
    }
    c.experience = static_cast<std::uint64_t>(p.experienceBillions) * 1000000000ull + p.experienceRemainder;
}

void GameRuntime::setMailService(const WccmmudMailService *service)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (!service)
    {
        mailService_ = {};
        mailServerNumber_.clear();
        mailCopyRecipient_.reset();
        return;
    }
    if (service->structure_size < sizeof(WccmmudMailService) || !service->send || !service->server_number ||
        !*service->server_number || std::strlen(service->server_number) > 80 ||
        (service->copy_recipient && std::strlen(service->copy_recipient) > 255))
    {
        throw std::invalid_argument("Invalid simple-mail service or oversized host identity/copy recipient");
    }
    // Keep failed registration from partly changing the active configuration.
    std::string number(service->server_number);
    std::optional<std::string> copy;
    if (service->copy_recipient)
    {
        copy = service->copy_recipient;
    }
    mailService_ = *service;
    mailServerNumber_ = std::move(number);
    mailCopyRecipient_ = std::move(copy);
    mailService_.server_number = nullptr;
    mailService_.copy_recipient = nullptr;
}

void GameRuntime::beginGamePolling(Session &session)
{
    // 00479640 is assigned on accepted entry from the other active users;
    // departures do not continuously recalculate it. Full WG entry remains open.
    world_->polling.savePeriodBase = 0;
    for (const auto &[id, other] : sessions_)
    {
        if (&other != &session && other.state == LoginState::playing && other.character)
        {
            ++world_->polling.savePeriodBase;
        }
    }
    session.commandState.host.pollingCallbackAt48 = 1;
}

void GameRuntime::announceRealmEntry(Session &session, std::string_view name, std::string &pendingOutput)
{
    pendingOutput += std::string(name) + " just entered the Realm.\r";
    auto host = commandHost(&session, true);
    // Both native entry callers use tell_game(user, 1, 1, 0xff): recipient
    // entrance preference, sender exclusion and each recipient's own prompt.
    (void)broadcastQuarter4Game(*world_, pendingOutput, session.nativeSlot, 1, 1, 0xff, host);
    pendingOutput.clear();
}

void GameRuntime::rebuildSharedUserIndex(Session &session, std::string &pendingOutput)
{
    // The existing background adapter supplies the same terminal/player view;
    // constructing it only binds services, without running scheduled updates.
    auto host = commandHost(&session, true);
    auto services = backgroundServices();
    auto runtime = makeWorldBackgroundRuntime(*world_, *this, host, nativeBackgroundHost_, services, pendingOutput);
    runtime->rebuildUserIndex();
}

void GameRuntime::beginNameValidation(Session &session)
{
    auto &player = session.character->native;
    player.validationScanPositionAt7CC = 0;
    player.flagsAt7C8 |= 1u;
    player.flagsAt700 &= ~0x2000u;
    // Standalone development policy supplies the character-save entitlement.
    // Native ljndun 00404376 sets/clears this bit from haskey(00482dac).
    if (world_->settings.bypassPlayCredits)
    {
        player.flagsAt700 |= 0x8000u;
    }
    else
    {
        player.flagsAt700 &= ~0x8000u;
    }
    session.playerAccountsForValidation.clear();
    session.state = LoginState::validatingName;
    session.commandState.host.substateAt1C = 0x14;
    session.commandState.host.pollingCallbackAt48 = 2;
    session.output += terminalText("\x1b[[\x1b[1;36m| \b \b \b \b]Please wait - Validating your name.\r ");
}

void GameRuntime::saveValidatedPlayer(Session &session, std::string &pendingOutput)
{
    auto host = commandHost(&session, true);
    // Keep the pending shared profile; successful insertion registers it below.
    host.mirrorStoredPlayer = {};
    CommandInput input(""); // A polling callback has no password/game command.
    MailInputScope mailInput(host, input);
    class Records final : public PlayerRecords
    {
        public:
            explicit Records(Session &session) : session_(session)
            {
            }
            PlayerRecord *get_player(int user) override
            {
                return user == session_.nativeSlot ? &session_.character->native : nullptr;
            }

        private:
            Session &session_;
    } records(session);
    class Output final : public BufferedGameOutput
    {
        public:
            Output(PlayerCommandHost &host, std::string &text) : host_(host), text_(text)
            {
            }
            int currentUser() const override
            {
                return host_.currentUser;
            }
            void append(std::string_view value) override
            {
                text_.append(value);
            }
            void tell_user(int user) override
            {
                host_.emit(user, text_);
                text_.clear();
            }
            void clrprf() override
            {
                text_.clear();
            }

        private:
            PlayerCommandHost &host_;
            std::string &text_;
    } output(host, pendingOutput);
    StoredPlayerTable database(*world_, host,
                               [&](std::string_view message, int user)
                               {
                                   const std::string terminated(message);
                                   reportNativeInternalError(*world_, user, terminated.c_str(), host, pendingOutput);
                               });
    save_player(session.nativeSlot, records, database, output);
    applyNative(session); // Native save can remove ability IDs before returning.
    if (playerStore_->find(session.account))
    {
        characters_[session.account] = session.character;
    }
    rebuildRankings();
    // Durability is host policy; never insert a rejected/unsaved draft here.
    playerStore_->checkpoint(world_->snapshot());
}

void GameRuntime::pollNameValidation(Session &session)
{
    // 00402d12 is a WG dopoll callback. The local update loop invokes it once
    // per opportunity; the row cursor and table selection live in the player.
    nativeCurrentUser_ = session.nativeSlot;
    class Adapter final : public NameValidationRuntime
    {
        public:
            Adapter(GameRuntime &game, Session &session) : game_(game), session_(session)
            {
            }
            int currentUser() const override
            {
                return session_.nativeSlot;
            }
            void append(std::string_view text) override
            {
                buffer_.append(text);
            }
            void tell_user(int) override
            {
                session_.output += terminalText(buffer_);
                buffer_.clear();
            }
            void clrprf() override
            {
                buffer_.clear();
            }
            PlayerRecord *playerForUser(int user) override
            {
                return user == currentUser() ? &session_.character->native : nullptr;
            }
            void updateDiagnosticDisplay(int phase) override
            {
                updateNativeDiagnosticPhase(*game_.world_, phase, currentUser());
            }
            void waitCycle() override
            {
                WaitCycleState phase{game_.nameValidationWaitPhase_};
                prf_wait_cycle(phase, *this);
                game_.nameValidationWaitPhase_ = phase.phase;
            }
            void selectNameTable(NameValidationTable table) override
            {
                table_ = table;
                game_.world_->dfaSetBlk(table == NameValidationTable::player ? RecordTable::player
                                                                             : RecordTable::knownMonster);
                if (table == NameValidationTable::player)
                {
                    // Keep opaque handles stable when later players are admitted.
                    // Names themselves are read live, never frozen at scan start.
                    for (const auto &stored : game_.playerStore_->players())
                    {
                        const std::string account(stored.player.bbsName);
                        auto &accounts = session_.playerAccountsForValidation;
                        if (std::find(accounts.begin(), accounts.end(), account) == accounts.end())
                        {
                            accounts.push_back(account);
                        }
                    }
                }
            }
            void restoreNameTable() override
            {
                game_.world_->dfaRstBlk();
            }
            bool firstNameRecord() override
            {
                if (table_ == NameValidationTable::knownMonster)
                {
                    return game_.world_->dfaStepLock(&known_, sizeof known_, 0x21, 0);
                }
                index_ = 0;
                return nextLivePlayer();
            }
            bool nameRecordAt(std::uint32_t position, NameValidationTable table) override
            {
                table_ = table;
                if (position == 0)
                {
                    return false;
                }
                if (table == NameValidationTable::knownMonster)
                {
                    return game_.world_->dfaAcqAbsLock(&known_, sizeof known_, position - 1, 0, 1);
                }
                index_ = position - 1;
                if (index_ >= session_.playerAccountsForValidation.size())
                {
                    return false;
                }
                const auto *player = game_.playerStore_->find(session_.playerAccountsForValidation[index_]);
                if (!player)
                {
                    return false; // Native failed reacquisition ends this table.
                }
                scannedName_ = player->name;
                return true;
            }
            bool nextNameRecord() override
            {
                if (table_ == NameValidationTable::knownMonster)
                {
                    return game_.world_->dfaStepLock(&known_, sizeof known_, 0x18, 0);
                }
                ++index_;
                return nextLivePlayer();
            }
            std::uint32_t currentNamePosition() override
            {
                // Native cursor zero means unpositioned; local content handles
                // are zero-based, so encode them as nonzero opaque positions.
                return table_ == NameValidationTable::knownMonster ? game_.world_->dfaAbs() + 1
                                                                   : static_cast<std::uint32_t>(index_ + 1);
            }
            std::string_view currentScannedName(NameValidationTable table) override
            {
                return table == NameValidationTable::knownMonster ? std::string_view(known_.name)
                                                                  : std::string_view(scannedName_);
            }
            bool sameName(std::string_view left, std::string_view right) override
            {
                const std::string a(left), b(right);
                return game_.world_->sameas(a.c_str(), b.c_str()) != 0;
            }
            std::uint16_t today() override
            {
                const std::time_t now = std::time(nullptr);
                const auto *date = std::localtime(&now);
                if (!date)
                {
                    throw NativeDependencyError("Name validation date conversion failed");
                }
                return packHostDate(*date);
            }
            void setHostModuleToGame(int) override
            {
            }
            void setHostSubstate(int, std::uint32_t value) override
            {
                session_.commandState.host.substateAt1C = static_cast<int>(value);
            }
            void stopPolling(int) override
            {
                session_.commandState.host.pollingCallbackAt48 = 0;
            }
            void beginGameUserPolling(int) override
            {
                session_.nativeMenuFlow = false;
                session_.state = LoginState::playing;
                game_.beginGamePolling(session_);
            }
            int terminalCount() const override
            {
                int count = static_cast<int>(std::max<std::size_t>(1, game_.nativeCombat_.users.size()));
                for (const auto &[id, peer] : game_.sessions_)
                {
                    count = std::max(count, peer.nativeSlot + 1);
                }
                return count;
            }
            bool isActiveGameUser(int terminal) override
            {
                for (const auto &[id, peer] : game_.sessions_)
                {
                    if (peer.nativeSlot == terminal && peer.state == LoginState::playing && peer.character &&
                        (peer.character->native.flagsAt700 & 0x2000u))
                    {
                        return true;
                    }
                }
                return false;
            }
            int maximumConcurrentGameUsers() const override
            {
                // The standalone host has no licensed terminal limit.
                return std::numeric_limits<int>::max();
            }
            bool hostUserIsHidden(int) const override
            {
                return (session_.commandState.host.flagsAt00 & 0x4000u) != 0;
            }
            void announceEnteredRealm(int, std::string_view name) override
            {
                game_.announceRealmEntry(session_, name, buffer_);
            }
            void savePlayer(int) override
            {
                game_.saveValidatedPlayer(session_, buffer_);
            }
            void enterFullscreenHostMode(int) override
            {
                if (session_.character->native.flagsAt7D4 & 0x10u)
                {
                    throw NativeDependencyError("Name validation requires the WG fullscreen terminal service");
                }
            }
            void showStatus(int) override
            {
                NativeStatusView backing(session_.character->native);
                append(renderStatusRaw(game_.data_, backing.view(), &session_.character->native));
            }
            void appendPrompt(int) override
            {
                append(game_.world_->prompt(session_.character->native));
            }
            void rebuildActiveUserList() override
            {
                // 00402d12 calls 0046b9f7 after installing the game-user poller.
                game_.rebuildSharedUserIndex(session_, buffer_);
            }
            void internalError(std::string_view message) override
            {
                game_.world_->internal_error(message, -1);
            }

        private:
            bool nextLivePlayer()
            {
                const auto &accounts = session_.playerAccountsForValidation;
                while (index_ < accounts.size())
                {
                    if (const auto *player = game_.playerStore_->find(accounts[index_]))
                    {
                        scannedName_ = player->name;
                        return true;
                    }
                    ++index_; // A physical Step skips deleted records.
                }
                return false;
            }
            GameRuntime &game_;
            Session &session_;
            NameValidationTable table_ = NameValidationTable::player;
            std::size_t index_ = 0;
            KnownMonsterRecord known_{};
            std::string scannedName_;
            std::string buffer_;
    } adapter(*this, session);
    ljngame_validate_name_polling(nameValidation_, adapter);
    if (session.commandState.host.substateAt1C == 0x15)
    {
        session.state = LoginState::rename;
    }
    else if (session.commandState.host.substateAt1C == 0x38)
    {
        session.state = LoginState::closing;
    }
}

void GameRuntime::applyBackgroundPlayers()
{
    for (auto &[id, session] : sessions_)
    {
        if (session.character && session.character->nativeReady &&
            (session.state == LoginState::playing || session.state == LoginState::closing))
        {
            applyNative(session);
        }
    }
}

BackgroundHostServices GameRuntime::backgroundServices()
{
    BackgroundHostServices services;
    services.phase = [this](int phase) { updateNativeDiagnosticPhase(*world_, phase, nativeCurrentUser_); };
    services.hostKick = [this](std::int32_t delay, KickCallback callback)
    { moduleClock_->scheduleHostKick(delay, callback); };
    // This host keeps the game message cache selected for the whole callback.
    // WG's setmbk/rstmbk bracket has no separate transport bank to switch.
    services.messageBank = [](bool) {};
    services.byeNow = [this](int user, std::uint32_t reason, std::string &pending)
    {
        if (reason != 0x50)
        {
            throw NativeDependencyError("Unbound WG hangup reason");
        }
        for (auto &[id, session] : sessions_)
        {
            if (session.nativeSlot != user)
            {
                continue;
            }
            session.output += terminalText(pending);
            pending.clear();
            session.state = LoginState::closing;
            session.commandState.host.substateAt1C = 0x38;
            return;
        }
        throw NativeDependencyError("Inactivity hangup has no terminal");
    };
    services.characterResult = [this](int user, int result)
    {
        // Apply every native peer before later host callbacks synchronize
        // compatibility fields back into the shared records.
        applyBackgroundPlayers();
        if (!result)
        {
            return;
        }
        for (auto &[id, session] : sessions_)
        {
            if (session.nativeSlot != user || !session.character)
            {
                continue;
            }
            session.resting = false;
            // Native death owns its output; neither timer caller renders a room.
            // Final profiles retire after the complete outer timer callback.
            return;
        }
    };
    return services;
}

PlayerCommandHost GameRuntime::commandHost(Session *sender, bool preserveSenderNative)
{
    // WG nterms stays fixed for the module lifetime. The standalone host
    // retains its learned allocation, including vacant terminal slots.
    std::size_t slotCount = std::max<std::size_t>(1, nativeCombat_.users.size());
    for (const auto &[id, session] : sessions_)
    {
        slotCount = std::max(slotCount, static_cast<std::size_t>(session.nativeSlot + 1));
    }
    std::vector<Session *> peers(slotCount, nullptr);
    if (nativeCombat_.users.size() < slotCount)
    {
        nativeCombat_.users.resize(slotCount);
    }
    if (vacantPlayerSlots_.size() < slotCount)
    {
        vacantPlayerSlots_.resize(slotCount);
    }
    for (std::size_t slot = 0; slot < slotCount; ++slot)
    {
        if (!vacantPlayerSlots_[slot])
        {
            vacantPlayerSlots_[slot] = std::make_unique<PlayerRecord>();
        }
    }
    for (auto &[id, other] : sessions_)
    {
        if (&other == sender || other.nativeMenuFlow || (other.state == LoginState::playing && other.character))
        {
            if (other.character && !other.nativeMenuFlow && (&other != sender || !preserveSenderNative))
            {
                syncNative(other);
            }
            peers.at(other.nativeSlot) = &other;
        }
    }
    // The world's single-player adapter still uses index zero internally;
    // its broadcast context belongs to this caller's stable terminal slot.
    if (sender && sender->character && !sender->nativeMenuFlow && !preserveSenderNative)
    {
        syncNative(*sender);
    }
    PlayerCommandHost host;
    if (sender)
    {
        nativeCurrentUser_ = sender->nativeSlot;
    }
    host.currentUser.bind(nativeCurrentUser_);
    host.autocombat = &nativeCombat_;
    host.store = playerStore_.get();
    host.rankings = &rankings_;
    host.activeUsers = &nativeBackgroundHost_.users;

    host.mirrorStoredPlayer = [this](const PlayerRecord &player)
    {
        auto &profile = characters_[lowercase(player.bbsName)];
        if (!profile)
        {
            profile = std::make_shared<CharacterProfile>();
        }
        profile->native = player;
        profile->nativeReady = true;
        Session view;
        view.character = profile;
        applyNative(view);
    };
    host.gangInvitations = &gangInvitations_;
    host.maximumConcurrentGameUsers = std::numeric_limits<int>::max();
    host.persistentCharacterKey = true; // Explicit standalone persistence policy.
    host.blankLastNameAllowed = world_->ini.blankLastNameAllowed != 0;
    host.nameValidation = &nameValidation_;
    host.today = []
    {
        // Supplied WG DNTAPI.C today and DNTAPI.H dddate use local DOS date.
        const std::time_t now = std::time(nullptr);
        const auto *date = std::localtime(&now);
        if (!date)
        {
            throw NativeDependencyError("Host packed-date conversion failed");
        }
        return packHostDate(*date);
    };
    host.now = []
    {
        const std::time_t instant = std::time(nullptr);
        const auto *time = std::localtime(&instant);
        if (!time)
        {
            throw NativeDependencyError("Host packed-time conversion failed");
        }
        return packHostTime(*time);
    };
    host.mailServerNumber = mailServerNumber_;
    host.mailCopyRecipient = mailCopyRecipient_;
    host.mailCopySuppressed = mailService_.copy_suppressed != 0;
    if (mailService_.send)
    {
        host.sendSimpleMail = [this](SimpleMailMessage &message, const char *body, const char *attachment)
        {
            return mailService_.send(mailService_.context, reinterpret_cast<std::uint8_t *>(&message), sizeof(message),
                                     body, attachment);
        };
    }
    for (std::size_t slot = 0; slot < peers.size(); ++slot)
    {
        auto *peer = peers[slot];
        host.peers.push_back(
            peer ? PlayerCommandPeer{peer->character ? &peer->character->native : &peer->menuPlayer, &peer->fighting,
                                     &peer->commandState, &peer->attack, peer->account, vacantPlayerSlots_[slot].get()}
                 : PlayerCommandPeer{nullptr, nullptr, nullptr, nullptr, {}, vacantPlayerSlots_[slot].get()});
    }
    host.emitBbs = [peers](int user, std::string_view raw)
    {
        if (user >= 0 && static_cast<std::size_t>(user) < peers.size() && peers[user])
        {
            peers[user]->output += wrapTerminalWords(terminalText(raw), peers[user]->commandState.terminalTextSwitch);
        }
    };
    host.emitExact = [peers](int user, std::string_view bytes)
    {
        if (user >= 0 && static_cast<std::size_t>(user) < peers.size() && peers[user])
        {
            peers[user]->output.append(bytes);
        }
    };
    host.rememberHelpReturnText = [peers](int user, std::string_view raw)
    {
        if (user >= 0 && static_cast<std::size_t>(user) < peers.size() && peers[user])
        {
            peers[user]->helpPageAbortText = wrapTerminalWords(terminalText(raw.substr(0, raw.find('\0'))),
                                                               peers[user]->commandState.terminalTextSwitch);
        }
    };
    bindNativeTerminalDelivery(host);
    host.logText = [this](std::string_view line) { writeOperatorLog(line); };
    host.hasKey = [peers](int user, std::string_view key)
    {
        return user >= 0 && static_cast<std::size_t>(user) < peers.size() && peers[user] &&
               peers[user]->testKeys.count(std::string(key)) != 0;
    };
    host.hostNotice = [this](std::string_view title, std::string_view detail) { world_->shocst(title, detail); };
    host.schedulePreload = [this](std::int32_t delay)
    {
        if (!moduleClock_)
        {
            throw NativeDependencyError("SYSOP INITIALIZE requires the module clock");
        }
        moduleClock_->scheduleModuleTask(delay, ModuleScheduledTask::preloadAndGenerateBuffers);
    };
    host.pollUpdatePeriod = [this](std::int32_t period)
    {
        if (!updateSession_)
        {
            return;
        }
        const bool wasActive = updateSession_->active();
        updateSession_->pollBySuppliedPeriod(period, world_->polling.savePeriodBase);
        if (wasActive && !updateSession_->active())
        {
            updateCompletedPendingCheckpoint_ = true;
        }
    };
    const auto control = [this, peers](int user, std::uint32_t operation, int value)
    {
        if (!terminalControl_ || !terminalControl_(terminalControlContext_, peers.at(user)->id, operation, value))
        {
            throw NativeDependencyError("Attack interruption requires the host terminal control service");
        }
    };
    host.clearTerminalOutput = [peers, control](int user)
    {
        control(user, WCCMMUD_TERMINAL_CLEAR_OUTPUT, 0);
        peers.at(user)->output.clear();
    };
    host.injectTerminalStatus = [control](int user, int status)
    { control(user, WCCMMUD_TERMINAL_INJECT_STATUS, status); };
    host.clearTerminalInput = [control](int user) { control(user, WCCMMUD_TERMINAL_CLEAR_INPUT, 0); };
    host.setTrigger = [peers](int user, int trigger)
    {
        if (user >= 0 && static_cast<std::size_t>(user) < peers.size() && peers[user])
        {
            peers[user]->inputTrigger = trigger;
        }
    };
    host.prompt = [this, peers](int user)
    {
        auto &session = *peers.at(user);
        auto &player = session.character ? session.character->native : session.menuPlayer;
        const auto *profession = world_->content.get_class_data(player.classId);
        if (!profession)
        {
            throw std::runtime_error("Missing prompt class record");
        }
        const auto &access = session.commandState.access;
        RuntimePromptAdapter output(*world_, player, *profession, &data_, session.commandState.customStatline,
                                    access.sysopAt01 != 0 && access.diagnosticAt00 != 0);
        wccmmud::prf_prompt(0, output);
        return output.raw();
    };
    host.save = [this, peers](int user)
    {
        auto &session = *peers.at(user);
        applyNative(session);
        if (!characters_.count(lowercase(session.character->account)))
        {
            std::string pending;
            saveValidatedPlayer(session, pending);
            session.output += terminalText(pending);
        }
        else
        {
            playerStore_->save(session.character->native, session.commandState.customStatline);
        }
    };
    host.close = [peers](int user)
    {
        peers.at(user)->state = LoginState::closing;
        peers.at(user)->commandState.host.substateAt1C = 0x38;
    };
    host.execute = [this, peers](int user, const std::string &text)
    {
        auto &session = *peers.at(user);
        applyNative(session);
        handleCommand(session, text, true);
    };
    host.submitInput = [this, peers](int user, const std::string &text)
    {
        auto &session = *peers.at(user);
        applyNative(session);
        handleCommand(session, text, false);
    };
    host.pollCharacterInput = [this, peers](int user)
    {
        if (user < 0 || static_cast<std::size_t>(user) >= peers.size() || !peers[user])
        {
            throw NativeDependencyError("Character input requires an active host terminal");
        }
        processCharacterBytes(*peers[user]);
    };
    host.rebuildRankings = [this] { rebuildRankings(); };
    if (sender)
    {
        host.socialCommand = [this, source = sender](int command, const std::string &input)
        {
            applyNative(*source);
            return handleSocial(*source, command, input);
        };
    }
    host.editCharacterStats = [this, peers](int user, bool creating)
    {
        auto &session = *peers.at(user);
        if (session.character && data_.race(session.character->native.raceId) &&
            data_.characterClass(session.character->native.classId))
        {
            saveInitialCharacterPointsScratch(user, session.character->native.characterPointsAt6E2);
        }
        clamp_character_appearance(session.character->native);
        applyNative(session);
        session.editingExistingStats = !creating;
        session.editorMinimumStats = session.character->stats;
        session.editorPointBudget = session.character->native.characterPointsAt6FA;
        // Existing native FSD locks Given Name and highlights Family Name.
        session.editorSelection = creating ? 0 : 1;
        session.editorExitChoice = 0;
        session.state = LoginState::statEditor;
        showStatEditor(session);
    };
    host.prepareMenuPlayer = [peers](int user)
    {
        auto &session = *peers.at(user);
        if (!session.character)
        {
            session.character = std::make_shared<CharacterProfile>();
        }
        session.character->account = session.account;
        session.character->nativeReady = true;
        return &session.character->native;
    };
    return host;
}

void GameRuntime::saveInitialCharacterPointsScratch(int user, std::uint16_t points)
{
    // Stock edit_character_stats 00404994 sign-extends player +0x6E2 into
    // dword_493DE0[usrnum] after the form buffer gates and before clamping.
    if (user < 0 || static_cast<std::size_t>(user) >= rankings_.terminalScratchAt493DE0.size())
    {
        throw NativeDependencyError("Stat editor terminal scratch is outside represented slots");
    }
    const auto signedPoints = static_cast<std::int16_t>(points);
    rankings_.terminalScratchAt493DE0[static_cast<std::size_t>(user)] =
        static_cast<std::uint32_t>(static_cast<std::int32_t>(signedPoints));
}

void GameRuntime::rebuildRankings()
{
    class Generation final : public TopTenGenerationRuntime
    {
        public:
            explicit Generation(PlayerStore &store) : store(store)
            {
            }
            PlayerStore &store;
            std::vector<PlayerRecord *> players;
            std::size_t position = 0;
            std::FILE *log = nullptr;
            ~Generation() override
            {
                if (log)
                {
                    std::fclose(log);
                }
            }
            std::int32_t playerRecordCount() override
            {
                return static_cast<std::int32_t>(players.size());
            }
            bool beginPlayerNameOrder() override
            {
                position = 0;
                std::sort(players.begin(), players.end(),
                          [](auto *a, auto *b) { return std::string(a->bbsName) < std::string(b->bbsName); });
                return !players.empty();
            }
            void loadCurrentPlayer(PlayerRecord &target) override
            {
                target = *players.at(position);
            }
            void advancePlayerPosition() override
            {
                ++position;
            }
            void openTopTenLogForRewrite() override
            {
                log = std::fopen("log.log", "w+");
            }
            void flushTopTenLog() override
            {
                std::fflush(log);
            }
            void logRestructuredPlayer(const PlayerRecord &) override
            {
            }
            void logRestructuredPlayerName(const PlayerRecord &player) override
            {
                std::fprintf(log, "Restructured experience for %s\n", player.name);
            }
            void logRestructuredPlayerExperience(const PlayerRecord &player) override
            {
                std::fprintf(log, "userid = %s  exp = %lu  new_Exp = %lu%lu\n", player.bbsName,
                             static_cast<unsigned long>(player.legacyExperience),
                             static_cast<unsigned long>(player.experienceBillions),
                             static_cast<unsigned long>(player.experienceRemainder));
            }
            void updateCurrentPlayer(const PlayerRecord &player) override
            {
                *players.at(position) = player;
                // Native dfaUpdateDup writes each migrated row before the next scan.
                // Keep the last checkpointed world image while committing this row.
                if (store.replaceNative(player))
                {
                    store.checkpoint(store.worldState());
                }
            }
    } generation(*playerStore_);
    for (auto &[account, character] : characters_)
    {
        if (character->nativeReady)
        {
            generation.players.push_back(&character->native);
        }
    }
    generate_top_list(rankings_, generation);
    // Legacy XP restructuring can write records during ranking generation.
    // Keep the compatibility view current before its next merge or save.
    for (auto &[account, character] : characters_)
    {
        if (character->nativeReady)
        {
            Session view;
            view.character = character;
            view.commandState.customStatline = character->customStatline;
            applyNative(view);
        }
    }
}

void GameRuntime::saveRuntimeState(bool flushBuffers)
{
    for (auto &[id, session] : sessions_)
    {
        if (session.state == LoginState::playing && session.character &&
            characters_.count(lowercase(session.character->account)))
        {
            syncNative(session);
            session.character->customStatline = session.commandState.customStatline;
        }
    }
    for (const auto &[account, character] : characters_)
    {
        if (character->nativeReady && character->native.bbsName[0] != '\0')
        {
            playerStore_->save(character->native, character->customStatline);
        }
    }
    playerStore_->checkpoint(world_->snapshot(flushBuffers));
}

void GameRuntime::finishFinalReroll(Session &source)
{
    const auto account = source.account;
    const auto character = source.character;
    // Native commit_suicide has already saved the generic profile, deleted
    // the player-table row, and cleared its live record. Drop every local
    // session that still shares that record before the next checkpoint.
    for (auto &[id, session] : sessions_)
    {
        if (session.character != character)
        {
            continue;
        }
        session.character.reset();
        session.fighting = false;
        session.resting = false;
        session.commandState.finalReroll = false;
        session.commandState.host.substateAt1C = 0x38;
        session.commandState.echo = true;
        session.commandState.secretInputMask = '\0';
        session.commandState.secretInputMaximumLength = 0;
        if (&session == &source)
        {
            session.state = LoginState::mainMenu;
            session.nativeMenuFlow = true;
        }
        else
        {
            session.output += "\r\nThat character has rerolled.\r\n";
            session.state = LoginState::closing;
        }
    }
    characters_.erase(account);
    playerStore_->erase(account);
    rebuildRankings();
    saveRuntimeState();
}

void GameRuntime::finishPendingFinalRerolls()
{
    // Native work has returned: held peer pointers are no longer in use.
    // Do not retire another user's profile from inside a nested spell callback.
    for (auto &[id, session] : sessions_)
    {
        if (session.character && session.commandState.finalReroll)
        {
            finishFinalReroll(session);
        }
    }
}

void GameRuntime::handleCommand(Session &session, const std::string &line, bool pending)
{
    syncNative(session);
    if (session.commandState.host.substateAt1C != 0x82)
    {
        auto host = commandHost(session);
        try
        {
            if (handlePlayerSessionInput(*world_, line, *this, host))
            {
                if (session.commandState.finalReroll)
                {
                    finishFinalReroll(session);
                    return;
                }
                for (const auto &peer : host.peers)
                {
                    for (auto &[peerId, other] : sessions_)
                    {
                        if (other.character && &other.character->native == peer.player)
                        {
                            applyNative(other);
                        }
                    }
                }
                if (session.commandState.host.substateAt1C == 0x38)
                {
                    session.state = LoginState::closing;
                }
                return;
            }
        }
        catch (const NativeDependencyError &error)
        {
            for (const auto &peer : host.peers)
            {
                for (auto &[peerId, other] : sessions_)
                {
                    if (other.character && &other.character->native == peer.player)
                    {
                        applyNative(other);
                    }
                }
            }
            session.output += "\r\n[Reconstruction gap] " + std::string(error.what()) + "\r\n";
            appendPrompt(session);
            return;
        }
    }
    auto host = commandHost(session);
    bool blocked = false;
    try
    {
        handlePlayerInput(*world_, session.character->native, line, *this, session.fighting, session.attack, host,
                          pending);
    }
    catch (const NativeDependencyError &error)
    {
        blocked = true;
        session.output += "\r\n[Reconstruction gap] " + std::string(error.what()) + "\r\n";
    }
    if (session.commandState.finalReroll)
    {
        finishFinalReroll(session);
        return;
    }
    for (const auto &peer : host.peers)
    {
        for (auto &[peerId, other] : sessions_)
        {
            if (other.character && &other.character->native == peer.player)
            {
                applyNative(other);
            }
        }
    }
    if (session.commandState.host.substateAt1C == 0x38)
    {
        session.state = LoginState::closing;
    }
    if (blocked)
    {
        appendPrompt(session);
        return;
    }
    // execute_input owns the native prompt and continuation ordering.
}

bool GameRuntime::handleSocial(Session &sender, int command, const std::string &line)
{
    const bool speech = !line.empty() && line[0] == '.';
    if (!speech && command != 0x7e && command != 0x80 && command != 0x29 && command != 0x7d && command != 0x2b &&
        command != 0x2a && command != 0x38)
    {
        return false;
    }
    std::size_t slotCount = std::max<std::size_t>(1, nativeCombat_.users.size());
    for (const auto &[id, other] : sessions_)
    {
        slotCount = std::max(slotCount, static_cast<std::size_t>(other.nativeSlot + 1));
    }
    std::vector<Session *> sessions(slotCount, nullptr);
    for (auto &[id, other] : sessions_)
    {
        if (&other == &sender || (other.state == LoginState::playing && other.character))
        {
            syncNative(other);
            sessions.at(other.nativeSlot) = &other;
        }
    }
    syncNative(sender);
    std::vector<SocialPeer> peers;
    for (auto *other : sessions)
    {
        peers.push_back(other ? SocialPeer{&other->character->native, &other->output} : SocialPeer{});
    }
    const auto prompt = [&](int user) -> std::string
    {
        if (user < 0 || static_cast<std::size_t>(user) >= peers.size() || !peers[user].player)
        {
            return {};
        }
        auto &player = *peers[static_cast<std::size_t>(user)].player;
        const auto *profession = world_->content.get_class_data(player.classId);
        if (!profession)
        {
            throw std::runtime_error("Missing prompt class record");
        }
        const auto &command = sessions[user]->commandState;
        RuntimePromptAdapter output(*world_, player, *profession, &data_, command.customStatline,
                                    command.access.sysopAt01 != 0 && command.access.diagnosticAt00 != 0);
        wccmmud::prf_prompt(0, output);
        return output.raw();
    };
    const bool handled = handleSocialCommand(
        *world_, peers, command, line, [](std::string_view bytes) { return terminalText(bytes); }, prompt,
        world_->forgottenUsers, sender.nativeSlot);
    if (handled)
    {
        for (auto *other : sessions)
        {
            if (other)
            {
                applyNative(*other);
            }
        }
    }
    return handled;
}

void GameRuntime::showRoom(Session &session)
{
    auto host = commandHost(session);
    try
    {
        // Accepted entry at 00406f3e passes +0x5f0, peek=0 and excluded=-1.
        // Reuse the shared renderer used by native LOOK/movement. Displaying
        // a room does not generate a private monster from its template fields.
        displayRoomUser(*world_, session.nativeSlot, session.character->native.roomDescriptionModeAt5F0, *this, host);
    }
    catch (const NativeDependencyError &error)
    {
        session.output += "\r\n[Reconstruction gap] " + std::string(error.what()) + "\r\n";
    }
    // Native rendering can repair cached room/monster links and player state.
    applyBackgroundPlayers();
}

StatusCharacterView GameRuntime::makeStatusView(const CharacterProfile &character)
{
    return {
        character.account,
        character.givenName,
        character.familyName,
        character.race,
        character.characterClass,
        character.hairLength,
        character.hairColor,
        character.eyeColor,
        character.stats,
        character.characterPointsRemaining,
        character.level,
        character.experience,
        character.maximumHitPoints,
        character.hitPoints,
        character.maximumMana,
        character.currentMana,
        character.copper,
        character.inventory,
        character.wornItems,
        character.weapon,
        character.nativeReady ? &character.native : nullptr,
    };
}

void GameRuntime::appendPrompt(Session &session)
{
    if (session.state != LoginState::playing || !session.character)
    {
        return;
    }
    syncNative(session);
    auto &player = session.character->native;
    const auto *profession = world_->content.get_class_data(player.classId);
    if (!profession)
    {
        return;
    }
    const auto &access = session.commandState.access;
    RuntimePromptAdapter adapter(*world_, player, *profession, &data_, session.commandState.customStatline,
                                 access.sysopAt01 != 0 && access.diagnosticAt00 != 0);
    wccmmud::prf_prompt(0, adapter);
    session.output += terminalPrompt(adapter.raw());
}

std::string GameRuntime::trim(std::string value)
{
    const auto first =
        std::find_if_not(value.begin(), value.end(), [](unsigned char ch) { return std::isspace(ch) != 0; });
    const auto last =
        std::find_if_not(value.rbegin(), value.rend(), [](unsigned char ch) { return std::isspace(ch) != 0; }).base();
    if (first >= last)
    {
        return {};
    }
    return std::string(first, last);
}

std::string GameRuntime::lowercase(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return value;
}

bool GameRuntime::matches(const std::string &query, const std::string &value)
{
    const auto wanted = lowercase(trim(query));
    const auto candidate = lowercase(value);
    return !wanted.empty() &&
           (candidate == wanted || candidate.rfind(wanted, 0) == 0 || candidate.find(wanted) != std::string::npos);
}

std::pair<std::string, std::string> GameRuntime::splitCommand(const std::string &line)
{
    const auto separator = line.find_first_of(" \t");
    if (separator == std::string::npos)
    {
        return {lowercase(line), {}};
    }
    return {lowercase(line.substr(0, separator)), trim(line.substr(separator + 1))};
}

} // namespace wccmmud::runtime

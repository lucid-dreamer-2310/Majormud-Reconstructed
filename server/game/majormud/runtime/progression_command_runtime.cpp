#include "progression_command_runtime.hpp"
#include "host_text.hpp"

#include "character_methods.hpp"
#include "command_input.hpp"
#include "fullscreen_host_methods.hpp"
#include "native_dependency.hpp"
#include "player_command_runtime.hpp"
#include "related_methods.hpp"
#include "simple_command_methods.hpp"
#include "status_runtime.hpp"

#include <cstring>
#include <optional>

namespace wccmmud::runtime
{
    namespace
    {

        // build_kai_power_cache asks Btrieve for the last spell record and then scans
        // the complete numeric range. The converted content has the same uint16 key;
        // this boundary provides only the native last-record operations it needs.
        class SpellLastRecordDatabase final : public RecordDatabase
        {
            public:
                explicit SpellLastRecordDatabase(WorldRuntime &world) : world_(world)
                {
                }

                void dfaSetBlk(RecordTable table) override
                {
                    if (selected_ || table != RecordTable::spell)
                    {
                        unsupported();
                    }
                    selected_ = true;
                }

                void dfaRstBlk() override
                {
                    if (!selected_)
                    {
                        unsupported();
                    }
                    selected_ = false;
                }

                bool dfaAcqLock(void *record, std::size_t bytes, const void *key, std::size_t keyBytes, int keyNumber,
                                int operation, int lock) override
                {
                    if (!selected_ || key || keyBytes || keyNumber || operation != 13 || lock ||
                        bytes != sizeof(SpellRecord))
                    {
                        unsupported();
                    }
                    std::optional<std::uint16_t> last;
                    for (std::uint32_t number = 0; number <= 0xffffu; ++number)
                    {
                        if (world_.data.spell(static_cast<std::uint16_t>(number)))
                        {
                            last = static_cast<std::uint16_t>(number);
                        }
                    }
                    if (!last)
                    {
                        return false;
                    }
                    lastNumber_ = *last;
                    copy(record);
                    return true;
                }

                std::uint32_t dfaAbs() override
                {
                    if (!selected_)
                    {
                        unsupported();
                    }
                    return lastNumber_;
                }

                void dfaGetAbsLock(void *record, std::uint32_t position, int key, int lock) override
                {
                    if (!selected_ || position != lastNumber_ || key || lock)
                    {
                        unsupported();
                    }
                    copy(record);
                }

                bool dfaQuery(const void *, std::size_t, int, int) override
                {
                    unsupported();
                }

                bool dfaQueryNextPosition(int) override
                {
                    unsupported();
                }

                bool dfaStepLock(void *, std::size_t, int, int) override
                {
                    unsupported();
                }

                bool dfaAcqAbsLock(void *, std::size_t, std::uint32_t, int, int) override
                {
                    unsupported();
                }

                bool dfaUpdateDup(const void *, std::size_t) override
                {
                    unsupported();
                }

                bool dfaInsertDup(const void *, std::size_t) override
                {
                    unsupported();
                }

                bool dfaInsertVariable(const void *, std::size_t) override
                {
                    unsupported();
                }

                void dfaDelete() override
                {
                    unsupported();
                }

                void internal_error(std::string_view message, int user) override
                {
                    world_.internal_error(message, user);
                }

                void shocst(std::string_view title, std::string_view message) override
                {
                    world_.shocst(title, message);
                }

            private:
                [[noreturn]] static void unsupported()
                {
                    throw NativeDependencyError("Kai cache requires an unbound spell-record database operation");
                }

                void copy(void *destination)
                {
                    const auto *spell = world_.content.get_spell_data(lastNumber_);
                    if (!destination || !spell)
                    {
                        throw NativeDependencyError("Kai cache last spell record is unavailable");
                    }
                    std::memcpy(destination, spell, sizeof *spell);
                }

                WorldRuntime &world_;
                bool selected_ = false;
                std::uint16_t lastNumber_ = 0;
        };

        class ProgressionCommandAdapter final : public TrainCommandRuntime,
                                                public LevelTrainingRuntime,
                                                public TitleFormatter,
                                                public FullscreenHostRuntime
        {
            public:
                ProgressionCommandAdapter(WorldRuntime &world, RandomSource &random, PlayerCommandHost &host,
                                          const std::string &line = {})
                    : world_(world), random_(random), host_(host), input_(line), names_(world.currencyNames())
                {
                }

                int currentUser() const override
                {
                    return host_.currentUser;
                }

                void append(std::string_view bytes) override
                {
                    buffer_.append(bytes);
                }

                void tell_user(int user) override
                {
                    host_.emit(user, buffer_);
                    buffer_.clear();
                }

                void clrprf() override
                {
                    buffer_.clear();
                }

                void flush()
                {
                    if (!buffer_.empty())
                    {
                        tell_user(currentUser());
                    }
                }

                PlayerRecord *get_player(int user) override
                {
                    return lookupNativePlayerSlot(host_, user,
                                                  [this](std::string_view text, int recipient)
                                                  { world_.internal_error(text, recipient); });
                }

                RoomRecord *get_room_data(std::uint32_t room, std::uint32_t map) override
                {
                    return world_.get_room_data(room, map);
                }

                ShopRecord *get_shop_data(std::uint32_t number) override
                {
                    return world_.get_shop_data(number);
                }

                const RaceRecord *get_race_data(std::uint32_t number) override
                {
                    return world_.content.get_race_data(number);
                }

                const ClassRecord *get_class_data(std::uint32_t number) override
                {
                    return world_.content.get_class_data(number);
                }

                int argumentCount() const override
                {
                    return input_.count();
                }

                const char *argument(int index) const override
                {
                    return index < 0 ? "" : input_.argument(static_cast<std::size_t>(index));
                }

                std::int16_t sameto(const char *a, const char *b) override
                {
                    return world_.sameto(a, b);
                }

                std::int16_t sameas(const char *a, const char *b) override
                {
                    return world_.sameas(a, b);
                }

                const char *skpwrd(const char *s) override
                {
                    return world_.skpwrd(s);
                }

                const char *skpwht(const char *s) override
                {
                    return world_.skpwht(s);
                }

                bool trainingBlocked() const override
                {
                    return world_.settings.combatRoomPolicy == 2;
                }

                bool playerHasAbility(std::uint32_t ability, const PlayerRecord &player) override
                {
                    return user_has_ability(ability, -1, &player, static_cast<LevelTrainingRuntime &>(*this),
                                            world_.content, world_.content, world_.content, world_.content);
                }

                void trainLevel(int user) override
                {
                    if (user != currentUser())
                    {
                        unsupported("training another terminal");
                    }
                    train_level(user, names_, *this);
                }

                bool train()
                {
                    return train_level(currentUser(), names_, *this);
                }

                void savePlayer(int user) override
                {
                    host_.save(user);
                }

                bool suppressDepartureAnnouncement(int user) const override
                {
                    return (host_.peers.at(user).state->host.flagsAt00 & 0x4000u) != 0;
                }

                void announceDeparture(int excludedUser, const char *playerName) override
                {
                    append("\x1b[[\x1b[79D\x1b[K| \b \b \b \b]");
                    append(playerName);
                    append(" just left the Realm.\r");
                    for (std::size_t user = 0; user < host_.peers.size(); ++user)
                    {
                        const auto &peer = host_.peers[user];
                        if (static_cast<int>(user) != excludedUser && peer.player && peer.state &&
                            peer.state->host.substateAt1C == 0x82)
                        {
                            host_.emit(static_cast<int>(user), buffer_);
                        }
                    }
                    buffer_.clear();
                }

                void leaveGameForEditor() override
                {
                    leave_fullscreen_host_mode(currentUser(), *this);
                }

                void editCharacterStats(bool creating) override
                {
                    if (!host_.editCharacterStats)
                    {
                        unsupported("TRAIN STATS requires the host character-editor transition");
                    }
                    flush();
                    host_.editCharacterStats(currentUser(), creating);
                }

                bool diagnosticsEnabled(int user) const override
                {
                    return host_.peers.at(user).state->access.diagnosticAt00 != 0;
                }

                void updateKaiPowers(int user) override
                {
                    if (!kaiCache_)
                    {
                        KaiPowerCache cache{};
                        SpellLastRecordDatabase database(world_);
                        build_kai_power_cache(cache, world_.content, database);
                        kaiCache_ = cache;
                    }
                    update_kai_powers(user, *kaiCache_, static_cast<LevelTrainingRuntime &>(*this), world_.content,
                                      static_cast<LevelTrainingRuntime &>(*this));
                }

                std::uint8_t maximumTrainableLevel() const override
                {
                    return world_.settings.maximumTrainableLevel;
                }

                bool hasTrainingOverrideKey() const override
                {
                    return world_.settings.trainingOverrideKey;
                }

                std::string classTitle(std::uint32_t classId, std::int32_t level, std::uint8_t sex) override
                {
                    return get_class_title(classId, level, sex, world_.content, world_.content, *this);
                }

                void depad(std::string &text) override
                {
                    depadText(text);
                }

                std::int16_t livesPerLevel() const override
                {
                    return world_.settings.livesPerTraining;
                }

                void calculateSecondaryStats(int user, std::uint8_t mode) override
                {
                    if (auto *player = get_player(user))
                    {
                        refreshNativePlayer(world_.data, *player, mode);
                    }
                }

                std::int32_t genrdn(std::int32_t low, std::int32_t high) override
                {
                    return random_.genrdn(low, high);
                }

                bool hostControlMarkersEnabled() const override
                {
                    return false;
                }

                FullscreenHostUserState &fullscreenState(int user) override
                {
                    return host_.peers.at(user).state->fullscreen;
                }

                void setTrigger(int, int) override
                {
                }

                void closeUser(int) override
                {
                } // Optional fullscreen control layer.

                void transmitBufferedExact(int user) override
                {
                    host_.transmitExact(user, std::string_view(buffer_.c_str()));
                }

                void transmitBuffered(int user) override
                {
                    host_.transmitBbs(user, buffer_);
                }

                void transmit(int user, std::string_view bytes) override
                {
                    host_.transmitBbs(user, bytes);
                }

                void transmitExact(int user, std::string_view bytes) override
                {
                    host_.transmitExact(user, bytes);
                }

                void rewindOutput() override
                {
                    clrprf();
                }

            private:
                [[noreturn]] static void unsupported(const char *operation)
                {
                    throw NativeDependencyError(operation);
                }

                WorldRuntime &world_;
                RandomSource &random_;
                PlayerCommandHost &host_;
                CommandInput input_;
                CurrencyNames names_;
                std::optional<KaiPowerCache> kaiCache_;
                std::string buffer_;
        };
    } // namespace

    std::uint32_t handleProgressionCommand(WorldRuntime &world, PlayerRecord &player, int code, const std::string &line,
                                           RandomSource &random, PlayerCommandHost &host)
    {
        if (code != 0x64)
        {
            throw NativeDependencyError("Unknown progression command binding");
        }
        ProgressionCommandAdapter adapter(world, random, host, line);
        try
        {
            const auto result = cmd_train(&player, adapter);
            adapter.flush();
            return result;
        }
        catch (const NativeDependencyError &)
        {
            adapter.flush();
            throw;
        }
    }

    bool trainProgressionLevel(WorldRuntime &world, RandomSource &random, PlayerCommandHost &host)
    {
        ProgressionCommandAdapter adapter(world, random, host);
        try
        {
            const auto result = adapter.train();
            adapter.flush();
            return result;
        }
        catch (const NativeDependencyError &)
        {
            adapter.flush();
            throw;
        }
    }
} // namespace wccmmud::runtime

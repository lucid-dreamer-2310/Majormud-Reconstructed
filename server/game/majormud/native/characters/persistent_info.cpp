#include "persistent_info.hpp"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <new>
#include <string>

namespace wccmmud
{
    namespace
    {

        constexpr const char *kEvilService = "WCC MAJOR MUD EVIL";
        constexpr const char *kPermanentService = "WCC PERMANENT USER";

        class DefaultGenericRecordMemory final : public GenericRecordMemory
        {
            public:
                void *allocateZeroed(std::size_t bytes) override
                {
                    return new unsigned char[bytes]();
                }

                void free(void *buffer) override
                {
                    delete[] static_cast<unsigned char *>(buffer);
                }
        };

        GenericRecordMemory &defaultGenericRecordMemory()
        {
            static DefaultGenericRecordMemory memory;
            return memory;
        }

        template <class Record> struct GenericRecordBuffers
        {
                GenericRecordMemory &memory;
                Record *key = nullptr;
                Record *loaded = nullptr;

                explicit GenericRecordBuffers(GenericRecordMemory &source) : memory(source)
                {
                }

                GenericRecordBuffers(const GenericRecordBuffers &) = delete;
                GenericRecordBuffers &operator=(const GenericRecordBuffers &) = delete;

                bool allocate()
                {
                    auto *storage = memory.allocateZeroed(sizeof(Record));
                    if (!storage)
                    {
                        return false;
                    }
                    key = ::new (storage) Record;
                    storage = memory.allocateZeroed(sizeof(Record));
                    if (!storage)
                    {
                        return false;
                    }
                    loaded = ::new (storage) Record;
                    return true;
                }

                void free()
                {
                    // Native free order is key first, loaded record second.
                    if (key)
                    {
                        memory.free(key);
                        key = nullptr;
                    }
                    if (loaded)
                    {
                        memory.free(loaded);
                        loaded = nullptr;
                    }
                }

                ~GenericRecordBuffers()
                {
                    free();
                }
        };

        using EvilRecordBuffers = GenericRecordBuffers<StoredEvilPointsRecord>;
        using PermanentRecordBuffers = GenericRecordBuffers<StoredPermanentInfoRecord>;

        void preparePermanentKey(StoredPermanentInfoRecord &record, const char *account)
        {
            std::memset(&record, 0, sizeof record);
            auto *bytes = reinterpret_cast<char *>(&record);
            // Native copies the account before overwriting service at +30. In
            // particular, exported delete has no proved 29-character input bound.
            // TODO: native behavior for strings beyond the 208-byte allocation.
            std::strcpy(bytes, account);
            std::strcpy(bytes + offsetof(GenericRecordKey, service), kPermanentService);
        }

        void preparePermanentKey(StoredPermanentInfoRecord &record, const char *account, GenericRecordMemory &memory)
        {
            std::memset(&record, 0, sizeof record);
            auto *bytes = reinterpret_cast<char *>(&record);
            memory.copyCString(bytes, account);
            memory.copyCString(bytes + offsetof(GenericRecordKey, service), kPermanentService);
        }

        struct NativeExperiencePair
        {
                // No initializers: placement construction must preserve allocation-hook
                // writes, including scratch bytes left unused on the no-XP path.
                std::uint32_t billions;
                std::uint32_t remainder;
        };

        static_assert(sizeof(NativeExperiencePair) == 8);

        NativeExperiencePair *allocateExperiencePair(GenericRecordMemory &memory)
        {
            auto *storage = memory.allocateZeroed(sizeof(NativeExperiencePair));
            return storage ? ::new (storage) NativeExperiencePair : nullptr;
        }

        template <std::size_t Size> void copyField(char (&destination)[Size], const char *source)
        {
            if (!source)
            {
                return;
            }
            const auto count = std::min(Size - 1, std::strlen(source));
            std::memcpy(destination, source, count);
            destination[count] = '\0';
        }

        GenericRecordKey makeKey(const char *account, const char *service)
        {
            GenericRecordKey key{};
            copyField(key.account, account);
            copyField(key.service, service);
            return key;
        }

        bool beginCleanup(GenericCleanupState &state, GenericCleanupKind kind, GenericCleanupStore &store,
                          GenericCleanupRuntime &runtime)
        {
            store.selectGenericBlock();
            if (!store.stepLock(33))
            {
                store.restoreBlock();
                return false;
            }
            state.previousAbsolute = 0;
            state.currentAbsolute = store.absolutePosition();
            store.restoreBlock();
            runtime.beginPolling(runtime.currentUser(), kind);
            return true;
        }

        void appendWaitCycle(GenericCleanupState &state, BufferedGameOutput &output)
        {
            static constexpr const char *frames[] = {"\b-", "\b\\", "\b|", "\b/"};
            if (state.waitCyclePhase <= 3)
            {
                output.append(frames[state.waitCyclePhase]);
            }
            ++state.waitCyclePhase; // Reread after append; unsigned byte wraps at255.
            if (state.waitCyclePhase > 3)
            {
                state.waitCyclePhase = 0;
            }
        }

        void finishCleanup(GenericCleanupPollingRuntime &runtime)
        {
            runtime.stopPolling(runtime.currentUser());
            runtime.append("\bDone\r");
            runtime.append("\r\x1b[1;30m[\x1b[0mMAJORMUD Sysop"
                           "\x1b[1;30m]\x1b[0m: ");
            runtime.append("\x1b[[\x1b[0;37;40m| \b \b \b \b \b]");
            runtime.tell_user(runtime.currentUser());
            runtime.setCurrentUserSubstate(11); // Reload usrptr independently after TELL.
        }

        void clearGenericRoutine(GenericCleanupState &state, std::string_view service, std::string_view clearedPrefix,
                                 GenericCleanupStore &store, GenericCleanupPollingRuntime &runtime)
        {
            appendWaitCycle(state, runtime);
            runtime.tell_user(runtime.currentUser());

            store.selectGenericBlock();
            if (!store.acquireAbsolute(state.currentAbsolute))
            {
                finishCleanup(runtime);
                store.restoreBlock();
                return;
            }
            auto &record = store.recordBuffer();
            record.account[29] = '\0';
            record.service[29] = '\0';
            if (runtime.sameas(record.service, service.data()) != 0)
            {
                const auto line = std::string("\b") + std::string(clearedPrefix) + record.account + "\r";
                runtime.append(line);
                runtime.append("Clearing:  ");
                runtime.tell_user(runtime.currentUser());
                const auto position = store.absolutePosition();
                store.getAbsolute(position);
                store.deleteLoaded();

                if (state.previousAbsolute != 0)
                {
                    state.currentAbsolute = state.previousAbsolute;
                }
                else
                {
                    if (store.stepLock(33))
                    {
                        state.currentAbsolute = store.absolutePosition();
                    }
                }
                store.restoreBlock();
                return;
            }

            state.previousAbsolute = state.currentAbsolute;
            if (store.stepLock(24))
            {
                state.currentAbsolute = store.absolutePosition();
            }
            else
            {
                finishCleanup(runtime);
            }
            store.restoreBlock();
        }

    } // namespace

    void GenericRecordMemory::copyCString(char *destination, std::string_view source)
    {
        const auto nul = source.find('\0');
        const auto size = nul == std::string_view::npos ? source.size() : nul;
        if (size)
        {
            std::memcpy(destination, source.data(), size);
        }
        destination[size] = '\0';
    }

    // 0044eaa3. The saved value is either cleared, retained for a same-day save,
    // or multiplied by the configured carry-over percentage on a later date.
    void save_evil_points(int user, GenericRecordStore &store, EvilPointSaveRuntime &runtime)
    {
        save_evil_points(user, store, runtime, defaultGenericRecordMemory());
    }

    void save_evil_points(int user, GenericRecordStore &store, EvilPointSaveRuntime &runtime,
                          GenericRecordMemory &memory)
    {
        const auto *player = runtime.get_player(user);
        if (!player)
        {
            return;
        }

        EvilRecordBuffers buffers(memory);
        if (!buffers.allocate())
        {
            return;
        }
        auto &record = *buffers.key;
        std::memset(&record, 0, sizeof record);
        record.key = makeKey(player->bbsName, kEvilService);
        if (runtime.evilPointRetentionPercent() == 0)
        {
            record.points = 0;
        }
        else
        {
            const auto date = runtime.today();
            if (date == player->lastEvilPointSaveDateAt7D2)
            {
                record.points = player->legalScore;
            }
            else
            {
                const auto score = static_cast<std::int32_t>(player->legalScore);
                // The native IMUL reads the current setting after today's callback.
                const auto retention = runtime.evilPointRetentionPercent();
                const auto bits = static_cast<std::uint32_t>(score) * static_cast<std::uint32_t>(retention);
                std::int32_t product;
                std::memcpy(&product, &bits, sizeof product);
                const auto word = static_cast<std::uint16_t>(product / 100);
                std::memcpy(&record.points, &word, sizeof word);
            }
        }

        store.selectGenericBlock();
        if (store.loadByKey(record.key, buffers.loaded, sizeof record))
        {
            store.deleteLoaded();
        }
        store.insert(&record, sizeof record);
        store.restoreBlock();
    }

    // 0044eba0.
    void delete_evil_points(const char *account, GenericRecordStore &store)
    {
        delete_evil_points(account, store, defaultGenericRecordMemory());
    }

    void delete_evil_points(const char *account, GenericRecordStore &store, GenericRecordMemory &memory)
    {
        if (!account)
        {
            return;
        }
        EvilRecordBuffers buffers(memory);
        if (!buffers.allocate())
        {
            return;
        }
        std::memset(buffers.key, 0, sizeof *buffers.key);
        buffers.key->key = makeKey(account, kEvilService);
        buffers.key->points = 0;
        store.selectGenericBlock();
        if (store.loadByKey(buffers.key->key, buffers.loaded, sizeof *buffers.loaded))
        {
            store.deleteLoaded();
        }
        store.restoreBlock();
    }

    // 0044ec48. Missing keys and allocation/query failures all returned zero.
    std::int16_t get_saved_evil_points(const char *account, GenericRecordStore &store)
    {
        return get_saved_evil_points(account, store, defaultGenericRecordMemory());
    }

    std::int16_t get_saved_evil_points(const char *account, GenericRecordStore &store, GenericRecordMemory &memory)
    {
        if (!account)
        {
            return 0;
        }
        EvilRecordBuffers buffers(memory);
        if (!buffers.allocate())
        {
            return 0;
        }
        std::memset(buffers.key, 0, sizeof *buffers.key);
        buffers.key->key = makeKey(account, kEvilService);
        store.selectGenericBlock();
        const auto found = store.loadByKey(buffers.key->key, buffers.loaded, sizeof *buffers.loaded);
        store.restoreBlock();
        return found ? buffers.loaded->points : 0;
    }

    // 0047224c.
    void delete_permanent_info(const char *account, GenericRecordStore &store)
    {
        delete_permanent_info(account, store, defaultGenericRecordMemory());
    }

    void delete_permanent_info(const char *account, GenericRecordStore &store, GenericRecordMemory &memory)
    {
        if (!account)
        {
            return;
        }
        PermanentRecordBuffers buffers(memory);
        if (!buffers.allocate())
        {
            return;
        }
        preparePermanentKey(*buffers.key, account);
        store.selectGenericBlock();
        if (store.loadByKey(buffers.key->key, buffers.loaded, sizeof *buffers.loaded))
        {
            store.deleteLoaded();
        }
        store.restoreBlock();
    }

    // 0047253c. The DLL copies the saved +0x6c string to the current runtime user.
    void load_saved_permanent_alias(const char *account, GenericRecordStore &store, PermanentAliasTarget &target)
    {
        load_saved_permanent_alias(account, store, target, defaultGenericRecordMemory());
    }

    void load_saved_permanent_alias(const char *account, GenericRecordStore &store, PermanentAliasTarget &target,
                                    GenericRecordMemory &memory)
    {
        if (!account)
        {
            return;
        }
        PermanentRecordBuffers buffers(memory);
        if (!buffers.allocate())
        {
            return;
        }
        preparePermanentKey(*buffers.key, account);
        store.selectGenericBlock();
        const auto found = store.loadByKey(buffers.key->key, buffers.loaded, sizeof *buffers.loaded);
        store.restoreBlock();
        if (!found)
        {
            return;
        }
        // Resolve the target after restore, as the native usrnum/base reads do.
        // Native strcpy is not restricted to the projected alias[61] member.
        // TODO: native behavior when no terminating NUL exists in allocated data.
        const auto *alias =
            reinterpret_cast<const char *>(buffers.loaded) + offsetof(StoredPermanentInfoRecord, userAliasAt6C);
        target.setCurrentUserAlias(alias);
    }

    // 004722f7. This copies the permanent-profile fields individually; the player
    // flags at +0x700 deliberately lose bits 0x2000 and 0x4000 after loading.
    bool update_user_with_permanent_info(PlayerRecord *player, GenericRecordStore &store, PermanentInfoRuntime &runtime)
    {
        return update_user_with_permanent_info(player, store, runtime, defaultGenericRecordMemory());
    }

    bool update_user_with_permanent_info(PlayerRecord *player, GenericRecordStore &store, PermanentInfoRuntime &runtime,
                                         GenericRecordMemory &memory)
    {
        if (!player)
        {
            return false;
        }
        PermanentRecordBuffers buffers(memory);
        if (!buffers.allocate())
        {
            return false;
        }
        preparePermanentKey(*buffers.key, reinterpret_cast<const char *>(player), memory);
        store.selectGenericBlock();
        const auto found = store.loadByKey(buffers.key->key, buffers.loaded, sizeof *buffers.loaded);
        store.restoreBlock();
        if (!found)
        {
            return false;
        }
        const auto &record = *buffers.loaded;

        player->lastEvilPointSaveDateAt7D2 = record.savedDateAt38;
        player->colourModeAt7D0 = record.colourModeAt3A;
        player->visibilityLevelAt722 = record.visibilityLevelAt3B;
        player->flagsAt700 = record.flagsAt3C & 0x9fffu;
        player->flagsAt7D4 = record.playerFlagsAt6A;
        player->maximumPagesAt6FE = record.maximumPagesAt3E;
        player->messageLimit2At702 = record.messageLimit2AtA9;
        player->messageLimit4At703 = record.messageLimit4AtAA;
        player->hairLengthAt6DC = record.hairLengthAt3F;
        player->hairColorAt6DD = record.hairColourAt40;
        player->appearanceByteAt6DE = record.appearanceAt41;
        player->eyeColorAt6DF = record.eyeColourAt42;
        player->appearanceByteAt6E0 = record.appearanceAt43;
        player->statlineModeAt5F5 = record.statlineModeAt44;
        player->talkModeAt5F4 = record.talkModeAt45;
        player->roomDescriptionModeAt5F0 = record.roomDescriptionModeAt46;
        player->toggleAtD4 = record.toggleAt47;
        player->experienceBillions = record.experienceBillionsAtB0;
        player->experienceRemainder = record.experienceRemainderAtB4;
        player->legacyExperience = record.legacyExperienceAt48;

        const auto *bytes = reinterpret_cast<const char *>(&record);
        auto *playerBytes = reinterpret_cast<char *>(player);
        // Native copies can cross the projected members; preserve their order.
        // TODO: native behavior for strings leaving their allocated source/dest.
        memory.copyCString(playerBytes + offsetof(PlayerRecord, name),
                           bytes + offsetof(StoredPermanentInfoRecord, firstNameAt4C));
        memory.copyCString(playerBytes + offsetof(PlayerRecord, name) + 11,
                           bytes + offsetof(StoredPermanentInfoRecord, lastNameAt57));
        runtime.setCurrentUserAlias(bytes + offsetof(StoredPermanentInfoRecord, userAliasAt6C));
        // 004724a9 calls today before reading the player's date. Sequence the
        // imported callback explicitly, including any changes it makes to player.
        const auto today = runtime.today();
        runtime.setCurrentUserDailyValue(today == player->lastEvilPointSaveDateAt7D2 ? record.dailyValueAtAB : 0);
        player->permanentValueAt7E0 = record.playerValueAtAC;
        player->permanentValueAt7E2 = record.playerValueAtAE;
        return true;
    }

    // 00471e9c. The compiler removed a defective legacy-experience branch whose
    // boolean was tested in DH; the reachable path always uses the two-word total.
    void save_permanent_info(int user, bool includeExperience, GenericRecordStore &store, PermanentSaveRuntime &runtime)
    {
        save_permanent_info(user, includeExperience, store, runtime, defaultGenericRecordMemory());
    }

    void save_permanent_info(int user, bool includeExperience, GenericRecordStore &store, PermanentSaveRuntime &runtime,
                             GenericRecordMemory &memory)
    {
        const auto *player = runtime.get_player(user);
        auto *scratch = allocateExperiencePair(memory);
        // TODO: native behavior. These early returns intentionally leak scratch.
        if (!player)
        {
            return;
        }
        const auto *profession = runtime.get_class_data(player->classId);
        if (!profession)
        {
            return;
        }
        const auto *race = runtime.get_race_data(player->raceId);
        if (!race)
        {
            return;
        }

        PermanentRecordBuffers buffers(memory);
        if (!buffers.allocate())
        {
            return; // Native also retains scratch here.
        }
        auto &record = *buffers.key;
        preparePermanentKey(record, reinterpret_cast<const char *>(player), memory);
        record.savedDateAt38 = player->lastEvilPointSaveDateAt7D2;
        record.colourModeAt3A = player->colourModeAt7D0;
        record.visibilityLevelAt3B = player->visibilityLevelAt722;
        record.flagsAt3C = player->flagsAt700;
        record.playerFlagsAt6A = player->flagsAt7D4;
        record.maximumPagesAt3E = player->maximumPagesAt6FE;
        record.messageLimit2AtA9 = player->messageLimit2At702;
        record.messageLimit4AtAA = player->messageLimit4At703;
        record.hairLengthAt3F = player->hairLengthAt6DC;
        record.hairColourAt40 = player->hairColorAt6DD;
        record.appearanceAt41 = player->appearanceByteAt6DE;
        record.eyeColourAt42 = player->eyeColorAt6DF;
        record.appearanceAt43 = player->appearanceByteAt6E0;
        record.statlineModeAt44 = player->statlineModeAt5F5;
        record.talkModeAt45 = player->talkModeAt5F4;
        record.roomDescriptionModeAt46 = player->roomDescriptionModeAt5F0;
        record.toggleAt47 = player->toggleAtD4;

        if (includeExperience && player->level >= 2)
        {
            // The native callee allocates before computing. Its arguments have
            // already been read when that allocation callback runs.
            const auto level = static_cast<std::int32_t>(player->level) / 2;
            const auto modifier = static_cast<std::int32_t>(profession->experienceModifierAt24) +
                                  static_cast<std::int32_t>(race->experienceModifierAt62);
            auto *required = allocateExperiencePair(memory);
            const auto computed = new_calc_exp_needed(level, modifier);
            // The original does not guard either eight-byte allocation; NULL
            // fault controls remain distinct from normally returning executions.
            required->billions = computed.billions;
            required->remainder = computed.remainder;
            ++required->remainder;
            scratch->remainder = player->experienceRemainder / 10;
            scratch->remainder += (player->experienceBillions % 10) * 100000000u;
            scratch->billions = player->experienceBillions / 10;
            if (required->billions == scratch->billions)
            {
                if (required->remainder < scratch->remainder)
                {
                    record.experienceBillionsAtB0 = scratch->billions;
                    record.experienceRemainderAtB4 = scratch->remainder;
                    memory.free(required);
                }
                else
                {
                    record.experienceBillionsAtB0 = required->billions;
                    record.experienceRemainderAtB4 = required->remainder;
                    // TODO: native behavior: this branch leaks required.
                }
            }
            else if (required->billions < scratch->billions)
            {
                record.experienceBillionsAtB0 = scratch->billions;
                record.experienceRemainderAtB4 = scratch->remainder;
                memory.free(required);
            }
            else
            {
                record.experienceBillionsAtB0 = required->billions;
                record.experienceRemainderAtB4 = required->remainder;
                memory.free(required);
            }
        }
        else
        {
            // These stores remain explicit after the earlier copy callbacks.
            record.legacyExperienceAt48 = 0;
            record.experienceRemainderAtB4 = 0;
            record.experienceBillionsAtB0 = 0;
        }

        auto *bytes = reinterpret_cast<char *>(&record);
        const auto *playerBytes = reinterpret_cast<const char *>(player);
        memory.copyCString(bytes + offsetof(StoredPermanentInfoRecord, firstNameAt4C),
                           playerBytes + offsetof(PlayerRecord, name));
        memory.copyCString(bytes + offsetof(StoredPermanentInfoRecord, lastNameAt57),
                           playerBytes + offsetof(PlayerRecord, name) + 11);
        memory.copyCString(bytes + offsetof(StoredPermanentInfoRecord, userAliasAt6C), runtime.currentUserAlias(user));
        record.dailyValueAtAB = runtime.currentUserDailyValue(user);
        record.playerValueAtAC = player->permanentValueAt7E0;
        record.playerValueAtAE = player->permanentValueAt7E2;

        store.selectGenericBlock();
        if (store.loadByKey(record.key, buffers.loaded, sizeof record))
        {
            store.deleteLoaded();
        }
        store.insert(&record, sizeof record);
        store.restoreBlock();
        buffers.free();
        memory.free(scratch);
    }

    // 0044eec7.
    bool begin_clearing_evil_points(GenericCleanupState &state, GenericCleanupStore &store,
                                    GenericCleanupRuntime &runtime)
    {
        return beginCleanup(state, GenericCleanupKind::evilPoints, store, runtime);
    }

    // 004727be.
    bool begin_clearing_permanent_info(GenericCleanupState &state, GenericCleanupStore &store,
                                       GenericCleanupRuntime &runtime)
    {
        return beginCleanup(state, GenericCleanupKind::permanentInfo, store, runtime);
    }

    // 0044ed0a. One absolute generic record is inspected per polling cycle.
    void clear_evil_points_routine(GenericCleanupState &state, GenericCleanupStore &store,
                                   GenericCleanupPollingRuntime &runtime)
    {
        clearGenericRoutine(state, kEvilService, "Cleared: ", store, runtime);
    }

    // 0047261d. Control flow is identical to evil cleanup; only the service key
    // and progress label differ.
    void clear_permanent_routine(GenericCleanupState &state, GenericCleanupStore &store,
                                 GenericCleanupPollingRuntime &runtime)
    {
        clearGenericRoutine(state, kPermanentService, "Cleared Profile: ", store, runtime);
    }

} // namespace wccmmud

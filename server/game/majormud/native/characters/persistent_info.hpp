#pragma once

#include "command_methods.hpp"
#include "game_methods.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace wccmmud
{

#pragma pack(push, 1)

    struct GenericRecordKey
    {
            char account[30];
            // Native aligned record prefix: service[25] and padding at byte55.
            // GENBB key0 indexes only the first55 bytes, not sizeof this prefix.
            char service[26];
    };

    struct StoredEvilPointsRecord
    {
            GenericRecordKey key;
            std::int16_t points;
    };

    struct StoredPermanentInfoRecord
    {
            GenericRecordKey key;
            std::uint16_t savedDateAt38;
            std::uint8_t colourModeAt3A;
            std::uint8_t visibilityLevelAt3B;
            std::uint16_t flagsAt3C;
            std::uint8_t maximumPagesAt3E;
            std::uint8_t hairLengthAt3F;
            std::uint8_t hairColourAt40;
            std::uint8_t appearanceAt41;
            std::uint8_t eyeColourAt42;
            std::uint8_t appearanceAt43;
            std::uint8_t statlineModeAt44;
            std::uint8_t talkModeAt45;
            std::uint8_t roomDescriptionModeAt46;
            std::uint8_t toggleAt47;
            std::uint32_t legacyExperienceAt48;
            char firstNameAt4C[11];
            char lastNameAt57[19];
            std::uint16_t playerFlagsAt6A;
            char userAliasAt6C[0xa9 - 0x6c];
            std::uint8_t messageLimit2AtA9;
            std::uint8_t messageLimit4AtAA;
            std::uint8_t dailyValueAtAB;
            std::uint16_t playerValueAtAC;
            std::uint16_t playerValueAtAE;
            std::uint32_t experienceBillionsAtB0;
            std::uint32_t experienceRemainderAtB4;
            std::uint8_t unknown0b8[0xd0 - 0xb8];
    };

    // The generic Btrieve scan buffer exposes two independently terminated
    // 30-byte text fields even though individual variable records may be shorter.
    struct GenericScanRecord
    {
            char account[30];
            char service[30];
    };

#pragma pack(pop)

    static_assert(sizeof(GenericRecordKey) == 0x38);
    static_assert(sizeof(StoredEvilPointsRecord) == 0x3a);
    static_assert(sizeof(StoredPermanentInfoRecord) == 0xd0);
    static_assert(offsetof(StoredPermanentInfoRecord, userAliasAt6C) == 0x6c);
    static_assert(offsetof(StoredPermanentInfoRecord, experienceBillionsAtB0) == 0xb0);
    static_assert(sizeof(GenericScanRecord) == 0x3c);

    // Semantic boundary for records stored in WGSERVER's generic Btrieve block.
    // loadByKey leaves one record selected so deleteLoaded can remove that record.
    class GenericRecordStore
    {
        public:
            virtual ~GenericRecordStore() = default;
            virtual bool loadByKey(const GenericRecordKey &key, void *destination, std::size_t recordBytes) = 0;
            virtual void deleteLoaded() = 0;
            virtual void insert(const void *source, std::size_t recordBytes) = 0;
            virtual bool firstAbsolutePosition(std::uint32_t &position) = 0;
            virtual bool loadAbsolutePosition(std::uint32_t position, GenericScanRecord &record) = 0;
            virtual bool nextAbsolutePosition(std::uint32_t &position) = 0;

            // File-backed stores are already bound to their namespace. WG adapters can
            // override these separate operations to preserve the imported block stack.
            virtual void selectGenericBlock()
            {
            }

            virtual void restoreBlock()
            {
            }
    };

    class GenericRecordMemory
    {
        public:
            virtual ~GenericRecordMemory() = default;
            // Normally return fresh, independent zeroed storage, or the import's NULL
            // result. Default C++ allocation errors are not converted into NULL.
            virtual void *allocateZeroed(std::size_t bytes) = 0;
            virtual void free(void *buffer) = 0;
            // Complete source text through its first NUL (or view end), followed by
            // the terminating NUL. No destination-field truncation is implied.
            virtual void copyCString(char *destination, std::string_view source);
    };

    // Separate imported DFA operations: callbacks can change the selected block,
    // cursor, module globals or bank between calls. NULL destinations use the
    // selected block's shared data bank; absolute operations use key1, locktype0.
    class GenericCleanupStore
    {
        public:
            virtual ~GenericCleanupStore() = default;
            virtual void selectGenericBlock() = 0;
            virtual void restoreBlock() = 0;
            virtual bool stepLock(std::uint16_t operation) = 0; // 33 first, 24 next
            virtual std::uint32_t absolutePosition() = 0;
            virtual bool acquireAbsolute(std::uint32_t position) = 0;
            virtual void getAbsolute(std::uint32_t position) = 0; // native ignores return
            virtual GenericScanRecord &recordBuffer() = 0;        // current GENBB, after acquire
            virtual void deleteLoaded() = 0;
    };

    class EvilPointSaveRuntime : public PlayerRecords
    {
        public:
            virtual std::int32_t evilPointRetentionPercent() const = 0;
            virtual std::uint16_t today() = 0;
    };

    void save_evil_points(int user, GenericRecordStore &store, EvilPointSaveRuntime &runtime);
    void save_evil_points(int user, GenericRecordStore &store, EvilPointSaveRuntime &runtime,
                          GenericRecordMemory &memory);

    void delete_evil_points(const char *account, GenericRecordStore &store);
    void delete_evil_points(const char *account, GenericRecordStore &store, GenericRecordMemory &memory);
    std::int16_t get_saved_evil_points(const char *account, GenericRecordStore &store);
    std::int16_t get_saved_evil_points(const char *account, GenericRecordStore &store, GenericRecordMemory &memory);
    void delete_permanent_info(const char *account, GenericRecordStore &store);
    void delete_permanent_info(const char *account, GenericRecordStore &store, GenericRecordMemory &memory);

    class PermanentAliasTarget
    {
        public:
            virtual ~PermanentAliasTarget() = default;
            virtual void setCurrentUserAlias(std::string_view alias) = 0;
    };

    // Recovered semantic name for FUN_0047253c.
    void load_saved_permanent_alias(const char *account, GenericRecordStore &store, PermanentAliasTarget &target);
    void load_saved_permanent_alias(const char *account, GenericRecordStore &store, PermanentAliasTarget &target,
                                    GenericRecordMemory &memory);

    class PermanentInfoRuntime : public PermanentAliasTarget
    {
        public:
            virtual std::uint16_t today() = 0;
            virtual void setCurrentUserDailyValue(std::uint8_t value) = 0;
    };

    bool update_user_with_permanent_info(PlayerRecord *player, GenericRecordStore &store,
                                         PermanentInfoRuntime &runtime);
    bool update_user_with_permanent_info(PlayerRecord *player, GenericRecordStore &store, PermanentInfoRuntime &runtime,
                                         GenericRecordMemory &memory);

    class PermanentSaveRuntime : public PlayerRecords, public ClassRecords, public RaceRecords
    {
        public:
            virtual std::string_view currentUserAlias(int user) const = 0;
            virtual std::uint8_t currentUserDailyValue(int user) const = 0;
    };

    void save_permanent_info(int user, bool includeExperience, GenericRecordStore &store,
                             PermanentSaveRuntime &runtime);
    void save_permanent_info(int user, bool includeExperience, GenericRecordStore &store, PermanentSaveRuntime &runtime,
                             GenericRecordMemory &memory);

    enum class GenericCleanupKind
    {
        evilPoints,
        permanentInfo
    };

    struct GenericCleanupState
    {
            std::uint32_t currentAbsolute = 0;
            std::uint32_t previousAbsolute = 0;
            std::uint8_t waitCyclePhase = 0;
    };

    // Native families have separate cursor pairs but share spinner global00482de8.
    // A host switching families must bind/synchronize that common phase byte.
    class GenericCleanupRuntime
    {
        public:
            virtual ~GenericCleanupRuntime() = default;
            virtual int currentUser() const = 0;
            virtual void beginPolling(int user, GenericCleanupKind kind) = 0;
    };

    bool begin_clearing_evil_points(GenericCleanupState &state, GenericCleanupStore &store,
                                    GenericCleanupRuntime &runtime);
    bool begin_clearing_permanent_info(GenericCleanupState &state, GenericCleanupStore &store,
                                       GenericCleanupRuntime &runtime);

    class GenericCleanupPollingRuntime : public GenericCleanupRuntime, public BufferedGameOutput, public TextPrimitives
    {
        public:
            virtual int currentUser() const override = 0;
            virtual void stopPolling(int user) = 0;
            virtual void setCurrentUserSubstate(std::int32_t substate) = 0;
    };

    void clear_evil_points_routine(GenericCleanupState &state, GenericCleanupStore &store,
                                   GenericCleanupPollingRuntime &runtime);
    void clear_permanent_routine(GenericCleanupState &state, GenericCleanupStore &store,
                                 GenericCleanupPollingRuntime &runtime);

} // namespace wccmmud

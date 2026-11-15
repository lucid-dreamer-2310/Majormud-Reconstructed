#pragma once

#include "native_scalar.hpp"

#include "gang_methods.hpp"
#include "record_caches.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace wccmmud
{

#pragma pack(push, 1)

    struct TopTenEntry
    {
            char accountAt00[30];
            char firstNameAt1E[11];
            char lastNameAt29[19];
            std::uint16_t classAt3C;
            char gangAt3E[0x16];
            std::uint32_t experienceBillionsAt54;
            std::uint32_t experienceRemainderAt58;
            char markerAt5C[8];
            std::uint32_t scratchAt64;
    };

#pragma pack(pop)

    static_assert(sizeof(TopTenEntry) == 0x68);
    static_assert(offsetof(TopTenEntry, accountAt00) == 0x00);
    static_assert(offsetof(TopTenEntry, firstNameAt1E) == 0x1e);
    static_assert(offsetof(TopTenEntry, lastNameAt29) == 0x29);
    static_assert(offsetof(TopTenEntry, classAt3C) == 0x3c);
    static_assert(offsetof(TopTenEntry, gangAt3E) == 0x3e);
    static_assert(offsetof(TopTenEntry, experienceBillionsAt54) == 0x54);
    static_assert(offsetof(TopTenEntry, markerAt5C) == 0x5c);

    struct TopTenList
    {
            std::vector<TopTenEntry> entries;
            // At 00493DE0 the 100-row cache abuts the DLL's per-terminal DWORDs.
            // A count-100 update can treat the first 0x68 bytes as row 100.
            std::array<std::uint32_t, 100> terminalScratchAt493DE0{};
            // The native count is stored at the first fixed row's +0x64. Tests can
            // retain physical rows beyond this count; generated host lists now keep
            // all 100 rows, while handcrafted short lists can fall back to size().
            std::optional<std::int32_t> logicalCountAt64;
    };

    struct TopTenReportState
    {
            NativeScalar<std::uint32_t> flagsAt00 = 0;
            NativeScalar<std::int32_t> limitAt04 = 0;
            NativeScalar<std::int32_t> indexAt08 = 0;
            std::uint32_t classFilterAt0C = 0;
            std::int32_t nextFilteredRankAt10 = 1;
            NativeScalar<std::uint32_t> valueAt14 = 0;
    };

    class TopTenRuntime : public GangDisplayRuntime, public ClassRecords, public TextPrimitives
    {
        public:
            virtual const char *getClassName(std::uint32_t number) = 0; // Direct get_class_name, not cached data.
            virtual TopTenReportState &topTenState(int user) = 0;
            virtual void setHostSubstate(int user, std::int32_t substate) = 0;
            virtual void prfPrompt(int user) = 0;
            virtual bool experienceColumnEnabled() const = 0;
            virtual int argumentCount() const = 0;
            virtual const char *argument(int index) const = 0;
            virtual std::int32_t atol(const char *text) = 0;
            virtual std::int32_t maximumTopCount() const = 0;
            virtual bool canExceedTopLimit() const = 0;
            // Root command service boundaries; default implementations call the
            // recovered display methods. A root oracle can observe the selected count.
            virtual void displayTopTenCommand(int requested, const TopTenList &list);
            virtual void displayTopGangsCommand(int requested, GangCache &gangs);
            virtual void displayNextTopTenCommand(const TopTenList &list);
            virtual void setCurrentHostSubstate(std::int32_t substate);
            // One imported SPR scratch-format boundary in the next-row display.
            virtual std::string sprTopTen(std::string formatted);
    };

    class TopTenPlayerScan
    {
        public:
            virtual ~TopTenPlayerScan() = default;

            virtual void setPlayerBlock()
            {
            } // dfaSetBlk on the global player DFA

            virtual std::int32_t playerRecordCount() = 0;

            virtual bool playerBlockPresent()
            {
                return true;
            } // live global pointer

            virtual bool beginPlayerNameOrder() = 0; // key 0, operation 0x3e

            virtual std::uint32_t absolutePlayerPosition()
            {
                return 0;
            } // dfaAbs(0,0)

            virtual void lockCurrentPlayerAt(std::uint32_t, PlayerRecord &record)
            {
                loadCurrentPlayer(record); // dfaGetAbsLock into reused stack buffer
            }

            virtual bool samePlayerBufferAsRow(const PlayerRecord &player, const TopTenEntry &row)
            {
                return static_cast<const void *>(&player) == static_cast<const void *>(&row);
            }

            virtual void formatEditedMarker(char *target, bool edited);
            virtual void loadCurrentPlayer(PlayerRecord &record) = 0;
            virtual void advancePlayerPosition() = 0; // operation 0x38
    };

    class TopTenGenerationRuntime : public TopTenPlayerScan
    {
        public:
            virtual void openTopTenLogForRewrite() = 0;           // fopen("log.log", "w+")
            virtual void clearPlayerBuffer(PlayerRecord &player); // memset 0x7ec
            virtual void clearDisplacedRow(TopTenEntry &row);     // memset 0x68
            virtual TopTenEntry blankTopTenRow();                 // partly initialized stack template
            virtual void formatEmpty(char *destination);          // imported sprintf("%s", "")
            virtual void formatField(char *destination, const char *source);
            virtual int compareEdited(const char *marker);
            virtual std::size_t markerLength(const char *marker);
            virtual void flushTopTenLog() = 0;
            virtual void logRestructuredPlayer(const PlayerRecord &player) = 0;
            virtual void logRestructuredPlayerName(const PlayerRecord &player);
            virtual void logRestructuredPlayerExperience(const PlayerRecord &player);
            virtual void updateCurrentPlayer(const PlayerRecord &player) = 0;
    };

    class RemoveRerollServices
    {
        public:
            virtual ~RemoveRerollServices() = default;
            // The original copies a partly initialized 0x68-byte stack template.
            // Production uses zero padding; a controlled oracle can seed opaque bytes.
            virtual TopTenEntry blankRow();
            virtual void formatEmpty(char *destination); // one imported sprintf("%s", "")
            virtual int compareAccount(const char *row, const char *account);
    };

    class UpdateTopListServices
    {
        public:
            virtual ~UpdateTopListServices() = default;
            virtual int compareAccount(const char *row, const char *account);
            virtual void formatField(char *destination, const char *source);
    };

    void display_only_topten(const TopTenList &list, TopTenRuntime &runtime);
    void display_next_topten(const TopTenList &list, TopTenRuntime &runtime);
    void display_topten(std::int32_t requested, const TopTenList &list, TopTenRuntime &runtime);
    std::uint32_t cmd_topten(PlayerRecord *player, const TopTenList &list, GangCache &gangs, RecordDatabase &database,
                             TopTenRuntime &runtime);
    void update_edit(TopTenList &list, TopTenPlayerScan &players);
    void generate_top_list(TopTenList &list, TopTenGenerationRuntime &players);
    bool remove_reroll(int user, TopTenList &list, PlayerRecords &players);
    bool remove_reroll(int user, TopTenList &list, PlayerRecords &players, RemoveRerollServices &services);
    bool update_top_list(int user, TopTenList &list, PlayerRecords &players);
    bool update_top_list(int user, TopTenList &list, PlayerRecords &players, UpdateTopListServices &services);

} // namespace wccmmud

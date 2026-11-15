#pragma once

#include "item_inventory_methods.hpp"

#include <cstdint>

namespace wccmmud
{

    struct ExecuteInputSettings
    {
            bool profanityFilterEnabled = false; // DLL 00482d78
            std::uint8_t sayPrefix = 0;          // DLL 00482d14
            std::uint8_t yellPrefix = 0;         // DLL 00482d15
    };

    // execute_input is the bridge between WGServer's parsed input and the game
    // command, room-script, spell, action and speech handlers. The large handlers
    // stay behind semantic calls here; their native bodies are reconstructed in
    // their own source groups.
    class ExecuteInputRuntime : public InventorySearchRuntime,
                                public RoomRecords,
                                public ClassRecords,
                                public SpellRecords,
                                public DynamicPlayerStats
    {
        public:
            virtual void updateDiagnosticDisplay(std::int32_t value) = 0;
            virtual bool bufferDiagnosticsEnabled() const = 0;
            virtual std::uint8_t diagnosticMode(int user) const = 0;
            virtual void clearStatistics() = 0;
            virtual void displayBufferStatistics() = 0;

            virtual void hostInputTransition(int user, std::int32_t first, std::int32_t second) = 0;
            virtual std::uint8_t hostUserFlags() const = 0;
            virtual void clearRuntimeInputBits(int user, std::uint32_t mask) = 0;
            virtual void internalError(const char *operation, int user) = 0;

            virtual void setOptionMessageBank() = 0;
            virtual void resetMessageBank() = 0;
            virtual int argumentCount() const = 0;
            virtual const char *argument(int index) const = 0;
            virtual char *input() = 0;
            virtual void restoreInput() = 0;
            virtual void prfPrompt(int user) = 0;
            virtual void displayRoomDescription(int user, bool includeLongDescription, bool peekMode,
                                                int excludedExit) = 0;

            virtual bool pendingCommands(int user) const = 0;
            virtual void addDelayedCommand() = 0;
            virtual void echoNoInput(int user) = 0;
            virtual void stopUsersExit(int user) = 0;

            virtual std::uint32_t cmdQuit(PlayerRecord &player) = 0;
            virtual bool checkConfusion(int user, PlayerRecord &player) = 0;
            virtual std::uint32_t handleCommands(MultipleOptions &options) = 0;
            virtual void moveUser(int user, std::int32_t direction, std::int32_t mode) = 0;

            virtual const MessageRecord *getMessageData(std::uint32_t number) = 0;
            virtual void performExitAction(RoomRecord *room, std::uint32_t messageNumber, std::int32_t actionNumber,
                                           std::int32_t exit) = 0;
            virtual bool deductItemCharge(int user, ItemRecord *item, std::int32_t &uses) = 0;
            virtual bool performSpecialCommand(int user, std::uint32_t textBlock) = 0;
            virtual std::uint32_t cmdCast(PlayerRecord *player, std::uint32_t command, int argumentOffset,
                                          MultipleOptions &options) = 0;
            virtual bool profane(const char *text) = 0;
            virtual std::uint32_t handleLjnActions(MultipleOptions &options) = 0;

            // Unlike the common RoomBroadcast adapter, execute_input uses tell_room's
            // recipient count to decide whether free-form speech had an effect.
            virtual std::uint32_t tellRoom(std::uint32_t map, std::uint32_t room, int argument3, int argument4,
                                           int argument5, std::uint8_t argument6, std::uint8_t argument7,
                                           std::uint8_t argument8) = 0;
    };

    // The DLL leaves EBP-0x28 unwritten. A strict invocation starts with unknown
    // state unless its observed backing value is supplied. Copies own their count;
    // updates persist across exits within one invocation and do not escape it.
    class ExecuteInputFrameResidue
    {
        public:
            ExecuteInputFrameResidue() = default;

            explicit ExecuteInputFrameResidue(int observedCount) : requiredItemMatchCount_(observedCount)
            {
            }

            int observedInventoryCount() const
            {
                return requiredItemMatchCount_.read();
            }

        private:
            InventorySearchCount requiredItemMatchCount_;
            friend std::uint32_t execute_input(std::uint8_t, MultipleOptions &, const ExecuteInputSettings &,
                                               ExecuteInputFrameResidue, ExecuteInputRuntime &);
    };

    // 0045003c. Dispatch one parsed WGServer input line. A false pending flag is a
    // live command and may be queued while delay or prior commands remain. The
    // original consumes only the low byte of its promoted stack argument.
    std::uint32_t execute_input(std::uint8_t pending, MultipleOptions &options, const ExecuteInputSettings &settings,
                                ExecuteInputFrameResidue frame, ExecuteInputRuntime &runtime);

} // namespace wccmmud

#include "topten_methods.hpp"

#include "game_methods.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>

namespace wccmmud
{
    namespace
    {

        constexpr auto clearLine = "\x1b[[\x1b[79D\x1b[K| \b \b \b \b]"
                                   "\x1b[[\x1b[0;33m| \b \b \b \b]"; // 00482df5
        constexpr auto white = "\x1b[[\x1b[37m| \b \b \b]";
        constexpr auto red = "\x1b[[\x1b[31m| \b \b \b]";
        constexpr auto green = "\x1b[[\x1b[32m| \b \b \b]";
        constexpr auto magenta = "\x1b[[\x1b[35m| \b \b \b]";
        constexpr auto yellow = "\x1b[[\x1b[33m| \b \b \b]";
        constexpr auto dark = "\x1b[[\x1b[1;30m| \b \b \b \b]";
        constexpr auto normal = "\x1b[[\x1b[0m| \b \b \b]";

        std::string bounded(const char *value, std::size_t maximum)
        {
            std::size_t size = 0;
            while (size < maximum && value[size] != '\0')
            {
                ++size;
            }
            return {value, size};
        }

        std::string left(std::string value, std::size_t width)
        {
            if (value.size() > width)
            {
                value.resize(width);
            }
            value.append(width - value.size(), ' ');
            return value;
        }

        std::string zeroPad(std::uint32_t value, std::size_t width)
        {
            auto result = std::to_string(value);
            if (result.size() < width)
            {
                result.insert(0, width - result.size(), '0');
            }
            return result;
        }

        std::string className(std::uint16_t number, TopTenRuntime &runtime)
        {
            return runtime.getClassName(number);
        }

        std::string entryName(const TopTenEntry &entry)
        {
            return bounded(entry.firstNameAt1E, sizeof entry.firstNameAt1E) + " " +
                   bounded(entry.lastNameAt29, sizeof entry.lastNameAt29);
        }

        void appendInteractiveHeader(TopTenRuntime &runtime)
        {
            // Keep the original five or six imported PRF boundaries and their intervening
            // global reads. A PRF callback can change usrnum or the XP option.
            runtime.append(clearLine);
            runtime.append(std::string("Top Heroes of the Realm\r") + white + "-=-=-=-=-=-=-=-=-=-=-=-\r\r");
            if (runtime.topTenState(runtime.currentUser()).classFilterAt0C != 0)
            {
                runtime.append(std::string(red) + "Class");
            }
            const bool experience = runtime.experienceColumnEnabled();
            std::string columns = std::string(red) + left("Rank", 4) + " " + green + left("Name", 21) + " " + magenta +
                                  left("Class", 10) + " " + yellow + left("Gang/Guild", 19);
            if (experience)
            {
                columns += std::string(" ") + green + left("Experience", 12);
            }
            columns += std::string(" ") + (experience ? magenta : green) + "      \r";
            runtime.append(columns);
            runtime.append(std::string(dark) +
                           (experience
                                ? "=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=\r"
                                : "=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=\r"));
            runtime.append(normal);
        }

        void appendMenuTopTenHeader(TopTenRuntime &runtime)
        {
            // The menu-only root makes five imported PRF calls before its first TELL.
            runtime.append(clearLine);
            runtime.append(std::string("Heroes of The Realm\r") + white + "=-=-=-=-=-=-=-=-=-=\r\r");
            const std::string columns = std::string(red) + left("Rank", 3) + " " + green + left("Name", 21) + " " +
                                        magenta + left("Class", 10) + " " + yellow + left("Gang/Guild", 19) + " " +
                                        green + "      \r";
            runtime.append(columns);
            runtime.append(std::string(dark) + "=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-\r");
            runtime.append(normal);
        }

        void incrementWrap32(std::int32_t &value)
        {
            std::uint32_t bits = 0;
            std::memcpy(&bits, &value, sizeof bits);
            ++bits;
            std::memcpy(&value, &bits, sizeof value);
        }

        const TopTenEntry &physicalTopTenEntry(const TopTenList &list, std::int32_t index)
        {
            // The DLL indexes a fixed row buffer even when its logical count is zero.
            // The host vector retains represented stale rows. A zero row models slots
            // cleared by generate_top_list; prefix memory at negative indices is open.
            static const TopTenEntry empty{};
            return index >= 0 && static_cast<std::size_t>(index) < list.entries.size()
                       ? list.entries[static_cast<std::size_t>(index)]
                       : empty;
        }

        void appendMenuTopTenRow(const TopTenList &list, std::int32_t index, TopTenRuntime &runtime)
        {
            const auto &entry = physicalTopTenEntry(list, index);
            const bool emptyGang = entry.gangAt3E[0] == '\0';
            const std::string nameOfClass = className(entry.classAt3C, runtime);
            const std::string name = runtime.sprTopTen(entryName(entry));
            const std::string rankText = runtime.sprTopTen(std::to_string(index + 1));
            const std::string gang = emptyGang ? "None" : bounded(entry.gangAt3E, sizeof entry.gangAt3E);
            const std::string marker = bounded(entry.markerAt5C, sizeof entry.markerAt5C);
            std::string rankCell = rankText.substr(0, 3);
            if (rankCell.size() < 3)
            {
                rankCell.insert(0, 3 - rankCell.size(), ' ');
            }
            runtime.append(std::string(red) + rankCell + ". " + green + left(name, 21) + " " + magenta +
                           left(nameOfClass, 10) + " " + yellow + left(gang, 19) + " " + green + left(marker, 6) +
                           "\r");
        }

        void appendNextTopTenEntry(const TopTenList &list, std::int32_t index, bool experience, TopTenRuntime &runtime)
        {
            const auto &entry = physicalTopTenEntry(list, index);
            std::string marker;
            std::string amount;
            if (experience)
            {
                marker = runtime.sprTopTen(bounded(entry.markerAt5C, sizeof entry.markerAt5C));
                const auto billions = entry.experienceBillionsAt54;
                const auto remainder = entry.experienceRemainderAt58;
                amount = runtime.sprTopTen(billions == 0 ? std::to_string(remainder)
                                                         : std::to_string(billions) + zeroPad(remainder, 9));
            }
            const bool emptyGang = entry.gangAt3E[0] == '\0';
            const std::string nameOfClass = className(entry.classAt3C, runtime);
            const std::string name = runtime.sprTopTen(entryName(entry));

            std::int32_t rank = 0;
            if (runtime.topTenState(runtime.currentUser()).classFilterAt0C == 0)
            {
                rank = index;
                incrementWrap32(rank);
            }
            else
            {
                auto &state = runtime.topTenState(runtime.currentUser());
                rank = state.nextFilteredRankAt10;
                incrementWrap32(state.nextFilteredRankAt10);
            }
            const std::string rankText = runtime.sprTopTen(std::to_string(rank));
            const std::string gang = emptyGang ? "None" : bounded(entry.gangAt3E, sizeof entry.gangAt3E);
            std::string rankCell = rankText.substr(0, 3);
            if (rankCell.size() < 3)
            {
                rankCell.insert(0, 3 - rankCell.size(), ' ');
            }
            std::string row = std::string(red) + rankCell + ". " + green + left(name, 21) + " " + magenta +
                              left(nameOfClass, 10) + " " + yellow + left(gang, 19);
            if (experience)
            {
                row += std::string(" ") + green + left(amount, 12) + " " + magenta + left(marker, 6);
            }
            row += "\r";
            runtime.append(row);
        }

        void updateMutableFields(TopTenEntry &entry, const PlayerRecord &player, UpdateTopListServices &services)
        {
            services.formatField(entry.firstNameAt1E, player.name);
            services.formatField(entry.lastNameAt29, player.name + 11);
            entry.experienceBillionsAt54 = player.experienceBillions;
            entry.experienceRemainderAt58 = player.experienceRemainder;
            services.formatField(entry.markerAt5C, player.editedAt6FC == 0 ? "" : "EDITED");
        }

        void writePlayerEntry(TopTenEntry &entry, const PlayerRecord &player, UpdateTopListServices &services,
                              bool remainderAfterMarker)
        {
            services.formatField(entry.accountAt00, player.bbsName);
            services.formatField(entry.firstNameAt1E, player.name);
            services.formatField(entry.lastNameAt29, player.name + 11);
            entry.classAt3C = player.classId;
            services.formatField(entry.gangAt3E, player.gangNameAt6C8);
            entry.experienceBillionsAt54 = player.experienceBillions;
            if (!remainderAfterMarker)
            {
                entry.experienceRemainderAt58 = player.experienceRemainder;
            }
            services.formatField(entry.markerAt5C, player.editedAt6FC == 0 ? "" : "EDITED");
            if (remainderAfterMarker)
            {
                entry.experienceRemainderAt58 = player.experienceRemainder;
            }
        }

        void writeGeneratedEntry(TopTenEntry &entry, const PlayerRecord &player, bool edited,
                                 TopTenGenerationRuntime &runtime)
        {
            runtime.formatField(entry.accountAt00, player.bbsName);
            runtime.formatField(entry.firstNameAt1E, player.name);
            runtime.formatField(entry.lastNameAt29, player.name + 11);
            entry.classAt3C = player.classId;
            runtime.formatField(entry.gangAt3E, player.gangNameAt6C8);
            entry.experienceBillionsAt54 = player.experienceBillions;
            entry.experienceRemainderAt58 = player.experienceRemainder;
            runtime.formatField(entry.markerAt5C, edited ? "EDITED" : "");
            if (edited)
            {
                entry.markerAt5C[runtime.markerLength(entry.markerAt5C)] = '\0';
            }
        }

        void loadGeneratedCarry(const TopTenEntry &displaced, PlayerRecord &player, TopTenGenerationRuntime &runtime)
        {
            runtime.formatField(player.bbsName, displaced.accountAt00);
            runtime.formatField(player.name, displaced.firstNameAt1E);
            runtime.formatField(player.name + 11, displaced.lastNameAt29);
            player.classId = displaced.classAt3C;
            runtime.formatField(player.gangNameAt6C8, displaced.gangAt3E);
            player.experienceBillions = displaced.experienceBillionsAt54;
            player.experienceRemainder = displaced.experienceRemainderAt58;
        }

    } // namespace

    // 00433b4e.
    void display_only_topten(const TopTenList &list, TopTenRuntime &runtime)
    {
        appendMenuTopTenHeader(runtime);
        runtime.tell_user(runtime.currentUser());
        runtime.clrprf();
        const std::int32_t count = list.logicalCountAt64.value_or(static_cast<std::int32_t>(list.entries.size()));
        for (std::int32_t index = 0; index < 10 && index < count; ++index)
        {
            const auto &entry = physicalTopTenEntry(list, index);
            if (entry.classAt3C != 0)
            {
                appendMenuTopTenRow(list, index, runtime);
            }
            runtime.tell_user(runtime.currentUser());
            runtime.clrprf();
        }
    }

    // 00433ce7. One invocation consumes exactly one list slot.
    void display_next_topten(const TopTenList &list, TopTenRuntime &runtime)
    {
        // EBX in the original retains the initial index; every state lookup after
        // that reloads the imported user. The original does not check list count.
        const std::int32_t index = runtime.topTenState(runtime.currentUser()).indexAt08;
        const auto &entry = physicalTopTenEntry(list, index);
        if (entry.classAt3C != 0 && (runtime.topTenState(runtime.currentUser()).classFilterAt0C == 0 ||
                                     (runtime.topTenState(runtime.currentUser()).classFilterAt0C != 0 &&
                                      runtime.topTenState(runtime.currentUser()).classFilterAt0C == entry.classAt3C)))
        {
            appendNextTopTenEntry(list, index, runtime.experienceColumnEnabled(), runtime);
        }
        runtime.tell_user(runtime.currentUser());
        runtime.clrprf();
        incrementWrap32(runtime.topTenState(runtime.currentUser()).indexAt08.get());
        const std::int32_t currentIndex = runtime.topTenState(runtime.currentUser()).indexAt08;
        const std::int32_t currentLimit = runtime.topTenState(runtime.currentUser()).limitAt04;
        if (currentIndex >= currentLimit)
        {
            runtime.topTenState(runtime.currentUser()).flagsAt00 &= ~0x01U;
            runtime.setCurrentHostSubstate(0x82);
            runtime.prfPrompt(runtime.currentUser());
            runtime.tell_user(runtime.currentUser());
        }
    }

    // 00434037.
    void display_topten(std::int32_t requested, const TopTenList &list, TopTenRuntime &runtime)
    {
        appendInteractiveHeader(runtime);
        runtime.tell_user(runtime.currentUser());
        runtime.clrprf();
        runtime.topTenState(runtime.currentUser()).limitAt04 = std::min<std::int32_t>(
            requested, list.logicalCountAt64.value_or(static_cast<std::int32_t>(list.entries.size())));
        runtime.topTenState(runtime.currentUser()).indexAt08 = 0;
        runtime.topTenState(runtime.currentUser()).flagsAt00 |= 0x01U;
        runtime.topTenState(runtime.currentUser()).valueAt14 = 0;
        runtime.setCurrentHostSubstate(0x83);
        runtime.displayNextTopTenCommand(list);
    }

    void TopTenRuntime::displayTopTenCommand(int requested, const TopTenList &list)
    {
        display_topten(requested, list, *this);
    }

    void TopTenRuntime::displayTopGangsCommand(int requested, GangCache &gangs)
    {
        display_top_gangs(requested, gangs, *this);
    }

    void TopTenRuntime::displayNextTopTenCommand(const TopTenList &list)
    {
        display_next_topten(list, *this);
    }

    void TopTenRuntime::setCurrentHostSubstate(std::int32_t substate)
    {
        setHostSubstate(currentUser(), substate);
    }

    std::string TopTenRuntime::sprTopTen(std::string formatted)
    {
        return formatted;
    }

    // 00458891.
    std::uint32_t cmd_topten(PlayerRecord *player, const TopTenList &list, GangCache &gangs, RecordDatabase &database,
                             TopTenRuntime &runtime)
    {
        runtime.topTenState(runtime.currentUser()).classFilterAt0C = 0;
        if (!player)
        {
            return 0;
        }
        if (runtime.argumentCount() == 2)
        {
            ClassRecord record{};
            database.dfaSetBlk(RecordTable::profession);
            bool found = database.dfaStepLock(&record, sizeof record, 0x21, 0);
            while (found)
            {
                if (runtime.sameto(runtime.argument(1), record.name) != 0)
                {
                    runtime.topTenState(runtime.currentUser()).classFilterAt0C = record.number;
                    runtime.topTenState(runtime.currentUser()).nextFilteredRankAt10 = 1;
                }
                found = database.dfaStepLock(&record, sizeof record, 0x18, 0);
            }
            database.dfaRstBlk();
        }

        if (runtime.argumentCount() == 1)
        {
            runtime.displayTopTenCommand(10, list);
            return 2;
        }
        if (runtime.argumentCount() < 2)
        {
            return 0;
        }
        if (runtime.argumentCount() == 3)
        {
            if (runtime.sameto(runtime.argument(1), "gangs") != 0)
            {
                if (runtime.atol(runtime.argument(2)) > runtime.maximumTopCount() && !runtime.canExceedTopLimit())
                {
                    runtime.displayTopGangsCommand(runtime.maximumTopCount(), gangs);
                }
                else
                {
                    runtime.displayTopGangsCommand(runtime.atol(runtime.argument(2)), gangs);
                }
            }
            else if (runtime.sameto(runtime.argument(2), "gangs") != 0)
            {
                if (runtime.atol(runtime.argument(1)) > runtime.maximumTopCount() && !runtime.canExceedTopLimit())
                {
                    runtime.displayTopGangsCommand(runtime.maximumTopCount(), gangs);
                }
                else
                {
                    runtime.displayTopGangsCommand(runtime.atol(runtime.argument(1)), gangs);
                }
            }
            return 1;
        }
        if (runtime.topTenState(runtime.currentUser()).classFilterAt0C != 0)
        {
            runtime.displayTopTenCommand(runtime.maximumTopCount(), list);
            return 2;
        }
        if (runtime.sameto(runtime.argument(1), "gangs") != 0)
        {
            runtime.displayTopGangsCommand(10, gangs);
            return 1;
        }
        if (runtime.atol(runtime.argument(1)) < 1)
        {
            return 0;
        }
        if (runtime.atol(runtime.argument(1)) > runtime.maximumTopCount() && !runtime.canExceedTopLimit())
        {
            runtime.displayTopTenCommand(runtime.maximumTopCount(), list);
        }
        else
        {
            runtime.displayTopTenCommand(runtime.atol(runtime.argument(1)), list);
        }
        return 2;
    }

    void TopTenPlayerScan::formatEditedMarker(char *target, bool edited)
    {
        std::sprintf(target, "%s", edited ? "EDITED" : "");
    }

    // 00476fb8. The native count is snapshotted from row zero before any DFA
    // callback. The player buffer is one reused stack object. Its address cannot
    // equal a physical cached row in the normal global-list caller, so the marker
    // writes remain unreachable there; retain the comparison and formatter path.
    void update_edit(TopTenList &list, TopTenPlayerScan &players)
    {
        const std::int32_t topCount = list.logicalCountAt64.value_or(static_cast<std::int32_t>(list.entries.size()));
        players.setPlayerBlock();
        const auto recordCount = players.playerRecordCount();
        if (!players.playerBlockPresent() || !players.beginPlayerNameOrder())
        {
            return;
        }
        PlayerRecord player{};
        for (std::int32_t recordIndex = 0; recordIndex < recordCount; ++recordIndex)
        {
            const auto position = players.absolutePlayerPosition();
            players.lockCurrentPlayerAt(position, player);
            if ((player.flagsAt700 & 0x4000u) == 0 && topCount > 0)
            {
                for (std::int32_t rowIndex = 0; rowIndex < topCount; ++rowIndex)
                {
                    // A malformed count can address outside the host vector;
                    // only represented physical rows have mutable storage here.
                    if (static_cast<std::size_t>(rowIndex) >= list.entries.size())
                    {
                        continue;
                    }
                    auto &entry = list.entries[static_cast<std::size_t>(rowIndex)];
                    if (players.samePlayerBufferAsRow(player, entry))
                    {
                        players.formatEditedMarker(entry.markerAt5C, player.editedAt6FC != 0);
                    }
                }
            }
            players.advancePlayerPosition();
        }
    }

    void TopTenGenerationRuntime::clearPlayerBuffer(PlayerRecord &player)
    {
        std::memset(&player, 0, sizeof player);
    }

    void TopTenGenerationRuntime::clearDisplacedRow(TopTenEntry &row)
    {
        std::memset(&row, 0, sizeof row);
    }

    TopTenEntry TopTenGenerationRuntime::blankTopTenRow()
    {
        return {};
    }

    void TopTenGenerationRuntime::formatEmpty(char *destination)
    {
        std::sprintf(destination, "%s", "");
    }

    void TopTenGenerationRuntime::formatField(char *destination, const char *source)
    {
        std::sprintf(destination, "%s", source);
    }

    int TopTenGenerationRuntime::compareEdited(const char *marker)
    {
        return std::strcmp(marker, "EDITED");
    }

    std::size_t TopTenGenerationRuntime::markerLength(const char *marker)
    {
        return std::strlen(marker);
    }

    void TopTenGenerationRuntime::logRestructuredPlayerName(const PlayerRecord &player)
    {
        logRestructuredPlayer(player);
    }

    void TopTenGenerationRuntime::logRestructuredPlayerExperience(const PlayerRecord &)
    {
    }

    // 004770b1. The root fills all 100 physical rows before its DFA calls, then
    // carries each displaced row through descending experience insertion.
    void generate_top_list(TopTenList &list, TopTenGenerationRuntime &players)
    {
        PlayerRecord candidate{};
        TopTenEntry displaced{};
        TopTenEntry blank = players.blankTopTenRow();
        players.openTopTenLogForRewrite();
        players.clearPlayerBuffer(candidate);
        players.clearDisplacedRow(displaced);
        players.formatEmpty(blank.accountAt00);
        players.formatEmpty(blank.firstNameAt1E);
        players.formatEmpty(blank.lastNameAt29);
        blank.classAt3C = 0;
        players.formatEmpty(blank.gangAt3E);
        blank.experienceBillionsAt54 = 0;
        blank.experienceRemainderAt58 = 0;
        players.formatEmpty(blank.markerAt5C);
        list.entries.assign(100, blank);
        players.setPlayerBlock();
        const std::int32_t recordCount = players.playerRecordCount();
        list.entries[0].scratchAt64 = static_cast<std::uint32_t>(recordCount);
        list.logicalCountAt64 = recordCount;

        if (players.playerBlockPresent() && players.beginPlayerNameOrder() && recordCount > 0)
        {
            for (std::int32_t recordIndex = 0; recordIndex < recordCount; ++recordIndex)
            {
                const auto position = players.absolutePlayerPosition();
                players.lockCurrentPlayerAt(position, candidate);
                if ((candidate.flagsAt700 & 0x4000u) != 0)
                {
                    --list.entries[0].scratchAt64;
                    list.logicalCountAt64 = static_cast<std::int32_t>(list.entries[0].scratchAt64);
                    players.advancePlayerPosition();
                    continue;
                }

                bool edited = candidate.editedAt6FC != 0;
                players.flushTopTenLog();
                if ((candidate.flagsAt7D4 & 0x2000u) == 0)
                {
                    restructure_experience(&candidate);
                    players.logRestructuredPlayerName(candidate);
                    players.logRestructuredPlayerExperience(candidate);
                    players.flushTopTenLog();
                    players.updateCurrentPlayer(candidate);
                }

                for (auto &entry : list.entries)
                {
                    enum class InsertionReason
                    {
                        none,
                        higherBillions,
                        higherRemainder,
                        equalExperience,
                    };
                    InsertionReason reason = InsertionReason::none;
                    if (entry.experienceBillionsAt54 < candidate.experienceBillions)
                    {
                        reason = InsertionReason::higherBillions;
                    }
                    else if (entry.experienceBillionsAt54 == candidate.experienceBillions)
                    {
                        if (entry.experienceRemainderAt58 < candidate.experienceRemainder)
                        {
                            reason = InsertionReason::higherRemainder;
                        }
                        else if (entry.experienceRemainderAt58 == candidate.experienceRemainder)
                        {
                            reason = InsertionReason::equalExperience;
                        }
                    }
                    if (reason == InsertionReason::none)
                    {
                        continue;
                    }

                    if (recordIndex == 0)
                    {
                        writeGeneratedEntry(entry, candidate, edited, players);
                        break;
                    }

                    displaced = entry;
                    writeGeneratedEntry(entry, candidate, edited, players);
                    loadGeneratedCarry(displaced, candidate, players);
                    const bool displacedWasEdited = players.compareEdited(displaced.markerAt5C) == 0;
                    if (reason == InsertionReason::equalExperience)
                    {
                        edited = displacedWasEdited;
                    }
                    else if (!displacedWasEdited)
                    {
                        // The two strict-greater branches only clear this flag.
                        // An EDITED displaced row inherits the prior candidate's
                        // flag instead of setting it, matching 0047753e/00477818.
                        edited = false;
                    }
                    displaced = blank;
                }
                players.advancePlayerPosition();
            }
        }

        std::int32_t liveCount = 0;
        std::memcpy(&liveCount, &list.entries[0].scratchAt64, sizeof liveCount);
        if (liveCount > 100)
        {
            liveCount = 100;
            list.entries[0].scratchAt64 = 100;
        }
        list.logicalCountAt64 = liveCount;
        // The original keeps all 100 physical slots after generation, including
        // the blank work rows beyond its signed logical count.
    }

    // 00477b4f. The scan does not stop at the first duplicate account; the final
    // matching row is removed. Later entries shift down before the last row is
    // zeroed and the native count is decremented.
    TopTenEntry RemoveRerollServices::blankRow()
    {
        return {};
    }

    void RemoveRerollServices::formatEmpty(char *destination)
    {
        destination[0] = '\0';
    }

    int RemoveRerollServices::compareAccount(const char *row, const char *account)
    {
        return std::strcmp(row, account);
    }

    bool remove_reroll(int user, TopTenList &list, PlayerRecords &players)
    {
        RemoveRerollServices services;
        return remove_reroll(user, list, players, services);
    }

    bool remove_reroll(int user, TopTenList &list, PlayerRecords &players, RemoveRerollServices &services)
    {
        // Native ESI snapshots the signed DWORD at physical row zero +0x64.
        const bool representedPhysicalRows = list.logicalCountAt64.has_value();
        const std::int32_t count = list.logicalCountAt64.value_or(static_cast<std::int32_t>(list.entries.size()));
        if (!representedPhysicalRows && !list.entries.empty())
        {
            list.entries[0].scratchAt64 = static_cast<std::uint32_t>(count);
        }

        TopTenEntry blank = services.blankRow();
        services.formatEmpty(blank.accountAt00);
        services.formatEmpty(blank.firstNameAt1E);
        services.formatEmpty(blank.lastNameAt29);
        blank.classAt3C = 0;
        services.formatEmpty(blank.gangAt3E);
        blank.experienceBillionsAt54 = 0;
        blank.experienceRemainderAt58 = 0;
        services.formatEmpty(blank.markerAt5C);

        if (user < 0 || count < 0)
        {
            return false;
        }
        const auto *player = players.get_player(user);
        if (!player)
        {
            return false;
        }

        std::int32_t match = -1;
        for (std::int32_t index = 0; index < count; ++index)
        {
            if (services.compareAccount(physicalTopTenEntry(list, index).accountAt00, player->bbsName) == 0)
            {
                match = index;
            }
        }
        if (match >= 0)
        {
            for (std::int32_t index = match; index < count - 1; ++index)
            {
                if (static_cast<std::size_t>(index + 1) < list.entries.size())
                {
                    list.entries[static_cast<std::size_t>(index)] = list.entries[static_cast<std::size_t>(index + 1)];
                }
            }
            if (static_cast<std::size_t>(count - 1) < list.entries.size())
            {
                list.entries[static_cast<std::size_t>(count - 1)] = blank;
            }

            // This is a live decrement of row0+0x64 after the row copies, not
            // snapshotCount-1. Removing row zero can replace the count word.
            std::uint32_t live = list.entries.empty()
                                     ? static_cast<std::uint32_t>(list.logicalCountAt64.value_or(count))
                                     : list.entries[0].scratchAt64;
            --live;
            if (!list.entries.empty())
            {
                list.entries[0].scratchAt64 = live;
            }
            std::int32_t signedLive = 0;
            std::memcpy(&signedLive, &live, sizeof signedLive);
            list.logicalCountAt64 = signedLive;
            if (!representedPhysicalRows && !list.entries.empty())
            {
                list.entries.pop_back();
            }
        }
        return true;
    }

    int UpdateTopListServices::compareAccount(const char *row, const char *account)
    {
        return std::strcmp(row, account);
    }

    void UpdateTopListServices::formatField(char *destination, const char *source)
    {
        std::sprintf(destination, "%s", source);
    }

    // 00477c79. The DLL reads one row on either side while moving an entry. At
    // physical row 100, those bytes are the per-terminal DWORD array at 00493DE0.
    // The offset working array preserves the original row arithmetic, with the
    // adjacent bytes copied into it when the host has the complete 100-row cache.
    bool update_top_list(int user, TopTenList &list, PlayerRecords &players)
    {
        UpdateTopListServices services;
        return update_top_list(user, list, players, services);
    }

    bool update_top_list(int user, TopTenList &list, PlayerRecords &players, UpdateTopListServices &services)
    {
        const std::int32_t initialCount =
            list.logicalCountAt64.value_or(static_cast<std::int32_t>(list.entries.size()));
        if (user < 0 || initialCount < 0)
        {
            return false;
        }
        const auto *player = players.get_player(user);
        if (!player)
        {
            return false;
        }

        std::int32_t count = initialCount;
        const std::size_t physicalSize = list.entries.size();
        std::vector<TopTenEntry> storage(std::max<std::size_t>(static_cast<std::size_t>(count) + 4, physicalSize + 3),
                                         TopTenEntry{});
        const auto row = [&](std::int32_t index) -> TopTenEntry &
        {
            // Logical row -1 is the leading sentinel at storage[0].
            return storage[static_cast<std::size_t>(index + 1)];
        };
        for (std::size_t index = 0; index < physicalSize; ++index)
        {
            row(static_cast<std::int32_t>(index)) = list.entries[index];
        }
        const bool sharedAdjacentRows = physicalSize == 100 && count >= 99;
        if (sharedAdjacentRows)
        {
            const auto *adjacent = reinterpret_cast<const std::uint8_t *>(list.terminalScratchAt493DE0.data());
            for (std::int32_t index = 100; index < 103 && static_cast<std::size_t>(index + 1) < storage.size(); ++index)
            {
                std::memcpy(&row(index), adjacent + (index - 100) * sizeof(TopTenEntry), sizeof(TopTenEntry));
            }
        }
        row(0).scratchAt64 = static_cast<std::uint32_t>(count);

        bool found = false;
        bool stopAfterMove = false;
        bool moveDown = false;
        for (std::int32_t index = 0; index < count; ++index)
        {
            if (services.compareAccount(row(index).accountAt00, player->bbsName) != 0)
            {
                continue;
            }
            updateMutableFields(row(index), *player, services);
            found = true;
            break;
        }

        for (int pass = 0; pass < 2; ++pass)
        {
            if (found)
            {
                std::int32_t index = count;
                for (; index > 0; --index)
                {
                    auto &current = row(index);
                    if (services.compareAccount(current.accountAt00, player->bbsName) != 0)
                    {
                        continue;
                    }

                    auto &previous = row(index - 1);
                    if (previous.experienceBillionsAt54 < current.experienceBillionsAt54)
                    {
                        if (current.experienceBillionsAt54 < row(index - 2).experienceBillionsAt54)
                        {
                            stopAfterMove = true;
                        }
                        std::swap(previous, current);
                        if (stopAfterMove)
                        {
                            break;
                        }
                        continue;
                    }

                    if (current.experienceBillionsAt54 < row(index + 1).experienceBillionsAt54)
                    {
                        moveDown = true;
                        break;
                    }
                    if (current.experienceBillionsAt54 != previous.experienceBillionsAt54)
                    {
                        continue;
                    }
                    if (previous.experienceRemainderAt58 < current.experienceRemainderAt58)
                    {
                        if (current.experienceRemainderAt58 < row(index - 2).experienceRemainderAt58)
                        {
                            stopAfterMove = true;
                        }
                        std::swap(previous, current);
                        if (stopAfterMove)
                        {
                            break;
                        }
                    }
                    else if (current.experienceRemainderAt58 < row(index + 1).experienceRemainderAt58)
                    {
                        moveDown = true;
                        break;
                    }
                }

                if (moveDown && count > 0)
                {
                    for (index = 0; index < count; ++index)
                    {
                        auto &current = row(index);
                        if (services.compareAccount(current.accountAt00, player->bbsName) != 0)
                        {
                            continue;
                        }
                        auto &next = row(index + 1);
                        if (current.experienceBillionsAt54 < next.experienceBillionsAt54)
                        {
                            if (current.experienceBillionsAt54 < row(index + 2).experienceBillionsAt54)
                            {
                                stopAfterMove = true;
                            }
                            std::swap(current, next);
                            if (stopAfterMove)
                            {
                                break;
                            }
                        }
                        else if (current.experienceBillionsAt54 == next.experienceBillionsAt54 &&
                                 current.experienceRemainderAt58 < next.experienceRemainderAt58)
                        {
                            if (current.experienceRemainderAt58 < row(index + 2).experienceRemainderAt58)
                            {
                                stopAfterMove = true;
                            }

                            const TopTenEntry savedNext = next;
                            // TODO: fix after compatibility validation. The DLL's
                            // 0047800d copy source is the constant row 1 rather
                            // than the current row. For index != 1 this duplicates
                            // row 1 and discards the updated player row.
                            next = row(1);
                            current = savedNext;
                            if (stopAfterMove)
                            {
                                break;
                            }
                        }
                    }
                }
            }
            else
            {
                auto &insertion = row(count);
                const bool higherBillions = insertion.experienceBillionsAt54 < player->experienceBillions;
                const bool equalBillions = insertion.experienceBillionsAt54 == player->experienceBillions;
                const bool higherRemainder = insertion.experienceRemainderAt58 < player->experienceRemainder;
                if (higherBillions || (equalBillions && higherRemainder))
                {
                    if (count < 99)
                    {
                        const TopTenEntry displaced = insertion;
                        writePlayerEntry(insertion, *player, services, !higherBillions);
                        ++count;
                        row(count) = displaced;
                        if (higherBillions)
                        {
                            // 00478177 stores the new count in row zero only on the billions path; the remainder
                            // path leaves it for the final store, so a displaced row zero keeps the old count.
                            row(0).scratchAt64 = static_cast<std::uint32_t>(count);
                        }
                    }
                    else
                    {
                        writePlayerEntry(insertion, *player, services, false);
                    }
                    found = true;
                }
                else if (equalBillions)
                {
                    // Native 004784a0 sets the found flag even when the low part
                    // is not high enough to insert the player.
                    found = true;
                }
            }
        }

        row(0).scratchAt64 = static_cast<std::uint32_t>(count);
        // At count 99 the DLL writes the work slot without incrementing the
        // logical count. Row 100 and later are adjacent terminal scratch bytes,
        // not extra cache rows, when the host has the complete 100-row cache.
        const std::size_t representedRows = static_cast<std::size_t>(count) + (count >= 99 ? 1u : 0u);
        list.entries.resize(
            std::max(physicalSize, sharedAdjacentRows ? std::min<std::size_t>(representedRows, 100) : representedRows));
        for (std::size_t index = 0; index < list.entries.size(); ++index)
        {
            list.entries[index] = row(static_cast<std::int32_t>(index));
        }
        if (sharedAdjacentRows)
        {
            auto *adjacent = reinterpret_cast<std::uint8_t *>(list.terminalScratchAt493DE0.data());
            for (std::int32_t index = 100; index < 103 && static_cast<std::size_t>(index + 1) < storage.size(); ++index)
            {
                std::memcpy(adjacent + (index - 100) * sizeof(TopTenEntry), &row(index), sizeof(TopTenEntry));
            }
        }
        list.logicalCountAt64 = count;
        return true;
    }

} // namespace wccmmud

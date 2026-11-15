#include "world_runtime.hpp"
#include "target_search_diagnostics.hpp"
#include "original_ability_names.hpp"
#include "host_buffer_statistics.hpp"
#include "ini_settings_methods.hpp"
#include "host_date.hpp"
#include "content_checkpoint.hpp"
#include "equipment_methods.hpp"
#include "monster_methods.hpp"
#include "hide_command_methods.hpp"
#include "inventory_runtime.hpp"
#include "item_owner_methods.hpp"
#include "item_charge_methods.hpp"
#include "shop_command_methods.hpp"
#include "economy_methods.hpp"
#include "misc_methods.hpp"
#include "cast_command_methods.hpp"
#include "diagnostic_methods.hpp"
#include "no_target_cast_methods.hpp"
#include "spell_effect_methods.hpp"
#include "use_command_methods.hpp"
#include "player_listing_methods.hpp"
#include "utility_methods.hpp"
#include <cstdio>
#include "get_command_methods.hpp"
#include "main_command_parser.hpp"
#include "room_item_runtime.hpp"
#include "scheduler_methods.hpp"
#include "simple_command_methods.hpp"
#include "status_runtime.hpp"
#include "state_archive.hpp"
#include "combat_status_methods.hpp"
#include "command_input.hpp"
#include "native_dependency.hpp"
#include "lifecycle_command_runtime.hpp"
#include "quarter4_command_runtime.hpp"
#include "room_command_runtime.hpp"
#include "spell_output_runtime.hpp"
#include "cold_start_monster_state.hpp"
#include "use_no_target_methods.hpp"
#include "sqlite_record_reader.hpp"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <set>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace wccmmud::runtime
{
    namespace
    {
        std::string lower(std::string s)
        {
            for (auto &c : s)
            {
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            return s;
        }

        class WorldEvilMemory final : public EvilEntryMemory
        {
            public:
                explicit WorldEvilMemory(WorldRuntime &world) : world_(world)
                {
                }

                EvilEntry *allocateZeroed() override
                {
                    return world_.allocateEvilEntry();
                }

                void release(EvilEntry *node) override
                {
                    world_.releaseEvilEntry(node);
                }

            private:
                WorldRuntime &world_;
        };

        class WorldMonsterQuickReferences final : public MonsterQuickReferenceStore
        {
            public:
                explicit WorldMonsterQuickReferences(WorldRuntime &world) : world_(world)
                {
                }

                KnownMonsterRecord &argumentBuffer() override
                {
                    return world_.monsterQuickReferenceArgumentBuffer;
                }

                void writeOutsideQuickReferenceTable(MonsterQuickReference *, std::uint32_t, std::uint32_t) override
                {
                    throw NativeDependencyError("Quick-reference native heap write requires a mapped provider");
                }

                void selectKnownMonsterTable() override
                {
                    world_.dfaSetBlk(RecordTable::knownMonster);
                }

                bool stepKnownMonster(KnownMonsterRecord &record, std::uint16_t operation) override
                {
                    return world_.dfaStepLock(&record, sizeof record, operation, 0);
                }

                void resetSelectedTable() override
                {
                    world_.dfaRstBlk();
                }

            private:
                WorldRuntime &world_;
        };

        class ColdStartOwnerLog final : public ItemOwnerLog
        {
            public:
                bool itemOwnerLoggingEnabled() const override
                {
                    return false;
                }

                void logItemOwner(std::string_view) override
                {
                }
        };
    } // namespace

    EvilEntry *WorldRuntime::allocateEvilEntry()
    {
        evilNodes.push_back(std::make_unique<EvilEntry>());
        return evilNodes.back().get();
    }

    void WorldRuntime::releaseEvilEntry(EvilEntry *node)
    {
        const auto found =
            std::find_if(evilNodes.begin(), evilNodes.end(), [node](const auto &entry) { return entry.get() == node; });
        if (found == evilNodes.end())
        {
            throw std::logic_error("Unknown native evil timer node");
        }
        evilNodes.erase(found);
    }

    void WorldRuntime::releaseUniqueMonsterNumberNode(std::uintptr_t)
    {
        // The native method has already popped owned storage, or retained its
        // singleton orphan. Providers may observe this event; never raw-free it.
    }

    void WorldRuntime::decrementEvilTimers(int user)
    {
        WorldEvilMemory memory(*this);
        decrement_evil_timers(user, evil.entries, memory);
    }

    void WorldRuntime::loadSourceMessageRecords()
    {
        std::vector<std::uint8_t> bytes;
        std::uint64_t count = 0;
        std::string error;
        if (!readSqliteRecords(data.directory() / "wccmsg2.db", sizeof(MessageRecord), bytes, count, error))
        {
            throw std::runtime_error(error);
        }
        auto &rows = records_[RecordTable::message];
        rows.clear();
        for (std::size_t offset = 0; offset < bytes.size(); offset += sizeof(MessageRecord))
        {
            rows.emplace_back(bytes.begin() + offset, bytes.begin() + offset + sizeof(MessageRecord));
        }
    }

    bool WorldRuntime::hasMessageRecord(std::uint32_t number) const
    {
        const auto found = records_.find(RecordTable::message);
        if (found == records_.end())
        {
            return false;
        }
        for (const auto &row : found->second)
        {
            std::uint32_t id = 0;
            if (row.size() < sizeof id)
            {
                continue;
            }
            std::memcpy(&id, row.data(), sizeof id);
            if (id == number)
            {
                return true;
            }
        }
        return false;
    }

    WorldRuntime::WorldRuntime(const DatStore &d)
        : settings(RuntimeSettings::load(std::getenv("WCCMMUD_WORLD_SETTINGS")
                                             ? std::filesystem::u8path(std::getenv("WCCMMUD_WORLD_SETTINGS"))
                                             : std::filesystem::path{})),
          content(d), messageTable(*this, writes), messages(30, messageTable),
          bankbooks(settings.bankbookMaximumSlot, *this, writes, *this),
          gangs(settings.gangMaximumSlot, *this, writes, *this),
          monsterCache(settings.monsterMaximumSlot, *this, writes), roomCache(settings.roomMaximumSlot, *this, writes),
          itemCache(settings.itemMaximumSlot, *this, writes), spellCache(settings.spellMaximumSlot, *this, writes),
          raceCache(settings.raceMaximumSlot, *this, writes), classCache(settings.classMaximumSlot, *this, writes),
          knownMonsterCache(settings.knownMonsterMaximumSlot, *this, writes),
          shopCache(settings.shopMaximumSlot, *this, writes), data(d), rooms_(d)
    {
        packedTimeClock = []
        {
            const auto timestamp = std::time(nullptr);
            const auto *local = std::localtime(&timestamp);
            if (!local)
            {
                throw NativeDependencyError("Host packed-time conversion failed");
            }
            return packHostTime(*local);
        };
        monsterCycleStartMinutes = packed_time_to_minutes(packedTimeNow());
        // Original data global 00482D0C is initialized to five; CONFIGURE MINWAIT
        // writes the same live value used by generate_monster.
        sysop.regenerationMinutes = 5;
        // Both fields model DLL byte 00482D99 after WG option 0x40 is loaded.
        sysop.lightningAnyAlignment = settings.sysopLightningAllPlayers ? 1 : 0;
        loadSourceMessageRecords();
        loadSourceContentRecords();
        content.bindCaches(itemCache, spellCache, raceCache, classCache, knownMonsterCache);
        content.bindTextBlockBuffers(textBuffers);
        // reload__wccmmud resolves ENABLAWF once, then clears its byte in mode2.
        // Later addon changes to the tournament byte do not re-read that option.
        if (settings.combatRoomPolicy == 2)
        {
            settings.askLawfulAlignment = false;
        }
        deathSettings.normalStartRoom = settings.normalStartRoom;
        deathSettings.evilStartRoom = settings.evilStartRoom;
        deathSettings.lethalHealthThreshold = settings.lethalHealthThreshold;
        deathSettings.arenaRescueEnabled = settings.arenaRescueEnabled;
        deathSettings.preserveExperienceOnReroll = settings.preserveExperienceOnReroll;
        polling.savePeriodMultiplier = settings.pollSaveMultiplier;
        background.minimumDatabaseWritesPerCycle = static_cast<std::uint32_t>(settings.pollSaveMultiplier);
        mediumMilliseconds = settings.mediumSeconds * 1000;
        slowMilliseconds = settings.slowSeconds * 1000;
        energyMilliseconds = settings.energySeconds * 1000;
        exits.tickInterval = settings.exitSeconds;
        bankbooks.maximumAccountBalance = settings.maximumBankBalance;
        ini.expInTopGang = settings.expInTopGang;
        ini.kidGloves = settings.kidGloves;
        ini.blankLastNameAllowed = settings.blankLastNameAllowed;
        ini.sysLogDeaths = settings.sysLogDeaths;
        ini.trackLimited = settings.trackLimited;
        if (settings.mudLogFile.size() >= ini.logFile.size())
        {
            throw std::invalid_argument("logging.mud_log_file exceeds the native 99-byte path limit");
        }
        std::memcpy(ini.logFile.data(), settings.mudLogFile.c_str(), settings.mudLogFile.size() + 1);
        nativeLog.mmLogPath = settings.mudLogFile;
        evil.gameMode = settings.combatRoomPolicy;
        evil.restrictedLifestyleRules = settings.combatRoomPolicy != 2 && settings.restrictedLifestyleRules;
        std::vector<std::uint8_t> actionBytes;
        std::uint64_t actionCount = 0;
        std::string actionError;
        if (!readSqliteRecords(data.directory() / "wccacts2.db", sizeof(ActionRecord), actionBytes, actionCount,
                               actionError))
        {
            throw std::runtime_error(actionError);
        }
        for (std::size_t offset = 0; offset < actionBytes.size(); offset += sizeof(ActionRecord))
        {
            ActionRecord action{};
            std::memcpy(&action, actionBytes.data() + offset, sizeof action);
            actionRecords.push_back(action);
        }
        WorldMonsterQuickReferences quickReferences(*this);
        load_monster_quickreferences(monsterQuickReferences, quickReferences);
        if (!get_room_data(deathSettings.normalStartRoom, 1) || !get_room_data(deathSettings.evilStartRoom, 1))
        {
            throw std::runtime_error("Configured respawn room is missing from the content");
        }
        // The imported owner table/counts belong to the old running game. A fresh
        // world starts with only the stock room placements, registered by the native
        // owner helper so their item counts and owner rows agree. restore() replaces
        // these startup rows with a saved local checkpoint when one exists.
        ColdStartOwnerLog ownerLog;
        for (const auto &placement : data.stockPlacedRoomItems())
        {
            auto *item = const_cast<ItemRecord *>(content.get_item_data(placement.item));
            if (!item)
            {
                throw std::runtime_error("Stock room placement refers to a missing item");
            }
            if (item->gameLimit != 0 && !add_logical_to_room(item, placement.map, placement.room, *this, ownerLog))
            {
                throw std::runtime_error("Stock limited-item placement exceeds its game limit");
            }
        }
    }

    void WorldRuntime::mudLog(std::string_view line)
    {
        const auto message = std::string(line);
        MMLog(nativeLog, nativeLogRuntime, "%s", message.c_str());
    }

    CurrencyNames WorldRuntime::currencyNames() const
    {
        CurrencyNames names;
        // reload__wccmmud's option 23h is copied to both tables, with no pluralization.
        names.singular[4] = settings.userCurrencyName.c_str();
        names.plural[4] = settings.userCurrencyName.c_str();
        return names;
    }

    RoomRecord *WorldRuntime::get_room_data(std::uint32_t room, std::uint32_t map)
    {
        return roomCache.get(room, map);
    }

    ShopRecord *WorldRuntime::get_shop_data(std::uint32_t n)
    {
        return shopCache.get(n);
    }

    const MonsterRecord *WorldRuntime::get_monster_data(std::uint32_t number)
    {
        return activeMonsterForUpdate(number);
    }

    MonsterRecord *WorldRuntime::activeMonsterForUpdate(std::uint32_t number)
    {
        return monsterCache.get(number);
    }

    std::vector<std::uint32_t> WorldRuntime::activeMonsterNumbers() const
    {
        std::vector<std::uint32_t> numbers;
        numbers.reserve(monsters_.size());
        for (const auto &[number, monster] : monsters_)
        {
            numbers.push_back(number);
        }
        return numbers;
    }

    int WorldRuntime::eraseActiveMonster(std::uint32_t number)
    {
        class DeletionLog final : public MonsterDeletionLog
        {
            public:
                explicit DeletionLog(WorldRuntime &world) : world_(world)
                {
                }

                void log(std::string_view text) override
                {
                    world_.mudLog(text);
                }

            private:
                WorldRuntime &world_;
        } log(*this);

        return delete_monster(number, monsterCache, *this, log);
    }

    const KnownMonsterRecord *WorldRuntime::get_known_monster_data(std::uint32_t number)
    {
        return content.get_known_monster_data(number);
    }

    std::int16_t WorldRuntime::sameto(const char *a, const char *b)
    {
        if (!a || !b)
        {
            return 0; // Host guard; original SAMETO requires valid pointers.
        }
        auto q = lower(a);
        auto t = lower(b);
        // source33/SRC/api/gcommlib/SAMETO.C succeeds at the short terminator,
        // including an empty short string. Argument validation belongs to callers.
        return t.compare(0, q.size(), q) == 0;
    }

    std::int16_t WorldRuntime::sameas(const char *a, const char *b)
    {
        return lower(a ? a : "") == lower(b ? b : "");
    }

    const char *WorldRuntime::skpwrd(const char *s)
    {
        // GCOMMLIB/SKPWRD.C stops on a literal space and leaves it for skpwht.
        while (*s && *s != ' ')
        {
            ++s;
        }
        return s;
    }

    const char *WorldRuntime::skpwht(const char *s)
    {
        while (*s == ' ')
        {
            ++s;
        }
        return s;
    }

    void WorldRuntime::dfaSetBlk(RecordTable t)
    {
        // source33 VCPROJ/GCOMMLIB/dfaapi.cpp:151 stacks dfablk pointers, not
        // snapshots of their position blocks. Reselecting a file does not rewind it.
        cursors_[cursor_.table] = cursor_;
        stack_.push_back(cursor_.table);
        const auto found = cursors_.find(t);
        cursor_ = found == cursors_.end() ? Cursor{t, 0} : found->second;
    }

    void WorldRuntime::dfaRstBlk()
    {
        if (stack_.empty())
        {
            throw std::logic_error("Unbalanced native selected-block stack");
        }
        cursors_[cursor_.table] = cursor_;
        cursor_ = cursors_.at(stack_.back());
        stack_.pop_back();
    }

    void WorldRuntime::positionGangRecord(std::size_t position, int keyNumber)
    {
        const auto &row = records_[RecordTable::gang].at(position);
        cursor_.position = position;
        cursor_.gangPhysicalValid = cursor_.gangWritable = cursor_.gangLogicalValid = true;
        cursor_.gangLogicalKeyNumber = keyNumber;
        cursor_.gangKeyBuffer = GangIndex::key(row, keyNumber);
        cursor_.gangLogicalSequence = gangIndex_.sequence.at(position);
    }

    bool WorldRuntime::acquireGangRecord(void *record, std::size_t size, const void *key, std::size_t keySize,
                                         int operation, int lock)
    {
        const int keyNumber = cursor_.keyNumber;
        GangIndex::requireKey(keyNumber);
        const bool keyOnly = operation >= 55 && operation <= 63;
        if (keyOnly)
        {
            operation -= 50;
        }
        if (operation < 5 || operation > 13)
        {
            throw std::runtime_error("Unsupported gang index operation");
        }
        auto &rows = records_[RecordTable::gang];
        const auto ordered = gangIndex_.ordered(rows, keyNumber);
        Bytes sought;
        if (operation >= 5 && operation <= 11 && operation != 6 && operation != 7)
        {
            if (key)
            {
                const auto length = keyNumber == 0 ? 20u : 4u;
                if (keySize < length)
                {
                    throw std::runtime_error("Gang lookup key too short");
                }
                const auto *p = static_cast<const unsigned char *>(key);
                sought.assign(p, p + length);
            }
            else
            {
                sought = cursor_.gangKeyBuffer;
            }
        }
        if ((operation == 6 || operation == 7) &&
            (!cursor_.gangLogicalValid || cursor_.gangLogicalKeyNumber != keyNumber))
        {
            throw std::runtime_error("Gang index positioning missing or key changed");
        }
        std::size_t selected = rows.size();
        for (const auto position : ordered)
        {
            bool match = operation == 12 || operation == 13;
            if (!match)
            {
                auto cmp =
                    GangIndex::compare(GangIndex::key(rows[position], keyNumber),
                                       operation == 6 || operation == 7 ? cursor_.gangKeyBuffer : sought, keyNumber);
                if ((operation == 6 || operation == 7) && cmp == 0)
                {
                    const auto sequence = gangIndex_.sequence[position];
                    cmp = sequence < cursor_.gangLogicalSequence ? -1 : sequence > cursor_.gangLogicalSequence ? 1 : 0;
                }
                match = operation == 5                      ? cmp == 0
                        : operation == 6 || operation == 8  ? cmp > 0
                        : operation == 7 || operation == 10 ? cmp < 0
                        : operation == 9                    ? cmp >= 0
                                                            : cmp <= 0;
            }
            if (!match)
            {
                continue;
            }
            selected = position;
            if (operation != 7 && operation != 10 && operation != 11 && operation != 13)
            {
                break;
            }
        }
        if (selected == rows.size())
        {
            return false;
        }
        const bool found = dfaAcqAbsLock(keyOnly ? nullptr : record, keyOnly ? 0 : size,
                                         static_cast<std::uint32_t>(selected), keyNumber, lock);
        if (found && keyOnly)
        {
            cursor_.gangWritable = false;
        }
        return found;
    }

    bool WorldRuntime::dfaAcqLock(void *r, std::size_t size, const void *key, std::size_t keySize, int keyNumber,
                                  int op, int lock)
    {
        // Supplied dfaapi.cpp updates lastkn before attempting the read, even on
        // failure. -1 reuses the file's previous key. Key ordering remains separate.
        if (keyNumber >= 0)
        {
            cursor_.keyNumber = keyNumber;
        }
        if (auto *table = selectedContentTable())
        {
            return content_database_status(table->acquire(r, size, key, keySize, op));
        }
        if (cursor_.table == RecordTable::room)
        {
            if (cursor_.keyNumber != 0)
            {
                throw std::runtime_error("Room table has only key zero");
            }
            return rooms_.acquire(r, size, key, keySize, op);
        }
        if (cursor_.table == RecordTable::gang)
        {
            return acquireGangRecord(r, size, key, keySize, op, lock);
        }
        if (cursor_.table == RecordTable::monster)
        {
            auto found = monsters_.end();
            if (op == 0x0c || op == 0x3e)
            {
                found = monsters_.begin(); // GET FIRST / QUERY FIRST, independent of a key value.
            }
            else if (op == 0x0d || op == 0x3f)
            {
                if (!monsters_.empty())
                {
                    found = std::prev(monsters_.end());
                }
            }
            else if (key && keySize == sizeof(std::uint32_t))
            {
                std::uint32_t number;
                std::memcpy(&number, key, sizeof number);
                if (op == 5 || op == 0x37)
                {
                    found = monsters_.find(number);
                }
                else if (op == 9)
                {
                    found = monsters_.lower_bound(number);
                }
                else if (op == 8)
                {
                    found = monsters_.upper_bound(number);
                }
            }
            return found != monsters_.end() && dfaAcqAbsLock(r, size, found->first, cursor_.keyNumber, lock);
        }
        auto &rows = records_[cursor_.table];
        if (op == 0x0c || op == 0x3e)
        {
            if (rows.empty())
            {
                return false;
            }
            cursor_.position = 0;
        }
        else if (op == 0x0d || op == 0x3f)
        {
            if (rows.empty())
            {
                return false;
            }
            cursor_.position = rows.size() - 1;
        }
        else
        {
            bool found = false;
            for (std::size_t i = 0; i < rows.size(); ++i)
            {
                int cmp = 0;
                if (cursor_.table == RecordTable::bankbook && keySize == 36)
                {
                    const auto *book = reinterpret_cast<const BankbookRecord *>(rows[i].data());
                    const auto *k = static_cast<const char *>(key);
                    std::uint32_t shop;
                    std::memcpy(&shop, k + 32, 4);
                    auto a = lower(book->bbsName), b = lower(k);
                    cmp = a.compare(b);
                    if (cmp == 0)
                    {
                        cmp = book->shopNumber < shop ? -1 : book->shopNumber > shop ? 1 : 0;
                    }
                }
                else if (key && rows[i].size() >= keySize)
                {
                    cmp = std::memcmp(rows[i].data(), key, keySize);
                }
                else
                {
                    continue;
                }
                if ((op == 9 && cmp >= 0) || (op == 8 && cmp > 0) || ((op == 5 || op == 0x37) && cmp == 0))
                {
                    cursor_.position = i;
                    found = true;
                    break;
                }
            }
            if (!found)
            {
                return false;
            }
        }
        return dfaAcqAbsLock(r, size, static_cast<std::uint32_t>(cursor_.position), cursor_.keyNumber, lock);
    }

    bool WorldRuntime::dfaQuery(const void *k, std::size_t n, int key, int op)
    {
        return dfaAcqLock(nullptr, 0, k, n, key, op, 0);
    }

    bool WorldRuntime::dfaQueryNextPosition(int operation)
    {
        if (auto *table = selectedContentTable())
        {
            if (operation < 55 || operation > 63)
            {
                throw std::runtime_error("Invalid content QUERY-NP operation");
            }
            return content_database_status(table->acquire(nullptr, 0, nullptr, 0, operation - 50));
        }
        if (cursor_.table == RecordTable::room)
        {
            if (operation < 55 || operation > 63)
            {
                throw std::runtime_error("Invalid room QUERY-NP operation");
            }
            return rooms_.acquire(nullptr, 0, nullptr, 0, operation - 50);
        }
        if (cursor_.table == RecordTable::gang)
        {
            if (operation < 55 || operation > 63)
            {
                throw std::runtime_error("Invalid gang QUERY-NP operation");
            }
            // WG QueryNP calls an ordinary Get (operation - 50), visiting duplicates.
            return acquireGangRecord(nullptr, 0, nullptr, 0, operation - 50, 0);
        }
        if (cursor_.table == RecordTable::monster)
        {
            const auto found = monsters_.upper_bound(static_cast<std::uint32_t>(cursor_.position));
            if (found == monsters_.end())
            {
                return false;
            }
            cursor_.position = found->first;
            return true;
        }
        return ++cursor_.position < records_[cursor_.table].size();
    }

    bool WorldRuntime::dfaStepLock(void *r, std::size_t n, int op, int lock)
    {
        if (auto *table = selectedContentTable())
        {
            return content_database_status(table->step(r, n, op));
        }
        if (cursor_.table == RecordTable::room)
        {
            return rooms_.step(r, n, op);
        }
        if (cursor_.table == RecordTable::gang)
        {
            auto &rows = records_[RecordTable::gang];
            if (op != 24 && op != 33 && op != 34 && op != 35)
            {
                throw std::runtime_error("Invalid gang physical step operation");
            }
            std::size_t chosen = rows.size();
            for (std::size_t i = 0; i < rows.size(); ++i)
            {
                if (rows[i].empty())
                {
                    continue;
                }
                if ((op == 24 && i <= cursor_.position) || (op == 35 && i >= cursor_.position))
                {
                    continue;
                }
                chosen = i;
                if (op == 24 || op == 33)
                {
                    break;
                }
            }
            if (chosen == rows.size())
            {
                return false;
            }
            if (n > rows[chosen].size())
            {
                throw std::runtime_error("Gang record size mismatch");
            }
            cursor_.position = chosen;
            cursor_.gangPhysicalValid = cursor_.gangWritable = true;
            if (r)
            {
                std::memcpy(r, rows[chosen].data(), n);
            }
            // A physical Step does not select a different logical key path.
            return true;
        }
        if (cursor_.table == RecordTable::monster)
        {
            const auto found =
                op == 0x21 ? monsters_.begin() : monsters_.upper_bound(static_cast<std::uint32_t>(cursor_.position));
            return found != monsters_.end() && dfaAcqAbsLock(r, n, found->first, cursor_.keyNumber, lock);
        }
        if (op == 0x21)
        {
            cursor_.position = 0;
        }
        else
        {
            ++cursor_.position;
        }
        return dfaAcqAbsLock(r, n, static_cast<std::uint32_t>(cursor_.position), cursor_.keyNumber, lock);
    }

    std::uint32_t WorldRuntime::dfaAbs()
    {
        if (auto *table = selectedContentTable())
        {
            return table->position();
        }
        if (cursor_.table == RecordTable::room)
        {
            return rooms_.position();
        }
        if (cursor_.table == RecordTable::gang && !cursor_.gangPhysicalValid)
        {
            throw std::runtime_error("Gang absolute position is not established");
        }
        return static_cast<std::uint32_t>(cursor_.position);
    }

    bool WorldRuntime::dfaAcqAbsLock(void *r, std::size_t n, std::uint32_t pos, int keyNumber, int)
    {
        if (keyNumber < 0)
        {
            throw std::logic_error("Invalid absolute database key number");
        }
        cursor_.keyNumber = keyNumber;
        if (auto *table = selectedContentTable())
        {
            return content_database_status(table->absolute(r, n, pos));
        }
        if (cursor_.table == RecordTable::room)
        {
            if (keyNumber != 0)
            {
                throw std::runtime_error("Room table has only key zero");
            }
            return rooms_.absolute(r, n, pos);
        }
        if (cursor_.table == RecordTable::gang)
        {
            GangIndex::requireKey(keyNumber);
        }
        if (cursor_.table == RecordTable::monster)
        {
            const auto found = monsters_.find(pos);
            if (found == monsters_.end())
            {
                return false;
            }
            if (n > sizeof(MonsterRecord))
            {
                throw std::runtime_error("Active monster record size mismatch");
            }
            cursor_.position = pos;
            if (r)
            {
                std::memcpy(r, &found->second, n);
            }
            return true;
        }
        auto &rows = records_[cursor_.table];
        if (pos >= rows.size())
        {
            return false;
        }
        if (cursor_.table == RecordTable::gang && rows[pos].empty())
        {
            return false;
        }
        cursor_.position = pos;
        if (r)
        {
            if (n > rows[pos].size())
            {
                throw std::runtime_error("Logical record size mismatch");
            }
            std::memcpy(r, rows[pos].data(), n);
        }
        if (cursor_.table == RecordTable::gang)
        {
            positionGangRecord(pos, keyNumber);
        }
        return true;
    }

    void WorldRuntime::dfaGetAbsLock(void *record, std::uint32_t pos, int keyNumber, int lock)
    {
        // source33 VCPROJ/GCOMMLIB/dfaapi.cpp: dfaGetAbsLock delegates to the
        // absolute record read and reports a positioning error on failure.
        if (auto *table = selectedContentTable())
        {
            if (!dfaAcqAbsLock(record, table->recordSize(), pos, keyNumber, lock))
            {
                throw std::runtime_error("GET-ABSOLUTE: missing content record");
            }
            return;
        }
        std::size_t length = sizeof(MonsterRecord);
        if (cursor_.table == RecordTable::room)
        {
            length = sizeof(RoomRecord);
        }
        else if (cursor_.table != RecordTable::monster)
        {
            const auto &rows = records_[cursor_.table];
            // Even a failed absolute acquisition updates the selected key in WG.
            length = pos < rows.size() ? rows[pos].size() : 0;
        }
        if (!dfaAcqAbsLock(record, length, pos, keyNumber, lock))
        {
            throw std::runtime_error("GET-ABSOLUTE: missing logical record");
        }
    }

    bool WorldRuntime::dfaUpdateDup(const void *r, std::size_t n)
    {
        if (auto *table = selectedContentTable())
        {
            return content_database_status(table->update(r, n), true);
        }
        if (cursor_.table == RecordTable::room)
        {
            return rooms_.update(r, n);
        }
        if (cursor_.table == RecordTable::gang)
        {
            auto &rows = records_[RecordTable::gang];
            if (!cursor_.gangPhysicalValid || !cursor_.gangWritable || cursor_.position >= rows.size() ||
                rows[cursor_.position].empty())
            {
                throw std::runtime_error("Gang update has no acquired record");
            }
            if (n != sizeof(GangRecord))
            {
                throw std::runtime_error("Gang record size mismatch");
            }
            const auto *p = static_cast<const unsigned char *>(r);
            Bytes replacement(p, p + n);
            auto &before = rows[cursor_.position];
            if (GangIndex::compare(GangIndex::key(before, 0), GangIndex::key(replacement, 0), 0) != 0)
            {
                throw std::runtime_error("Gang primary key is not modifiable");
            }
            gangIndex_.updated(cursor_.position, before, replacement);
            before = std::move(replacement);
            positionGangRecord(cursor_.position, cursor_.keyNumber);
            return true;
        }
        if (cursor_.table == RecordTable::monster)
        {
            const auto found = monsters_.find(static_cast<std::uint32_t>(cursor_.position));
            if (found == monsters_.end())
            {
                return false;
            }
            if (n != sizeof(MonsterRecord))
            {
                throw std::runtime_error("Active monster record size mismatch");
            }
            MonsterRecord record;
            std::memcpy(&record, r, n);
            if (record.number != found->first)
            {
                throw std::runtime_error("Active monster primary key change");
            }
            found->second = record;
            return true;
        }
        auto &rows = records_[cursor_.table];
        if (cursor_.position >= rows.size())
        {
            return false;
        }
        auto *b = static_cast<const unsigned char *>(r);
        if (cursor_.table == RecordTable::message)
        {
            if (n != sizeof(MessageRecord))
            {
                throw std::runtime_error("Message record size mismatch");
            }
            if (std::memcmp(rows[cursor_.position].data(), b, sizeof(std::uint32_t)) != 0)
            {
                throw std::runtime_error("Message primary key is not modifiable");
            }
        }
        rows[cursor_.position] = Bytes(b, b + n);
        return true;
    }

    bool WorldRuntime::dfaInsertDup(const void *r, std::size_t n)
    {
        if (auto *table = selectedContentTable())
        {
            const auto *p = static_cast<const unsigned char *>(r);
            Bytes record(p, p + n);
            // Fixed cache saves always supply nonzero IDs. The current const DFA
            // interface cannot return an auto-assigned key to an import caller.
            // TODO: expose the original mutable insert buffer when wiring hot imports.
            return content_database_status(table->insert(record.data(), n), true);
        }
        if (cursor_.table == RecordTable::room)
        {
            return rooms_.insert(r, n);
        }
        if (cursor_.table == RecordTable::gang)
        {
            if (n != sizeof(GangRecord))
            {
                throw std::runtime_error("Gang record size mismatch");
            }
            const auto *p = static_cast<const unsigned char *>(r);
            Bytes record(p, p + n);
            auto &rows = records_[RecordTable::gang];
            const auto key = GangIndex::key(record, 0);
            for (const auto &row : rows)
            {
                if (!row.empty() && GangIndex::compare(GangIndex::key(row, 0), key, 0) == 0)
                {
                    return false;
                }
            }
            gangIndex_.inserted(rows.size());
            rows.push_back(std::move(record));
            // WG INSERT passes key 0 to Btrieve without assigning dfablk::lastkn.
            positionGangRecord(rows.size() - 1, 0);
            return true;
        }
        if (cursor_.table == RecordTable::monster)
        {
            if (n != sizeof(MonsterRecord))
            {
                throw std::runtime_error("Active monster record size mismatch");
            }
            MonsterRecord record;
            std::memcpy(&record, r, n);
            if (record.number == 0 || !monsters_.emplace(record.number, record).second)
            {
                return false;
            }
            cursor_.position = record.number;
            return true;
        }
        auto *b = static_cast<const unsigned char *>(r);
        auto &rows = records_[cursor_.table];
        if (cursor_.table == RecordTable::message)
        {
            if (n != sizeof(MessageRecord))
            {
                throw std::runtime_error("Message record size mismatch");
            }
            for (const auto &row : rows)
            {
                if (std::memcmp(row.data(), b, sizeof(std::uint32_t)) == 0)
                {
                    return false;
                }
            }
        }
        rows.emplace_back(b, b + n);
        if (cursor_.table == RecordTable::message)
        {
            cursor_.position = rows.size() - 1;
        }
        if (cursor_.table == RecordTable::bankbook)
        {
            std::sort(rows.begin(), rows.end(),
                      [](const Bytes &a, const Bytes &b)
                      {
                          const auto &x = *reinterpret_cast<const BankbookRecord *>(a.data());
                          const auto &y = *reinterpret_cast<const BankbookRecord *>(b.data());
                          const auto xn = lower(x.bbsName), yn = lower(y.bbsName);
                          return xn != yn ? xn < yn : x.shopNumber < y.shopNumber;
                      });
        }
        return true;
    }

    bool WorldRuntime::dfaInsertVariable(const void *r, std::size_t n)
    {
        return dfaInsertDup(r, n);
    }

    void WorldRuntime::dfaDelete()
    {
        if (auto *table = selectedContentTable())
        {
            content_database_status(table->erase(), true);
            return;
        }
        if (cursor_.table == RecordTable::room)
        {
            rooms_.erase();
            return;
        }
        if (cursor_.table == RecordTable::gang)
        {
            auto &rows = records_[RecordTable::gang];
            if (!cursor_.gangPhysicalValid || !cursor_.gangWritable || cursor_.position >= rows.size() ||
                rows[cursor_.position].empty())
            {
                throw std::runtime_error("Gang delete has no acquired record");
            }
            rows[cursor_.position].clear(); // A tombstone preserves every other physical handle.
            cursor_.gangPhysicalValid = cursor_.gangWritable = false;
            // Retain the logical key/sequence for next/previous after deletion.
            return;
        }
        if (cursor_.table == RecordTable::monster)
        {
            monsters_.erase(static_cast<std::uint32_t>(cursor_.position));
            return;
        }
        auto &rows = records_[cursor_.table];
        if (cursor_.position < rows.size())
        {
            rows.erase(rows.begin() + cursor_.position);
        }
    }

    void WorldRuntime::internal_error(std::string_view s, int user)
    {
        // 0040abed sends diagnostic mail and returns to the native caller. A cache
        // save must then reset its selected block even when UPDATE/INSERT failed.
        // This host binding has the process-wide context needed by cache saves,
        // whose native callers all pass -1. Per-user command errors still need the
        // active output buffer and terminal context and retain their explicit gap.
        if (user == -1 && reportInternalError)
        {
            reportInternalError(s, user);
            return;
        }
        throw std::runtime_error(std::string(s));
    }

    void WorldRuntime::shocst(std::string_view a, std::string_view b)
    {
        if (hostNotice)
        {
            hostNotice(a, b);
        }
        else
        {
            operatorNotices.push_back(std::string(a) + ": " + std::string(b));
        }
    }

    void WorldRuntime::leave(PlayerRecord &p)
    {
        clear_search_flags(&p, get_room_data(p.roomNumber, p.mapNumber));
    }

    void WorldRuntime::reloadMudIni(const char *iniPath)
    {
        reload_ini_settings(ini, addonRegistry, addonTurnNumber.c_str(), addonEncoding, addonCommands, *this, iniPath,
                            "WCCADDON.SYS");
        bankbooks.maximumAccountBalance = ini.maximumBankBalance;
        nativeLog.mmLogPath = ini.logFile.data();
        settings.combatRoomPolicy = ini.tournamentPlay;
        evil.gameMode = ini.tournamentPlay;
        evil.restrictedLifestyleRules = ini.tournamentPlay != 2 && settings.restrictedLifestyleRules;
    }

    std::vector<unsigned char> WorldRuntime::snapshot(bool flushBuffers)
    {
        if (flushBuffers)
        {
            saveAllBuffers();
        }
        StateWriter output;
        constexpr char signature[8] = {'M', 'M', 'W', 'O', 'R', 'L', 'D', '6'};
        output.raw(signature, sizeof signature);
        output.value(static_cast<std::uint32_t>(sizeof(RoomRecord)));
        output.value(static_cast<std::uint32_t>(sizeof(ShopRecord)));
        output.value(static_cast<std::uint32_t>(sizeof(ItemRecord)));
        output.count(rooms_.changes().size());
        for (const auto &[key, room] : rooms_.changes())
        {
            output.value(room);
        }
        write_content_rows<ShopRecord>(output, contentTables_.at(RecordTable::shop));
        write_content_rows<ItemRecord>(output, contentTables_.at(RecordTable::item));
        // Local ownership, bank balances and gang state.
        for (const auto table : {RecordTable::bankbook, RecordTable::gang, RecordTable::itemOwner})
        {
            const auto &rows = records_[table];
            output.count(rows.size());
            for (const auto &row : rows)
            {
                output.block(row);
            }
        }
        std::uint32_t count = 0;
        for (auto *entry = exits.head; entry; entry = entry->next)
        {
            ++count;
        }
        output.value(count);
        for (auto *entry = exits.head; entry; entry = entry->next)
        {
            output.value(entry->room);
            output.value(entry->map);
            output.value(entry->exit);
            output.value(entry->countdown);
        }
        output.count(exitDeadlines.size());
        for (auto deadline : exitDeadlines)
        {
            output.value(deadline > elapsedMilliseconds ? deadline - elapsedMilliseconds : std::uint64_t{0});
        }
        output.value(static_cast<std::uint32_t>(sizeof(MonsterRecord)));
        output.count(monsters_.size());
        for (const auto &[number, monster] : monsters_)
        {
            output.value(monster);
        }
        output.value(static_cast<std::uint32_t>(sizeof(KnownMonsterRecord)));
        write_content_rows<KnownMonsterRecord>(output, contentTables_.at(RecordTable::knownMonster));
        const auto &numbers = monsterGeneration.uniqueNumbers;
        output.value(numbers.lastIssued);
        output.value(numbers.databaseAllocations);
        output.value(numbers.recycledAllocations);
        output.count(numbers.releasedNumbers.size());
        for (const auto number : numbers.releasedNumbers)
        {
            output.value(number);
        }
        output.value(monsterGeneration.recoveryInProgress);
        output.value(monsterGeneration.recoveryRequired);
        output.raw(monsterGeneration.randomName.value.data(), monsterGeneration.randomName.value.size());
        gangIndex_.validate(records_[RecordTable::gang]);
        output.value(gangIndex_.nextSequence);
        output.count(gangIndex_.sequence.size());
        for (const auto sequence : gangIndex_.sequence)
        {
            output.value(sequence);
        }
        // Full logical WCCMSG2 table, including imported IDs and opaque record bytes.
        output.value(static_cast<std::uint32_t>(sizeof(MessageRecord)));
        const auto &messageRows = records_[RecordTable::message];
        output.count(messageRows.size());
        for (const auto &row : messageRows)
        {
            output.raw(row.data(), row.size());
        }
        // Local database handles are opaque process indices, not Btrieve page addresses.
        // Keep appended records and tombstones so inserts/deletes survive restart.
        const auto appended = rooms_.appendedKeys();
        output.count(appended.size());
        for (const auto key : appended)
        {
            output.value(key);
        }
        const auto deleted = rooms_.deletedPositions();
        output.count(deleted.size());
        for (const auto position : deleted)
        {
            output.value(position);
        }
        // WORLD6 retains every logical content row, including deleted physical slots.
        StateWriter extra;
        for (const auto family : {RecordTable::spell, RecordTable::race, RecordTable::profession})
        {
            const auto &table = contentTables_.at(family);
            extra.value(static_cast<std::uint32_t>(table.recordSize()));
            extra.count(table.rows().size());
            for (const auto &row : table.rows())
            {
                extra.block(row);
            }
        }
        output.raw(extra.bytes.data(), extra.bytes.size());
        output.count(extra.bytes.size());
        return std::move(output.bytes);
    }

    void WorldRuntime::restore(const std::vector<unsigned char> &bytes, RestoreMode mode)
    {
        if (bytes.empty())
        {
            return;
        }
        StateReader input(bytes);
        char signature[8]{};
        input.raw(signature, sizeof signature);
        const bool hasContentTables = std::memcmp(signature, "MMWORLD6", sizeof signature) == 0;
        const bool hasRoomTable = hasContentTables || std::memcmp(signature, "MMWORLD5", sizeof signature) == 0;
        const bool hasMessages = hasRoomTable || std::memcmp(signature, "MMWORLD4", sizeof signature) == 0;
        const bool hasGangIndex = hasMessages || std::memcmp(signature, "MMWORLD3", sizeof signature) == 0;
        const bool hasMonsters = hasGangIndex || std::memcmp(signature, "MMWORLD2", sizeof signature) == 0;
        if ((!hasMonsters && std::memcmp(signature, "MMWORLD1", sizeof signature) != 0) ||
            input.value<std::uint32_t>() != sizeof(RoomRecord) || input.value<std::uint32_t>() != sizeof(ShopRecord) ||
            input.value<std::uint32_t>() != sizeof(ItemRecord))
        {
            throw std::runtime_error("Unsupported local world checkpoint");
        }
        rooms_.reset();
        monsters_.clear();
        loadSourceContentRecords();
        const auto resetContent = [](auto &cache)
        {
            cache.clearAll();
            cache.statistics = {};
            cache.lastUsedSlot = 0xffffffffu;
        };
        resetContent(itemCache);
        resetContent(spellCache);
        resetContent(raceCache);
        resetContent(classCache);
        resetContent(knownMonsterCache);
        resetContent(shopCache);
        roomCache.clearAll();
        roomCache.statistics = {};
        roomCache.lastUsedSlot = 0xffffffffu;
        monsterCache.clearAll();
        monsterCache.statistics = {};
        monsterCache.lastUsedSlot = 0xffffffffu;
        restocks = {};
        restockingInitialized = false;
        slowRestockCounter = 0;
        cursor_ = {RecordTable::bankbook, 0};
        cursors_.clear();
        stack_.clear();
        monsterGeneration = {};
        const auto roomCount = input.count(1000000);
        std::vector<RoomRecord> restoredRooms;
        for (std::uint32_t i = 0; i < roomCount; ++i)
        {
            auto room = input.value<RoomRecord>();
            RoomRecord base{};
            if (!hasRoomTable && !data.copyRoomRecord(room.mapNumber, room.roomNumber, base))
            {
                throw std::runtime_error("Checkpoint room is missing or duplicated in this content set");
            }
            // MM WORLD 1 contains room copies but no active MonsterRecord instances.
            // Retain its unrelated room/item/currency/exit changes while resetting
            // the references/counts that cannot be restored with this checkpoint.
            if (!hasMonsters)
            {
                clearUnrestoredRoomMonsterState(room);
            }
            restoredRooms.push_back(room);
        }
        read_content_rows<ShopRecord>(input, contentTables_.at(RecordTable::shop), hasContentTables);
        read_content_rows<ItemRecord>(input, contentTables_.at(RecordTable::item), hasContentTables);
        for (const auto table : {RecordTable::bankbook, RecordTable::gang, RecordTable::itemOwner})
        {
            auto &rows = records_[table];
            rows.clear();
            const auto count = input.count(1000000);
            const auto size = table == RecordTable::bankbook ? sizeof(BankbookRecord)
                              : table == RecordTable::gang   ? sizeof(GangRecord)
                                                             : sizeof(ItemOwnerRecord);
            for (std::uint32_t i = 0; i < count; ++i)
            {
                auto row = input.block(static_cast<std::uint32_t>(size));
                if (row.size() != size && !(hasGangIndex && table == RecordTable::gang && row.empty()))
                {
                    throw std::runtime_error("Checkpoint mutable record size mismatch");
                }
                rows.push_back(std::move(row));
            }
        }
        bankbooks.clear_bankbooks_to_null();
        bankbooks.statistics = {};
        bankbooks.lastUsedSlot = 0xffffffffu;
        gangs.clear_gangs_to_null();
        gangs.statistics = {};
        gangs.lastUsedSlot = 0xffffffffu;
        exits.head = exits.tail = exits.freeList = nullptr;
        exits.allocations.clear();
        const auto exitCount = input.count(1000000);
        for (std::uint32_t i = 0; i < exitCount; ++i)
        {
            auto *entry = allocate_exit_update(exits);
            entry->room = input.value<std::uint32_t>();
            entry->map = input.value<std::uint32_t>();
            entry->exit = input.value<std::uint32_t>();
            entry->countdown = input.value<std::int8_t>();
            entry->next = nullptr;
            if (exits.tail)
            {
                exits.tail->next = entry;
            }
            else
            {
                exits.head = entry;
            }
            exits.tail = entry;
        }
        exitDeadlines.clear();
        elapsedMilliseconds = 0;
        const auto deadlineCount = input.count(1000000);
        for (std::uint32_t i = 0; i < deadlineCount; ++i)
        {
            exitDeadlines.push_back(input.value<std::uint64_t>());
        }
        if (hasMonsters)
        {
            if (input.value<std::uint32_t>() != sizeof(MonsterRecord))
            {
                throw std::runtime_error("Checkpoint active monster record size mismatch");
            }
            const auto monsterCount = input.count(1000000);
            for (std::uint32_t i = 0; i < monsterCount; ++i)
            {
                const auto monster = input.value<MonsterRecord>();
                if (monster.number == 0 || !monsters_.emplace(monster.number, monster).second)
                {
                    throw std::runtime_error("Checkpoint active monster is missing or duplicated");
                }
            }
            if (input.value<std::uint32_t>() != sizeof(KnownMonsterRecord))
            {
                throw std::runtime_error("Checkpoint monster template record size mismatch");
            }
            read_content_rows<KnownMonsterRecord>(input, contentTables_.at(RecordTable::knownMonster),
                                                  hasContentTables);
            for (const auto &entry : monsters_)
            {
                if (!contentTables_.at(RecordTable::knownMonster).contains(entry.second.templateId))
                {
                    throw std::runtime_error("Checkpoint active monster has no template");
                }
            }
            auto &numbers = monsterGeneration.uniqueNumbers;
            numbers.lastIssued = input.value<std::uint32_t>();
            numbers.databaseAllocations = input.value<std::uint32_t>();
            numbers.recycledAllocations = input.value<std::uint32_t>();
            const auto releasedCount = input.count(1000000);
            for (std::uint32_t i = 0; i < releasedCount; ++i)
            {
                numbers.releasedNumbers.push_back(input.value<std::uint32_t>());
            }
            monsterGeneration.recoveryInProgress = input.value<std::uint8_t>();
            monsterGeneration.recoveryRequired = input.value<std::uint8_t>();
            input.raw(monsterGeneration.randomName.value.data(), monsterGeneration.randomName.value.size());
            // 0043021c..0043029c clears missing or misplaced room monster IDs in
            // recovery stage 2. Preserve those raw references for that scan only;
            // ordinary startup still rejects them rather than exposing a corrupt room.
            if (mode == RestoreMode::strict)
            {
                for (const auto &room : restoredRooms)
                {
                    for (const auto number : room.monsterIds)
                    {
                        if (number == 0)
                        {
                            continue;
                        }
                        const auto found = monsters_.find(number);
                        if (found == monsters_.end() || found->second.roomNumber != room.roomNumber ||
                            found->second.mapNumber != room.mapNumber)
                        {
                            throw std::runtime_error(
                                "Checkpoint room references a missing or misplaced active monster");
                        }
                    }
                }
            }
        }
        if (hasGangIndex)
        {
            gangIndex_.nextSequence = input.value<std::uint64_t>();
            const auto count = input.count(1000000);
            if (count != records_[RecordTable::gang].size())
            {
                throw std::runtime_error("Gang index checkpoint size mismatch");
            }
            gangIndex_.sequence.clear();
            for (std::uint32_t i = 0; i < count; ++i)
            {
                gangIndex_.sequence.push_back(input.value<std::uint64_t>());
            }
            gangIndex_.validate(records_[RecordTable::gang]);
        }
        else
        {
            // WORLD1/2 did not save duplicate-chain history. Preserve physical order
            // as a legacy index rebuild; earlier XP rejoin history cannot be recovered.
            gangIndex_.fromLegacy(records_[RecordTable::gang]);
        }
        if (hasMessages)
        {
            if (input.value<std::uint32_t>() != sizeof(MessageRecord))
            {
                throw std::runtime_error("Checkpoint message record size mismatch");
            }
            const auto count = input.count(1000000);
            std::vector<Bytes> rows;
            std::set<std::uint32_t> numbers;
            for (std::uint32_t i = 0; i < count; ++i)
            {
                const auto record = input.value<MessageRecord>();
                if (!numbers.insert(record.number).second)
                {
                    throw std::runtime_error("Duplicate checkpoint message key");
                }
                const auto *first = reinterpret_cast<const unsigned char *>(&record);
                rows.emplace_back(first, first + sizeof record);
            }
            records_[RecordTable::message] = std::move(rows);
        }
        else
        {
            loadSourceMessageRecords();
        }
        messages.resetHostStorage();
        std::vector<RoomTable::Key> appended;
        std::vector<std::uint32_t> deleted;
        if (hasRoomTable)
        {
            const auto count = input.count(1000000);
            for (std::uint32_t i = 0; i < count; ++i)
            {
                appended.push_back(input.value<RoomTable::Key>());
            }
            const auto deletedCount = input.count(1000000);
            for (std::uint32_t i = 0; i < deletedCount; ++i)
            {
                deleted.push_back(input.value<std::uint32_t>());
            }
        }
        rooms_.restore(restoredRooms, appended, deleted);
        if (hasContentTables)
        {
            std::uint64_t length = 0;
            for (const auto family : {RecordTable::spell, RecordTable::race, RecordTable::profession})
            {
                auto &table = contentTables_.at(family);
                if (input.value<std::uint32_t>() != table.recordSize())
                {
                    throw std::runtime_error("Checkpoint content layout differs");
                }
                const auto count = input.count(1000000);
                length += 8;
                AutoincrementTable::Rows rows;
                for (std::uint32_t i = 0; i < count; ++i)
                {
                    rows.push_back(input.block(static_cast<std::uint32_t>(table.recordSize())));
                    length += 4 + rows.back().size();
                }
                table.restore(std::move(rows));
            }
            if (input.value<std::uint32_t>() != length)
            {
                throw std::runtime_error("Checkpoint content trailer length differs");
            }
        }
        input.finish();
    }

    namespace
    {
        class WorldAdapter final : public GetCommandRuntime,
                                   public MapCommandOutput,
                                   public SearchCommandRuntime,
                                   public BashCommandRuntime,
                                   public KillUserRuntime,
                                   public EconomyCommandRuntime,
                                   public LightCommandRuntime,
                                   public UseNoTargetRuntime,
                                   public HiddenExitSearchRuntime,
                                   public ExitBackgroundRuntime,
                                   public MediumCharacterRuntime,
                                   public SlowCharacterRuntime,
                                   public TargetValidationRuntime,
                                   public CastSpellApplicationRuntime,
                                   public PlayerSpellDisplayRuntime,
                                   public PlayerListingRuntime,
                                   public SillySpellRuntime,
                                   public PlayerSpellTerminationRuntime,
                                   public EquipCommandRuntime,
                                   public ReadyWeaponRuntime,
                                   public WearArmourRuntime,
                                   public RemoveArmourRuntime,
                                   public HideCommandRuntime,
                                   public ConsumableCommandRuntime,
                                   public AutocombatDisplayRuntime,
                                   public ShopListRuntime,
                                   public ShopDisplayRuntime,
                                   public BuyCommandRuntime,
                                   public BuyItemRuntime,
                                   public SellCommandRuntime,
                                   public SellItemRuntime,
                                   public StockCommandRuntime,
                                   public UnstockCommandRuntime,
                                   public MarkupCommandRuntime,
                                   public OpenCommandRuntime,
                                   public CloseCommandRuntime,
                                   public LockCommandRuntime,
                                   public PicklockCommandRuntime,
                                   public TerminalEcho
        {
            public:
                WorldAdapter(WorldRuntime &world, PlayerRecord &player, RandomSource &rng, bool &fighting,
                             std::string &output, const std::string &line = {}, std::string *sharedOutput = nullptr)
                    : w(world), p(player), random(rng), combat(fighting), out(output),
                      buffer(sharedOutput ? *sharedOutput : localBuffer), input_(line), names(world.currencyNames())
                {
                    auto first = line.find_first_of(" \t");
                    if (first != std::string::npos)
                    {
                        first = line.find_first_not_of(" \t", first);
                        if (first != std::string::npos)
                        {
                            rest = line.substr(first);
                        }
                    }
                }

                ~WorldAdapter() override
                {
                    for (const auto &entry : allocatedSpells)
                    {
                        auto *spell = entry.first;
                        w.freeSpellCopy(spell);
                    }
                }

                const WorldCommandCallbacks *commandCallbacks = nullptr;
                const WorldDeathCallbacks *deathCallbacks = nullptr;
                std::function<int(std::uint16_t, std::uint8_t)> upkeepSpell;

                GetCommandRuntime &get()
                {
                    return *this;
                }

                KillUserRuntime &kill()
                {
                    return *this;
                }

                LightCommandRuntime &light()
                {
                    return *this;
                }

                UseNoTargetRuntime &use()
                {
                    return *this;
                }

                int currentUser() const override
                {
                    return 0;
                }

                void append(std::string_view s) override
                {
                    buffer.append(s);
                }

                void appendMapFormat(std::string_view format) override
                {
                    std::size_t cursor = 0;
                    while (cursor < format.size())
                    {
                        const auto percent = format.find('%', cursor);
                        if (percent == std::string_view::npos)
                        {
                            buffer.append(format.substr(cursor));
                            return;
                        }
                        buffer.append(format.substr(cursor, percent - cursor));
                        if (percent + 1 >= format.size() || format[percent + 1] != '%')
                        {
                            throw NativeDependencyError(
                                "MAP prf conversion requires unspecified native stack arguments");
                        }
                        buffer.push_back('%');
                        cursor = percent + 2;
                    }
                }

                void tell_user(int) override
                {
                    if (deathCallbacks)
                    {
                        deathCallbacks->tellUser(buffer);
                    }
                    else
                    {
                        out += buffer;
                    }
                    buffer.clear();
                }

                void clrprf() override
                {
                    buffer.clear();
                }

                void tell_room(std::uint32_t map, std::uint32_t room, int excluded, int second, int visibility,
                               std::uint8_t blind, std::uint8_t prompt, std::uint8_t colour) override
                {
                    if (deathCallbacks)
                    {
                        deathCallbacks->tellRoom(map, room, excluded, second, visibility, blind, prompt, colour,
                                                 buffer);
                    }
                    else if (w.broadcast)
                    {
                        w.broadcast(map, room, buffer, excluded != 0);
                    }
                    buffer.clear();
                }

                PlayerRecord *get_player(int user) override
                {
                    return user == 0 ? &p : nullptr;
                }

                RoomRecord *get_room_data(std::uint32_t room, std::uint32_t map) override
                {
                    return w.get_room_data(room, map);
                }

                const ItemRecord *get_item_data(std::uint32_t n) override
                {
                    return w.content.get_item_data(n);
                }

                const SpellRecord *get_spell_data(std::uint32_t n) override
                {
                    return w.content.get_spell_data(n);
                }

                const RaceRecord *get_race_data(std::uint32_t n) override
                {
                    return w.content.get_race_data(n);
                }

                const ClassRecord *get_class_data(std::uint32_t n) override
                {
                    return w.content.get_class_data(n);
                }

                ShopRecord *get_shop_data(std::uint32_t n) override
                {
                    return w.get_shop_data(n);
                }

                std::int32_t get_user_ability_value(std::uint32_t a, int u, const PlayerRecord *q, std::uint32_t b,
                                                    std::int32_t *v) override
                {
                    auto &target = static_cast<TargetValidationRuntime &>(*this);
                    return wccmmud::get_user_ability_value(a, u, q, b, v, get(), kill(), target, target, get());
                }

                bool userHasAbility(std::uint32_t a, int user, const PlayerRecord *player) override
                {
                    // Preserve each native caller's user/record pair. -1 uses the supplied
                    // record; a nonnegative user resolves that user's cached player.
                    return wccmmud::user_has_ability(a, user, player, get(), w.content, w.content, w.content,
                                                     w.content);
                }

                int terminalCount() const override
                {
                    return 1;
                }

                HostUserView usroff(int) override
                {
                    return {0, 1, 0x82};
                }

                std::int32_t gameModule() const override
                {
                    return 1;
                }

                std::uint8_t runtimeState(int) const override
                {
                    return 0;
                }

                std::int32_t genrdn(std::int32_t a, std::int32_t b) override
                {
                    return random.genrdn(a, b);
                }

                int argumentCount() const override
                {
                    return input_.count();
                }

                const char *argument(int i) const override
                {
                    return i >= 0 ? input_.argument(static_cast<std::size_t>(i)) : "";
                }

                char *argument(int i)
                {
                    return input_.argument(static_cast<std::size_t>(i));
                }

                const char *argument(std::size_t i) const override
                {
                    return input_.argument(i);
                }

                char *argument(std::size_t i) override
                {
                    return input_.argument(i);
                }

                void rstrin() override
                {
                    input_.restore();
                }

                void parsin()
                {
                    input_.parse();
                }

                std::int32_t parseNumber(const char *s) const override
                {
                    return static_cast<std::int32_t>(std::strtol(s, nullptr, 10));
                }

                std::int32_t matchCurrency(const char *s) const override
                {
                    const auto q = lower(s);
                    for (int i = 0; i < 5; ++i)
                    {
                        if (!q.empty() && lower(std::string(names.plural[i])).find(q) == 0)
                        {
                            return i;
                        }
                    }
                    return -1;
                }

                const CurrencyNames &currencyNames() const override
                {
                    return names;
                }

                std::uint32_t parseCommand(std::int32_t &n, const char *s) override
                {
                    std::string q = s;
                    q.resize(std::max<std::size_t>(16, q.size() + 1), 0);
                    return parse_command(n, q.c_str());
                }

                bool isInsideAutocombat(int) const override
                {
                    return combat;
                }

                void addDelay(int user, std::uint8_t n) override
                {
                    add_delay(user, n, static_cast<GetCommandRuntime &>(*this), *this);
                }

                void setEcho(int user, bool enabled) override
                {
                    if (user != 0 || !commandCallbacks || !commandCallbacks->setEcho)
                    {
                        throw NativeDependencyError("Delayed world command requires the shared terminal echo host");
                    }
                    commandCallbacks->setEcho(enabled);
                }

                void displayAutocombatBroken(int user, bool announce) override
                {
                    display_autocombat_broken(user, announce, get(), *this);
                }

                int maximumTerminalNumber() const override
                {
                    return terminalCount();
                }

                void updateTopList(int) override
                {
                    if (w.updateRanking)
                    {
                        w.updateRanking(p);
                    }
                }

                void prf_prompt(int) override
                {
                    if (deathCallbacks && deathCallbacks->prompt)
                    {
                        append(deathCallbacks->prompt());
                    }
                    else if (w.prompt)
                    {
                        append(w.prompt(p));
                    }
                }

                void killAutocombat(int, bool clampEnergy) override
                {
                    if (deathCallbacks && deathCallbacks->userLeave)
                    {
                        deathCallbacks->userLeave->killAutocombat(deathCallbacks->nativeUser, clampEnergy);
                        return;
                    }
                    combat = false;
                    if (clampEnergy && p.energyAtBA > p.energyAtB8)
                    {
                        p.energyAtBA = p.energyAtB8;
                    }
                }

                void restartAutocombat(int, std::uint8_t) override
                {
                }

                std::uint32_t cmdAnyAttack(PlayerRecord &, const char *) override
                {
                    append("No attack target is available.\r");
                    tell_user(0);
                    return 1;
                }

                void scheduleBackgroundExitUpdate(std::int32_t seconds) override
                {
                    w.exitDeadlines.push_back(w.elapsedMilliseconds +
                                              static_cast<std::uint64_t>(std::max(0, seconds)) * 1000);
                }

                void appendDirectionFormat(std::string_view format, std::string_view direction) override
                {
                    std::string text(format);
                    auto pos = text.find("%s");
                    if (pos != std::string::npos)
                    {
                        text.replace(pos, 2, direction);
                    }
                    append(text);
                }

                void displayItemsInRoom(int, int, bool, bool) override
                {
                    auto *room = get_room_data(p.roomNumber, p.mapNumber);
                    if (room)
                    {
                        out += renderRoomItemsRaw(w.data, *room, p, random, true, names);
                    }
                }

                void searchForHiddenExits(int user, std::int32_t dir) override
                {
                    search_for_hidden_exits(user, dir, get(), get(), w.exits,
                                            static_cast<HiddenExitSearchRuntime &>(*this));
                }

                void calculateSecondaryStats(int, std::int32_t mode) override
                {
                    refreshNativePlayer(w.data, p, static_cast<std::uint8_t>(mode));
                }

                void calculateSecondaryStats(int, std::uint8_t mode) override
                {
                    refreshNativePlayer(w.data, p, mode);
                }

                // The recovered room-item removal gate reads the diagnostic byte.
                bool currentUserIsSysop() const override
                {
                    return diagnosticMode(currentUser()) != 0;
                }

                bool itemOwnerLoggingEnabled() const override
                {
                    return w.trackLimitedItemOwners();
                }

                void logItemOwner(std::string_view line) override
                {
                    w.logLimitedItemOwner(line);
                }

                std::int16_t sameto(const char *a, const char *b) override
                {
                    return w.sameto(a, b);
                }

                std::int16_t sameas(const char *a, const char *b) override
                {
                    return w.sameas(a, b);
                }

                const char *skpwrd(const char *a) override
                {
                    return w.skpwrd(a);
                }

                const char *skpwht(const char *a) override
                {
                    return w.skpwht(a);
                }

                char *lastWord(char *s) override
                {
                    char *result = s;
                    for (char *c = s; *c; ++c)
                    {
                        if (*c == ' ' && c[1])
                        {
                            result = c + 1;
                        }
                    }
                    return result;
                }

                bool searchDiagnosticsEnabled(int user) const override
                {
                    return diagnosticMode(user) != 0;
                }

                void reportMissingInventoryItem(int user, std::uint32_t item) override
                {
                    if (user != 0 || !commandCallbacks || !commandCallbacks->reportMissingInventoryItem)
                    {
                        throw NativeDependencyError(
                            "Item command missing-record repair requires the shared diagnostic host");
                    }
                    commandCallbacks->reportMissingInventoryItem(buffer, item, std::string_view(input_.input()));
                }

                void reportInventorySearch(std::string_view line) override
                {
                    append(formatInventorySearchDiagnostic(line));
                    tell_user(currentUser());
                }

                ItemRecord *findLightableInventoryItem(int u, const char *q, std::int32_t &uses, std::int32_t &words,
                                                       std::uint8_t &slot, std::int32_t &count,
                                                       std::uint32_t flags) override
                {
                    std::string query = q;
                    return const_cast<ItemRecord *>(find_item_in_inventory(u, query.data(), &uses, &words, &slot,
                                                                           &count, flags, options,
                                                                           static_cast<StockCommandRuntime &>(*this)));
                }

                ItemRecord *findItemInInventory(int u, const char *q, std::int32_t &uses, std::int32_t &words,
                                                std::uint8_t &slot, std::int32_t &count, std::uint32_t flags) override
                {
                    return findLightableInventoryItem(u, q, uses, words, slot, count, flags);
                }

                ItemRecord *findWearableInventoryItem(int u, const char *q, std::int32_t &uses, std::int32_t &words,
                                                      std::uint8_t &slot, std::int32_t &count,
                                                      std::uint32_t flags) override
                {
                    return findItemInInventory(u, q, uses, words, slot, count, flags);
                }

                ItemRecord *findWornInventoryItem(int u, const char *q, std::int32_t &uses, std::int32_t &words,
                                                  std::uint8_t &slot, std::int32_t &count, std::uint32_t flags) override
                {
                    return findItemInInventory(u, q, uses, words, slot, count, flags);
                }

                ItemRecord *findUnequippedInventoryItem(int u, const char *q, std::uint32_t &matchState,
                                                        std::uint32_t flags) override
                {
                    std::int32_t uses = 0, words = 0, count = static_cast<std::int32_t>(matchState);
                    std::uint8_t slot = 0;
                    auto *item = findItemInInventory(u, q, uses, words, slot, count, flags);
                    matchState = static_cast<std::uint32_t>(count);
                    return item;
                }

                ItemRecord *findInventoryItem(int u, const char *q, std::int32_t &uses, std::uint8_t &first,
                                              std::uint8_t &second, std::uint32_t &matchState,
                                              std::uint32_t flags) override
                {
                    std::int32_t words = 0, count = static_cast<std::int32_t>(matchState);
                    auto *item = findItemInInventory(u, q, uses, words, second, count, flags);
                    first = static_cast<std::uint8_t>(words);
                    matchState = static_cast<std::uint32_t>(count);
                    return item;
                }

                void displayInventoryItems(int) override
                {
                    NativeStatusView view(p);
                    append(renderInventoryRaw(w.data, view.view(), names));
                    tell_user(0);
                }

                void readyWeapon(int u, const char *q, ItemRecord *item) override
                {
                    ready_weapon(u, q, item, get(), get(), options, static_cast<ReadyWeaponRuntime &>(*this));
                }

                void readyWeapon(int u, const char *q, ItemRecord &item) override
                {
                    readyWeapon(u, q, &item);
                }

                void wearArmour(int u, const char *q, ItemRecord &item) override
                {
                    wear_armour(u, q, &item, options, static_cast<WearArmourRuntime &>(*this));
                }

                void removeArmour(int u, const char *q, bool force) override
                {
                    remove_armour(u, q, force, get(), get(), options, static_cast<RemoveArmourRuntime &>(*this));
                }

                bool isWeaponTooFast(PlayerRecord &player) override
                {
                    return runtimeWeaponTooFast(w.data, player, *attackState, random, &w.messages);
                }

                void terminateMultipleMatches(bool discard) override
                {
                    terminate_multiple_matches(discard ? 1 : 0, options, get());
                }

                bool removeItemFromInventory(int user, std::uint32_t number, std::int32_t &uses) override
                {
                    return remove_item_from_inventory(user, number, &uses, nullptr, get(), get(), w, get());
                }

                bool addItemToInventory(int user, std::uint32_t number, std::int32_t uses, ItemRecord *item) override
                {
                    return add_item_to_inventory(user, number, uses, item, get(), get(), get(), w, get(), get());
                }

                void updateEncumbrance(PlayerRecord &player) override
                {
                    get_encumbrance_percent(-1, &player, get(), get());
                }

                void internalError(const char *operation, int user) override
                {
                    internal_error(operation, user);
                }

                bool monsterCouldAttack(int user, PlayerRecord *player) override
                {
                    if (!player)
                    {
                        throw NativeDependencyError("HIDE threat check received no player record");
                    }
                    // Dispatch to the shared const-reference overload, not this pointer wrapper.
                    return monsterCouldAttack(user, static_cast<const PlayerRecord &>(*player));
                }

                void deductItemCharge(int user, ItemRecord &item, std::int32_t &uses) override
                {
                    auto &messages = w.messages;
                    deduct_item_charge(user, &item, uses, get(), messages, w,
                                       static_cast<MediumCharacterRuntime &>(*this));
                }

                void deductItemCharge(int user, ItemRecord *item, std::int32_t &uses) override
                {
                    auto &messages = w.messages;
                    deduct_item_charge(user, item, uses, get(), messages, w,
                                       static_cast<MediumCharacterRuntime &>(*this));
                }

                bool userCanUse(const PlayerRecord &q, const ItemRecord &item) override
                {
                    auto &target = static_cast<TargetValidationRuntime &>(*this);
                    return user_can_use(&q, &item, get(), kill(), target, target, get(), equipment, get());
                }

                bool diagnosticsEnabled(int user) const override
                {
                    return diagnosticMode(user) != 0;
                }

                bool spellTooPowerful() const override
                {
                    return equipment.spellTooPowerful != 0;
                }

                void displayShopItems(std::uint32_t shop, int user) override
                {
                    auto &runtime = static_cast<BuyItemRuntime &>(*this);
                    display_shop_items(shop, user, runtime, runtime, runtime, names,
                                       static_cast<ShopDisplayRuntime &>(*this));
                }

                void buyItem(std::uint32_t shop, const char *query) override
                {
                    buy_item(shop, query, options, w.gangs, &w.bankbooks, names, {w.settings.gangHouseExperienceBase},
                             static_cast<BuyItemRuntime &>(*this));
                }

                void sellItem(std::uint32_t shop, const char *query, bool appraiseOnly) override
                {
                    sell_item(shop, query, appraiseOnly, options, names, static_cast<SellItemRuntime &>(*this));
                }

                void trainLevel(int user) override
                {
                    if (user != 0 || !commandCallbacks || !commandCallbacks->trainLevel)
                    {
                        throw NativeDependencyError("Shop training needs the shared level/progression host context");
                    }
                    if (!buffer.empty())
                    {
                        tell_user(user);
                    }
                    commandCallbacks->trainLevel(out);
                }

                bool performSpecialCommand(int user, std::uint32_t block) override
                {
                    if (user != 0 || !commandCallbacks || !commandCallbacks->specialCommand)
                    {
                        throw NativeDependencyError("Shop special commands need the shared text/action interpreter");
                    }
                    return commandCallbacks->specialCommand(out, buffer, block);
                }

                bool bufferDiagnosticsEnabled() const override
                {
                    return w.sysop.extendedDiagnostics != 0;
                }

                std::uint8_t diagnosticMode(int) const override
                {
                    return commandCallbacks && commandCallbacks->diagnosticMode ? commandCallbacks->diagnosticMode()
                                                                                : 0;
                }

                void displayBufferStatistics() override
                {
                    auto caches = worldBufferCaches(w);
                    HostBufferStatisticsClock clock(w);
                    display_buffer_statistics(w.bufferStatistics, caches, w.bankbooks, w.messages, w.gangs, clock,
                                              static_cast<BuyCommandRuntime &>(*this));
                }

                void showStatus(std::string_view title, std::string_view detail) override
                {
                    w.shocst(title, detail);
                }

                bool stockDiagnosticsEnabled(int user) const override
                {
                    return diagnosticMode(user) != 0;
                }

                std::string_view sprStockItemNumber(std::uint32_t item) override
                {
                    formattedStock = std::to_string(item);
                    return formattedStock;
                }

                void prfGangShopSlot(int slot, std::string_view item) override
                {
                    append("GANSHOP ITEM NMBRS SLOT " + std::to_string(slot) + " => " + std::string(item) + "\r\n");
                }

                bool isBeingAttacked(int) const override
                {
                    return combat;
                }

                bool monsterCouldAttack(std::int32_t user, const PlayerRecord &player) const override
                {
                    // The recovered predicate can dirty room slots and consume protection
                    // uses. Preserve those mutations despite this host interface's const view.
                    auto *adapter = const_cast<WorldAdapter *>(this);
                    return monster_could_attack(user, const_cast<PlayerRecord *>(&player), adapter->get(), w, w,
                                                w.content, w.content, w);
                }

                std::uint32_t longRandom(std::uint32_t first, std::uint32_t second) override
                {
                    return static_cast<std::uint32_t>(
                        random.genrdn(static_cast<std::int32_t>(first), static_cast<std::int32_t>(second)));
                }

                void addExitToList(std::uint32_t room, std::uint32_t map, std::uint32_t direction,
                                   std::uint32_t delay) override
                {
                    add_exit_to_list(room, map, direction, delay, w.exits,
                                     static_cast<PicklockCommandRuntime &>(*this));
                }

                bool useNoTarget(ItemRecord &item, int user, std::int32_t context) override
                {
                    return use_no_target(&item, user, context, w.exits, options, use());
                }

                bool userCanUseSpell(const PlayerRecord &p, const SpellRecord &s) override
                {
                    return user_can_use_spell(&p, &s, static_cast<TargetValidationRuntime &>(*this), kill(), equipment,
                                              get());
                }

                SpellRecord *allocateSpell(std::int32_t n) override
                {
                    auto *result = w.allocateSpellCopy(static_cast<std::uint32_t>(n));
                    if (!result)
                    {
                        return nullptr;
                    }
                    try
                    {
                        allocatedSpells.emplace(result, true);
                    }
                    catch (...)
                    {
                        w.freeSpellCopy(result);
                        throw;
                    }
                    return result;
                }

                void freeSpell(SpellRecord *&s) override
                {
                    allocatedSpells.erase(s);
                    w.freeSpellCopy(s);
                }

                bool castNoTarget(SpellRecord &, int, bool) override;

                std::string displayItemName(const char *s) const override
                {
                    return s;
                }

                // Native save_player (0046df70) writes the player row only. Bankbooks stay
                // dirty in their cache until save_next_buffer reaches that family, or an
                // explicit bankbook walk saves them. Do not turn a player save into a bank
                // commit; a short original-WGS deposit/restart leaves WCCBANK2 empty.
                void savePlayer(int) override
                {
                }

                void beginCreditContext() override
                {
                }

                bool borrowingEnabled() const override
                {
                    return false;
                }

                bool hasCredits(int, std::uint32_t) override
                {
                    return false;
                }

                void adjustCredits(int, std::int32_t) override
                {
                    throw std::runtime_error("BBS credits unavailable");
                }

                void endCreditContext() override
                {
                }

                std::uint32_t creditsPerCopper() const override
                {
                    return 0;
                }

                int addItemToRoom(std::uint32_t room, std::uint32_t map, std::uint32_t item, bool hidden,
                                  std::int32_t uses) override
                {
                    return add_item_to_room(room, map, item, hidden, uses, get(), get(), w, get());
                }

                bool itemDropDiagnosticsEnabled() const override
                {
                    return true;
                }

                void killAutocombatAgainst(int) override
                {
                    if (deathCallbacks && deathCallbacks->userLeave)
                    {
                        deathCallbacks->userLeave->killAutocombatAgainst(deathCallbacks->nativeUser);
                    }
                    else
                    {
                        combat = false;
                    }
                }

                void stopDraggingUser(int) override
                {
                    if (deathCallbacks && deathCallbacks->userLeave)
                    {
                        deathCallbacks->userLeave->stopDraggingUser(deathCallbacks->nativeUser);
                    }
                    else
                    {
                        p.draggedUser = -1;
                    }
                }

                void stopFollowing(int, int follower) override
                {
                    if (deathCallbacks && deathCallbacks->userLeave)
                    {
                        deathCallbacks->userLeave->stopFollowing(deathCallbacks->nativeUser,
                                                                 follower == 0 ? deathCallbacks->nativeUser : follower);
                    }
                }

                void clearGangInvitations(int, int invitation) override
                {
                    if (deathCallbacks && deathCallbacks->userLeave)
                    {
                        deathCallbacks->userLeave->clearGangInvitations(deathCallbacks->nativeUser, invitation);
                    }
                }

                void dismissUsersAngels(int) override
                {
                    if (deathCallbacks && deathCallbacks->userLeave)
                    {
                        deathCallbacks->userLeave->dismissUsersAngels(deathCallbacks->nativeUser);
                    }
                }

                void cleanupPendingCommands(int) override
                {
                    if (deathCallbacks && deathCallbacks->userLeave)
                    {
                        deathCallbacks->userLeave->cleanupPendingCommands(deathCallbacks->nativeUser);
                    }
                }

                void echonu(int) override
                {
                }

                void saveEvilPoints(int) override
                {
                }

                std::uint16_t today() override
                {
                    return 0;
                }

                void savePermanentInfo(int, bool) override
                {
                }

                void removeReroll(int) override
                {
                }

                void removeFromGang(int, const char *) override
                {
                    throw std::runtime_error("Gang persistence unavailable");
                }

                void removeUsersBankbooks(int) override
                {
                    w.bankbooks.delete_users_bankbooks(p.bbsName);
                }

                void leaveFullscreenHostMode(int) override
                {
                }

                void prfMenu(int) override
                {
                }

                std::int32_t mudLogMode() const override
                {
                    return w.ini.sysLogDeaths;
                }

                void mudLog(std::string_view line) override
                {
                    w.mudLog(line);
                }

                void setHostSubstate(int, std::int32_t substate) override
                {
                    deleted = true;
                    if (deathCallbacks && deathCallbacks->setHostSubstate)
                    {
                        deathCallbacks->setHostSubstate(substate);
                    }
                }

                void resetMessageBank() override
                {
                }

                void invalidPlayerIndex(int, int) override
                {
                    throw std::runtime_error("Invalid player index");
                }

                void showConstant(std::string_view a, std::string_view b) override
                {
                    w.shocst(a, b);
                }

                bool seekAtOrAfter(std::uint32_t n, std::uint16_t part, TextBlockRecord &record) override
                {
                    return w.content.seekAtOrAfter(n, part, record);
                }

                std::uint8_t performMatchedAction(int, std::string) override
                {
                    throw std::runtime_error("Death item action requires special-command adapter");
                }

                void prfPrompt(int user) override
                {
                    prf_prompt(user);
                }

                void tellUser(int u) override
                {
                    tell_user(u);
                }

                void knockPlayerDown(PlayerRecord &player) override
                {
                    knock_player_down(-1, &player, get(), get());
                }

                std::int32_t pickValidRandomDirection(std::uint32_t, std::uint32_t) override
                {
                    throw std::runtime_error("Spell movement unavailable");
                }

                void moveUser(int, std::uint32_t, std::int32_t) override
                {
                    throw std::runtime_error("Spell movement unavailable");
                }

                void moveMonster(std::uint32_t, std::int32_t, int, bool) override
                {
                    throw std::runtime_error("Spell movement unavailable");
                }

                void appendSpellTerminationText(std::string_view text) override
                {
                    append(text);
                }

                void displaySpellTermination(int user, const SpellRecord &spell, std::uint32_t number) override
                {
                    emitSpellTermination(user, spell, number, w.messages, *this);
                }

                void castNoTargetSpellCopy(std::uint16_t number, int user, std::uint8_t mode) override
                {
                    if (user != 0 || !upkeepSpell)
                    {
                        throw NativeDependencyError("Item charge/upkeep needs the native nested-spell adapter");
                    }
                    const auto result = upkeepSpell(number, mode);
                    died = died || result != 0;
                    deleted = deleted || result == 2;
                }

                void appendItemFormat(std::string_view format, const char *name) override
                {
                    appendDirectionFormat(format, name);
                }

                void appendNameFormat(std::string_view format, const char *name) override
                {
                    const std::string pattern(format);
                    const int length = std::snprintf(nullptr, 0, pattern.c_str(), name);
                    if (length < 0)
                    {
                        throw NativeDependencyError("Combat-off name formatting failed");
                    }
                    std::string text(static_cast<std::size_t>(length), '\0');
                    std::snprintf(text.data(), text.size() + 1, pattern.c_str(), name);
                    append(text);
                }

                void appendPlayerItemFormat(std::string_view format, const char *user, const char *item) override
                {
                    std::string text(format);
                    auto pos = text.find("%s");
                    if (pos != std::string::npos)
                    {
                        text.replace(pos, 2, user);
                    }
                    pos = text.find("%s");
                    if (pos != std::string::npos)
                    {
                        text.replace(pos, 2, item);
                    }
                    append(text);
                }

                void roomCastOnUser(int user, std::uint16_t spell) override
                {
                    if (user != 0 || !commandCallbacks || !commandCallbacks->roomSpell)
                    {
                        throw NativeDependencyError("Room spell requires the shared terminal context");
                    }
                    if (!buffer.empty())
                    {
                        tell_user(user);
                    }
                    commandCallbacks->roomSpell(out, spell);
                }

                bool checkKillUser(PlayerRecord &player, int user) override
                {
                    if (user != 0 || !deathCallbacks || !deathCallbacks->checkKillUser)
                    {
                        throw NativeDependencyError("Character death requires the shared terminal services");
                    }
                    const auto result = deathCallbacks->checkKillUser(player);
                    died = died || result != 0;
                    deleted = deleted || result == 2;
                    return result != 0;
                }

                void decrementEvilTimers(int) override
                {
                    w.decrementEvilTimers(nativeUser);
                }

                void beginMessageBank() override
                {
                }

                void endMessageBank() override
                {
                }

                std::int32_t creditChargePerTick() const override
                {
                    return 0;
                }

                bool chargeCredits(int, std::uint32_t) override
                {
                    return true;
                }

                bool creditExemptionKeyA() const override
                {
                    return true;
                }

                bool creditExemptionKeyB() const override
                {
                    return true;
                }

                void finishCreditSession(int) override
                {
                }

                void stopPolling(int) override
                {
                }

                HostUserView &userView(int) override
                {
                    return host;
                }

                bool suppressDepartureBroadcast(int) const override
                {
                    return false;
                }

                void tellGame(int, int, std::uint8_t, std::uint8_t) override
                {
                }

                void rebuildUserIndex() override
                {
                }

                void updateDynamicStats(PlayerRecord &player) override
                {
                    wccmmud::update_dynamic_stats(&player, w.content, w.content, w.content, w.content);
                }

                void dfaSetBlk(RecordTable t) override
                {
                    w.dfaSetBlk(t);
                }

                void dfaRstBlk() override
                {
                    w.dfaRstBlk();
                }

                bool dfaQuery(const void *k, std::size_t n, int a, int b) override
                {
                    return w.dfaQuery(k, n, a, b);
                }

                bool dfaQueryNextPosition(int a) override
                {
                    return w.dfaQueryNextPosition(a);
                }

                bool dfaStepLock(void *r, std::size_t n, int a, int b) override
                {
                    return w.dfaStepLock(r, n, a, b);
                }

                bool dfaAcqLock(void *r, std::size_t n, const void *k, std::size_t l, int a, int b, int c) override
                {
                    return w.dfaAcqLock(r, n, k, l, a, b, c);
                }

                std::uint32_t dfaAbs() override
                {
                    return w.dfaAbs();
                }

                bool dfaAcqAbsLock(void *r, std::size_t n, std::uint32_t p, int key, int lock) override
                {
                    return w.dfaAcqAbsLock(r, n, p, key, lock);
                }

                void dfaGetAbsLock(void *r, std::uint32_t p, int key, int lock) override
                {
                    w.dfaGetAbsLock(r, p, key, lock);
                }

                bool dfaUpdateDup(const void *r, std::size_t n) override
                {
                    return w.dfaUpdateDup(r, n);
                }

                bool dfaInsertDup(const void *r, std::size_t n) override
                {
                    return w.dfaInsertDup(r, n);
                }

                bool dfaInsertVariable(const void *r, std::size_t n) override
                {
                    return w.dfaInsertVariable(r, n);
                }

                void dfaDelete() override
                {
                    w.dfaDelete();
                }

                void internal_error(std::string_view s, int u) override
                {
                    w.internal_error(s, u);
                }

                void shocst(std::string_view a, std::string_view b) override
                {
                    w.shocst(a, b);
                }

                const MonsterRecord *get_monster_data(std::uint32_t number) override
                {
                    return w.get_monster_data(number);
                }

                const KnownMonsterRecord *get_known_monster_data(std::uint32_t number) override
                {
                    return w.get_known_monster_data(number);
                }

                MonsterRecord *get_monster_data_for_update(std::uint32_t number) override
                {
                    return w.activeMonsterForUpdate(number);
                }

                bool shouldGiveEvil(int caster, int target) override
                {
                    if (caster == target)
                    {
                        return false;
                    }
                    throw std::runtime_error("Hostile spell targeting unavailable");
                }

                std::int32_t maximumHostileLevelDifference() const override
                {
                    return -1;
                }

                const EvilEntry *evilEntries() const override
                {
                    return nullptr;
                }

                bool allowTypeFiveRoomTargeting() const override
                {
                    return w.deathSettings.arenaRescueEnabled;
                }

                bool privilegedUser(int) const override
                {
                    return false;
                }

                void resetMessageBlock() override
                {
                }

                bool failureMessageAlreadyTold() const override
                {
                    return told.at485964 != 0;
                }

                std::string_view spellColour(std::uint8_t, bool restorative) const override
                {
                    return restorative ? "\x1b[1;34m" : "\x1b[1;31m";
                }

                void displaySpellSuccess(int caster, int target, const SpellRecord &spell, const PlayerRecord *source,
                                         const char *name, std::int32_t value) override
                {
                    auto &messages = w.messages;
                    display_spell_success(caster, target, &spell, source, name, value, told, w.content, messages,
                                          static_cast<PlayerSpellDisplayRuntime &>(*this));
                }

                void terminatePlayerSpell(int u, PlayerRecord &player, const SpellRecord &spell, std::int16_t value,
                                          bool expired) override
                {
                    perform_spell_termination_player_upkeep(u, &player, &spell, value, expired,
                                                            static_cast<MediumCharacterRuntime &>(*this));
                }

                void internalError(std::string_view text, int u) override
                {
                    internal_error(text, u);
                }

                SpellToldFlags told{};
                WorldRuntime &w;
                PlayerRecord &p;
                RandomSource &random;
                bool &combat;
                std::string &out;
                std::string localBuffer;
                std::string &buffer;
                std::string rest, formattedStock;
                CommandInput input_;
                // Unsupported host callbacks can throw before the native free call.
                // Keep spell-copy ownership in the adapter so unwinding does not leak it.
                std::map<SpellRecord *, bool> allocatedSpells;
                bool deleted = false, died = false;
                int nativeUser = 0;
                HostUserView host{0, 1, 0x82};
                EquipmentUseState equipment;
                CurrencyNames names;
                MultipleOptions options;
                AttackCommandState *attackState = nullptr;
        };

#include "spell_command_adapters.hpp"

        bool WorldAdapter::castNoTarget(SpellRecord &spell, int user, bool fromItem)
        {
            return SelfSpellAdapter(*this).cast(&spell, user, fromItem);
        }
    } // namespace

    bool WorldRuntime::grantTestItem(PlayerRecord &player, std::uint32_t item, RandomSource &random, bool &fighting,
                                     std::string &output)
    {
        WorldAdapter adapter(*this, player, random, fighting, output);
        const bool added = adapter.addItemToInventory(0, item, -2, nullptr);
        adapter.tell_user(0);
        return added;
    }

    bool WorldRuntime::command(PlayerRecord &p, int code, const std::string &line, RandomSource &rng, bool &fighting,
                               AttackCommandState &attack, std::string &output, std::uint32_t *nativeResult,
                               const WorldCommandCallbacks *callbacks)
    {
        WorldAdapter a(*this, p, rng, fighting, output, line);
        if (code == 0x1b && !output.empty())
        {
            a.buffer.swap(output);
        }
        a.commandCallbacks = callbacks;
        a.attackState = &attack;
        try
        {
            std::uint32_t result = 1;
            if (handleSpellCommands(a, code, result))
            {
                // All command variants preserve the native return instead of leaving
                // the dispatch caller's result initialized to zero.
            }
            else if (code == 0x1a)
            {
                result = cmd_get(&p, a.get());
            }
            else if (code == 0x1b)
            {
                result = cmd_drop(&p, static_cast<HideCommandRuntime &>(a));
            }
            else if (code == 0x41 || code == 0x60)
            {
                AutocombatState combat(1);
                if (fighting)
                {
                    push_autocombat(0, combat);
                }
                result = cmd_hide(&p, combat, static_cast<HideCommandRuntime &>(a));
            }
            else if (code == 0x18)
            {
                result = cmd_eat(&p, code, a.get(), a.options, static_cast<ConsumableCommandRuntime &>(a));
            }
            else if (code == 0x19)
            {
                result = cmd_drink(&p, code, a.get(), a.options, static_cast<ConsumableCommandRuntime &>(a));
            }
            else if (code == 0x5b || code == 0x2d || code == 0x2e || code == 0x62 || code == 0x63)
            {
                result = cmd_equip(&p, a.options, static_cast<EquipCommandRuntime &>(a));
            }
            else if (code == 0x2f)
            {
                a.readyWeapon(0, nullptr, static_cast<ItemRecord *>(nullptr));
            }
            else if (code == 0x45)
            {
                a.removeArmour(0, a.rest.c_str(), false);
            }
            else if (code == 0x24)
            {
                result = cmd_list(&p, *this, static_cast<ShopListRuntime &>(a));
            }
            else if (code == 0x25)
            {
                result = cmd_buy(&p, *this, static_cast<BuyCommandRuntime &>(a));
            }
            else if (code == 0x26)
            {
                result = cmd_sell(&p, *this, static_cast<SellCommandRuntime &>(a));
            }
            else if (code == 0x3b)
            {
                result = cmd_stock(&p, a.options, static_cast<StockCommandRuntime &>(a));
            }
            else if (code == 0x86)
            {
                result = cmd_unstock(&p, a.options, static_cast<UnstockCommandRuntime &>(a));
            }
            else if (code == 0x87)
            {
                result = cmd_markup(&p, *this, *this, a.get(), static_cast<MarkupCommandRuntime &>(a));
            }
            else if (code == 0x7f)
            {
                result = cmd_appraise(&p, *this, static_cast<SellCommandRuntime &>(a));
            }
            else if (code == 0x10)
            {
                result = cmd_map(&p, *this, static_cast<MapCommandOutput &>(a));
            }
            else if (code == 0x4c)
            {
                result =
                    cmd_deposit(&p, a.argumentCount(), a.argument(1), 0, a.get(), *this, *this, bankbooks, a, a.names);
            }
            else if (code == 0x4d)
            {
                result =
                    cmd_withdraw(&p, a.argumentCount(), a.argument(1), 0, a.get(), *this, *this, bankbooks, a, a.names);
            }
            else if (code == 0x50)
            {
                result = cmd_bankbook(&p, a.argumentCount(), a.argument(1), 0, a.get(), *this, *this, bankbooks,
                                      static_cast<EconomyCommandRuntime &>(a), a.names);
            }
            else if (code == 0x4e)
            {
                result = cmd_borrow(&p);
            }
            else if (code == 0x4f)
            {
                result = cmd_repay(&p);
            }
            else if (code == 0x51)
            {
                result = cmd_open(&p, code, a.get(), a.options, static_cast<OpenCommandRuntime &>(a));
            }
            else if (code == 0x52)
            {
                result = cmd_close(&p, static_cast<CloseCommandRuntime &>(a));
            }
            else if (code == 0x67)
            {
                result = cmd_lock(&p, static_cast<LockCommandRuntime &>(a));
            }
            else if (code == 0x42)
            {
                result = cmd_picklock(&p, exits, static_cast<PicklockCommandRuntime &>(a));
            }
            else if (code == 0x58)
            {
                result = cmd_bash(&p, a.rest.c_str(), attack, exits, static_cast<BashCommandRuntime &>(a));
            }
            else if (code == 0x43)
            {
                result = cmd_search(&p, a.get(), *this, a.light(), a.get(), static_cast<SearchCommandRuntime &>(a));
            }
            else if (code == 0x12)
            {
                show_health(0, a.get(), static_cast<TargetValidationRuntime &>(a), static_cast<GetCommandRuntime &>(a));
            }
            else if (code == 0x15)
            {
                result = cmd_light(&p, code, a.get(), a.options, a.light());
            }
            else
            {
                return false;
            }
            if (!a.buffer.empty())
            {
                a.tell_user(0);
            }
            if (nativeResult)
            {
                *nativeResult = result;
            }
            return true;
        }
        catch (const NativeDependencyError &)
        {
            if (!a.buffer.empty())
            {
                a.tell_user(0);
            }
            throw;
        }
    }

    bool WorldRuntime::visible(PlayerRecord &p, RandomSource &rng, std::string &output, std::string *description)
    {
        bool fighting = false;
        WorldAdapter a(*this, p, rng, fighting, output);
        std::int32_t level = 0;
        std::string_view text;
        bool result =
            can_see(0, &p, &level, &text, a.get(), *this, a.light(), a.get(), static_cast<SearchCommandRuntime &>(a));
        if (description && level < 0)
        {
            *description = "The room is " + std::string(text) + "\r";
        }
        return result;
    }

    std::string WorldRuntime::bankRates(PlayerRecord &p, RandomSource &rng)
    {
        bool combat = false;
        std::string output;
        WorldAdapter a(*this, p, rng, combat, output);
        display_conversion_rates(0, {}, a.names, a.get());
        return output;
    }

    void WorldRuntime::tick(std::uint32_t ms, RandomSource &rng)
    {
        elapsedMilliseconds += ms;
        PlayerRecord dummy{};
        bool combat = false;
        std::string output;
        WorldAdapter a(*this, dummy, rng, combat, output);
        auto &messages = this->messages;
        // Each native scheduling request remains a separate callback, including
        // duplicate requests. Process only the callbacks due at this host tick.
        const auto old = exitDeadlines;
        exitDeadlines.clear();
        for (const auto deadline : old)
        {
            if (deadline <= elapsedMilliseconds)
            {
                background_update_exits(exits, messages, static_cast<ExitBackgroundRuntime &>(a));
            }
            else
            {
                exitDeadlines.push_back(deadline);
            }
        }
    }

    int WorldRuntime::tickCharacter(PlayerRecord &p, RandomSource &rng, bool &fighting, bool medium, bool slow,
                                    bool castRoomSpellThisPass, PlayerCommandHost &host, std::string &pendingOutput)
    {
        const int user = host.currentUser;
        if (user < 0 || static_cast<std::size_t>(user) >= host.peers.size() || host.peers[user].player != &p ||
            host.peers[user].fighting != &fighting)
        {
            throw NativeDependencyError("Character tick requires its stable host terminal");
        }
        auto leave = makeUserLeaveServices(*this, rng, host, user, pendingOutput);
        WorldDeathCallbacks callbacks;
        callbacks.checkKillUser = [&](PlayerRecord &player)
        {
            const auto outcome = resolveSharedLifecycleDeath(*this, &player, user, rng, host, pendingOutput);
            return outcome.playerCleared ? 2u : outcome.nativeResult;
        };
        callbacks.outputBuffer = &pendingOutput;
        callbacks.userLeave = leave.get();
        callbacks.nativeUser = user;
        callbacks.tellUser = [&](std::string_view bytes) { host.emit(user, bytes); };
        callbacks.setHostSubstate = [&](std::int32_t substate)
        {
            // check_kill_user 0041a2b9 writes the actual WG user, before rstmbk.
            host.peers.at(user).state->host.substateAt1C = substate;
        };
        callbacks.prompt = [&] { return host.prompt(user); };
        callbacks.tellRoom = [&](std::uint32_t map, std::uint32_t room, int first, int second, int visibility,
                                 std::uint8_t blind, std::uint8_t prompt, std::uint8_t colour, std::string_view bytes)
        {
            // Native methods see the supplied actor as slot0. Room broadcasts and
            // leave/death services must use the actual shared terminal numbers.
            broadcastQuarter4Room(*this, bytes, map, room, first == 0 ? user : first, second == 0 ? user : second,
                                  visibility, blind, prompt, colour, host);
        };
        std::string output;
        WorldAdapter a(*this, p, rng, fighting, output, {}, &pendingOutput);
        a.deathCallbacks = &callbacks;
        a.nativeUser = user;
        WorldCommandCallbacks commandCallbacks;
        commandCallbacks.roomSpell = [&](std::string &prefix, std::uint16_t spell)
        {
            if (!prefix.empty())
            {
                host.emit(user, prefix);
            }
            prefix.clear();
            castRoomSpell(*this, user, spell, rng, host);
        };
        a.commandCallbacks = &commandCallbacks;
        a.upkeepSpell = [&](std::uint16_t spell, std::uint8_t mode)
        { return castSharedUpkeepSpellCopy(*this, user, spell, mode, rng, host, pendingOutput); };
        auto &messages = this->messages;
        if (medium)
        {
            medium_update_character(0, castRoomSpellThisPass, messages, *this,
                                    static_cast<MediumCharacterRuntime &>(a));
        }
        if (slow && !a.died)
        {
            slow_update_character(0, static_cast<SlowCharacterRuntime &>(a));
        }
        if (!output.empty())
        {
            host.emit(user, output);
        }
        // No implicit flush: an empty expiration message can leave its native
        // prefix pending for the next callback, including a different terminal.
        return a.deleted ? 2 : a.died ? 1 : 0;
    }
} // namespace wccmmud::runtime

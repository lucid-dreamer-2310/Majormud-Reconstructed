#include "sqlite_record_reader.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sqlite3.h>
#endif

#include <cstring>

namespace wccmmud::runtime
{
    namespace
    {

#ifdef _WIN32
        struct sqlite3;
        struct sqlite3_stmt;

        struct SqliteApi
        {
                // WinSQLite's x86 exports return with `ret N` (WINAPI/stdcall). Calling
                // them as cdecl makes the caller pop those arguments a second time and
                // corrupts the stack during DAT loading.
                using Open = int(WINAPI *)(const char *, sqlite3 **, int, const char *);
                using Close = int(WINAPI *)(sqlite3 *);
                using Prepare = int(WINAPI *)(sqlite3 *, const char *, int, sqlite3_stmt **, const char **);
                using Step = int(WINAPI *)(sqlite3_stmt *);
                using Finalize = int(WINAPI *)(sqlite3_stmt *);
                using ColumnBlob = const void *(WINAPI *)(sqlite3_stmt *, int);
                using ColumnBytes = int(WINAPI *)(sqlite3_stmt *, int);
                using ColumnText = const unsigned char *(WINAPI *)(sqlite3_stmt *, int);
                using ErrorMessage = const char *(WINAPI *)(sqlite3 *);

                HMODULE module = LoadLibraryW(L"winsqlite3.dll");
                Open open = resolve<Open>("sqlite3_open_v2");
                Close close = resolve<Close>("sqlite3_close");
                Prepare prepare = resolve<Prepare>("sqlite3_prepare_v2");
                Step step = resolve<Step>("sqlite3_step");
                Finalize finalize = resolve<Finalize>("sqlite3_finalize");
                ColumnBlob columnBlob = resolve<ColumnBlob>("sqlite3_column_blob");
                ColumnBytes columnBytes = resolve<ColumnBytes>("sqlite3_column_bytes");
                ColumnText columnText = resolve<ColumnText>("sqlite3_column_text");
                ErrorMessage errorMessage = resolve<ErrorMessage>("sqlite3_errmsg");

                ~SqliteApi()
                {
                    if (module)
                    {
                        FreeLibrary(module);
                    }
                }

                SqliteApi(const SqliteApi &) = delete;
                SqliteApi &operator=(const SqliteApi &) = delete;
                SqliteApi() = default;

                explicit operator bool() const
                {
                    return module && open && close && prepare && step && finalize && columnBlob && columnBytes &&
                           columnText && errorMessage;
                }

            private:
                template <typename Function> Function resolve(const char *name) const
                {
                    return module ? reinterpret_cast<Function>(GetProcAddress(module, name)) : nullptr;
                }
        };
#else
        struct SqliteApi
        {
                decltype(&sqlite3_open_v2) open = &sqlite3_open_v2;
                decltype(&sqlite3_close) close = &sqlite3_close;
                decltype(&sqlite3_prepare_v2) prepare = &sqlite3_prepare_v2;
                decltype(&sqlite3_step) step = &sqlite3_step;
                decltype(&sqlite3_finalize) finalize = &sqlite3_finalize;
                decltype(&sqlite3_column_blob) columnBlob = &sqlite3_column_blob;
                decltype(&sqlite3_column_bytes) columnBytes = &sqlite3_column_bytes;
                decltype(&sqlite3_column_text) columnText = &sqlite3_column_text;
                decltype(&sqlite3_errmsg) errorMessage = &sqlite3_errmsg;

                explicit operator bool() const
                {
                    return true;
                }
        };
#endif

    } // namespace

    bool readSqliteRecords(const std::filesystem::path &path, std::size_t expectedLength,
                           std::vector<std::uint8_t> &records, std::uint64_t &recordCount, std::string &error)
    {
        error.clear();
        records.clear();
        recordCount = 0;
        SqliteApi api;
        if (!api)
        {
#ifdef _WIN32
            error = "Windows winsqlite3.dll is unavailable";
#else
            error = "SQLite is unavailable";
#endif
            return false;
        }
        sqlite3 *database = nullptr;
        const auto filename = path.u8string();
        constexpr int kReadOnly = 1;
        if (api.open(filename.c_str(), &database, kReadOnly, nullptr) != 0)
        {
            error = "could not open SQLite data file: " + path.string();
            if (database)
            {
                api.close(database);
            }
            return false;
        }

        const auto query = [&](const char *sql, sqlite3_stmt *&statement)
        {
            if (api.prepare(database, sql, -1, &statement, nullptr) == 0)
            {
                return true;
            }
            error = "SQLite query failed for " + path.string() + ": " + api.errorMessage(database);
            return false;
        };
        sqlite3_stmt *statement = nullptr;
        bool success = false;
        do
        {
            if (!query("PRAGMA quick_check", statement))
            {
                break;
            }
            constexpr int kRow = 100;
            constexpr int kDone = 101;
            if (api.step(statement) != kRow || !api.columnText(statement, 0) ||
                std::strcmp(reinterpret_cast<const char *>(api.columnText(statement, 0)), "ok") != 0)
            {
                error = "SQLite quick_check failed for " + path.string();
                break;
            }
            api.finalize(statement);
            statement = nullptr;

            if (!query("SELECT data FROM data_t ORDER BY id", statement))
            {
                break;
            }
            int status = 0;
            while ((status = api.step(statement)) == kRow)
            {
                const auto length = api.columnBytes(statement, 0);
                if (length < 0 || (expectedLength != 0 && static_cast<std::size_t>(length) != expectedLength))
                {
                    error = "unexpected logical record length in " + path.string();
                    break;
                }
                if (expectedLength != 0 && length != 0)
                {
                    const auto *data = static_cast<const std::uint8_t *>(api.columnBlob(statement, 0));
                    if (!data)
                    {
                        error = "null logical record in " + path.string();
                        break;
                    }
                    records.insert(records.end(), data, data + length);
                }
                ++recordCount;
            }
            if (!error.empty())
            {
                break;
            }
            if (status != kDone)
            {
                error = "SQLite record read failed for " + path.string() + ": " + api.errorMessage(database);
                break;
            }
            success = true;
        } while (false);

        if (statement)
        {
            api.finalize(statement);
        }
        api.close(database);
        return success;
    }

} // namespace wccmmud::runtime

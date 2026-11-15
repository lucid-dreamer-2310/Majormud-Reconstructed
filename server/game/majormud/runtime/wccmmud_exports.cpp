#include "game_runtime.hpp"

#include <algorithm>
#include <exception>
#include <memory>
#include <mutex>
#include <string>

namespace
{

    std::mutex gLifecycleMutex;
    std::unique_ptr<wccmmud::runtime::GameRuntime> gRuntime;
    std::string gLastError;

    void setError(std::string message)
    {
        gLastError = std::move(message);
    }

    template <typename Callback> int guarded(Callback &&callback)
    {
        try
        {
            return callback();
        }
        catch (const std::exception &error)
        {
            setError(error.what());
        }
        catch (...)
        {
            setError("unknown exception crossed a WCCMMUD entry point");
        }
        return 0;
    }

} // namespace

extern "C"
{

    uint32_t WCCMMUD_CALL wccmmud_abi_version(void)
    {
        return WCCMMUD_ABI_VERSION;
    }

    int WCCMMUD_CALL wccmmud_initialize(const WccmmudConfig *config)
    {
        std::lock_guard<std::mutex> lock(gLifecycleMutex);
        return guarded(
            [&]()
            {
                if (!config || config->structure_size < offsetof(WccmmudConfig, local_test_commands))
                {
                    setError("invalid WccmmudConfig structure");
                    return 0;
                }
                if (config->abi_version != WCCMMUD_ABI_VERSION)
                {
                    setError("WCCMMUD ABI version mismatch");
                    return 0;
                }
                // The replacement runtime can read the same checkpoint directory.
                // Flush the current generation before loading it; keep the active
                // runtime available if replacement initialization fails.
                if (gRuntime)
                {
                    gRuntime->checkpoint();
                }
                auto runtime = std::make_unique<wccmmud::runtime::GameRuntime>();
                std::string error;
                const auto *activeMarker = gRuntime ? &gRuntime->recoveryMarkerPath() : nullptr;
                if (!runtime->initialize(*config, error, activeMarker))
                {
                    setError(std::move(error));
                    return 0;
                }
                if (gRuntime)
                {
                    gRuntime->shutdown(gRuntime->recoveryMarkerPath() == runtime->recoveryMarkerPath());
                }
                gRuntime = std::move(runtime);
                gLastError.clear();
                return 1;
            });
    }

    void WCCMMUD_CALL wccmmud_shutdown(void)
    {
        std::lock_guard<std::mutex> lock(gLifecycleMutex);
        guarded(
            [&]()
            {
                if (gRuntime)
                {
                    gRuntime->shutdown();
                }
                gRuntime.reset();
                return 1;
            });
    }

    const char *WCCMMUD_CALL wccmmud_last_error(void)
    {
        return gLastError.c_str();
    }

    int WCCMMUD_CALL wccmmud_data_stats(WccmmudDataStats *stats)
    {
        return guarded(
            [&]()
            {
                if (!gRuntime || !stats || stats->structure_size < sizeof(*stats))
                {
                    setError("runtime is not initialized or stats structure is invalid");
                    return 0;
                }
                const auto source = gRuntime->statistics();
                stats->files_loaded = source.filesLoaded;
                stats->rooms = source.rooms;
                stats->shops = source.shops;
                stats->items = source.items;
                stats->monsters = source.monsters;
                stats->races = source.races;
                stats->classes = source.classes;
                return 1;
            });
    }

    int WCCMMUD_CALL wccmmud_connect(uint32_t session_id)
    {
        return guarded(
            [&]()
            {
                if (!gRuntime)
                {
                    setError("runtime is not initialized");
                    return 0;
                }
                return gRuntime->connect(session_id) ? 1 : 0;
            });
    }

    int WCCMMUD_CALL wccmmud_connect_account(uint32_t session_id, const char *account_utf8, uint8_t account_sex)
    {
        return guarded(
            [&]()
            {
                if (!gRuntime || !account_utf8 || account_utf8[0] == '\0')
                {
                    setError("runtime is not initialized or account is empty");
                    return 0;
                }
                if (account_sex != 0 && account_sex != 'M' && account_sex != 'F')
                {
                    setError("account_sex must be 'M', 'F' or 0");
                    return 0;
                }
                return gRuntime->connectAccount(session_id, account_utf8, account_sex) ? 1 : 0;
            });
    }

    void WCCMMUD_CALL wccmmud_disconnect(uint32_t session_id)
    {
        guarded(
            [&]()
            {
                if (gRuntime)
                {
                    gRuntime->disconnect(session_id);
                }
                return 1;
            });
    }

    int WCCMMUD_CALL wccmmud_submit_line(uint32_t session_id, const char *line_utf8)
    {
        return guarded(
            [&]()
            {
                if (!gRuntime || !line_utf8)
                {
                    setError("runtime is not initialized or input line is null");
                    return 0;
                }
                return gRuntime->submitLine(session_id, line_utf8) ? 1 : 0;
            });
    }

    int WCCMMUD_CALL wccmmud_submit_bytes(uint32_t session_id, const uint8_t *bytes, uint32_t count)
    {
        return guarded(
            [&]()
            {
                if (!gRuntime || (count != 0 && !bytes))
                {
                    setError("runtime is not initialized or input bytes are null");
                    return 0;
                }
                return gRuntime->submitBytes(session_id, bytes, count) ? 1 : 0;
            });
    }

    void WCCMMUD_CALL wccmmud_update(uint32_t elapsed_milliseconds)
    {
        if (!gRuntime)
        {
            return;
        }
        try
        {
            gRuntime->update(elapsed_milliseconds);
        }
        catch (const std::exception &error)
        {
            setError(error.what());
        }
        catch (...)
        {
            setError("unknown exception in wccmmud_update");
        }
    }

    size_t WCCMMUD_CALL wccmmud_read_output(uint32_t session_id, char *destination, size_t capacity)
    {
        if (!gRuntime)
        {
            return 0;
        }
        try
        {
            return gRuntime->readOutput(session_id, destination, capacity);
        }
        catch (const std::exception &error)
        {
            setError(error.what());
        }
        catch (...)
        {
            setError("unknown exception in wccmmud_read_output");
        }
        return 0;
    }

    int WCCMMUD_CALL wccmmud_session_state(uint32_t session_id)
    {
        if (!gRuntime)
        {
            return 0;
        }
        try
        {
            return gRuntime->sessionState(session_id);
        }
        catch (const std::exception &error)
        {
            setError(error.what());
        }
        catch (...)
        {
            setError("unknown exception in wccmmud_session_state");
        }
        return 0;
    }

    int WCCMMUD_CALL wccmmud_set_terminal_control_handler(wccmmud_terminal_control_handler handler, void *context)
    {
        std::lock_guard<std::mutex> lock(gLifecycleMutex);
        return guarded(
            [&]()
            {
                if (!gRuntime)
                {
                    setError("runtime is not initialized");
                    return 0;
                }
                gRuntime->setTerminalControlHandler(handler, context);
                return 1;
            });
    }

    int WCCMMUD_CALL wccmmud_input_mode(uint32_t session_id)
    {
        if (!gRuntime)
        {
            return 0;
        }
        try
        {
            return gRuntime->inputMode(session_id);
        }
        catch (const std::exception &error)
        {
            setError(error.what());
        }
        catch (...)
        {
            setError("unknown exception in wccmmud_input_mode");
        }
        return 0;
    }

    int WCCMMUD_CALL wccmmud_set_mail_service(const WccmmudMailService *service)
    {
        std::lock_guard<std::mutex> lock(gLifecycleMutex);
        return guarded(
            [&]()
            {
                if (!gRuntime)
                {
                    setError("runtime is not initialized");
                    return 0;
                }
                gRuntime->setMailService(service);
                return 1;
            });
    }

} // extern "C"

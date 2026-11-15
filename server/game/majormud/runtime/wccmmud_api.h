#pragma once

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32)
#define WCCMMUD_CALL __cdecl
#if defined(WCCMMUD_RUNTIME_BUILD)
#define WCCMMUD_API __declspec(dllexport)
#else
#define WCCMMUD_API __declspec(dllimport)
#endif
#else
#define WCCMMUD_CALL
#define WCCMMUD_API
#endif

#ifdef __cplusplus
extern "C"
{
#endif

    enum
    {
        WCCMMUD_ABI_VERSION = 1
    };

    // Optional additive v1 transport service. Calls are ordered, synchronous and
    // made under the runtime lock. The host must not reenter DLL functions here.
    // Return 1 when applied, 0 when unsupported. Queue injected statuses until
    // after the current DLL call returns. Register again after reinitialization.
    enum
    {
        WCCMMUD_TERMINAL_CLEAR_OUTPUT = 1,
        WCCMMUD_TERMINAL_INJECT_STATUS = 2,
        WCCMMUD_TERMINAL_CLEAR_INPUT = 3
    };

    typedef int(WCCMMUD_CALL *wccmmud_terminal_control_handler)(void *context, uint32_t session_id, uint32_t operation,
                                                                int32_t value);
    WCCMMUD_API int WCCMMUD_CALL wccmmud_set_terminal_control_handler(wccmmud_terminal_control_handler handler,
                                                                      void *context);
    typedef int(WCCMMUD_CALL *wccmmud_set_terminal_control_handler_fn)(wccmmud_terminal_control_handler, void *);

    // Optional additive v1 simple-mail service. Header is the mutable packed WG
    // message (0x2a0 bytes), followed by module-owned scratch; do not retain pointers.
    // Return WG GME status: 1=accepted, 0=processing, negative=failure. The module
    // ignores that status, as in the original DLL. Calls are synchronous under the
    // runtime lock; no reentry or exceptions across this callback. Re-register after
    // initialize. The standalone host implements LOCAL CAPTURE, not external mail.
    typedef int32_t(WCCMMUD_CALL *wccmmud_simple_mail_handler)(void *context, uint8_t *header, uint32_t header_size,
                                                               const char *body, const char *attachment);

    typedef struct WccmmudMailService
    {
            uint32_t structure_size;
            wccmmud_simple_mail_handler send;
            void *context;
            const char *server_number;  // Copied. Standalone identity, not a license key.
            const char *copy_recipient; // Copied; NULL disables the native copy branch.
            uint32_t copy_suppressed;
    } WccmmudMailService;

    WCCMMUD_API int WCCMMUD_CALL wccmmud_set_mail_service(const WccmmudMailService *service);
    typedef int(WCCMMUD_CALL *wccmmud_set_mail_service_fn)(const WccmmudMailService *);

    // Optional additive entry point: connects a session whose account the host has already authenticated, as
    // Worldgroup does before it hands a caller to a module. The module skips its own account and password prompts
    // and goes straight to the player's character (or character creation). account_sex is the sex Worldgroup records
    // at account signup ('M' or 'F'), or 0 to ask during character creation. Leaving character creation closes the
    // session instead of asking for another account.
    WCCMMUD_API int WCCMMUD_CALL wccmmud_connect_account(uint32_t session_id, const char *account_utf8,
                                                         uint8_t account_sex);
    typedef int(WCCMMUD_CALL *wccmmud_connect_account_fn)(uint32_t, const char *, uint8_t);

    typedef struct WccmmudConfig
    {
            uint32_t structure_size;
            uint32_t abi_version;
            const char *dat_directory_utf8;
            uint32_t random_seed;
            uint32_t combat_tick_milliseconds;
            // Optional v1 extension. Older hosts omit this field; the DLL treats it as 0.
            uint32_t local_test_commands;
    } WccmmudConfig;

    typedef struct WccmmudDataStats
    {
            uint32_t structure_size;
            uint32_t files_loaded;
            uint32_t rooms;
            uint32_t shops;
            uint32_t items;
            uint32_t monsters;
            uint32_t races;
            uint32_t classes;
    } WccmmudDataStats;

    WCCMMUD_API uint32_t WCCMMUD_CALL wccmmud_abi_version(void);
    WCCMMUD_API int WCCMMUD_CALL wccmmud_initialize(const WccmmudConfig *config);
    WCCMMUD_API void WCCMMUD_CALL wccmmud_shutdown(void);
    WCCMMUD_API const char *WCCMMUD_CALL wccmmud_last_error(void);
    WCCMMUD_API int WCCMMUD_CALL wccmmud_data_stats(WccmmudDataStats *stats);

    WCCMMUD_API int WCCMMUD_CALL wccmmud_connect(uint32_t session_id);
    WCCMMUD_API void WCCMMUD_CALL wccmmud_disconnect(uint32_t session_id);
    WCCMMUD_API int WCCMMUD_CALL wccmmud_submit_line(uint32_t session_id, const char *line_utf8);
    // Submit IAC-filtered raw input while input_mode is 4 (fullscreen byte input).
    // Length is explicit so NUL and subsequent bytes remain observable.
    WCCMMUD_API int WCCMMUD_CALL wccmmud_submit_bytes(uint32_t session_id, const uint8_t *bytes, uint32_t count);
    WCCMMUD_API void WCCMMUD_CALL wccmmud_update(uint32_t elapsed_milliseconds);
    WCCMMUD_API size_t WCCMMUD_CALL wccmmud_read_output(uint32_t session_id, char *destination, size_t capacity);
    // 0 = unknown session, 1 = connected, 2 = close after pending output drains.
    WCCMMUD_API int WCCMMUD_CALL wccmmud_session_state(uint32_t session_id);
    // 0 = normal line input, 1 = password (suppress echo), 2 = stat editor,
    // 3 = pager waiting for one key (pass a one-byte string to submit_line),
    // 4 = fullscreen byte input (pass raw bytes to submit_bytes).
    WCCMMUD_API int WCCMMUD_CALL wccmmud_input_mode(uint32_t session_id);

    typedef uint32_t(WCCMMUD_CALL *wccmmud_abi_version_fn)(void);
    typedef int(WCCMMUD_CALL *wccmmud_initialize_fn)(const WccmmudConfig *);
    typedef void(WCCMMUD_CALL *wccmmud_shutdown_fn)(void);
    typedef const char *(WCCMMUD_CALL *wccmmud_last_error_fn)(void);
    typedef int(WCCMMUD_CALL *wccmmud_data_stats_fn)(WccmmudDataStats *);
    typedef int(WCCMMUD_CALL *wccmmud_connect_fn)(uint32_t);
    typedef void(WCCMMUD_CALL *wccmmud_disconnect_fn)(uint32_t);
    typedef int(WCCMMUD_CALL *wccmmud_submit_line_fn)(uint32_t, const char *);
    typedef int(WCCMMUD_CALL *wccmmud_submit_bytes_fn)(uint32_t, const uint8_t *, uint32_t);
    typedef void(WCCMMUD_CALL *wccmmud_update_fn)(uint32_t);
    typedef size_t(WCCMMUD_CALL *wccmmud_read_output_fn)(uint32_t, char *, size_t);
    typedef int(WCCMMUD_CALL *wccmmud_session_state_fn)(uint32_t);
    typedef int(WCCMMUD_CALL *wccmmud_input_mode_fn)(uint32_t);

#ifdef __cplusplus
}
#endif

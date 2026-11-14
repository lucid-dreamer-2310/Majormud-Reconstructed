cmake_minimum_required(VERSION 3.20)
project(WccmmudReadable LANGUAGES CXX)

include(CTest)

# The runtime's filesystem boundary uses the C++17 char-based UTF-8 API.
# Some current MinGW releases default to C++20 or newer, where u8string()
# changes its element type. Set the language mode explicitly so x86 and x64
# builds use the same ABI-facing source semantics.
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# The recovered routines are a library. Host and game-data adapters can link to
# this target as their native implementations become available.
file(GLOB_RECURSE WCCMMUD_READABLE_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/game/majormud/native/*/*.cpp")

add_library(wccmmud_readable STATIC ${WCCMMUD_READABLE_SOURCES})
target_compile_features(wccmmud_readable PUBLIC cxx_std_17)
set_target_properties(wccmmud_readable PROPERTIES CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON)

# Recovered headers still use their original short include names. Each theme
# is exported so consumers can include the same headers without rewriting them.
foreach(group IN ITEMS core world database economy characters monsters
                       combat commands social session)
    target_include_directories(wccmmud_readable PUBLIC
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/game/majormud/native/${group}>")
endforeach()

# Stable C ABI used by the lightweight WGServer replacement. The runtime owns
# session routing and converted game-data state while linking recovered native routines
# from wccmmud_readable, including prompt, status, secondary stats, and combat.
add_library(wccmmud_runtime SHARED
    game/majormud/runtime/character_stat_validation.cpp
    game/majormud/runtime/fsd_form.cpp
    game/majormud/runtime/stat_editor_form.cpp
    game/majormud/runtime/dat_store.cpp
    game/majormud/runtime/sqlite_record_reader.cpp
    game/majormud/runtime/update_logical_source.cpp
    game/majormud/runtime/startup_update_session.cpp
    game/majormud/runtime/game_runtime.cpp
    game/majormud/runtime/recovery_preload_runtime.cpp
    game/majormud/runtime/terminal_delivery_runtime.cpp
    game/majormud/runtime/test_command_runtime.cpp
    game/majormud/runtime/player_command_runtime.cpp
    game/majormud/runtime/help_runtime.cpp
    game/majormud/runtime/quarter4_command_runtime.cpp
    game/majormud/runtime/quarter4_admin_runtime.cpp
    game/majormud/runtime/mail_runtime.cpp
    game/majormud/runtime/command_input_runtime.cpp
    game/majormud/runtime/room_command_runtime.cpp
    game/majormud/runtime/combat_command_runtime.cpp
    game/majormud/runtime/combat_resolution_runtime.cpp
    game/majormud/runtime/progression_command_runtime.cpp
    game/majormud/runtime/lifecycle_command_runtime.cpp
    game/majormud/runtime/main_menu_runtime.cpp
    game/majormud/runtime/native_log_runtime.cpp
    game/majormud/runtime/existing_stat_editor_runtime.cpp
    game/majormud/runtime/player_store.cpp
    game/majormud/runtime/stored_player_table.cpp
    game/majormud/runtime/world_runtime.cpp
    game/majormud/runtime/room_table.cpp
    game/majormud/runtime/autoincrement_table.cpp
    game/majormud/runtime/content_cache_runtime.cpp
    game/majormud/runtime/runtime_settings.cpp
    game/majormud/runtime/profanity_runtime.cpp
    game/majormud/runtime/inventory_runtime.cpp
    game/majormud/runtime/item_description_runtime.cpp
    game/majormud/runtime/monster_description_runtime.cpp
    game/majormud/runtime/monster_runtime.cpp
    game/majormud/runtime/autoplay_runtime.cpp
    game/majormud/runtime/background_runtime.cpp
    game/majormud/runtime/monster_movement_runtime.cpp
    game/majormud/runtime/room_description_runtime.cpp
    game/majormud/runtime/room_item_runtime.cpp
    game/majormud/runtime/social_runtime.cpp
    game/majormud/runtime/shop_runtime.cpp
    game/majormud/runtime/restock_runtime.cpp
    game/majormud/runtime/status_runtime.cpp
    game/majormud/runtime/tfs_text_reader.cpp
    game/majormud/runtime/wccmmud_exports.cpp)
target_compile_features(wccmmud_runtime PRIVATE cxx_std_17)
target_compile_definitions(wccmmud_runtime PRIVATE WCCMMUD_RUNTIME_BUILD)
target_include_directories(wccmmud_runtime PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/game/majormud/runtime>")
target_link_libraries(wccmmud_runtime PRIVATE wccmmud_readable)
if(WIN32)
    target_link_libraries(wccmmud_runtime PRIVATE bcrypt)
else()
    find_package(SQLite3 REQUIRED)
    target_link_libraries(wccmmud_runtime PRIVATE SQLite::SQLite3)
endif()
set_target_properties(wccmmud_runtime PROPERTIES
    CXX_EXTENSIONS OFF
    OUTPUT_NAME wccmmud
    PREFIX "")

# Explicitly requested behavior verification. These checks exercise the real
# command adapters with controlled mutable records; they do not change native
# code or the shipped content. Off for normal game/server builds.
option(WCCMMUD_BUILD_BEHAVIOR_CHECKS "Build controlled command behavior checks" OFF)
if(WCCMMUD_BUILD_BEHAVIOR_CHECKS)
    get_target_property(WCCMMUD_CHECK_RUNTIME_SOURCES wccmmud_runtime SOURCES)
    list(REMOVE_ITEM WCCMMUD_CHECK_RUNTIME_SOURCES game/majormud/runtime/wccmmud_exports.cpp)
    add_library(wccmmud_check_runtime STATIC ${WCCMMUD_CHECK_RUNTIME_SOURCES})
    target_include_directories(wccmmud_check_runtime PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/game/majormud/runtime")
    target_link_libraries(wccmmud_check_runtime PUBLIC wccmmud_readable)
    if(WIN32)
        target_link_libraries(wccmmud_check_runtime PUBLIC bcrypt)
        add_executable(update_logical_source_check
            tests/update_logical_source_check.cpp game/majormud/runtime/update_logical_source.cpp)
        target_include_directories(update_logical_source_check PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/game/majormud/runtime")
        target_link_libraries(update_logical_source_check PRIVATE wccmmud_readable bcrypt)
        add_test(NAME behavior.update-logical-source COMMAND update_logical_source_check
            "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/update-logical-source-2026-10-31/wccupda2.dat"
            "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/update-logical-source-2026-10-31/wccupda2.upd"
            "${CMAKE_BINARY_DIR}")
        set_tests_properties(behavior.update-logical-source PROPERTIES LABELS "behavior;database" TIMEOUT 30)
    endif()
    add_executable(text_action_buffer_check tests/text_action_buffer_check.cpp)
    target_link_libraries(text_action_buffer_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.text-action-buffer COMMAND text_action_buffer_check "${CMAKE_BINARY_DIR}/text-action-buffer.json")
    set_tests_properties(behavior.text-action-buffer PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
    add_executable(recovery_marker_check tests/recovery_marker_check.cpp)
    target_link_libraries(recovery_marker_check PRIVATE wccmmud_runtime)
    add_executable(recovery_preload_host_check tests/recovery_preload_host_check.cpp)
    target_link_libraries(recovery_preload_host_check PRIVATE wccmmud_runtime wccmmud_check_runtime)

    add_executable(room_monster_cast_check tests/room_monster_cast_check.cpp)
    target_link_libraries(room_monster_cast_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.room-monster-cast COMMAND room_monster_cast_check "${CMAKE_BINARY_DIR}/room-monster-cast.json")
    set_tests_properties(behavior.room-monster-cast PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
    add_executable(monster_attack_sequence_check tests/monster_attack_sequence_check.cpp)
    target_link_libraries(monster_attack_sequence_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.monster-attack-sequence COMMAND monster_attack_sequence_check "${CMAKE_BINARY_DIR}/monster-attack-sequence.json")
    set_tests_properties(behavior.monster-attack-sequence PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
    add_executable(player_monster_attack_check tests/player_monster_attack_check.cpp)
    target_link_libraries(player_monster_attack_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.player-monster-attack COMMAND player_monster_attack_check "${CMAKE_BINARY_DIR}/player-monster-attack.json")
    set_tests_properties(behavior.player-monster-attack PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
    add_executable(monster_duel_check tests/monster_duel_check.cpp)
    target_link_libraries(monster_duel_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.monster-duel COMMAND monster_duel_check "${CMAKE_BINARY_DIR}/monster-duel.json")
    set_tests_properties(behavior.monster-duel PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
    add_executable(character_editor_check tests/character_editor_check.cpp)
    target_link_libraries(character_editor_check PRIVATE wccmmud_check_runtime)
    add_executable(fsd_form_check tests/fsd_form_check.cpp)
    target_link_libraries(fsd_form_check PRIVATE wccmmud_check_runtime)
    add_test(NAME behavior.fsd-editor-original
        COMMAND fsd_form_check
            "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/fsd-editor-2026-11-10/original-editor-capture.tsv"
            "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/fsd-editor-2026-11-10/original-editor-exit-capture.tsv")
    set_tests_properties(behavior.fsd-editor-original PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
    add_executable(character_appearance_check tests/character_appearance_check.cpp)
    target_link_libraries(character_appearance_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.character-appearance COMMAND character_appearance_check "${CMAKE_BINARY_DIR}/character-appearance.json")
    set_tests_properties(behavior.character-appearance PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
    add_executable(stat_amount_original_check tests/stat_amount_original_check.cpp)
    target_link_libraries(stat_amount_original_check PRIVATE wccmmud_readable)
    add_executable(restructure_experience_original_check tests/restructure_experience_original_check.cpp)
    target_link_libraries(restructure_experience_original_check PRIVATE wccmmud_readable)
    add_executable(calc_exp_needed_original_check tests/calc_exp_needed_original_check.cpp)
    target_link_libraries(calc_exp_needed_original_check PRIVATE wccmmud_readable)
    add_executable(mm_log_lifecycle_original_check tests/mm_log_lifecycle_original_check.cpp)
    target_link_libraries(mm_log_lifecycle_original_check PRIVATE wccmmud_readable)
    add_executable(error_log_lifecycle_original_check tests/error_log_lifecycle_original_check.cpp)
    target_link_libraries(error_log_lifecycle_original_check PRIVATE wccmmud_readable)
    add_executable(log_writer_original_check tests/log_writer_original_check.cpp)
    target_link_libraries(log_writer_original_check PRIVATE wccmmud_readable)
    add_executable(log_writer_host_check tests/log_writer_host_check.cpp)
    target_link_libraries(log_writer_host_check PRIVATE wccmmud_check_runtime)
    add_test(NAME behavior.log-writer-original
        COMMAND log_writer_original_check
            "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/log-writer-return-original-2026-11-04/original-cases.csv"
            "${CMAKE_CURRENT_BINARY_DIR}/analysis/log-writer-original-ctest.json")
    add_test(NAME behavior.error-log-lifecycle-original
        COMMAND error_log_lifecycle_original_check
            "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/error-log-lifecycle-original-2026-11-04/original-cases.csv"
            "${CMAKE_CURRENT_BINARY_DIR}/analysis/error-log-lifecycle-original-ctest.json")
    set_tests_properties(behavior.error-log-lifecycle-original PROPERTIES
        LABELS "behavior;oracle" TIMEOUT 30)
    add_executable(legal_level_original_check tests/legal_level_original_check.cpp)
    target_link_libraries(legal_level_original_check PRIVATE wccmmud_readable)
    add_executable(fighter_alignment_original_check tests/fighter_alignment_original_check.cpp)
    target_link_libraries(fighter_alignment_original_check PRIVATE wccmmud_readable)
    add_executable(release_callback_original_check tests/release_callback_original_check.cpp)
    target_link_libraries(release_callback_original_check PRIVATE wccmmud_readable)
    add_executable(end_listing_original_check tests/end_listing_original_check.cpp)
    target_link_libraries(end_listing_original_check PRIVATE wccmmud_readable)
    add_executable(recovery_mode_status_original_check tests/recovery_mode_status_original_check.cpp)
    target_link_libraries(recovery_mode_status_original_check PRIVATE wccmmud_readable)
    add_executable(xref_status_original_check tests/xref_status_original_check.cpp)
    target_link_libraries(xref_status_original_check PRIVATE wccmmud_readable)
    add_executable(xref_start_original_check tests/xref_start_original_check.cpp)
    target_link_libraries(xref_start_original_check PRIVATE wccmmud_readable)
    add_executable(xref_user_empty_poll_original_check tests/xref_user_empty_poll_original_check.cpp)
    target_link_libraries(xref_user_empty_poll_original_check PRIVATE wccmmud_readable)
    add_executable(xref_user_missing_account_original_check tests/xref_user_missing_account_original_check.cpp)
    target_link_libraries(xref_user_missing_account_original_check PRIVATE wccmmud_readable)
    add_executable(offline_delete_callback_original_check tests/offline_delete_callback_original_check.cpp)
    target_link_libraries(offline_delete_callback_original_check PRIVATE wccmmud_readable)
    add_executable(logout_callback_original_check tests/logout_callback_original_check.cpp)
    target_link_libraries(logout_callback_original_check PRIVATE wccmmud_readable)
    add_executable(diagnostic_display_original_check tests/diagnostic_display_original_check.cpp)
    target_link_libraries(diagnostic_display_original_check PRIVATE wccmmud_readable)
    add_executable(logon_callback_original_check tests/logon_callback_original_check.cpp)
    target_link_libraries(logon_callback_original_check PRIVATE wccmmud_readable)
    add_executable(status_input_original_check tests/status_input_original_check.cpp)
    target_link_libraries(status_input_original_check PRIVATE wccmmud_readable)
    add_executable(fixed_buffer_acquire_original_check tests/fixed_buffer_acquire_original_check.cpp)
    target_link_libraries(fixed_buffer_acquire_original_check PRIVATE wccmmud_readable)
    add_executable(fixed_buffer_release_original_check tests/fixed_buffer_release_original_check.cpp)
    target_link_libraries(fixed_buffer_release_original_check PRIVATE wccmmud_readable)
    add_executable(character_input_original_check tests/character_input_original_check.cpp)
    target_link_libraries(character_input_original_check PRIVATE wccmmud_readable)
    add_executable(character_input_failed_read_check tests/character_input_failed_read_check.cpp)
    target_link_libraries(character_input_failed_read_check PRIVATE wccmmud_readable)
    add_executable(character_negative_ctrl_u_check tests/character_negative_ctrl_u_check.cpp)
    target_link_libraries(character_negative_ctrl_u_check PRIVATE wccmmud_readable)
    add_executable(invalid_global_original_check tests/invalid_global_original_check.cpp)
    target_link_libraries(invalid_global_original_check PRIVATE wccmmud_readable)
    add_executable(fullscreen_host_original_check tests/fullscreen_host_original_check.cpp)
    target_link_libraries(fullscreen_host_original_check PRIVATE wccmmud_readable)
    add_executable(cmd_global_original_check tests/cmd_global_original_check.cpp)
    target_link_libraries(cmd_global_original_check PRIVATE wccmmud_readable)
    add_executable(hp_colour_original_check tests/hp_colour_original_check.cpp)
    target_link_libraries(hp_colour_original_check PRIVATE wccmmud_readable)
    add_executable(prf_prompt_original_check tests/prf_prompt_original_check.cpp)
    target_link_libraries(prf_prompt_original_check PRIVATE wccmmud_readable)
    add_executable(substitute_string_original_check tests/substitute_string_original_check.cpp)
    target_link_libraries(substitute_string_original_check PRIVATE wccmmud_readable)
    add_executable(system_cycle_original_check tests/system_cycle_original_check.cpp)
    target_link_libraries(system_cycle_original_check PRIVATE wccmmud_readable)
    add_executable(evil_list_predicate_original_check tests/evil_list_predicate_original_check.cpp)
    target_link_libraries(evil_list_predicate_original_check PRIVATE wccmmud_readable)
    add_executable(user_being_dragged_original_check tests/user_being_dragged_original_check.cpp)
    target_link_libraries(user_being_dragged_original_check PRIVATE wccmmud_readable)
    add_executable(sysop_text_wrapper_original_check tests/sysop_text_wrapper_original_check.cpp)
    target_link_libraries(sysop_text_wrapper_original_check PRIVATE wccmmud_readable)
    add_executable(vacation_init_original_check tests/vacation_init_original_check.cpp)
    target_link_libraries(vacation_init_original_check PRIVATE wccmmud_readable)
    add_executable(vacation_menu_original_check tests/vacation_menu_original_check.cpp)
    target_link_libraries(vacation_menu_original_check PRIVATE wccmmud_readable)
    add_executable(vacation_header_original_check tests/vacation_header_original_check.cpp)
    target_link_libraries(vacation_header_original_check PRIVATE wccmmud_readable)
    add_executable(vacation_choice_original_check tests/vacation_choice_original_check.cpp)
    target_link_libraries(vacation_choice_original_check PRIVATE wccmmud_readable)
    add_executable(player_d4_toggle_original_check tests/player_d4_toggle_original_check.cpp)
    target_link_libraries(player_d4_toggle_original_check PRIVATE wccmmud_readable)
    add_executable(addon_command_dispatch_original_check tests/addon_command_dispatch_original_check.cpp)
    target_link_libraries(addon_command_dispatch_original_check PRIVATE wccmmud_readable)
    add_executable(addon_description_original_check tests/addon_description_original_check.cpp)
    target_link_libraries(addon_description_original_check PRIVATE wccmmud_readable)
    add_executable(addon_codes_display_original_check tests/addon_codes_display_original_check.cpp)
    target_link_libraries(addon_codes_display_original_check PRIVATE wccmmud_readable)
    add_executable(addon_registration_original_check tests/addon_registration_original_check.cpp)
    target_link_libraries(addon_registration_original_check PRIVATE wccmmud_readable)
    add_executable(addon_life_original_check tests/addon_life_original_check.cpp)
    target_link_libraries(addon_life_original_check PRIVATE wccmmud_readable)
    add_executable(addon_wealth_original_check tests/addon_wealth_original_check.cpp)
    target_link_libraries(addon_wealth_original_check PRIVATE wccmmud_readable)
    add_executable(public_user_number_original_check tests/public_user_number_original_check.cpp)
    target_link_libraries(public_user_number_original_check PRIVATE wccmmud_readable)
    add_executable(public_name_query_original_check tests/public_name_query_original_check.cpp)
    target_link_libraries(public_name_query_original_check PRIVATE wccmmud_readable)
    add_executable(public_info_lookup_order_check tests/public_info_lookup_order_check.cpp)
    target_link_libraries(public_info_lookup_order_check PRIVATE wccmmud_readable)
    add_executable(public_info_full_original_check tests/public_info_full_original_check.cpp)
    target_link_libraries(public_info_full_original_check PRIVATE wccmmud_readable)
    add_executable(addon_name_match_original_check tests/addon_name_match_original_check.cpp)
    target_link_libraries(addon_name_match_original_check PRIVATE wccmmud_readable)
    add_executable(addon_lookup_original_check tests/addon_lookup_original_check.cpp)
    target_link_libraries(addon_lookup_original_check PRIVATE wccmmud_readable)
    add_executable(addon_map_clear_original_check tests/addon_map_clear_original_check.cpp)
    target_link_libraries(addon_map_clear_original_check PRIVATE wccmmud_readable)
    add_executable(subbbs_probe_original_check tests/subbbs_probe_original_check.cpp)
    target_link_libraries(subbbs_probe_original_check PRIVATE wccmmud_readable)
    add_executable(character_points_display_original_check tests/character_points_display_original_check.cpp)
    target_link_libraries(character_points_display_original_check PRIVATE wccmmud_readable)
    add_executable(addon_loader_whitespace_check tests/addon_loader_whitespace_check.cpp)
    target_link_libraries(addon_loader_whitespace_check PRIVATE wccmmud_readable)
    add_executable(evil_timer_original_check tests/evil_timer_original_check.cpp)
    target_link_libraries(evil_timer_original_check PRIVATE wccmmud_readable)
    add_executable(evil_timer_allocation_check tests/evil_timer_allocation_check.cpp)
    target_link_libraries(evil_timer_allocation_check PRIVATE wccmmud_readable)
    add_executable(evil_timer_remove_display_check tests/evil_timer_remove_display_check.cpp)
    target_link_libraries(evil_timer_remove_display_check PRIVATE wccmmud_readable)
    add_executable(add_evil_points_original_check tests/add_evil_points_original_check.cpp)
    target_link_libraries(add_evil_points_original_check PRIVATE wccmmud_readable)
    add_executable(evil_point_storage_original_check tests/evil_point_storage_original_check.cpp)
    target_link_libraries(evil_point_storage_original_check PRIVATE wccmmud_readable)
    add_executable(permanent_storage_original_check tests/permanent_storage_original_check.cpp)
    target_link_libraries(permanent_storage_original_check PRIVATE wccmmud_readable)
    add_executable(permanent_profile_resources_check tests/permanent_profile_resources_check.cpp)
    target_link_libraries(permanent_profile_resources_check PRIVATE wccmmud_readable)
    add_executable(evil_list_status_original_check tests/evil_list_status_original_check.cpp)
    target_link_libraries(evil_list_status_original_check PRIVATE wccmmud_readable)
    add_executable(packed_time_original_check tests/packed_time_original_check.cpp)
    target_link_libraries(packed_time_original_check PRIVATE wccmmud_readable)
    add_executable(class_race_validator_original_check tests/class_race_validator_original_check.cpp)
    target_link_libraries(class_race_validator_original_check PRIVATE wccmmud_readable)
    add_executable(spell_copy_pool_original_check tests/spell_copy_pool_original_check.cpp)
    target_link_libraries(spell_copy_pool_original_check PRIVATE wccmmud_readable)
    add_executable(spell_cache_get_original_check tests/spell_cache_get_original_check.cpp)
    target_link_libraries(spell_cache_get_original_check PRIVATE wccmmud_readable)
    add_executable(item_cache_get_original_check tests/item_cache_get_original_check.cpp)
    target_link_libraries(item_cache_get_original_check PRIVATE wccmmud_readable)
    add_executable(shop_cache_dirty_original_check tests/shop_cache_dirty_original_check.cpp)
    target_link_libraries(shop_cache_dirty_original_check PRIVATE wccmmud_readable)
    add_executable(auxiliary_cache_dirty_original_check tests/auxiliary_cache_dirty_original_check.cpp)
    target_link_libraries(auxiliary_cache_dirty_original_check PRIVATE wccmmud_readable)
    add_executable(auxiliary_cache_save_original_check tests/auxiliary_cache_save_original_check.cpp)
    target_link_libraries(auxiliary_cache_save_original_check PRIVATE wccmmud_readable)
    add_executable(auxiliary_cache_load_original_check tests/auxiliary_cache_load_original_check.cpp)
    target_link_libraries(auxiliary_cache_load_original_check PRIVATE wccmmud_readable)
    add_executable(bankbook_get_original_check tests/bankbook_get_original_check.cpp)
    target_link_libraries(bankbook_get_original_check PRIVATE wccmmud_readable)
    add_executable(bankbook_total_original_check tests/bankbook_total_original_check.cpp)
    target_link_libraries(bankbook_total_original_check PRIVATE wccmmud_readable)
    add_executable(bankbook_list_original_check tests/bankbook_list_original_check.cpp)
    target_link_libraries(bankbook_list_original_check PRIVATE wccmmud_readable)
    add_executable(bank_balance_original_check tests/bank_balance_original_check.cpp)
    target_link_libraries(bank_balance_original_check PRIVATE wccmmud_readable)
    add_executable(bankbook_command_original_check tests/bankbook_command_original_check.cpp)
    target_link_libraries(bankbook_command_original_check PRIVATE wccmmud_readable)
    add_executable(bank_transfer_command_original_check tests/bank_transfer_command_original_check.cpp)
    target_link_libraries(bank_transfer_command_original_check PRIVATE wccmmud_readable)
    add_executable(bank_transfer_original_check tests/bank_transfer_original_check.cpp)
    target_link_libraries(bank_transfer_original_check PRIVATE wccmmud_readable)
    add_executable(deduct_currency_original_check tests/deduct_currency_original_check.cpp)
    target_link_libraries(deduct_currency_original_check PRIVATE wccmmud_readable)
    add_executable(wealth_display_original_check tests/wealth_display_original_check.cpp)
    target_link_libraries(wealth_display_original_check PRIVATE wccmmud_readable)
    add_executable(bankbook_delete_original_check tests/bankbook_delete_original_check.cpp)
    target_link_libraries(bankbook_delete_original_check PRIVATE wccmmud_readable)
    add_executable(gang_get_original_check tests/gang_get_original_check.cpp)
    target_link_libraries(gang_get_original_check PRIVATE wccmmud_readable)
    add_executable(cache_diagnostics_original_check tests/cache_diagnostics_original_check.cpp)
    target_link_libraries(cache_diagnostics_original_check PRIVATE wccmmud_readable)
    add_executable(spell_cache_services_original_check tests/spell_cache_services_original_check.cpp)
    target_link_libraries(spell_cache_services_original_check PRIVATE wccmmud_readable)
    add_executable(item_cache_services_original_check tests/item_cache_services_original_check.cpp)
    target_link_libraries(item_cache_services_original_check PRIVATE wccmmud_readable)
    add_executable(known_monster_cache_services_original_check tests/known_monster_cache_services_original_check.cpp)
    target_link_libraries(known_monster_cache_services_original_check PRIVATE wccmmud_readable)
    add_executable(message_cache_services_original_check tests/message_cache_services_original_check.cpp)
    target_link_libraries(message_cache_services_original_check PRIVATE wccmmud_readable)
    add_executable(message_cache_get_original_check tests/message_cache_get_original_check.cpp)
    target_link_libraries(message_cache_get_original_check PRIVATE wccmmud_readable)
    add_executable(spell_cache_clear_original_check tests/spell_cache_clear_original_check.cpp)
    target_link_libraries(spell_cache_clear_original_check PRIVATE wccmmud_readable)
    add_executable(class_race_cache_clear_original_check tests/class_race_cache_clear_original_check.cpp)
    target_link_libraries(class_race_cache_clear_original_check PRIVATE wccmmud_readable)
    add_executable(player_clear_original_check tests/player_clear_original_check.cpp)
    target_link_libraries(player_clear_original_check PRIVATE wccmmud_readable)
    add_executable(shop_cache_clear_original_check tests/shop_cache_clear_original_check.cpp)
    target_link_libraries(shop_cache_clear_original_check PRIVATE wccmmud_readable)
    add_executable(auxiliary_cache_clear_all_original_check tests/auxiliary_cache_clear_all_original_check.cpp)
    target_link_libraries(auxiliary_cache_clear_all_original_check PRIVATE wccmmud_readable)
    add_executable(auxiliary_cache_single_clear_original_check tests/auxiliary_cache_single_clear_original_check.cpp)
    target_link_libraries(auxiliary_cache_single_clear_original_check PRIVATE wccmmud_readable)
    add_executable(item_cache_clear_original_check tests/item_cache_clear_original_check.cpp)
    target_link_libraries(item_cache_clear_original_check PRIVATE wccmmud_readable)
    add_executable(known_monster_cache_clear_original_check tests/known_monster_cache_clear_original_check.cpp)
    target_link_libraries(known_monster_cache_clear_original_check PRIVATE wccmmud_readable)
    add_executable(monster_cache_clear_original_check tests/monster_cache_clear_original_check.cpp)
    target_link_libraries(monster_cache_clear_original_check PRIVATE wccmmud_readable)
    add_executable(last_monster_number_original_check tests/last_monster_number_original_check.cpp)
    target_link_libraries(last_monster_number_original_check PRIVATE wccmmud_readable)
    add_executable(item_room_last_number_original_check tests/item_room_last_number_original_check.cpp)
    target_link_libraries(item_room_last_number_original_check PRIVATE wccmmud_readable)
    add_executable(spell_last_lookup_original_check tests/spell_last_lookup_original_check.cpp)
    target_link_libraries(spell_last_lookup_original_check PRIVATE wccmmud_readable)
    add_executable(ljnsame_original_check tests/ljnsame_original_check.cpp)
    target_link_libraries(ljnsame_original_check PRIVATE wccmmud_readable)
    add_executable(room_monster_slots_original_check tests/room_monster_slots_original_check.cpp)
    target_link_libraries(room_monster_slots_original_check PRIVATE wccmmud_readable)
    add_executable(item_ability_original_check tests/item_ability_original_check.cpp)
    target_link_libraries(item_ability_original_check PRIVATE wccmmud_readable)
    add_executable(spell_ability_original_check tests/spell_ability_original_check.cpp)
    target_link_libraries(spell_ability_original_check PRIVATE wccmmud_readable)
    add_executable(multiple_option_original_check tests/multiple_option_original_check.cpp)
    target_link_libraries(multiple_option_original_check PRIVATE wccmmud_readable)
    add_executable(termination_flags_original_check tests/termination_flags_original_check.cpp)
    target_link_libraries(termination_flags_original_check PRIVATE wccmmud_readable)
    add_executable(autocombat_state_original_check tests/autocombat_state_original_check.cpp)
    target_link_libraries(autocombat_state_original_check PRIVATE wccmmud_readable)
    add_executable(autocombat_small_roots_check tests/autocombat_small_roots_check.cpp)
    target_link_libraries(autocombat_small_roots_check PRIVATE wccmmud_readable)
    add_executable(protected_reason_original_check tests/protected_reason_original_check.cpp)
    target_link_libraries(protected_reason_original_check PRIVATE wccmmud_readable)
    add_executable(action_target_user_reread_check tests/action_target_user_reread_check.cpp)
    target_link_libraries(action_target_user_reread_check PRIVATE wccmmud_readable)
    add_executable(action_index_original_check tests/action_index_original_check.cpp)
    target_link_libraries(action_index_original_check PRIVATE wccmmud_readable)
    add_executable(action_name_output_check tests/action_name_output_check.cpp)
    target_link_libraries(action_name_output_check PRIVATE wccmmud_readable)
    add_executable(inventory_frame_count_check tests/inventory_frame_count_check.cpp)
    target_link_libraries(inventory_frame_count_check PRIVATE wccmmud_readable)
    add_executable(action_copper_original_check tests/action_copper_original_check.cpp)
    target_link_libraries(action_copper_original_check PRIVATE wccmmud_readable)
    add_executable(action_message_original_check tests/action_message_original_check.cpp)
    target_link_libraries(action_message_original_check PRIVATE wccmmud_readable)
    add_executable(needmonster_original_check tests/needmonster_original_check.cpp)
    target_link_libraries(needmonster_original_check PRIVATE wccmmud_readable)
    add_executable(checkspell_original_check tests/checkspell_original_check.cpp)
    target_link_libraries(checkspell_original_check PRIVATE wccmmud_readable)
    add_executable(action_learnspell_original_check tests/action_learnspell_original_check.cpp)
    target_link_libraries(action_learnspell_original_check PRIVATE wccmmud_readable)
    add_executable(action_testskill_original_check tests/action_testskill_original_check.cpp)
    target_link_libraries(action_testskill_original_check PRIVATE wccmmud_readable)
    add_executable(use_spell_target_original_check tests/use_spell_target_original_check.cpp)
    target_link_libraries(use_spell_target_original_check PRIVATE wccmmud_readable)
    add_executable(player_flag_original_check tests/player_flag_original_check.cpp)
    target_link_libraries(player_flag_original_check PRIVATE wccmmud_readable)
    add_executable(exit_visibility_original_check tests/exit_visibility_original_check.cpp)
    target_link_libraries(exit_visibility_original_check PRIVATE wccmmud_readable)
    add_executable(user_is_wearing_original_check tests/user_is_wearing_original_check.cpp)
    target_link_libraries(user_is_wearing_original_check PRIVATE wccmmud_readable)
    add_executable(confirm_monster_room_original_check tests/confirm_monster_room_original_check.cpp)
    target_link_libraries(confirm_monster_room_original_check PRIVATE wccmmud_readable)
    add_executable(find_monster_memory_original_check tests/find_monster_memory_original_check.cpp)
    target_link_libraries(find_monster_memory_original_check PRIVATE wccmmud_readable)
    add_executable(find_any_action_target_original_check tests/find_any_action_target_original_check.cpp)
    target_link_libraries(find_any_action_target_original_check PRIVATE wccmmud_readable)
    add_executable(autocombat_targets_original_check tests/autocombat_targets_original_check.cpp)
    target_link_libraries(autocombat_targets_original_check PRIVATE wccmmud_readable)
    add_executable(autocombat_cleanup_original_check tests/autocombat_cleanup_original_check.cpp)
    target_link_libraries(autocombat_cleanup_original_check PRIVATE wccmmud_readable)
    add_executable(autocombat_against_original_check tests/autocombat_against_original_check.cpp)
    target_link_libraries(autocombat_against_original_check PRIVATE wccmmud_readable)
    add_executable(item_display_debug_original_check tests/item_display_debug_original_check.cpp)
    target_link_libraries(item_display_debug_original_check PRIVATE wccmmud_readable)
    add_executable(emulation_flags_original_check tests/emulation_flags_original_check.cpp)
    target_link_libraries(emulation_flags_original_check PRIVATE wccmmud_readable)
    add_executable(emulation_lifecycle_original_check tests/emulation_lifecycle_original_check.cpp)
    target_link_libraries(emulation_lifecycle_original_check PRIVATE wccmmud_readable)
    add_executable(talk_mode_original_check tests/talk_mode_original_check.cpp)
    target_link_libraries(talk_mode_original_check PRIVATE wccmmud_readable)
    add_executable(exit_interruption_original_check tests/exit_interruption_original_check.cpp)
    target_link_libraries(exit_interruption_original_check PRIVATE wccmmud_readable)
    add_executable(level_reconciliation_original_check tests/level_reconciliation_original_check.cpp)
    target_link_libraries(level_reconciliation_original_check PRIVATE wccmmud_readable)
    add_executable(legacy_ability_original_check tests/legacy_ability_original_check.cpp)
    target_link_libraries(legacy_ability_original_check PRIVATE wccmmud_readable)
    add_executable(main_menu_original_check tests/main_menu_original_check.cpp)
    target_link_libraries(main_menu_original_check PRIVATE wccmmud_readable)
    add_executable(race_class_original_check tests/race_class_original_check.cpp)
    target_link_libraries(race_class_original_check PRIVATE wccmmud_readable)
    add_executable(permanent_profile_original_check tests/permanent_profile_original_check.cpp)
    target_link_libraries(permanent_profile_original_check PRIVATE wccmmud_readable)
    add_executable(help_routing_original_check tests/help_routing_original_check.cpp)
    target_link_libraries(help_routing_original_check PRIVATE wccmmud_readable)
    add_executable(player_spell_target_original_check tests/player_spell_target_original_check.cpp)
    target_link_libraries(player_spell_target_original_check PRIVATE wccmmud_readable)
    add_executable(monster_spell_target_original_check tests/monster_spell_target_original_check.cpp)
    target_link_libraries(monster_spell_target_original_check PRIVATE wccmmud_readable)
    add_executable(monster_weapon_ability158_original_check tests/monster_weapon_ability158_original_check.cpp)
    target_link_libraries(monster_weapon_ability158_original_check PRIVATE wccmmud_readable)
    add_executable(monster_spell_select_dispatch_original_check tests/monster_spell_select_dispatch_original_check.cpp)
    target_link_libraries(monster_spell_select_dispatch_original_check PRIVATE wccmmud_readable)
    add_executable(monster_self_cast_original_check tests/monster_self_cast_original_check.cpp)
    target_link_libraries(monster_self_cast_original_check PRIVATE wccmmud_readable)
    add_executable(target_count_original_check tests/target_count_original_check.cpp)
    target_link_libraries(target_count_original_check PRIVATE wccmmud_readable)
    add_executable(monster_reload_failure_check tests/monster_reload_failure_check.cpp)
    target_link_libraries(monster_reload_failure_check PRIVATE wccmmud_readable)
    add_executable(evil_warnings_original_check tests/evil_warnings_original_check.cpp)
    target_link_libraries(evil_warnings_original_check PRIVATE wccmmud_readable)
    if(MINGW)
        add_executable(monster_reload_failure_optimized_check tests/monster_reload_failure_check.cpp game/majormud/native/monsters/target_filter_methods.cpp)
        target_compile_options(monster_reload_failure_optimized_check PRIVATE -O2)
        target_link_libraries(monster_reload_failure_optimized_check PRIVATE wccmmud_readable)
        add_executable(evil_warnings_optimized_check tests/evil_warnings_original_check.cpp game/majormud/native/monsters/target_filter_methods.cpp)
        target_compile_options(evil_warnings_optimized_check PRIVATE -O2)
        target_link_libraries(evil_warnings_optimized_check PRIVATE wccmmud_readable)
        add_executable(evil_timer_optimized_check tests/evil_timer_original_check.cpp game/majormud/native/core/support_methods.cpp)
        target_compile_options(evil_timer_optimized_check PRIVATE -O2)
        target_link_libraries(evil_timer_optimized_check PRIVATE wccmmud_readable)
        add_executable(evil_timer_allocation_optimized_check tests/evil_timer_allocation_check.cpp game/majormud/native/core/support_methods.cpp)
        target_compile_options(evil_timer_allocation_optimized_check PRIVATE -O2)
        target_link_libraries(evil_timer_allocation_optimized_check PRIVATE wccmmud_readable)
        add_executable(evil_timer_remove_display_optimized_check tests/evil_timer_remove_display_check.cpp game/majormud/native/core/support_methods.cpp)
        target_compile_options(evil_timer_remove_display_optimized_check PRIVATE -O2)
        target_link_libraries(evil_timer_remove_display_optimized_check PRIVATE wccmmud_readable)
        # Keep one optimization level throughout this archive. Mixing explicit
        # O2 game objects with the default archive lets x86 COFF template symbols
        # pull duplicate default objects during archive resolution.
        add_library(wccmmud_readable_optimized STATIC ${WCCMMUD_READABLE_SOURCES})
        get_target_property(WCCMMUD_READABLE_INCLUDES wccmmud_readable INTERFACE_INCLUDE_DIRECTORIES)
        target_include_directories(wccmmud_readable_optimized PUBLIC ${WCCMMUD_READABLE_INCLUDES})
        target_compile_options(wccmmud_readable_optimized PRIVATE -O2)
        add_executable(add_evil_points_optimized_check tests/add_evil_points_original_check.cpp)
        target_compile_options(add_evil_points_optimized_check PRIVATE -O2)
        target_link_libraries(add_evil_points_optimized_check PRIVATE wccmmud_readable_optimized)
        add_executable(evil_point_storage_optimized_check tests/evil_point_storage_original_check.cpp)
        target_compile_options(evil_point_storage_optimized_check PRIVATE -O2)
        target_link_libraries(evil_point_storage_optimized_check PRIVATE wccmmud_readable_optimized)
        add_executable(permanent_storage_optimized_check tests/permanent_storage_original_check.cpp)
        target_compile_options(permanent_storage_optimized_check PRIVATE -O2)
        target_link_libraries(permanent_storage_optimized_check PRIVATE wccmmud_readable_optimized)
        add_executable(permanent_profile_resources_optimized_check tests/permanent_profile_resources_check.cpp)
        target_compile_options(permanent_profile_resources_optimized_check PRIVATE -O2)
        target_link_libraries(permanent_profile_resources_optimized_check PRIVATE wccmmud_readable_optimized)
        add_executable(generic_cleanup_optimized_check tests/generic_cleanup_original_check.cpp)
        target_compile_options(generic_cleanup_optimized_check PRIVATE -O2)
        target_link_libraries(generic_cleanup_optimized_check PRIVATE wccmmud_readable_optimized)
        add_executable(limited_refresh_controller_optimized_check tests/limited_refresh_controller_check.cpp)
        target_compile_options(limited_refresh_controller_optimized_check PRIVATE -O2)
        target_link_libraries(limited_refresh_controller_optimized_check PRIVATE wccmmud_readable_optimized)
        add_executable(limited_refresh_search_optimized_check tests/limited_refresh_search_check.cpp)
        target_compile_options(limited_refresh_search_optimized_check PRIVATE -O2)
        target_link_libraries(limited_refresh_search_optimized_check PRIVATE wccmmud_readable_optimized)
        add_executable(limited_refresh_reconcile_optimized_check tests/limited_refresh_reconcile_check.cpp)
        target_compile_options(limited_refresh_reconcile_optimized_check PRIVATE -O2)
        target_link_libraries(limited_refresh_reconcile_optimized_check PRIVATE wccmmud_readable_optimized)
        add_executable(limited_item_list_optimized_check tests/limited_item_list_original_check.cpp)
        target_compile_options(limited_item_list_optimized_check PRIVATE -O2)
        target_link_libraries(limited_item_list_optimized_check PRIVATE wccmmud_readable_optimized)
        add_executable(update_polling_optimized_check tests/update_polling_original_check.cpp)
        target_compile_options(update_polling_optimized_check PRIVATE -O2)
        target_link_libraries(update_polling_optimized_check PRIVATE wccmmud_readable_optimized)
        add_executable(update_open_optimized_check tests/update_open_original_check.cpp)
        target_compile_options(update_open_optimized_check PRIVATE -O2)
        target_link_libraries(update_open_optimized_check PRIVATE wccmmud_readable_optimized)
        add_executable(update_dispatch_optimized_check tests/update_dispatch_original_check.cpp)
        target_compile_options(update_dispatch_optimized_check PRIVATE -O2)
        target_link_libraries(update_dispatch_optimized_check PRIVATE wccmmud_readable_optimized)
        add_executable(update_write_optimized_check tests/update_write_original_check.cpp)
        target_compile_options(update_write_optimized_check PRIVATE -O2)
        target_link_libraries(update_write_optimized_check PRIVATE wccmmud_readable_optimized)
        add_executable(update_insert_optimized_check tests/update_insert_original_check.cpp)
        target_compile_options(update_insert_optimized_check PRIVATE -O2)
        target_link_libraries(update_insert_optimized_check PRIVATE wccmmud_readable_optimized)
        add_executable(update_fixed_insert_optimized_check tests/update_fixed_insert_original_check.cpp)
        target_compile_options(update_fixed_insert_optimized_check PRIVATE -O2)
        target_link_libraries(update_fixed_insert_optimized_check PRIVATE wccmmud_readable_optimized)
        add_executable(update_room_shop_insert_optimized_check tests/update_room_shop_insert_original_check.cpp)
        target_compile_options(update_room_shop_insert_optimized_check PRIVATE -O2)
        target_link_libraries(update_room_shop_insert_optimized_check PRIVATE wccmmud_readable_optimized)
        add_executable(update_item_spell_insert_optimized_check tests/update_item_spell_insert_original_check.cpp)
        target_compile_options(update_item_spell_insert_optimized_check PRIVATE -O2)
        target_link_libraries(update_item_spell_insert_optimized_check PRIVATE wccmmud_readable_optimized)
        add_executable(update_known_message_insert_optimized_check tests/update_known_message_insert_original_check.cpp)
        target_compile_options(update_known_message_insert_optimized_check PRIVATE -O2)
        target_link_libraries(update_known_message_insert_optimized_check PRIVATE wccmmud_readable_optimized)
    endif()
    add_executable(group_id_original_check tests/group_id_original_check.cpp)
    add_executable(generic_cleanup_original_check tests/generic_cleanup_original_check.cpp)
    target_link_libraries(generic_cleanup_original_check PRIVATE wccmmud_readable)
    add_executable(limited_refresh_controller_check tests/limited_refresh_controller_check.cpp)
    target_link_libraries(limited_refresh_controller_check PRIVATE wccmmud_readable)
    add_executable(limited_refresh_search_check tests/limited_refresh_search_check.cpp)
    target_link_libraries(limited_refresh_search_check PRIVATE wccmmud_readable)
    add_executable(limited_refresh_reconcile_check tests/limited_refresh_reconcile_check.cpp)
    target_link_libraries(limited_refresh_reconcile_check PRIVATE wccmmud_readable)
    add_executable(limited_item_list_original_check tests/limited_item_list_original_check.cpp)
    target_link_libraries(limited_item_list_original_check PRIVATE wccmmud_readable)
    add_executable(update_polling_original_check tests/update_polling_original_check.cpp)
    target_link_libraries(update_polling_original_check PRIVATE wccmmud_readable)
    add_executable(original_fixture_hex_check tests/original_fixture_hex_check.cpp)
    target_compile_features(original_fixture_hex_check PRIVATE cxx_std_17)
    add_executable(update_open_original_check tests/update_open_original_check.cpp)
    target_link_libraries(update_open_original_check PRIVATE wccmmud_readable)
    add_executable(update_dispatch_original_check tests/update_dispatch_original_check.cpp)
    target_link_libraries(update_dispatch_original_check PRIVATE wccmmud_readable)
    add_executable(update_write_original_check tests/update_write_original_check.cpp)
    target_link_libraries(update_write_original_check PRIVATE wccmmud_readable)
    add_executable(update_insert_original_check tests/update_insert_original_check.cpp)
    target_link_libraries(update_insert_original_check PRIVATE wccmmud_readable)
    add_executable(update_fixed_insert_original_check tests/update_fixed_insert_original_check.cpp)
    target_link_libraries(update_fixed_insert_original_check PRIVATE wccmmud_readable)
    add_executable(update_room_shop_insert_original_check tests/update_room_shop_insert_original_check.cpp)
    target_link_libraries(update_room_shop_insert_original_check PRIVATE wccmmud_readable)
    add_executable(update_item_spell_insert_original_check tests/update_item_spell_insert_original_check.cpp)
    target_link_libraries(update_item_spell_insert_original_check PRIVATE wccmmud_readable)
    add_executable(update_known_message_insert_original_check tests/update_known_message_insert_original_check.cpp)
    target_link_libraries(update_known_message_insert_original_check PRIVATE wccmmud_readable)
    add_executable(generic_cleanup_host_check tests/generic_cleanup_host_check.cpp)
    target_link_libraries(generic_cleanup_host_check PRIVATE wccmmud_check_runtime)
    target_link_libraries(group_id_original_check PRIVATE wccmmud_readable)
    add_executable(player_location_original_check tests/player_location_original_check.cpp)
    target_link_libraries(player_location_original_check PRIVATE wccmmud_readable)
    add_executable(set_player_room_original_check tests/set_player_room_original_check.cpp)
    target_link_libraries(set_player_room_original_check PRIVATE wccmmud_readable)
    add_executable(movement_leaf_original_check tests/movement_leaf_original_check.cpp)
    target_link_libraries(movement_leaf_original_check PRIVATE wccmmud_readable)
    add_executable(cmd_search_original_check tests/cmd_search_original_check.cpp)
    target_link_libraries(cmd_search_original_check PRIVATE wccmmud_readable)
    add_executable(cmd_track_original_check tests/cmd_track_original_check.cpp)
    target_link_libraries(cmd_track_original_check PRIVATE wccmmud_readable)
    add_executable(conversation_commands_original_check
        tests/conversation_commands_original_check.cpp)
    add_executable(aid_root_check tests/aid_root_check.cpp)
    target_link_libraries(aid_root_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.aid-root COMMAND aid_root_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/aid-root-2026-11-04/original-cases.tsv" 15)
    set_tests_properties(behavior.aid-root PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)

    add_executable(remove_gang_root_check tests/remove_gang_root_check.cpp)
    target_link_libraries(remove_gang_root_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.remove-gang-root COMMAND remove_gang_root_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/gang-membership-2026-11-04/remove-gang-cases.tsv" 32)
    set_tests_properties(behavior.remove-gang-root PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)

    add_executable(join_gang_root_check tests/join_gang_root_check.cpp)
    target_link_libraries(join_gang_root_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.join-gang-root COMMAND join_gang_root_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/gang-membership-2026-11-04/join-gang-cases.tsv" 32)
    set_tests_properties(behavior.join-gang-root PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)

    add_executable(cmd_leave_root_check tests/cmd_leave_root_check.cpp)
    target_link_libraries(cmd_leave_root_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.cmd-leave-root COMMAND cmd_leave_root_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/gang-command-roots-2026-11-04/cmd-leave-cases.tsv" 27)
    set_tests_properties(behavior.cmd-leave-root PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)

    add_executable(cmd_join_root_check tests/cmd_join_root_check.cpp)
    target_link_libraries(cmd_join_root_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.cmd-join-root COMMAND cmd_join_root_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/gang-command-roots-2026-11-04/cmd-join-cases.tsv" 34)
    set_tests_properties(behavior.cmd-join-root PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)

    add_executable(cmd_invite_root_check tests/cmd_invite_root_check.cpp)
    target_link_libraries(cmd_invite_root_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.cmd-invite-root COMMAND cmd_invite_root_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/gang-invite-commands-2026-11-04/cmd-invite-cases.tsv" 48)
    set_tests_properties(behavior.cmd-invite-root PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)

    add_executable(cmd_uninvite_root_check tests/cmd_uninvite_root_check.cpp)
    target_link_libraries(cmd_uninvite_root_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.cmd-uninvite-root COMMAND cmd_uninvite_root_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/gang-invite-commands-2026-11-04/cmd-uninvite-cases.tsv" 40)
    set_tests_properties(behavior.cmd-uninvite-root PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)

    add_executable(cmd_follow_root_check tests/cmd_follow_root_check.cpp)
    target_link_libraries(cmd_follow_root_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.cmd-follow-root COMMAND cmd_follow_root_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/follow-broadcast-roots-2026-11-04/cmd-follow-cases.tsv" 38)
    set_tests_properties(behavior.cmd-follow-root PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)

    add_executable(cmd_broadcast_root_check tests/cmd_broadcast_root_check.cpp)
    target_link_libraries(cmd_broadcast_root_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.cmd-broadcast-root COMMAND cmd_broadcast_root_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/follow-broadcast-roots-2026-11-04/cmd-broadcast-cases.tsv" 43)
    set_tests_properties(behavior.cmd-broadcast-root PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)

    add_executable(cmd_disband_root_check tests/cmd_disband_root_check.cpp)
    target_link_libraries(cmd_disband_root_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.cmd-disband-root COMMAND cmd_disband_root_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/gang-create-disband-roots-2026-11-04/cmd-disband-cases.tsv" 28)
    set_tests_properties(behavior.cmd-disband-root PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)

    add_executable(cmd_create_root_check tests/cmd_create_root_check.cpp)
    target_link_libraries(cmd_create_root_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.cmd-create-root COMMAND cmd_create_root_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/gang-create-disband-roots-2026-11-04/cmd-create-cases.tsv")
    set_tests_properties(behavior.cmd-create-root PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)

    add_executable(cmd_broadgang_root_check tests/cmd_broadgang_root_check.cpp)
    target_link_libraries(cmd_broadgang_root_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.cmd-broadgang-root COMMAND cmd_broadgang_root_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/broadgang-root-2026-11-04/cmd-broadgang-cases.tsv")
    set_tests_properties(behavior.cmd-broadgang-root PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)

    add_executable(display_gang_members_root_check tests/display_gang_members_root_check.cpp)
    target_link_libraries(display_gang_members_root_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.display-gang-members-root COMMAND display_gang_members_root_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/display-gang-members-root-2026-11-04/display-gang-members-cases.tsv")
    set_tests_properties(behavior.display-gang-members-root PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)

    add_executable(display_next_gang_member_root_check tests/display_next_gang_member_root_check.cpp)
    target_link_libraries(display_next_gang_member_root_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.display-next-gang-member-root COMMAND display_next_gang_member_root_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/display-next-gang-member-root-2026-11-04/display-next-gang-member-cases.tsv")
    set_tests_properties(behavior.display-next-gang-member-root PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)

    add_executable(cmd_topten_root_check tests/cmd_topten_root_check.cpp)
    target_link_libraries(cmd_topten_root_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.cmd-topten-root COMMAND cmd_topten_root_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/topten-root-2026-11-04/cmd-topten-cases.tsv")
    set_tests_properties(behavior.cmd-topten-root PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)

    add_executable(display_topten_root_check tests/display_topten_root_check.cpp)
    target_link_libraries(display_topten_root_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.display-topten-root COMMAND display_topten_root_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/display-topten-root-2026-11-04/display-topten-cases.tsv")
    set_tests_properties(behavior.display-topten-root PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)

    add_executable(display_next_topten_root_check tests/display_next_topten_root_check.cpp)
    target_link_libraries(display_next_topten_root_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.display-next-topten-root COMMAND display_next_topten_root_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/display-next-topten-root-2026-11-04/display-next-topten-cases.tsv")
    set_tests_properties(behavior.display-next-topten-root PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)

    add_executable(display_only_topten_root_check tests/display_only_topten_root_check.cpp)
    target_link_libraries(display_only_topten_root_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.display-only-topten-root COMMAND display_only_topten_root_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/display-only-topten-root-2026-11-04/display-only-topten-cases.tsv")
    set_tests_properties(behavior.display-only-topten-root PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)

    add_executable(remove_reroll_root_check tests/remove_reroll_root_check.cpp)
    target_link_libraries(remove_reroll_root_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.remove-reroll-root COMMAND remove_reroll_root_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/remove-reroll-root-2026-11-04/remove-reroll-cases.tsv")
    set_tests_properties(behavior.remove-reroll-root PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)

    add_executable(topten_rebuild_count_check tests/topten_rebuild_count_check.cpp)
    target_link_libraries(topten_rebuild_count_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.topten-rebuild-count COMMAND topten_rebuild_count_check)
    set_tests_properties(behavior.topten-rebuild-count PROPERTIES LABELS "behavior;host" TIMEOUT 30)

    add_executable(update_edit_root_check tests/update_edit_root_check.cpp)
    target_link_libraries(update_edit_root_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.update-edit-root COMMAND update_edit_root_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/update-edit-root-2026-11-04/update-edit-cases.tsv")
    set_tests_properties(behavior.update-edit-root PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)

    add_executable(generate_top_list_root_check tests/generate_top_list_root_check.cpp)
    target_link_libraries(generate_top_list_root_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.generate-top-list-root COMMAND generate_top_list_root_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/generate-top-list-2026-11-04/generate-top-list-cases.tsv")
    set_tests_properties(behavior.generate-top-list-root PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)

    add_executable(update_top_list_root_check tests/update_top_list_root_check.cpp)
    target_link_libraries(update_top_list_root_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.update-top-list-root COMMAND update_top_list_root_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/update-top-list-root-2026-11-04/update-top-list-cases.tsv")
    set_tests_properties(behavior.update-top-list-root PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)

    add_executable(remove_group_root_check tests/remove_group_root_check.cpp)
    target_link_libraries(remove_group_root_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.remove-group-root COMMAND remove_group_root_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/monster-follow-group-2026-11-04/remove-group-cases.tsv" 16)
    set_tests_properties(behavior.remove-group-root PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)

    add_executable(monster_follow_root_check tests/monster_follow_root_check.cpp)
    target_link_libraries(monster_follow_root_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.monster-follow-root COMMAND monster_follow_root_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/monster-follow-group-2026-11-04/monster-follow-cases.tsv" 23)
    set_tests_properties(behavior.monster-follow-root PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
    if(WIN32)
        find_package(Python3 COMPONENTS Interpreter REQUIRED)
        add_test(NAME behavior.monster-follow-faults COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/tools/analysis/check_monster_follow_faults.py"
            --executable "$<TARGET_FILE:monster_follow_root_check>"
            --corpus "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/monster-follow-group-2026-11-04/monster-follow-cases.tsv"
            --report "${CMAKE_CURRENT_BINARY_DIR}/analysis/monster-follow-faults-ctest.json")
        set_tests_properties(behavior.monster-follow-faults PROPERTIES LABELS "behavior;oracle" TIMEOUT 50)
    endif()

    add_executable(invite_root_check tests/invite_root_check.cpp)
    target_link_libraries(invite_root_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.invite-root COMMAND invite_root_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/invite-follow-family-2026-11-04/invite-cases.tsv" 18)
    set_tests_properties(behavior.invite-root PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)

    add_executable(following_root_check tests/following_root_check.cpp)
    target_link_libraries(following_root_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.following-root COMMAND following_root_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/invite-follow-family-2026-11-04/following-cases.tsv" 17)
    set_tests_properties(behavior.following-root PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)

    add_executable(gang_cleanup_family_check tests/gang_cleanup_family_check.cpp)
    target_link_libraries(gang_cleanup_family_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.gang-cleanup-family COMMAND gang_cleanup_family_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/quit-cleanup-family-2026-11-04/gang-cases.tsv")
    set_tests_properties(behavior.gang-cleanup-family PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
    add_executable(angel_cleanup_family_check tests/angel_cleanup_family_check.cpp)
    target_link_libraries(angel_cleanup_family_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.angel-cleanup-family COMMAND angel_cleanup_family_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/quit-cleanup-family-2026-11-04/angel-cases.tsv")
    set_tests_properties(behavior.angel-cleanup-family PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
    add_executable(quit_root_family_check tests/quit_root_family_check.cpp)
    target_link_libraries(quit_root_family_check PRIVATE wccmmud_readable)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(quit_root_family_check PRIVATE -ffunction-sections -fdata-sections)
        target_link_options(quit_root_family_check PRIVATE -Wl,--gc-sections)
    endif()
    add_test(NAME behavior.quit-root-family COMMAND quit_root_family_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/quit-cleanup-family-2026-11-04/quit-cases.tsv")
    set_tests_properties(behavior.quit-root-family PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
    add_executable(quit_cleanup_family_check tests/quit_cleanup_family_check.cpp)
    target_link_libraries(quit_cleanup_family_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.leave-cleanup-root COMMAND quit_cleanup_family_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/quit-cleanup-family-2026-11-04/cleanup-cases.tsv" 10)
    add_test(NAME behavior.stop-dragging-root COMMAND quit_cleanup_family_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/quit-cleanup-family-2026-11-04/drag-cases.tsv" 15)
    set_tests_properties(behavior.leave-cleanup-root behavior.stop-dragging-root PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
    add_executable(forgiveness_list_check tests/forgiveness_list_check.cpp)
    target_link_libraries(forgiveness_list_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.forgiveness-list-five COMMAND forgiveness_list_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/forgiveness-list-2026-11-04/original-five.tsv" 5)
    add_test(NAME behavior.forgiveness-list-ten COMMAND forgiveness_list_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/forgiveness-list-2026-11-04/original-cases.tsv" 10)
    add_test(NAME behavior.forgiveness-list-fifteen COMMAND forgiveness_list_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/forgiveness-list-2026-11-04/original-fifteen.tsv" 15)
    set_tests_properties(behavior.forgiveness-list-five behavior.forgiveness-list-ten behavior.forgiveness-list-fifteen PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
    add_executable(forgive_order_check tests/forgive_order_check.cpp)
    target_link_libraries(forgive_order_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.forgive-order COMMAND forgive_order_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/forgive-pronoun-order-2026-11-04/original-cases.tsv")
    set_tests_properties(behavior.forgive-order PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
    add_test(NAME behavior.forgive-root COMMAND forgive_order_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/forgive-root-2026-11-04/original-cases.tsv" 10)
    set_tests_properties(behavior.forgive-root PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
    add_executable(monster_question_root_check tests/monster_question_root_check.cpp)
    target_link_libraries(monster_question_root_check PRIVATE wccmmud_readable)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(monster_question_root_check PRIVATE -ffunction-sections -fdata-sections)
        target_link_options(monster_question_root_check PRIVATE -Wl,--gc-sections)
    endif()
    add_test(NAME behavior.monster-question-root
        COMMAND monster_question_root_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/question-root-five-2026-11-04/original-cases.tsv")
    set_tests_properties(behavior.monster-question-root PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
    add_test(NAME behavior.monster-question-root-ten
        COMMAND monster_question_root_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/question-root-ten-2026-11-04/original-cases.tsv" 10)
    set_tests_properties(behavior.monster-question-root-ten PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
    add_test(NAME behavior.monster-question-root-fifteen
        COMMAND monster_question_root_check
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/question-root-scratch-2026-11-04/original-cases.tsv" 15)
    set_tests_properties(behavior.monster-question-root-fifteen PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
    target_link_libraries(conversation_commands_original_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.conversation-commands-original
        COMMAND conversation_commands_original_check
            "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/conversation-commands-original-2026-11-04/original-cases.tsv")
    set_tests_properties(behavior.conversation-commands-original PROPERTIES
        LABELS "behavior;oracle" TIMEOUT 30)
    add_executable(track_history_original_check tests/track_history_original_check.cpp)
    target_link_libraries(track_history_original_check PRIVATE wccmmud_readable)
    add_executable(hidden_users_original_check tests/hidden_users_original_check.cpp)
    target_link_libraries(hidden_users_original_check PRIVATE wccmmud_readable)
    add_executable(display_items_original_check tests/display_items_original_check.cpp)
    target_link_libraries(display_items_original_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.display-items-original
        COMMAND display_items_original_check
            "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/display-items-original-2026-11-01/original-cases.tsv")
    set_tests_properties(behavior.display-items-original PROPERTIES
        LABELS "behavior;oracle" TIMEOUT 30)
    add_executable(search_hidden_exits_original_check
        tests/search_hidden_exits_original_check.cpp)
    target_link_libraries(search_hidden_exits_original_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.search-hidden-exits-original
        COMMAND search_hidden_exits_original_check
            "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/search-hidden-exits-original-2026-11-01/original-cases.tsv")
    set_tests_properties(behavior.search-hidden-exits-original PROPERTIES
        LABELS "behavior;oracle" TIMEOUT 30)
    add_executable(exit_update_pool_original_check
        tests/exit_update_pool_original_check.cpp)
    target_link_libraries(exit_update_pool_original_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.exit-update-pool-original
        COMMAND exit_update_pool_original_check
            "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/exit-update-recycle-original-2026-11-01/original-cases.tsv")
    set_tests_properties(behavior.exit-update-pool-original PROPERTIES
        LABELS "behavior;oracle" TIMEOUT 30)
    add_executable(background_exit_original_check
        tests/background_exit_original_check.cpp)
    target_link_libraries(background_exit_original_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.background-exit-original
        COMMAND background_exit_original_check
            "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/background-exits-original-2026-11-01/original-cases.tsv")
    set_tests_properties(behavior.background-exit-original PROPERTIES
        LABELS "behavior;oracle" TIMEOUT 30)
    add_executable(forget_pool_original_check tests/forget_pool_original_check.cpp)
    target_link_libraries(forget_pool_original_check PRIVATE wccmmud_readable)
    add_executable(forget_cleanup_filter_original_check
        tests/forget_cleanup_filter_original_check.cpp)
    target_link_libraries(forget_cleanup_filter_original_check PRIVATE wccmmud_readable)
    add_executable(forget_command_original_check tests/forget_command_original_check.cpp)
    target_link_libraries(forget_command_original_check PRIVATE wccmmud_readable)
    add_executable(delay_original_check tests/delay_original_check.cpp)
    target_link_libraries(delay_original_check PRIVATE wccmmud_readable)
    add_executable(pending_command_heads_original_check tests/pending_command_heads_original_check.cpp)
    target_link_libraries(pending_command_heads_original_check PRIVATE wccmmud_readable)
    add_executable(pending_command_append_original_check tests/pending_command_append_original_check.cpp)
    target_link_libraries(pending_command_append_original_check PRIVATE wccmmud_readable)
    add_executable(pending_command_execution_original_check tests/pending_command_execution_original_check.cpp)
    target_link_libraries(pending_command_execution_original_check PRIVATE wccmmud_readable)
    add_executable(room_cache_clear_original_check tests/room_cache_clear_original_check.cpp)
    target_link_libraries(room_cache_clear_original_check PRIVATE wccmmud_readable)
    add_executable(text_block_original_check tests/text_block_original_check.cpp)
    target_link_libraries(text_block_original_check PRIVATE wccmmud_readable)
    add_executable(spell_mem_ptrblok_host_check tests/spell_mem_ptrblok_host_check.cpp)
    target_link_libraries(spell_mem_ptrblok_host_check PRIVATE wccmmud_readable)
    add_executable(currency_original_check tests/currency_original_check.cpp)
    target_link_libraries(currency_original_check PRIVATE wccmmud_readable)
    add_executable(currency_followup_original_check tests/currency_followup_original_check.cpp)
    target_link_libraries(currency_followup_original_check PRIVATE wccmmud_readable)
    add_executable(quarter2_behavior_check tests/quarter2_behavior_check.cpp)
    target_link_libraries(quarter2_behavior_check PRIVATE wccmmud_check_runtime)
    add_executable(offline_gang_host_check tests/offline_gang_host_check.cpp)
    target_link_libraries(offline_gang_host_check PRIVATE wccmmud_check_runtime)
    add_executable(gang_database_check tests/gang_database_check.cpp)
    target_link_libraries(gang_database_check PRIVATE wccmmud_check_runtime)
    add_executable(create_room_check tests/create_room_check.cpp)
    target_link_libraries(create_room_check PRIVATE wccmmud_readable)
    add_executable(hangup_check tests/hangup_check.cpp)
    target_link_libraries(hangup_check PRIVATE wccmmud_readable)
    add_executable(hangup_post_callback_check tests/hangup_post_callback_check.cpp)
    target_link_libraries(hangup_post_callback_check PRIVATE wccmmud_readable)
    add_executable(hangup_item_loss_check tests/hangup_item_loss_check.cpp)
    target_link_libraries(hangup_item_loss_check PRIVATE wccmmud_readable)
    add_executable(hangup_order_check tests/hangup_order_check.cpp)
    target_link_libraries(hangup_order_check PRIVATE wccmmud_readable)
    add_executable(restock_diagnostics_check tests/restock_diagnostics_check.cpp)
    target_link_libraries(restock_diagnostics_check PRIVATE wccmmud_readable)
    target_include_directories(restock_diagnostics_check PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/game/majormud/runtime")
    add_executable(sysop_dispatch_check tests/sysop_dispatch_check.cpp)
    target_link_libraries(sysop_dispatch_check PRIVATE wccmmud_readable)
    target_include_directories(sysop_dispatch_check PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/game/majormud/runtime")
    add_executable(sysop_services_check tests/sysop_services_check.cpp)
    target_link_libraries(sysop_services_check PRIVATE wccmmud_check_runtime)
    add_executable(monster_cache_host_check tests/monster_cache_host_check.cpp)
    target_link_libraries(monster_cache_host_check PRIVATE wccmmud_check_runtime)
    add_executable(monster_tick_host_check tests/monster_tick_host_check.cpp)
    target_link_libraries(monster_tick_host_check PRIVATE wccmmud_check_runtime)
    add_executable(monster_tick_check tests/monster_tick_check.cpp)
    target_link_libraries(monster_tick_check PRIVATE wccmmud_check_runtime)
    add_executable(monster_retirement_check tests/monster_retirement_check.cpp)
    target_link_libraries(monster_retirement_check PRIVATE wccmmud_check_runtime)
    add_executable(monster_generation_binding_check tests/monster_generation_binding_check.cpp)
    target_link_libraries(monster_generation_binding_check PRIVATE wccmmud_check_runtime)
    add_executable(monster_generation_selection_fixture
        tests/monster_generation_selection_fixture.cpp)
    target_link_libraries(monster_generation_selection_fixture PRIVATE wccmmud_readable)
    add_executable(monster_generation_live_rng_fixture
        tests/monster_generation_live_rng_fixture.cpp)
    target_link_libraries(monster_generation_live_rng_fixture PRIVATE wccmmud_readable)
    add_executable(monster_generation_armor_copy_fixture
        tests/monster_generation_armor_copy_fixture.cpp)
    target_link_libraries(monster_generation_armor_copy_fixture PRIVATE wccmmud_readable)
    add_executable(monster_generation_selection_coverage_fixture
        tests/monster_generation_selection_coverage_fixture.cpp)
    target_link_libraries(monster_generation_selection_coverage_fixture PRIVATE wccmmud_readable)
    add_executable(monster_generation_loot_freshness_fixture
        tests/monster_generation_loot_freshness_fixture.cpp)
    target_link_libraries(monster_generation_loot_freshness_fixture PRIVATE wccmmud_readable)
    add_executable(monster_generation_loot_ten_slot_fixture
        tests/monster_generation_loot_ten_slot_fixture.cpp)
    target_link_libraries(monster_generation_loot_ten_slot_fixture PRIVATE wccmmud_readable)
    add_executable(monster_quickreferences_fixture
        tests/monster_quickreferences_fixture.cpp
        game/majormud/native/database/monster_quickreferences.cpp)
    target_link_libraries(monster_quickreferences_fixture PRIVATE wccmmud_readable)
    add_executable(unique_monster_number_fixture
        tests/unique_monster_number_fixture.cpp
        game/majormud/native/core/related_methods.cpp game/majormud/native/core/support_methods.cpp)
    target_link_libraries(unique_monster_number_fixture PRIVATE wccmmud_readable)
    if(MINGW)
        add_executable(monster_generation_selection_optimized_fixture
            tests/monster_generation_selection_fixture.cpp
            game/majormud/native/monsters/monster_generation_methods.cpp)
        target_compile_options(monster_generation_selection_optimized_fixture PRIVATE -O3)
        target_link_libraries(monster_generation_selection_optimized_fixture PRIVATE wccmmud_readable)
        add_executable(monster_generation_selection_coverage_optimized_fixture
            tests/monster_generation_selection_coverage_fixture.cpp
            game/majormud/native/monsters/monster_generation_methods.cpp)
        target_compile_options(monster_generation_selection_coverage_optimized_fixture PRIVATE -O3)
        target_link_libraries(monster_generation_selection_coverage_optimized_fixture PRIVATE wccmmud_readable)
        add_executable(monster_generation_loot_freshness_optimized_fixture
            tests/monster_generation_loot_freshness_fixture.cpp
            game/majormud/native/monsters/monster_generation_methods.cpp)
        target_compile_options(monster_generation_loot_freshness_optimized_fixture PRIVATE -O3)
        target_link_libraries(monster_generation_loot_freshness_optimized_fixture PRIVATE wccmmud_readable)
        add_executable(monster_generation_loot_ten_slot_optimized_fixture
            tests/monster_generation_loot_ten_slot_fixture.cpp
            game/majormud/native/monsters/monster_generation_methods.cpp)
        target_compile_options(monster_generation_loot_ten_slot_optimized_fixture PRIVATE -O3)
        target_link_libraries(monster_generation_loot_ten_slot_optimized_fixture PRIVATE wccmmud_readable)
        add_executable(monster_quickreferences_optimized_fixture
            tests/monster_quickreferences_fixture.cpp
            game/majormud/native/database/monster_quickreferences.cpp)
        target_compile_options(monster_quickreferences_optimized_fixture PRIVATE -O3)
        target_link_libraries(monster_quickreferences_optimized_fixture PRIVATE wccmmud_readable)
        add_executable(unique_monster_number_optimized_fixture
            tests/unique_monster_number_fixture.cpp
            game/majormud/native/core/related_methods.cpp game/majormud/native/core/support_methods.cpp)
        target_compile_options(unique_monster_number_optimized_fixture PRIVATE -O3)
        target_link_libraries(unique_monster_number_optimized_fixture PRIVATE wccmmud_readable)
        foreach(target IN ITEMS monster_generation_selection_fixture
                monster_generation_selection_optimized_fixture
                monster_generation_selection_coverage_fixture
                monster_generation_selection_coverage_optimized_fixture
                monster_generation_loot_freshness_fixture
                monster_generation_loot_freshness_optimized_fixture
                monster_generation_loot_ten_slot_fixture
                monster_generation_loot_ten_slot_optimized_fixture
                monster_quickreferences_fixture
                unique_monster_number_fixture monster_quickreferences_optimized_fixture
                unique_monster_number_optimized_fixture)
            target_link_options(${target} PRIVATE
                "-Wl,-Map,${CMAKE_CURRENT_BINARY_DIR}/${target}.map")
        endforeach()
    endif()
    add_executable(monster_cache_check tests/monster_cache_check.cpp)
    target_link_libraries(monster_cache_check PRIVATE wccmmud_check_runtime)
    add_executable(content_cache_host_check tests/content_cache_host_check.cpp)
    target_link_libraries(content_cache_host_check PRIVATE wccmmud_check_runtime)
    add_executable(content_table_check tests/content_table_check.cpp)
    target_link_libraries(content_table_check PRIVATE wccmmud_check_runtime)
    add_executable(room_cache_check tests/room_cache_check.cpp)
    target_link_libraries(room_cache_check PRIVATE wccmmud_check_runtime)
    add_executable(room_cache_host_check tests/room_cache_host_check.cpp)
    target_link_libraries(room_cache_host_check PRIVATE wccmmud_check_runtime)
    add_executable(generator_room_host_flush_check tests/generator_room_host_flush_check.cpp)
    target_link_libraries(generator_room_host_flush_check PRIVATE wccmmud_check_runtime)
    add_executable(generator_same_call_check tests/generator_same_call_check.cpp)
    target_link_libraries(generator_same_call_check PRIVATE wccmmud_check_runtime)
    add_executable(generator_arrival_check tests/generator_arrival_check.cpp)
    target_link_libraries(generator_arrival_check PRIVATE wccmmud_check_runtime)
    add_executable(generator_identity_check tests/generator_identity_check.cpp)
    target_link_libraries(generator_identity_check PRIVATE wccmmud_check_runtime)
    add_executable(generator_insert_retry_check tests/generator_insert_retry_check.cpp)
    target_link_libraries(generator_insert_retry_check PRIVATE wccmmud_check_runtime)
    add_executable(generator_all_fail_check tests/generator_all_fail_check.cpp)
    target_link_libraries(generator_all_fail_check PRIVATE wccmmud_check_runtime)
    add_executable(generator_limited_all_fail_check tests/generator_limited_all_fail_check.cpp)
    target_link_libraries(generator_limited_all_fail_check PRIVATE wccmmud_check_runtime)
add_executable(generator_create_spell_check tests/generator_create_spell_check.cpp)
target_link_libraries(generator_create_spell_check PRIVATE wccmmud_check_runtime)
    add_executable(sysop_catalog_leaves_check tests/sysop_catalog_leaves_check.cpp)
    target_link_libraries(sysop_catalog_leaves_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.sysop-catalog-leaves COMMAND sysop_catalog_leaves_check "${CMAKE_BINARY_DIR}/sysop-catalog-leaves.json")
    set_tests_properties(behavior.sysop-catalog-leaves PROPERTIES LABELS "behavior;oracle" TIMEOUT 60)
    add_executable(sysop_catalog_check tests/sysop_catalog_check.cpp)
    target_link_libraries(sysop_catalog_check PRIVATE wccmmud_check_runtime)
    add_executable(restock_host_check tests/restock_host_check.cpp)
    target_link_libraries(restock_host_check PRIVATE wccmmud_check_runtime)
    add_executable(game_random_check tests/game_random_check.cpp)
    target_link_libraries(game_random_check PRIVATE wccmmud_check_runtime)
    add_executable(direction_alias_check tests/direction_alias_check.cpp)
    target_link_libraries(direction_alias_check PRIVATE wccmmud_check_runtime)
    add_executable(quarter3_behavior_check
        tests/quarter3_behavior_check.cpp)
    target_link_libraries(quarter3_behavior_check PRIVATE wccmmud_check_runtime)
    add_executable(active_monster_reset_check tests/active_monster_reset_check.cpp)
    target_link_libraries(active_monster_reset_check PRIVATE wccmmud_check_runtime)
    add_executable(recovery_checkpoint_check tests/recovery_checkpoint_check.cpp)
    target_link_libraries(recovery_checkpoint_check PRIVATE wccmmud_check_runtime)
    add_executable(elemental_weapon_proc_check tests/elemental_weapon_proc_check.cpp)
    target_link_libraries(elemental_weapon_proc_check PRIVATE wccmmud_check_runtime)
    add_executable(attack_profile_check tests/attack_profile_check.cpp)
    target_link_libraries(attack_profile_check PRIVATE wccmmud_check_runtime)
    add_executable(monster_monster_bridge_check tests/monster_monster_bridge_check.cpp)
    target_link_libraries(monster_monster_bridge_check PRIVATE wccmmud_check_runtime)
    add_executable(new_player_record_version_check tests/new_player_record_version_check.cpp)
    target_link_libraries(new_player_record_version_check PRIVATE wccmmud_check_runtime)
    add_executable(prompt_diagnostics_host_check tests/prompt_diagnostics_host_check.cpp)
    target_link_libraries(prompt_diagnostics_host_check PRIVATE wccmmud_check_runtime)
    add_executable(command_trace_check tests/command_trace_check.cpp)
    target_link_libraries(command_trace_check PRIVATE wccmmud_readable)
    add_executable(long_text_check tests/long_text_check.cpp)
    target_link_libraries(long_text_check PRIVATE wccmmud_check_runtime)
    target_include_directories(command_trace_check PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/game/majormud/runtime")
    add_executable(native_compare_check tests/native_compare_check.cpp)
    target_link_libraries(native_compare_check PRIVATE wccmmud_readable)
    add_executable(remote_recovery_five_check tests/remote_recovery_five_check.cpp)
    target_link_libraries(remote_recovery_five_check PRIVATE wccmmud_readable)
    add_executable(remote_session_five_check tests/remote_session_five_check.cpp)
    target_link_libraries(remote_session_five_check PRIVATE wccmmud_readable)
    add_executable(player_listing_output_check tests/player_listing_output_check.cpp)
    target_link_libraries(player_listing_output_check PRIVATE wccmmud_readable)
    add_executable(player_spells_original_check tests/player_spells_original_check.cpp)
    target_link_libraries(player_spells_original_check PRIVATE wccmmud_readable)
    add_executable(player_keys_original_check tests/player_keys_original_check.cpp)
    target_link_libraries(player_keys_original_check PRIVATE wccmmud_readable)
    add_executable(spell_sort_original_check tests/spell_sort_original_check.cpp)
    target_link_libraries(spell_sort_original_check PRIVATE wccmmud_readable)
    add_executable(case_compare_original_check tests/case_compare_original_check.cpp)
    target_link_libraries(case_compare_original_check PRIVATE wccmmud_readable)
    add_executable(utility_small_original_check tests/utility_small_original_check.cpp)
    target_link_libraries(utility_small_original_check PRIVATE wccmmud_readable)
    add_executable(spell_match_type_original_check tests/spell_match_type_original_check.cpp)
    target_link_libraries(spell_match_type_original_check PRIVATE wccmmud_readable)
    add_executable(spell_random_modifier_original_check tests/spell_random_modifier_original_check.cpp)
    target_link_libraries(spell_random_modifier_original_check PRIVATE wccmmud_readable)
    add_executable(final_room_original_check tests/final_room_original_check.cpp)
    target_link_libraries(final_room_original_check PRIVATE wccmmud_readable)
    add_executable(attack_wrappers_original_check tests/attack_wrappers_original_check.cpp)
    target_link_libraries(attack_wrappers_original_check PRIVATE wccmmud_readable)
    add_executable(combat_selectors_original_check tests/combat_selectors_original_check.cpp)
    target_link_libraries(combat_selectors_original_check PRIVATE wccmmud_readable)
    add_executable(backstab_wrapper_original_check tests/backstab_wrapper_original_check.cpp)
    target_link_libraries(backstab_wrapper_original_check PRIVATE wccmmud_readable)
    add_executable(minute_difference_original_check tests/minute_difference_original_check.cpp)
    target_link_libraries(minute_difference_original_check PRIVATE wccmmud_readable)
    add_executable(component_string_original_check tests/component_string_original_check.cpp)
    target_link_libraries(component_string_original_check PRIVATE wccmmud_readable)
    add_executable(stealth_chance_original_check tests/stealth_chance_original_check.cpp)
    target_link_libraries(stealth_chance_original_check PRIVATE wccmmud_readable)
    add_executable(rea_next25_check tests/rea_next25_check.cpp)
    target_link_libraries(rea_next25_check PRIVATE wccmmud_readable)
    add_executable(player_duel_check tests/player_duel_check.cpp)
    target_link_libraries(player_duel_check PRIVATE wccmmud_readable)
    add_executable(autocombat_dispatch_check tests/autocombat_dispatch_check.cpp)
    target_link_libraries(autocombat_dispatch_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.autocombat-dispatch COMMAND autocombat_dispatch_check "${CMAKE_BINARY_DIR}/autocombat-dispatch.json")

    add_executable(autocombat_init_check tests/autocombat_init_check.cpp)
    target_link_libraries(autocombat_init_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.autocombat-init COMMAND autocombat_init_check "${CMAKE_BINARY_DIR}/autocombat-init.json")

    add_executable(autocombat_validate_check tests/autocombat_validate_check.cpp)
    target_link_libraries(autocombat_validate_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.autocombat-validate COMMAND autocombat_validate_check "${CMAKE_BINARY_DIR}/autocombat-validate.json")
    set_tests_properties(behavior.autocombat-validate PROPERTIES LABELS "behavior;oracle" TIMEOUT 60)

    add_executable(autocombat_validate_monster_check tests/autocombat_validate_monster_check.cpp)
    target_link_libraries(autocombat_validate_monster_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.autocombat-validate-monster COMMAND autocombat_validate_monster_check "${CMAKE_BINARY_DIR}/autocombat-validate-monster.json")
    set_tests_properties(behavior.autocombat-validate-monster PROPERTIES LABELS "behavior;oracle" TIMEOUT 60)

    add_executable(autocombat_display_check tests/autocombat_display_check.cpp)
    target_link_libraries(autocombat_display_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.autocombat-display COMMAND autocombat_display_check "${CMAKE_BINARY_DIR}/autocombat-display.json")
    set_tests_properties(behavior.autocombat-display PROPERTIES LABELS "behavior;oracle" TIMEOUT 60)
    add_executable(cmd_purge_check tests/cmd_purge_check.cpp)
    target_link_libraries(cmd_purge_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.cmd-purge-root COMMAND cmd_purge_check "${CMAKE_BINARY_DIR}/cmd-purge.json")
    set_tests_properties(behavior.cmd-purge-root PROPERTIES LABELS "behavior;oracle" TIMEOUT 60)
    add_executable(spellbook_primitives_check tests/spellbook_primitives_check.cpp)
    target_link_libraries(spellbook_primitives_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.spellbook-primitives COMMAND spellbook_primitives_check "${CMAKE_BINARY_DIR}/spellbook-primitives.json")
    set_tests_properties(behavior.spellbook-primitives PROPERTIES LABELS "behavior;oracle" TIMEOUT 60)
    add_executable(energy_update_roots_check tests/energy_update_roots_check.cpp)
    target_link_libraries(energy_update_roots_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.energy-update-roots COMMAND energy_update_roots_check "${CMAKE_BINARY_DIR}/energy-update-roots.json")
    set_tests_properties(behavior.energy-update-roots PROPERTIES LABELS "behavior;oracle" TIMEOUT 60)
    set_tests_properties(behavior.autocombat-dispatch PROPERTIES LABELS "behavior;oracle" TIMEOUT 60)
    add_executable(user_scan_check tests/user_scan_check.cpp)
    target_link_libraries(user_scan_check PRIVATE wccmmud_readable)
    add_executable(experience_threshold_check tests/experience_threshold_check.cpp)
    target_link_libraries(experience_threshold_check PRIVATE wccmmud_readable)
    add_executable(experience_percent_helpers_check tests/experience_percent_helpers_check.cpp)
    target_link_libraries(experience_percent_helpers_check PRIVATE wccmmud_readable)
    add_executable(cmd_experience_original_check tests/cmd_experience_original_check.cpp)
    target_link_libraries(cmd_experience_original_check PRIVATE wccmmud_readable)
    add_executable(add_experience_original_check tests/add_experience_original_check.cpp)
    target_link_libraries(add_experience_original_check PRIVATE wccmmud_readable)
    add_executable(encumbrance_original_check tests/encumbrance_original_check.cpp)
    target_link_libraries(encumbrance_original_check PRIVATE wccmmud_readable)
    add_executable(user_ability_original_check tests/user_ability_original_check.cpp)
    target_link_libraries(user_ability_original_check PRIVATE wccmmud_readable)
    add_executable(player_abilities_original_check tests/player_abilities_original_check.cpp)
    target_link_libraries(player_abilities_original_check PRIVATE wccmmud_readable)
    file(GLOB SMALL_ROOT_RUNNERS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/small_roots/*.cpp)
    add_executable(small_drafts_original_check tests/small_drafts_original_check.cpp ${SMALL_ROOT_RUNNERS})
    target_link_libraries(small_drafts_original_check PRIVATE wccmmud_readable)
    add_executable(player_knockdown_original_check tests/player_knockdown_original_check.cpp)
    target_link_libraries(player_knockdown_original_check PRIVATE wccmmud_readable)
    add_executable(user_presence_original_check tests/user_presence_original_check.cpp)
    target_link_libraries(user_presence_original_check PRIVATE wccmmud_readable)
    add_executable(monster_abilities_original_check tests/monster_abilities_original_check.cpp)
    target_link_libraries(monster_abilities_original_check PRIVATE wccmmud_readable)
    add_executable(monster_confusion_check tests/monster_confusion_check.cpp)
    target_link_libraries(monster_confusion_check PRIVATE wccmmud_readable)
    add_executable(player_confusion_check tests/player_confusion_check.cpp)
    target_link_libraries(player_confusion_check PRIVATE wccmmud_readable)
    add_executable(dynamic_ability_helpers_check tests/dynamic_ability_helpers_check.cpp)
    target_link_libraries(dynamic_ability_helpers_check PRIVATE wccmmud_readable)
    add_executable(light_level_original_check tests/light_level_original_check.cpp)
    target_link_libraries(light_level_original_check PRIVATE wccmmud_readable)
    add_executable(can_see_original_check tests/can_see_original_check.cpp)
    target_link_libraries(can_see_original_check PRIVATE wccmmud_readable)
    add_executable(can_sneak_original_check tests/can_sneak_original_check.cpp)
    target_link_libraries(can_sneak_original_check PRIVATE wccmmud_readable)
    add_executable(attack_scanners_original_check tests/attack_scanners_original_check.cpp)
    target_link_libraries(attack_scanners_original_check PRIVATE wccmmud_readable)
    add_executable(player_combat_predicates_original_check tests/player_combat_predicates_original_check.cpp)
    target_link_libraries(player_combat_predicates_original_check PRIVATE wccmmud_readable)
    add_executable(monster_threat_original_check tests/monster_threat_original_check.cpp)
    target_link_libraries(monster_threat_original_check PRIVATE wccmmud_readable)
    add_executable(mud_ini_original_check tests/mud_ini_original_check.cpp)
    target_link_libraries(mud_ini_original_check PRIVATE wccmmud_readable)
    add_executable(session_predicates_original_check tests/session_predicates_original_check.cpp)
    target_link_libraries(session_predicates_original_check PRIVATE wccmmud_readable)
    add_executable(arena_occupancy_original_check tests/arena_occupancy_original_check.cpp)
    target_link_libraries(arena_occupancy_original_check PRIVATE wccmmud_readable)
    add_executable(armour_rating_original_check tests/armour_rating_original_check.cpp)
    target_link_libraries(armour_rating_original_check PRIVATE wccmmud_readable)
    add_executable(equipment_abilities_original_check tests/equipment_abilities_original_check.cpp)
    target_link_libraries(equipment_abilities_original_check PRIVATE wccmmud_readable)
    add_executable(show_health_original_check tests/show_health_original_check.cpp)
    target_link_libraries(show_health_original_check PRIVATE wccmmud_readable)
    add_executable(conversion_rates_original_check tests/conversion_rates_original_check.cpp)
    target_link_libraries(conversion_rates_original_check PRIVATE wccmmud_readable)
    add_executable(bank_loan_command_original_check tests/bank_loan_command_original_check.cpp)
    target_link_libraries(bank_loan_command_original_check PRIVATE wccmmud_readable)
    add_executable(three_command_stubs_original_check tests/three_command_stubs_original_check.cpp)
    target_link_libraries(three_command_stubs_original_check PRIVATE wccmmud_readable)
    add_executable(cmd_appraise_original_check tests/cmd_appraise_original_check.cpp)
    target_link_libraries(cmd_appraise_original_check PRIVATE wccmmud_readable)
    add_executable(cmd_sell_original_check tests/cmd_sell_original_check.cpp)
    target_link_libraries(cmd_sell_original_check PRIVATE wccmmud_readable)
    add_executable(sell_item_currency_order_check tests/sell_item_currency_order_check.cpp)
    target_link_libraries(sell_item_currency_order_check PRIVATE wccmmud_readable)
    add_executable(sell_item_frontier_check tests/sell_item_frontier_check.cpp)
    target_link_libraries(sell_item_frontier_check PRIVATE wccmmud_readable)
    add_executable(sell_item_deed_check tests/sell_item_deed_check.cpp)
    target_link_libraries(sell_item_deed_check PRIVATE wccmmud_readable)
    add_executable(sell_item_ownership_check tests/sell_item_ownership_check.cpp)
    target_link_libraries(sell_item_ownership_check PRIVATE wccmmud_readable)
    add_executable(sell_item_rejection_check tests/sell_item_rejection_check.cpp)
    target_link_libraries(sell_item_rejection_check PRIVATE wccmmud_readable)
    add_executable(remove_item_inventory_original_check tests/remove_item_inventory_original_check.cpp)
    target_link_libraries(remove_item_inventory_original_check PRIVATE wccmmud_readable)
    add_executable(add_item_inventory_original_check tests/add_item_inventory_original_check.cpp)
    target_link_libraries(add_item_inventory_original_check PRIVATE wccmmud_readable)
    add_executable(add_item_room_original_check tests/add_item_room_original_check.cpp)
    target_link_libraries(add_item_room_original_check PRIVATE wccmmud_readable)
    add_executable(remove_item_room_original_check tests/remove_item_room_original_check.cpp)
    target_link_libraries(remove_item_room_original_check PRIVATE wccmmud_readable)
    add_executable(dispose_item_room_original_check tests/dispose_item_room_original_check.cpp)
    target_link_libraries(dispose_item_room_original_check PRIVATE wccmmud_readable)
    add_executable(dispose_item_trail_original_check tests/dispose_item_trail_original_check.cpp)
    target_link_libraries(dispose_item_trail_original_check PRIVATE wccmmud_readable)
    add_executable(cmd_drop_original_check tests/cmd_drop_original_check.cpp)
    target_link_libraries(cmd_drop_original_check PRIVATE wccmmud_readable)
    add_executable(cmd_get_original_check tests/cmd_get_original_check.cpp)
    target_link_libraries(cmd_get_original_check PRIVATE wccmmud_readable)
    add_executable(cmd_hide_currency_original_check tests/cmd_hide_currency_original_check.cpp)
    target_link_libraries(cmd_hide_currency_original_check PRIVATE wccmmud_readable)
    add_executable(cmd_hide_item_original_check tests/cmd_hide_item_original_check.cpp)
    target_link_libraries(cmd_hide_item_original_check PRIVATE wccmmud_readable)
    add_executable(cmd_hide_personal_original_check tests/cmd_hide_personal_original_check.cpp)
    target_link_libraries(cmd_hide_personal_original_check PRIVATE wccmmud_readable)
    add_executable(cmd_sneak_original_check tests/cmd_sneak_original_check.cpp)
    target_link_libraries(cmd_sneak_original_check PRIVATE wccmmud_readable)
    add_executable(cmd_light_null_original_check tests/cmd_light_null_original_check.cpp)
    target_link_libraries(cmd_light_null_original_check PRIVATE wccmmud_readable)
    add_executable(cmd_light_original_check tests/cmd_light_original_check.cpp)
    target_link_libraries(cmd_light_original_check PRIVATE wccmmud_readable)
    add_executable(cmd_list_original_check tests/cmd_list_original_check.cpp)
    target_link_libraries(cmd_list_original_check PRIVATE wccmmud_readable)
    add_executable(display_item_in_shop_original_check tests/display_item_in_shop_original_check.cpp)
    target_link_libraries(display_item_in_shop_original_check PRIVATE wccmmud_readable)
    add_executable(display_item_desc_original_check tests/display_item_desc_original_check.cpp)
    target_link_libraries(display_item_desc_original_check PRIVATE wccmmud_readable)
    add_executable(display_desc_from_file_original_check tests/display_desc_from_file_original_check.cpp)
    target_link_libraries(display_desc_from_file_original_check PRIVATE wccmmud_readable)
    add_executable(display_long_room_desc_original_check tests/display_long_room_desc_original_check.cpp)
    target_link_libraries(display_long_room_desc_original_check PRIVATE wccmmud_readable)
    add_executable(display_room_desc_original_check tests/display_room_desc_original_check.cpp)
    target_link_libraries(display_room_desc_original_check PRIVATE wccmmud_readable)
    add_executable(display_monster_desc_original_check tests/display_monster_desc_original_check.cpp)
    target_link_libraries(display_monster_desc_original_check PRIVATE wccmmud_readable)
    add_executable(display_spell_desc_original_check tests/display_spell_desc_original_check.cpp)
    target_link_libraries(display_spell_desc_original_check PRIVATE wccmmud_readable)
    add_executable(display_movement_original_check tests/display_movement_original_check.cpp)
    target_link_libraries(display_movement_original_check PRIVATE wccmmud_readable)
    add_executable(cmd_map_original_check tests/cmd_map_original_check.cpp)
    target_link_libraries(cmd_map_original_check PRIVATE wccmmud_readable)
    add_executable(cmd_consume_null_original_check tests/cmd_consume_null_original_check.cpp)
    target_link_libraries(cmd_consume_null_original_check PRIVATE wccmmud_readable)
    add_executable(cmd_consume_original_check tests/cmd_consume_original_check.cpp)
    target_link_libraries(cmd_consume_original_check PRIVATE wccmmud_readable)
    add_executable(bank_loan_original_check tests/bank_loan_original_check.cpp)
    target_link_libraries(bank_loan_original_check PRIVATE wccmmud_readable)
    add_executable(match_string_original_check tests/match_string_original_check.cpp)
    target_link_libraries(match_string_original_check PRIVATE wccmmud_readable)
    add_executable(coin_description_original_check tests/coin_description_original_check.cpp)
    target_link_libraries(coin_description_original_check PRIVATE wccmmud_readable)
    add_executable(move_exit_gate_original_check tests/move_exit_gate_original_check.cpp)
    target_link_libraries(move_exit_gate_original_check PRIVATE wccmmud_readable)
    add_executable(player_travel_direction_original_check tests/player_travel_direction_original_check.cpp)
    target_link_libraries(player_travel_direction_original_check PRIVATE wccmmud_readable)
    add_executable(monster_travel_direction_original_check tests/monster_travel_direction_original_check.cpp)
    target_link_libraries(monster_travel_direction_original_check PRIVATE wccmmud_readable)
    add_executable(pick_valid_direction_original_check tests/pick_valid_direction_original_check.cpp)
    target_link_libraries(pick_valid_direction_original_check PRIVATE wccmmud_readable)
    add_executable(kai_cache_original_check tests/kai_cache_original_check.cpp)
    target_link_libraries(kai_cache_original_check PRIVATE wccmmud_readable)
    add_executable(kai_update_original_check tests/kai_update_original_check.cpp)
    target_link_libraries(kai_update_original_check PRIVATE wccmmud_readable)
    add_executable(rob_monster_original_check tests/rob_monster_original_check.cpp)
    target_link_libraries(rob_monster_original_check PRIVATE wccmmud_readable)
    add_executable(cmd_move_original_check tests/cmd_move_original_check.cpp)
    target_link_libraries(cmd_move_original_check PRIVATE wccmmud_readable)
    add_executable(movement_mode_wrappers_original_check tests/movement_mode_wrappers_original_check.cpp)
    target_link_libraries(movement_mode_wrappers_original_check PRIVATE wccmmud_readable)
    add_executable(mail_report_check tests/mail_report_check.cpp)
    target_link_libraries(mail_report_check PRIVATE wccmmud_readable)
    add_executable(monster_movement_check tests/monster_movement_check.cpp)
    target_link_libraries(monster_movement_check PRIVATE wccmmud_readable)
    add_executable(spell_upkeep_check tests/spell_upkeep_check.cpp)
    target_link_libraries(spell_upkeep_check PRIVATE wccmmud_readable)
    add_executable(tell_user_check tests/tell_user_check.cpp)
    target_link_libraries(tell_user_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.tell-user COMMAND tell_user_check "${CMAKE_BINARY_DIR}/tell-user.json")
    set_tests_properties(behavior.tell-user PROPERTIES LABELS "behavior;controlled" TIMEOUT 30)
    add_executable(player_target_cast_check tests/player_target_cast_check.cpp)
    target_link_libraries(player_target_cast_check PRIVATE wccmmud_readable)
    add_test(NAME behavior.player-target-cast
        COMMAND player_target_cast_check "${CMAKE_BINARY_DIR}/player-target-cast.json")
    set_tests_properties(behavior.player-target-cast PROPERTIES LABELS "behavior;controlled" TIMEOUT 30)
    add_executable(spell_termination_check tests/spell_termination_check.cpp)
    target_link_libraries(spell_termination_check PRIVATE wccmmud_readable)
    add_executable(slow_stats_check tests/slow_stats_check.cpp)
    target_link_libraries(slow_stats_check PRIVATE wccmmud_readable)
    add_executable(dynamic_stats_check tests/dynamic_stats_check.cpp)
    target_link_libraries(dynamic_stats_check PRIVATE wccmmud_readable)
    add_executable(secondary_stats_check tests/secondary_stats_check.cpp)
    target_link_libraries(secondary_stats_check PRIVATE wccmmud_readable)
    add_executable(secondary_stats_live_check tests/secondary_stats_live_check.cpp)
    target_link_libraries(secondary_stats_live_check PRIVATE wccmmud_readable)
    add_executable(monster_spell_check tests/monster_spell_check.cpp)
    target_link_libraries(monster_spell_check PRIVATE wccmmud_readable)
    add_executable(player_monster_cast_check tests/player_monster_cast_check.cpp)
    target_link_libraries(player_monster_cast_check PRIVATE wccmmud_readable)
    add_executable(monster_area_check tests/monster_area_check.cpp)
    target_link_libraries(monster_area_check PRIVATE wccmmud_readable)
    add_executable(hangup_slot_reload_check tests/hangup_slot_reload_check.cpp)
    target_link_libraries(hangup_slot_reload_check PRIVATE wccmmud_readable)
    if(WIN32)
        add_executable(mail_host_check tests/mail_host_check.cpp)
        target_link_libraries(mail_host_check PRIVATE wccmmud_check_runtime)
    endif()
    add_executable(gang_display_check tests/gang_display_check.cpp)
    target_link_libraries(gang_display_check PRIVATE wccmmud_readable)
    target_include_directories(gang_display_check PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/game/majormud/runtime")
    add_executable(top_gangs_original_check tests/top_gangs_original_check.cpp)
    target_link_libraries(top_gangs_original_check PRIVATE wccmmud_readable)
    target_include_directories(top_gangs_original_check PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/game/majormud/runtime")
    add_executable(gang_traversal_check tests/gang_traversal_check.cpp)
    target_link_libraries(gang_traversal_check PRIVATE wccmmud_readable)
    target_include_directories(gang_traversal_check PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/game/majormud/runtime")

    add_executable(message_cache_check tests/message_cache_check.cpp)
    target_link_libraries(message_cache_check PRIVATE wccmmud_readable)
    add_executable(message_cache_host_check tests/message_cache_host_check.cpp)
    target_link_libraries(message_cache_host_check PRIVATE wccmmud_check_runtime)
    add_executable(entry_room_host_check tests/entry_room_host_check.cpp)
    target_link_libraries(entry_room_host_check PRIVATE wccmmud_check_runtime)
    add_executable(slow_medium_monster_pass_check tests/slow_medium_monster_pass_check.cpp)
    target_link_libraries(slow_medium_monster_pass_check PRIVATE wccmmud_readable)

    add_executable(random_event_host_check tests/random_event_host_check.cpp)
    target_link_libraries(random_event_host_check PRIVATE wccmmud_check_runtime)
    add_executable(random_event_check tests/random_event_check.cpp)
    target_link_libraries(random_event_check PRIVATE wccmmud_readable)

    add_executable(autoplay_host_check tests/autoplay_host_check.cpp)
    target_link_libraries(autoplay_host_check PRIVATE wccmmud_check_runtime)
    add_executable(autoplay_check tests/autoplay_check.cpp)
    target_link_libraries(autoplay_check PRIVATE wccmmud_check_runtime)

    add_executable(energy_callback_check tests/energy_callback_check.cpp)
    target_link_libraries(energy_callback_check PRIVATE wccmmud_readable)
    add_executable(energy_callback_host_check tests/energy_callback_host_check.cpp)
    target_link_libraries(energy_callback_host_check PRIVATE wccmmud_check_runtime)

    add_executable(private_kick_check tests/private_kick_check.cpp)
    target_link_libraries(private_kick_check PRIVATE wccmmud_readable)
    add_executable(private_kick_helpers_check tests/private_kick_helpers_check.cpp)
    target_link_libraries(private_kick_helpers_check PRIVATE wccmmud_readable)
    add_executable(host_realtime_check tests/host_realtime_check.cpp)
    target_link_libraries(host_realtime_check PRIVATE wccmmud_readable)
    target_include_directories(host_realtime_check PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/game/majormud/runtime"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/wg_realtime_shims"
        "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/reference/wg_realtime")
    add_executable(module_clock_check tests/module_clock_check.cpp)
    target_link_libraries(module_clock_check PRIVATE wccmmud_readable)
    target_include_directories(module_clock_check PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/game/majormud/runtime")
    add_executable(public_module_clock_check tests/public_module_clock_check.cpp)
    target_link_libraries(public_module_clock_check PRIVATE wccmmud_check_runtime)
    add_executable(character_save_check tests/character_save_check.cpp)
    target_link_libraries(character_save_check PRIVATE wccmmud_readable)
    add_executable(save_player_original_check tests/save_player_original_check.cpp)
    target_link_libraries(save_player_original_check PRIVATE wccmmud_readable)
    add_executable(delete_player_original_check tests/delete_player_original_check.cpp)
    target_link_libraries(delete_player_original_check PRIVATE wccmmud_readable)
    add_executable(find_player_original_check tests/find_player_original_check.cpp)
    target_link_libraries(find_player_original_check PRIVATE wccmmud_readable)
    add_executable(rename_player_original_check tests/rename_player_original_check.cpp)
    target_link_libraries(rename_player_original_check PRIVATE wccmmud_readable)
    add_executable(race_class_setters_original_check tests/race_class_setters_original_check.cpp)
    target_link_libraries(race_class_setters_original_check PRIVATE wccmmud_readable)
    add_executable(room_mode_accessors_original_check tests/room_mode_accessors_original_check.cpp)
    target_link_libraries(room_mode_accessors_original_check PRIVATE wccmmud_readable)
    add_executable(shop_catalog_original_check tests/shop_catalog_original_check.cpp)
    target_link_libraries(shop_catalog_original_check PRIVATE wccmmud_readable)
    add_executable(shop_item_name_original_check tests/shop_item_name_original_check.cpp)
    target_link_libraries(shop_item_name_original_check PRIVATE wccmmud_readable)
    add_executable(global_item_name_original_check tests/global_item_name_original_check.cpp)
    target_link_libraries(global_item_name_original_check PRIVATE wccmmud_readable)
    add_executable(broadcast_helpers_original_check tests/broadcast_helpers_original_check.cpp)
    target_link_libraries(broadcast_helpers_original_check PRIVATE wccmmud_readable)
    add_executable(game_room_broadcast_original_check tests/game_room_broadcast_original_check.cpp)
    target_link_libraries(game_room_broadcast_original_check PRIVATE wccmmud_readable)
    add_executable(user_number_original_check tests/user_number_original_check.cpp)
    target_link_libraries(user_number_original_check PRIVATE wccmmud_readable)
    add_executable(add_to_group_original_check tests/add_to_group_original_check.cpp)
    target_link_libraries(add_to_group_original_check PRIVATE wccmmud_readable)
    add_executable(account_id_lookup_original_check tests/account_id_lookup_original_check.cpp)
    target_link_libraries(account_id_lookup_original_check PRIVATE wccmmud_readable)
    add_executable(compute_energy_used_original_check tests/compute_energy_used_original_check.cpp)
    target_link_libraries(compute_energy_used_original_check PRIVATE wccmmud_readable)
    add_executable(shuffle_mappings_original_check tests/shuffle_mappings_original_check.cpp)
    target_link_libraries(shuffle_mappings_original_check PRIVATE wccmmud_readable)
    add_executable(addon_small_five_original_check tests/addon_small_five_original_check.cpp)
    target_link_libraries(addon_small_five_original_check PRIVATE wccmmud_readable)
    add_executable(registration_builders_original_check tests/registration_builders_original_check.cpp)
    target_link_libraries(registration_builders_original_check PRIVATE wccmmud_readable)
    add_executable(activation_small_original_check tests/activation_small_original_check.cpp)
    target_link_libraries(activation_small_original_check PRIVATE wccmmud_readable)
    add_executable(turn_recognizer_original_check tests/turn_recognizer_original_check.cpp)
    target_link_libraries(turn_recognizer_original_check PRIVATE wccmmud_readable)
    add_executable(statline_mode_accessors_original_check tests/statline_mode_accessors_original_check.cpp)
    target_link_libraries(statline_mode_accessors_original_check PRIVATE wccmmud_readable)
    add_executable(pronoun_helpers_original_check tests/pronoun_helpers_original_check.cpp)
    target_link_libraries(pronoun_helpers_original_check PRIVATE wccmmud_readable)
    add_executable(wildcard_match_original_check tests/wildcard_match_original_check.cpp)
    target_link_libraries(wildcard_match_original_check PRIVATE wccmmud_readable)
    add_executable(perform_special_command_buffer_check tests/perform_special_command_buffer_check.cpp)
    target_link_libraries(perform_special_command_buffer_check PRIVATE wccmmud_readable)
    add_executable(random_text_block_buffer_check tests/random_text_block_buffer_check.cpp)
    target_link_libraries(random_text_block_buffer_check PRIVATE wccmmud_readable)
    add_executable(credit_gate_check tests/credit_gate_check.cpp)
    target_link_libraries(credit_gate_check PRIVATE wccmmud_readable)
    add_executable(credit_expiration_target_check tests/credit_expiration_target_check.cpp)
    target_link_libraries(credit_expiration_target_check PRIVATE wccmmud_readable)

    add_executable(user_polling_check tests/user_polling_check.cpp)
    target_link_libraries(user_polling_check PRIVATE wccmmud_readable)
    add_executable(update_period_check tests/update_period_check.cpp)
    target_link_libraries(update_period_check PRIVATE wccmmud_readable)
    add_executable(terminal_delivery_host_check tests/terminal_delivery_host_check.cpp)
    target_link_libraries(terminal_delivery_host_check PRIVATE wccmmud_check_runtime)
    add_executable(get_player_host_original_check tests/get_player_host_original_check.cpp)
    target_link_libraries(get_player_host_original_check PRIVATE wccmmud_check_runtime)
    add_executable(session_runtime_views_check tests/session_runtime_views_check.cpp)
    target_link_libraries(session_runtime_views_check PRIVATE wccmmud_check_runtime)
    add_executable(character_pass_check tests/character_pass_check.cpp)
    target_link_libraries(character_pass_check PRIVATE wccmmud_readable)
    add_executable(fast_monster_pass_check tests/fast_monster_pass_check.cpp)
    target_link_libraries(fast_monster_pass_check PRIVATE wccmmud_readable)
    add_executable(background_host_check tests/background_host_check.cpp)
    target_link_libraries(background_host_check PRIVATE wccmmud_check_runtime)
    add_executable(background_bridge_check tests/background_bridge_check.cpp)
    target_link_libraries(background_bridge_check PRIVATE wccmmud_check_runtime)
    add_executable(module_registration_check tests/module_registration_check.cpp)
    target_link_libraries(module_registration_check PRIVATE wccmmud_readable)

    add_executable(background_scheduler_check tests/background_scheduler_check.cpp)
    target_link_libraries(background_scheduler_check PRIVATE wccmmud_readable)

    add_executable(incremental_save_host_check tests/incremental_save_host_check.cpp)
    target_link_libraries(incremental_save_host_check PRIVATE wccmmud_check_runtime)

    add_executable(buffer_save_check tests/buffer_save_check.cpp)
    target_link_libraries(buffer_save_check PRIVATE wccmmud_readable)

    if(BUILD_TESTING)
        set(WCCMMUD_TEST_DATA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/dats/v1.11p"
            CACHE PATH "Converted MajorMUD data used by behavior checks")
        if(WCCMMUD_TEST_DATA_DIR MATCHES "[/\\\\]data[/\\\\]v1[.]11p$" AND
           NOT EXISTS "${WCCMMUD_TEST_DATA_DIR}")
            set(WCCMMUD_TEST_DATA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/dats/v1.11p"
                CACHE PATH "Converted MajorMUD data used by behavior checks" FORCE)
        endif()
        add_test(NAME behavior.hangup COMMAND hangup_check "${CMAKE_BINARY_DIR}/hangup.json")
        set_tests_properties(behavior.hangup PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.pending-command-heads-original COMMAND pending_command_heads_original_check
            "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/native-pending-command-heads-2026-10-28/original-cases.csv")
        set_tests_properties(behavior.pending-command-heads-original PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.pending-command-append-original COMMAND pending_command_append_original_check
            "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/native-pending-command-append-2026-10-29/original-cases.csv")
        set_tests_properties(behavior.pending-command-append-original PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.pending-command-execution-original COMMAND pending_command_execution_original_check
            "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/native-pending-command-execution-2026-10-29/original-cases.csv")
        set_tests_properties(behavior.pending-command-execution-original PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.hangup-post-callback COMMAND hangup_post_callback_check "${CMAKE_BINARY_DIR}/hangup-post-callback.json")
        set_tests_properties(behavior.hangup-post-callback PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.hangup-item-loss COMMAND hangup_item_loss_check "${CMAKE_BINARY_DIR}/hangup-item-loss.json")
        set_tests_properties(behavior.hangup-item-loss PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.hangup-order COMMAND hangup_order_check "${CMAKE_BINARY_DIR}/hangup-order.json")
        set_tests_properties(behavior.hangup-order PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.private-kicks COMMAND private_kick_check "${CMAKE_BINARY_DIR}/private-kicks.json")
        add_test(NAME behavior.private-kick-helpers COMMAND private_kick_helpers_check "${CMAKE_BINARY_DIR}/private-kick-helpers.json")
        set_tests_properties(behavior.private-kick-helpers PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.host-realtime COMMAND host_realtime_check "${CMAKE_BINARY_DIR}/host-realtime.json")
        add_test(NAME behavior.character-saving COMMAND character_save_check "${CMAKE_BINARY_DIR}/character-saving.json")
        add_test(NAME behavior.save-player-original COMMAND save_player_original_check "${CMAKE_BINARY_DIR}/save-player-original.json")
        add_test(NAME behavior.delete-player-original COMMAND delete_player_original_check "${CMAKE_BINARY_DIR}/delete-player-original.json")
        add_test(NAME behavior.find-player-original COMMAND find_player_original_check "${CMAKE_BINARY_DIR}/find-player-original.json")
        add_test(NAME behavior.rename-player-original COMMAND rename_player_original_check "${CMAKE_BINARY_DIR}/rename-player-original.json")
        add_test(NAME behavior.race-class-setters-original COMMAND race_class_setters_original_check "${CMAKE_BINARY_DIR}/race-class-setters-original.json")
        add_test(NAME behavior.room-mode-accessors-original COMMAND room_mode_accessors_original_check "${CMAKE_BINARY_DIR}/room-mode-accessors-original.json")
        add_test(NAME behavior.statline-mode-accessors-original COMMAND statline_mode_accessors_original_check "${CMAKE_BINARY_DIR}/statline-mode-accessors-original.json")
        add_test(NAME behavior.pronoun-helpers-original COMMAND pronoun_helpers_original_check "${CMAKE_BINARY_DIR}/pronoun-helpers-original.json")
        add_test(NAME behavior.wildcard-match-original COMMAND wildcard_match_original_check "${CMAKE_BINARY_DIR}/wildcard-match-original.json")
        add_test(NAME behavior.perform-special-command-buffer COMMAND perform_special_command_buffer_check "${CMAKE_BINARY_DIR}/perform-special-command-buffer.json")
        add_test(NAME behavior.random-text-block-buffer COMMAND random_text_block_buffer_check "${CMAKE_BINARY_DIR}/random-text-block-buffer.json")
        add_test(NAME behavior.credit-gates COMMAND credit_gate_check "${CMAKE_BINARY_DIR}/credit-gates.json")
        add_test(NAME behavior.credit-expiration-target COMMAND credit_expiration_target_check)
        set_tests_properties(behavior.character-saving behavior.save-player-original behavior.delete-player-original behavior.find-player-original behavior.rename-player-original behavior.race-class-setters-original behavior.room-mode-accessors-original behavior.statline-mode-accessors-original behavior.pronoun-helpers-original behavior.wildcard-match-original behavior.perform-special-command-buffer behavior.random-text-block-buffer behavior.credit-gates PROPERTIES LABELS "behavior;oracle" TIMEOUT 60)
        add_test(NAME behavior.user-polling COMMAND user_polling_check "${CMAKE_BINARY_DIR}/user-polling.json")
        add_test(NAME behavior.module-clock COMMAND module_clock_check "${CMAKE_BINARY_DIR}/module-clock.json")
        add_test(NAME behavior.public-module-clock
            COMMAND public_module_clock_check "${WCCMMUD_TEST_DATA_DIR}"
                "${CMAKE_BINARY_DIR}/public-module-clock.json")
        set_tests_properties(behavior.public-module-clock PROPERTIES LABELS "behavior;converted-data" TIMEOUT 90)
        add_test(NAME behavior.module-registration COMMAND module_registration_check "${CMAKE_BINARY_DIR}/module-registration.json")
        set_tests_properties(behavior.private-kicks behavior.host-realtime behavior.user-polling behavior.module-clock
            behavior.module-registration PROPERTIES LABELS "behavior;oracle" TIMEOUT 60)
        add_test(NAME behavior.energy-callback COMMAND energy_callback_check "${CMAKE_BINARY_DIR}/energy-callback.json")
        set_tests_properties(behavior.energy-callback PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.player-monster-cast COMMAND player_monster_cast_check "${CMAKE_BINARY_DIR}/player-monster-cast.json")
        set_tests_properties(behavior.player-monster-cast PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.background-scheduler COMMAND background_scheduler_check "${CMAKE_BINARY_DIR}/background-scheduler.json")
        set_tests_properties(behavior.background-scheduler PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.player-duel COMMAND player_duel_check "${CMAKE_BINARY_DIR}/player-duel.json")
        set_tests_properties(behavior.player-duel PROPERTIES LABELS "behavior;oracle" TIMEOUT 60)
        add_test(NAME behavior.buffer-saving COMMAND buffer_save_check "${CMAKE_BINARY_DIR}/buffer-saving.json")
        set_tests_properties(behavior.buffer-saving PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.recovery-marker COMMAND recovery_marker_check
            "${WCCMMUD_TEST_DATA_DIR}" "${CMAKE_BINARY_DIR}/recovery-marker.json")
        set_tests_properties(behavior.recovery-marker PROPERTIES LABELS "behavior;converted-data" TIMEOUT 90)
        add_test(NAME behavior.recovery-preload-host COMMAND recovery_preload_host_check
            "${WCCMMUD_TEST_DATA_DIR}" "${CMAKE_BINARY_DIR}/recovery-preload-host.json")
        set_tests_properties(behavior.recovery-preload-host PROPERTIES LABELS "behavior;converted-data" TIMEOUT 180)
        if(WIN32)
            add_test(NAME behavior.mail-room-host COMMAND mail_host_check "${WCCMMUD_TEST_DATA_DIR}" "${CMAKE_BINARY_DIR}/mail-host.json")
            set_tests_properties(behavior.mail-room-host PROPERTIES LABELS "behavior;converted-data" TIMEOUT 120)
        endif()
        add_test(NAME behavior.terminal-delivery-host COMMAND terminal_delivery_host_check "${WCCMMUD_TEST_DATA_DIR}" "${CMAKE_BINARY_DIR}/terminal-delivery-host.json")
        set_tests_properties(behavior.terminal-delivery-host PROPERTIES LABELS "behavior;converted-data" TIMEOUT 90)
        add_test(NAME behavior.get-player-host-original COMMAND get_player_host_original_check
            "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/native-get-player-2026-10-28/original-cases.csv"
            "${WCCMMUD_TEST_DATA_DIR}")
        set_tests_properties(behavior.get-player-host-original PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.player-clear-original COMMAND player_clear_original_check
            "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/player-clear-original-2026-10-31/cases.csv"
            "${CMAKE_BINARY_DIR}/player-clear-original.json")
        set_tests_properties(behavior.player-clear-original PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.session-runtime-views COMMAND session_runtime_views_check "${WCCMMUD_TEST_DATA_DIR}" "${CMAKE_BINARY_DIR}/session-runtime-views.json")
        set_tests_properties(behavior.session-runtime-views PROPERTIES LABELS "behavior;converted-data" TIMEOUT 90)
        add_test(NAME behavior.character-passes COMMAND character_pass_check "${CMAKE_BINARY_DIR}/character-passes.json")
        set_tests_properties(behavior.character-passes PROPERTIES LABELS "behavior;oracle")
        add_test(NAME behavior.fast-monster-pass COMMAND fast_monster_pass_check "${CMAKE_BINARY_DIR}/fast-monster-pass.json")
        set_tests_properties(behavior.fast-monster-pass PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.slow-medium-monster-pass COMMAND slow_medium_monster_pass_check "${CMAKE_BINARY_DIR}/slow-medium-monster-pass.json")
        set_tests_properties(behavior.slow-medium-monster-pass PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.background-host COMMAND background_host_check "${WCCMMUD_TEST_DATA_DIR}" "${CMAKE_BINARY_DIR}/background-host.json")
        set_tests_properties(behavior.background-host PROPERTIES LABELS "behavior;converted-data")
        add_test(NAME behavior.background-bridge COMMAND background_bridge_check "${WCCMMUD_TEST_DATA_DIR}" "${CMAKE_BINARY_DIR}/background-bridge.json")
        set_tests_properties(behavior.background-bridge PROPERTIES LABELS "behavior;converted-data" TIMEOUT 60)
        add_test(NAME behavior.entry-room-host COMMAND entry_room_host_check "${WCCMMUD_TEST_DATA_DIR}" "${CMAKE_BINARY_DIR}/entry-room-host.json")
        set_tests_properties(behavior.entry-room-host PROPERTIES LABELS "behavior;converted-data" TIMEOUT 120)
        add_test(NAME behavior.energy-callback-host COMMAND energy_callback_host_check "${WCCMMUD_TEST_DATA_DIR}" "${CMAKE_BINARY_DIR}/energy-callback-host.json")
        set_tests_properties(behavior.energy-callback-host PROPERTIES LABELS "behavior;converted-data" TIMEOUT 180)
        add_test(NAME behavior.incremental-save-host COMMAND incremental_save_host_check "${WCCMMUD_TEST_DATA_DIR}" "${CMAKE_BINARY_DIR}/incremental-save-host.json")
        set_tests_properties(behavior.incremental-save-host PROPERTIES LABELS "behavior;converted-data" TIMEOUT 180)
        add_test(NAME behavior.content-cache-host COMMAND content_cache_host_check "${WCCMMUD_TEST_DATA_DIR}" "${CMAKE_BINARY_DIR}/content-cache-host.json")
        set_tests_properties(behavior.content-cache-host PROPERTIES LABELS "behavior;converted-data" TIMEOUT 180)
        add_test(NAME behavior.message-cache COMMAND message_cache_check "${CMAKE_BINARY_DIR}/message-cache.json")
        set_tests_properties(behavior.message-cache PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.message-cache-host COMMAND message_cache_host_check "${WCCMMUD_TEST_DATA_DIR}" "${CMAKE_BINARY_DIR}/message-cache-host.json")
        set_tests_properties(behavior.message-cache-host PROPERTIES LABELS "behavior;converted-data" TIMEOUT 90)
        add_test(NAME behavior.random-event-host COMMAND random_event_host_check "${WCCMMUD_TEST_DATA_DIR}" "${CMAKE_BINARY_DIR}/random-event-host.json")
        set_tests_properties(behavior.random-event-host PROPERTIES LABELS "behavior;converted-data" TIMEOUT 90)
        add_test(NAME behavior.random-events COMMAND random_event_check "${CMAKE_BINARY_DIR}/random-events.json")
        set_tests_properties(behavior.random-events PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.autoplay-host COMMAND autoplay_host_check "${WCCMMUD_TEST_DATA_DIR}" "${CMAKE_BINARY_DIR}/autoplay-host.json")
        set_tests_properties(behavior.autoplay-host PROPERTIES LABELS "behavior;converted-data" TIMEOUT 90)
        add_test(NAME behavior.autoplay COMMAND autoplay_check "${CMAKE_BINARY_DIR}/autoplay.json")
        set_tests_properties(behavior.autoplay PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.hangup-slot-reload COMMAND hangup_slot_reload_check "${CMAKE_BINARY_DIR}/hangup-slot-reload.json")
        set_tests_properties(behavior.hangup-slot-reload PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
        # The offline-gang cases refuse to reuse an evidence directory; clear the build-tree one
        # before each CTest run (manual evidence runs keep the guard).
        add_test(NAME behavior.quarter2.clean
            COMMAND ${CMAKE_COMMAND} -E rm -rf "${CMAKE_BINARY_DIR}/quarter2-report.json.offline-gang")
        set_tests_properties(behavior.quarter2.clean PROPERTIES FIXTURES_SETUP quarter2-report)
        add_test(NAME behavior.quarter2
            COMMAND quarter2_behavior_check
                "${WCCMMUD_TEST_DATA_DIR}"
                "${CMAKE_BINARY_DIR}/quarter2-report.json")
        set_tests_properties(behavior.quarter2 PROPERTIES FIXTURES_REQUIRED quarter2-report)
        add_test(NAME behavior.character-editor
            COMMAND character_editor_check "${WCCMMUD_TEST_DATA_DIR}"
                "${CMAKE_BINARY_DIR}/character-editor-report.json")
        add_test(NAME behavior.monster-tick-host
            COMMAND monster_tick_host_check "${WCCMMUD_TEST_DATA_DIR}"
                "${CMAKE_BINARY_DIR}/monster-tick-host.json")
        set_tests_properties(behavior.monster-tick-host PROPERTIES LABELS "behavior;converted-data" TIMEOUT 90)
        add_test(NAME behavior.monster-ticks
            COMMAND monster_tick_check "${WCCMMUD_TEST_DATA_DIR}"
                "${CMAKE_BINARY_DIR}/monster-ticks.json")
        set_tests_properties(behavior.monster-ticks PROPERTIES LABELS "behavior;converted-data" TIMEOUT 90)
        add_test(NAME behavior.monster-retirement
            COMMAND monster_retirement_check "${WCCMMUD_TEST_DATA_DIR}"
                "${CMAKE_BINARY_DIR}/monster-retirement.json")
        set_tests_properties(behavior.monster-retirement PROPERTIES
            LABELS "behavior;converted-data" TIMEOUT 90)
        add_test(NAME behavior.monster-cache-host
            COMMAND monster_cache_host_check "${WCCMMUD_TEST_DATA_DIR}"
                "${CMAKE_BINARY_DIR}/monster-cache-host.json")
        add_test(NAME behavior.monster-cache-capture
            COMMAND monster_cache_check "${WCCMMUD_TEST_DATA_DIR}"
                "${CMAKE_BINARY_DIR}/monster-cache-capture.json")
        add_test(NAME behavior.room-cache-capture
            COMMAND room_cache_check "${WCCMMUD_TEST_DATA_DIR}"
                "${CMAKE_BINARY_DIR}/room-cache-capture.json")
        set_tests_properties(behavior.room-cache-capture PROPERTIES LABELS "behavior;converted-data" TIMEOUT 90)
        add_test(NAME behavior.room-cache-host COMMAND room_cache_host_check "${WCCMMUD_TEST_DATA_DIR}" "${CMAKE_BINARY_DIR}/room-cache-host.json")
        set_tests_properties(behavior.room-cache-host PROPERTIES LABELS "behavior;converted-data" TIMEOUT 90)
        set_tests_properties(behavior.monster-cache-host behavior.monster-cache-capture
            PROPERTIES LABELS "behavior;converted-data" TIMEOUT 90)
        add_test(NAME behavior.sysop-services
            COMMAND sysop_services_check "${WCCMMUD_TEST_DATA_DIR}"
                "${CMAKE_BINARY_DIR}/sysop-services-report.json")
        set_tests_properties(behavior.sysop-services PROPERTIES
            LABELS "behavior;converted-data" TIMEOUT 300)
        add_test(NAME behavior.restock-host
            COMMAND restock_host_check "${WCCMMUD_TEST_DATA_DIR}"
                "${CMAKE_BINARY_DIR}/restock-host-report.json")
        set_tests_properties(behavior.restock-host PROPERTIES
            LABELS "behavior;converted-data" TIMEOUT 60)
        add_test(NAME behavior.recovery-checkpoint
            COMMAND recovery_checkpoint_check "${WCCMMUD_TEST_DATA_DIR}"
                "${CMAKE_BINARY_DIR}/recovery-checkpoint.json")
        set_tests_properties(behavior.recovery-checkpoint PROPERTIES
            LABELS "behavior;converted-data" TIMEOUT 90)
        add_test(NAME behavior.direction-alias
            COMMAND direction_alias_check "${WCCMMUD_TEST_DATA_DIR}"
                "${CMAKE_BINARY_DIR}/direction-alias-report.json")
        set_tests_properties(behavior.direction-alias PROPERTIES
            LABELS "behavior;converted-data" TIMEOUT 30)
        add_test(NAME behavior.quarter3
            COMMAND quarter3_behavior_check
                "${WCCMMUD_TEST_DATA_DIR}"
                "${CMAKE_BINARY_DIR}/quarter3-report.json")
        add_test(NAME behavior.monster-monster-bridge
            COMMAND monster_monster_bridge_check "${WCCMMUD_TEST_DATA_DIR}")
        set_tests_properties(behavior.monster-monster-bridge PROPERTIES
            LABELS "behavior;converted-data" TIMEOUT 30)
        add_test(NAME behavior.new-player-record-version
            COMMAND new_player_record_version_check "${WCCMMUD_TEST_DATA_DIR}")
        set_tests_properties(behavior.new-player-record-version PROPERTIES
            LABELS "behavior;converted-data" TIMEOUT 30)
        add_test(NAME behavior.prompt-diagnostics
            COMMAND prompt_diagnostics_host_check "${WCCMMUD_TEST_DATA_DIR}")
        set_tests_properties(behavior.prompt-diagnostics PROPERTIES
            LABELS "behavior;converted-data" TIMEOUT 30)
        add_test(NAME behavior.command-trace COMMAND command_trace_check)
        add_test(NAME behavior.long-text COMMAND long_text_check "${CMAKE_BINARY_DIR}/long-text.json" "${WCCMMUD_TEST_DATA_DIR}")
        set_tests_properties(behavior.long-text PROPERTIES LABELS "behavior;oracle" TIMEOUT 30)
        set_tests_properties(behavior.command-trace PROPERTIES
            LABELS "behavior;controlled" TIMEOUT 30)
        add_test(NAME behavior.experience-threshold
            COMMAND experience_threshold_check
                "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/character-progression-2026-10-14/original-xp-thresholds.csv" 4141)
        set_tests_properties(behavior.experience-threshold PROPERTIES
            LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.experience-threshold-edges
            COMMAND experience_threshold_check
                "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/native-new-exp-threshold-2026-10-28/original-edge-cases.csv" 443)
        set_tests_properties(behavior.experience-threshold-edges PROPERTIES
            LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.experience-percent-helpers
            COMMAND experience_percent_helpers_check
                "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/native-exp-percent-helpers-2026-10-28/original-cases.csv")
        set_tests_properties(behavior.experience-percent-helpers PROPERTIES
            LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.cmd-experience-original
            COMMAND cmd_experience_original_check
                "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/native-cmd-experience-2026-10-28/original-cases.csv")
        set_tests_properties(behavior.cmd-experience-original PROPERTIES
            LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.add-experience-original
            COMMAND add_experience_original_check
                "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/native-add-experience-2026-10-28/original-cases.csv")
        set_tests_properties(behavior.add-experience-original PROPERTIES
            LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.add-experience-incoming-edi
            COMMAND add_experience_original_check
                "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/add-experience-incoming-edi-2026-11-04/original-edi-cases.csv")
        set_tests_properties(behavior.add-experience-incoming-edi PROPERTIES
            LABELS "behavior;oracle" TIMEOUT 30)
        if(WIN32)
            add_test(NAME behavior.add-experience-sysop-fatal
                COMMAND "${Python3_EXECUTABLE}"
                    "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/tools/analysis/check_add_experience_fatal_host.py"
                    --executable "$<TARGET_FILE:sysop_services_check>"
                    --data "${WCCMMUD_TEST_DATA_DIR}"
                    --compiler "${CMAKE_CXX_COMPILER}"
                    --report "${CMAKE_CURRENT_BINARY_DIR}/analysis/add-experience-fatal-host.json")
            set_tests_properties(behavior.add-experience-sysop-fatal PROPERTIES
                LABELS "behavior;oracle" TIMEOUT 45)
        endif()
        add_test(NAME behavior.encumbrance-original
            COMMAND encumbrance_original_check
                "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/native-encumbrance-2026-10-28/original-cases.csv")
        set_tests_properties(behavior.encumbrance-original PROPERTIES
            LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.user-ability-original
            COMMAND user_ability_original_check
                "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/native-user-ability-2026-10-28/original-cases.csv")
        set_tests_properties(behavior.user-ability-original PROPERTIES
            LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.user-presence-original
            COMMAND user_presence_original_check
                "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/native-user-presence-2026-10-28/original-cases.csv")
        set_tests_properties(behavior.user-presence-original PROPERTIES
            LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.monster-abilities-original
            COMMAND monster_abilities_original_check
                "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/native-monster-abilities-2026-10-28/original-cases.csv")
        set_tests_properties(behavior.monster-abilities-original PROPERTIES
            LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.monster-confusion
            COMMAND monster_confusion_check
                "${CMAKE_CURRENT_BINARY_DIR}/monster-confusion.json")
        set_tests_properties(behavior.monster-confusion PROPERTIES
            LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.player-confusion
            COMMAND player_confusion_check
                "${CMAKE_CURRENT_BINARY_DIR}/player-confusion.json")
        set_tests_properties(behavior.player-confusion PROPERTIES
            LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.dynamic-ability-helpers
            COMMAND dynamic_ability_helpers_check
                "${CMAKE_CURRENT_BINARY_DIR}/dynamic-ability-helpers.json")
        set_tests_properties(behavior.dynamic-ability-helpers PROPERTIES
            LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.dynamic-stats
            COMMAND dynamic_stats_check
                "${CMAKE_CURRENT_BINARY_DIR}/dynamic-stats.json")
        set_tests_properties(behavior.dynamic-stats PROPERTIES
            LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.secondary-stats
            COMMAND secondary_stats_check
                "${CMAKE_CURRENT_BINARY_DIR}/secondary-stats.json")
        set_tests_properties(behavior.secondary-stats PROPERTIES
            LABELS "behavior;oracle" TIMEOUT 60)
        add_test(NAME behavior.secondary-stats-live
            COMMAND secondary_stats_live_check
                "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/secondary-stats-2026-10-31/live-fixture.bin")
        set_tests_properties(behavior.secondary-stats-live PROPERTIES
            LABELS "behavior;original-wgs" TIMEOUT 30)
        add_test(NAME behavior.light-level-original
            COMMAND light_level_original_check
                "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/native-light-level-2026-10-28/original-cases.csv")
        set_tests_properties(behavior.light-level-original PROPERTIES
            LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.can-see-original
            COMMAND can_see_original_check
                "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/can-see-original-2026-11-01/original-cases.csv")
        set_tests_properties(behavior.can-see-original PROPERTIES
            LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.can-sneak-original
            COMMAND can_sneak_original_check
                "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/can-sneak-original-2026-11-01/original-cases.csv")
        set_tests_properties(behavior.can-sneak-original PROPERTIES
            LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.attack-scanners-original
            COMMAND attack_scanners_original_check
                "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/attack-scanners-original-2026-11-01/original-cases.csv")
        set_tests_properties(behavior.attack-scanners-original PROPERTIES
            LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.player-combat-predicates-original
            COMMAND player_combat_predicates_original_check
                "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/player-combat-predicates-original-2026-11-01/original-cases.csv")
        set_tests_properties(behavior.player-combat-predicates-original PROPERTIES
            LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.monster-threat-original
            COMMAND monster_threat_original_check
                "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/monster-threat-original-2026-11-01/original-cases.csv")
        set_tests_properties(behavior.monster-threat-original PROPERTIES
            LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.mud-ini-original
            COMMAND mud_ini_original_check
                "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/mud-ini-original-2026-11-01/original-cases.csv"
                "${CMAKE_CURRENT_BINARY_DIR}/mud-ini-original-fixture")
        set_tests_properties(behavior.mud-ini-original PROPERTIES
            LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.session-predicates-original
            COMMAND session_predicates_original_check
                "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/session-predicates-original-2026-11-01/original-cases.csv")
        set_tests_properties(behavior.session-predicates-original PROPERTIES
            LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.arena-occupancy-original
            COMMAND arena_occupancy_original_check
                "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/arena-occupancy-original-2026-11-01/original-cases.csv")
        set_tests_properties(behavior.arena-occupancy-original PROPERTIES
            LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.armour-rating-original
            COMMAND armour_rating_original_check
                "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/native-armour-rating-2026-10-28/original-cases.csv")
        set_tests_properties(behavior.armour-rating-original PROPERTIES
            LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.show-health-original
            COMMAND show_health_original_check
                "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/native-show-health-2026-10-28/original-cases.csv")
        set_tests_properties(behavior.show-health-original PROPERTIES
            LABELS "behavior;oracle" TIMEOUT 30)
        add_test(NAME behavior.conversion-rates-original
            COMMAND conversion_rates_original_check
                "${CMAKE_CURRENT_SOURCE_DIR}/../reconstruction/evidence/native-conversion-rates-2026-10-28/original-cases.csv")
        set_tests_properties(behavior.conversion-rates-original PROPERTIES
            LABELS "behavior;oracle" TIMEOUT 30)
        set_tests_properties(behavior.quarter2 behavior.quarter3 PROPERTIES
            LABELS "behavior;converted-data"
            TIMEOUT 300)
    endif()
endif()

add_executable(wgserver wgs/wgserver.cpp wgs/host_menu.cpp wgs/host_accounts.cpp)
target_compile_features(wgserver PRIVATE cxx_std_17)
target_include_directories(wgserver PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/game/majormud/runtime")
if(WIN32)
    target_link_libraries(wgserver PRIVATE ws2_32)
else()
    target_link_libraries(wgserver PRIVATE ${CMAKE_DL_LIBS})
endif()
set_target_properties(wgserver PROPERTIES CXX_EXTENSIONS OFF)

# The preserved V1.11p binary is a 32-bit PE module. Its first loading
# milestone is resolving legacy imports before any WGSERVER behavior is
# implemented. Build proxy images only in an x86 configuration so they cannot
# be mistaken for a usable x64 host implementation.
if(WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 4)
    set(WCCMMUD_LEGACY_PROXY_OUTPUT_DIR "${CMAKE_BINARY_DIR}/legacy-proxies")

    function(add_wccmmud_legacy_import_proxy target output_name suffix definition_file)
        add_library(${target} SHARED
            compat/legacy_import_shim/legacy_import_stub.cpp
            ${definition_file})
        target_compile_options(${target} PRIVATE -static-libgcc)
        set_target_properties(${target} PROPERTIES
            CXX_EXTENSIONS OFF
            OUTPUT_NAME "${output_name}"
            PREFIX ""
            SUFFIX "${suffix}"
            RUNTIME_OUTPUT_DIRECTORY "${WCCMMUD_LEGACY_PROXY_OUTPUT_DIR}"
            LIBRARY_OUTPUT_DIRECTORY "${WCCMMUD_LEGACY_PROXY_OUTPUT_DIR}")
    endfunction()

    add_wccmmud_legacy_import_proxy(cw3220mt_import_proxy cw3220mt ".DLL"
        compat/legacy_import_shim/cw3220mt.def)
    add_wccmmud_legacy_import_proxy(wgserver_import_proxy WGSERVER ".EXE"
        compat/legacy_import_shim/wgserver.def)
    add_wccmmud_legacy_import_proxy(galgsbl_import_proxy GALGSBL ".DLL"
        compat/legacy_import_shim/galgsbl.def)
    add_wccmmud_legacy_import_proxy(galme_import_proxy GALME ".DLL"
        compat/legacy_import_shim/galme.def)

    add_custom_target(wccmmud_legacy_import_proxies DEPENDS
        cw3220mt_import_proxy
        wgserver_import_proxy
        galgsbl_import_proxy
        galme_import_proxy)
endif()

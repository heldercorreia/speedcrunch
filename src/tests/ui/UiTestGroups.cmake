# Only audited cases run offscreen. New functions in a mixed suite run on Cocoa.
option(SPEEDCRUNCH_PARALLEL_UI_TESTS "Run verified macOS UI cases offscreen in parallel" OFF)
function(add_speedcrunch_ui_test target)
    if(NOT SPEEDCRUNCH_PARALLEL_UI_TESTS OR NOT APPLE)
        # Each group is its own test, so that a long suite stays within the
        # time limit of one test on a slow machine.
        if(ARGV1 STREQUAL "GROUPS")
            set(groups ${ARGN})
            list(REMOVE_AT groups 0)
            add_speedcrunch_test_groups(${target} native ${groups})
            foreach(group IN LISTS groups)
                set_tests_properties(${target}-${group} PROPERTIES LABELS "ui")
            endforeach()
        else()
            add_test(NAME ${target} COMMAND ${target})
        endif()
        set_tests_properties(${target} PROPERTIES LABELS "ui")
    elseif(ARGV1 STREQUAL "OFFSCREEN")
        add_test(NAME ${target} COMMAND ${target})
        set_tests_properties(${target} PROPERTIES
            LABELS "ui;ui-offscreen"
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    else()
        if(ARGV1 STREQUAL "GROUPS")
            list(REMOVE_AT ARGN 0)
            add_speedcrunch_test_groups(${target} native ${ARGN})
            foreach(group IN LISTS ARGN)
                set_tests_properties(${target}-${group} PROPERTIES
                    LABELS "ui;ui-offscreen"
                    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
            endforeach()
        elseif(ARGN)
            add_test(NAME ${target}-offscreen COMMAND ${target} --offscreen-cases ${ARGN})
            set_tests_properties(${target}-offscreen PROPERTIES
                LABELS "ui;ui-offscreen"
                ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
            add_test(NAME ${target} COMMAND ${target} --native-cases ${ARGN})
        else()
            add_test(NAME ${target} COMMAND ${target})
        endif()
        set_tests_properties(${target} PROPERTIES
            LABELS "ui;ui-native"
            ENVIRONMENT "QT_QPA_PLATFORM=cocoa"
            RESOURCE_LOCK speedcrunch-native-desktop)
    endif()
endfunction()

add_speedcrunch_ui_test(testdocksui OFFSCREEN)
add_speedcrunch_ui_test(testeditorui
    synthetic_keys_edit_unfocused_widgets
    raw_input_preserves_text
    history_recall_respects_input_adjustments
    bare_unit_ambiguities
    bare_units_can_be_typed_with_input_adjustments
    recalled_bare_units_use_current_variables
    live_result_stops_slow_calculations
    live_results_leave_session_state_intact
    raw_input_keeps_character_navigation_and_deletion
    raw_input_preserves_calculator_commands
    raw_input_switch_preserves_document_and_restores_adjustments
    raw_input_preserves_visible_digit_grouping
    allows_unary_minus_after_binary_operators
    subtracts_negative_operands
    input_digit_grouping_formats_only_integer_digits
    input_digit_grouping_follows_number_format
    input_preserves_typed_and_pasted_number_separators
    validated_number_format_examples
    ambiguous_fractional_grouping_prefers_ungrouped
    number_grouping_edge_cases
    malformed_number_grouping_all_formats
    decimal_input_without_display_grouping
    decimal_input_all_number_formats
    number_input_interpreted_expressions_all_formats
    typing_hex_separators_preserves_number
    manual_grouping_keeps_punctuation
    undo_redo_shortcuts_preserve_expression
    typing_undoes_one_key_at_a_time
    themed_cursor_has_only_two_states_at_display_scale
    non_blinking_cursor_stays_visible
    cursor_free_painting_preserves_text_and_selections)

foreach(ui_test IN ITEMS testthemesui teststatusbarui testkeypadui)
    add_speedcrunch_ui_test(${ui_test} OFFSCREEN)
endforeach()
foreach(ui_test IN ITEMS
        testfocusui testeditorfocusui testprivatesessionsui testeditorappearanceui
        testsettingsdialogui testmenusui testbitfieldui testdisplayui testlaunchui)
    add_speedcrunch_ui_test(${ui_test})
endforeach()
add_speedcrunch_ui_test(teststartupfocusui startup_focuses_editor_with_visible_dock_input)
add_speedcrunch_ui_test(testdockappearanceui
    dock_refresh_reuses_unchanged_appearance_work
    themed_header_metrics_refresh_after_font_change
    themed_header_metrics_survive_list_reload
    dock_appearance_defaults_to_theme_and_persists
    themed_dropdown_arrow_keeps_its_background
    docks_behind_tabs_are_styled_when_selected
    dock_header_buttons_render_full_size
    dock_header_buttons_stay_centered_in_title_bar)
add_speedcrunch_ui_test(testdocklayoutui GROUPS offscreen)
add_speedcrunch_ui_test(testplotsui GROUPS equations regions axes curves intersections polarRegions)
add_speedcrunch_ui_test(testsettingsui
    loading_current_settings_does_not_rewrite_storage
    trailing_zeroes_formatting
    trailing_zeroes_setting_survives_reload
    appearance_presets_identify_saved_combinations
    manual_appearance_follows_docks_in_older_settings
    definition_import_counts_and_overwrites_session_symbols
    definition_import_check_preserves_session_and_globals)
add_speedcrunch_ui_test(testsessionsui
    saved_number_parser_preserves_values
    saved_real_parser_preserves_remainders_and_errors
    quantity_json_preserves_scalars_and_collections
    startup_statistics_average_runs_and_optional_phases
    startup_statistics_reject_invalid_runs
    restored_history_preserves_limits_and_merge_order
    restored_history_entries_replace_saved_fields
    restored_history_keeps_complex_and_quantity_results
    restored_functions_resolve_session_user_units
    restored_functions_resolve_global_user_units
    history_replay_keeps_context_answer_and_timestamp
    failed_history_replay_rolls_back_session
    recovered_answer_uses_saved_context
    session_file_saves_commit_in_order
    removing_session_file_cancels_pending_saves
    quantity_copies_preserve_shared_dimensions
    startup_deserialization_reports_history_phases
    deferred_history_round_trips_and_trims_without_loading
    startup_batched_timings_finish_after_flush
    startup_numeric_history_keeps_unit_registry_unloaded)
add_speedcrunch_ui_test(testkeybindingsui)

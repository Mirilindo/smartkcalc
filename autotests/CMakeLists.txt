#    SPDX-FileCopyrightText: 2023 Gabriel Barrantes <gabriel.barrantes.dev@outlook.com>

#    SPDX-License-Identifier: GPL-2.0-or-later

add_definitions( -DKDESRCDIR="${CMAKE_CURRENT_SOURCE_DIR}/" )
include_directories(${CMAKE_CURRENT_BINARY_DIR}/..)

find_package(Qt${QT_MAJOR_VERSION}Test CONFIG REQUIRED)
include(ECMAddTests)

ecm_add_test(kcalc_parser_core_test.cpp ../kcalc_parser.cpp ../kcalc_core.cpp ../kcalc_token.cpp ../kcalc_core_p.cpp ../kcalc_stats.cpp
${CMAKE_BINARY_DIR}/kcalc_debug.cpp
TEST_NAME "kcalc_parser_core_test"
LINK_LIBRARIES Qt${QT_MAJOR_VERSION}::Core
Qt${QT_MAJOR_VERSION}::Test
Qt${QT_MAJOR_VERSION}::Xml
knumber
)

# Fork-specific behaviour: live digit grouping, locale-aware result formatting, key labels.
# Needs Widgets (the input line and the keys are widgets) and the generated settings.
#
# kcalc_settings.cpp is produced by kconfig_add_kcfg_files at BUILD time, so unlike
# kcalc_debug.cpp -- which ECM writes during configure, and which the parser test can therefore
# just list -- it does not exist yet when this directory is configured. It has to be declared
# generated here, and the test made to wait for the target that produces it.
set_source_files_properties(${CMAKE_BINARY_DIR}/kcalc_settings.cpp PROPERTIES GENERATED TRUE)

ecm_add_test(smartkcalc_fork_test.cpp ../kcalc_input_display.cpp ../kcalc_number_format.cpp ../kcalc_button.cpp
${CMAKE_BINARY_DIR}/kcalc_settings.cpp
TEST_NAME "smartkcalc_fork_test"
LINK_LIBRARIES Qt${QT_MAJOR_VERSION}::Core
Qt${QT_MAJOR_VERSION}::Widgets
Qt${QT_MAJOR_VERSION}::Test
KF6::ConfigCore
KF6::ConfigGui
KF6::ColorScheme
KF6::I18n
)
add_dependencies(smartkcalc_fork_test smartkcalc)

# End-to-end: grouped input line -> stripGrouping() -> parser -> engine, checked against
# independently computed results. Same generated-settings constraint as the fork test above.
ecm_add_test(smartkcalc_grouped_calc_test.cpp ../kcalc_number_format.cpp
../kcalc_parser.cpp ../kcalc_core.cpp ../kcalc_token.cpp ../kcalc_core_p.cpp ../kcalc_stats.cpp
${CMAKE_BINARY_DIR}/kcalc_debug.cpp ${CMAKE_BINARY_DIR}/kcalc_settings.cpp
TEST_NAME "smartkcalc_grouped_calc_test"
LINK_LIBRARIES Qt${QT_MAJOR_VERSION}::Core
Qt${QT_MAJOR_VERSION}::Test
Qt${QT_MAJOR_VERSION}::Xml
KF6::ConfigCore
KF6::ConfigGui
KF6::ColorScheme
KF6::I18n
Qt${QT_MAJOR_VERSION}::Widgets
knumber
)
add_dependencies(smartkcalc_grouped_calc_test smartkcalc)

# The real main window. kcalc.cpp also holds the application's main(), renamed here so that it
# does not clash with the test's own; the property only applies to this directory's targets.
set_source_files_properties(../kcalc.cpp PROPERTIES COMPILE_DEFINITIONS "main=smartkcalc_app_main")

ecm_add_test(smartkcalc_window_test.cpp ../kcalc.cpp ../kcalc_bitbutton.cpp ../kcalc_bitset.cpp ../kcalc_button.cpp
../kcalc_const_button.cpp ../kcalc_const_menu.cpp ../kcalc_core.cpp ../kcalc_core_p.cpp ../kcalc_input_display.cpp
../kcalc_number_format.cpp ../kcalc_display_frame.cpp ../kcalc_parser.cpp ../kcalc_token.cpp ../kcalc_display.cpp
../kcalc_statusbar.cpp ../kcalc_stats.cpp ../kcalc_history.cpp ../kcalc_numeralsystem_view.cpp ../kcalc.qrc
${CMAKE_BINARY_DIR}/kcalc_debug.cpp ${CMAKE_BINARY_DIR}/kcalc_settings.cpp
TEST_NAME "smartkcalc_window_test"
LINK_LIBRARIES Qt${QT_MAJOR_VERSION}::Test
knumber
)
target_include_directories(smartkcalc_window_test PRIVATE ..) # ui_kcalc.h includes our headers by name
get_target_property(smartkcalc_libraries smartkcalc LINK_LIBRARIES)
target_link_libraries(smartkcalc_window_test ${smartkcalc_libraries})
add_dependencies(smartkcalc_window_test smartkcalc)

cmake_minimum_required(VERSION 3.16)
include("${CMAKE_CURRENT_LIST_DIR}/cmake/BuildVariants.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/cmake/MacOSDeploymentTarget.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/cmake/SpeedCrunchVersion.cmake")
project(speedcrunch VERSION "${speedcrunch_version_core}")
message(STATUS "SpeedCrunch version: ${SPEEDCRUNCH_VERSION}")

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
message("Using C++${CMAKE_CXX_STANDARD}")

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
message("Using C${CMAKE_C_STANDARD}")

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Build type (Debug, Release, RelWithDebInfo, MinSizeRel)" FORCE)
endif()
message("Build type: ${CMAKE_BUILD_TYPE}")

option(ENABLE_UPDATE_CHECKS "Enable launch-time and manual update checks" OFF)
option(ENABLE_STARTUP_DIAGNOSTICS "Record startup timings and detailed appearance diagnostics" OFF)
option(STRIP_BINARY "Remove debug symbols from the application binary" OFF)
option(SPEEDCRUNCH_APPIMAGE "Identify this build as an AppImage in App Diagnostics" OFF)
if(ENABLE_UPDATE_CHECKS)
    add_compile_definitions(SPEEDCRUNCH_ENABLE_UPDATE_CHECKS)
endif()

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Widgets Network LinguistTools)
qt_standard_project_setup()
message(STATUS "Found Qt version: ${Qt6_VERSION}")

if(APPLE)
    enable_language(OBJCXX)
    set(CMAKE_OBJCXX_STANDARD 17)
    set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
endif()

if(UNIX AND NOT APPLE AND NOT HAIKU AND QT_FEATURE_xcb)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(XCB REQUIRED IMPORTED_TARGET xcb)
endif()

if(BUILD_TESTING)
    find_package(Qt6 COMPONENTS Test REQUIRED)
endif()

if (MSVC)
    add_definitions(-D_USE_MATH_DEFINES)
    add_definitions(-D_CRT_SECURE_NO_WARNINGS -D_CRT_NONSTDC_NO_WARNINGS -D_SCL_SECURE_NO_WARNINGS)
    # MSVC's /Wall also enables normally disabled padding and inlining reports.
    add_compile_options(/W4)
    # Qt's inline overflow checks, which QVarLengthArray uses, have unreachable
    # branches. MSVC reports them during code generation, where the warning level
    # of external headers does not apply.
    add_compile_options("$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/wd4702>")
    if(CMAKE_GENERATOR MATCHES "^Visual Studio")
        # MSBuild parallelizes projects. /MP also parallelizes files within each project.
        add_compile_options(
            "$<$<COMPILE_LANG_AND_ID:C,MSVC>:/MP>"
            "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/MP>"
        )
    endif()
else()
    add_compile_options(-Wno-shift-negative-value -Wall -pedantic)
    # GCC reports historical calling convention changes even in a clean build.
    add_compile_options("$<$<COMPILE_LANG_AND_ID:CXX,GNU>:-Wno-psabi>")
endif()

if(APPLE)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -stdlib=libc++")
endif()

# Windows resources require four numeric version components, so they use the
# version core. Their string values keep the full version.
set(speedcrunch_VERSION_RC)
foreach(component IN ITEMS MAJOR MINOR PATCH TWEAK)
    set(version_component "${speedcrunch_VERSION_${component}}")
    if(version_component STREQUAL "")
        set(version_component 0)
    endif()
    list(APPEND speedcrunch_VERSION_RC "${version_component}")
endforeach()
string(REPLACE ";" "," speedcrunch_VERSION_RC "${speedcrunch_VERSION_RC}")
configure_file(resources/speedcrunch.rc.in speedcrunch.rc @ONLY)

set(CMAKE_AUTORCC ON)
set(CMAKE_COLOR_MAKEFILE ON)
set(CMAKE_VERBOSE_MAKEFILE OFF)
set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_INSTALL_RPATH_USE_LINK_PATH TRUE)
set(CMAKE_MACOSX_RPATH ON)

ADD_DEFINITIONS("-DSPEEDCRUNCH_VERSION=\"${SPEEDCRUNCH_VERSION}\"")
ADD_DEFINITIONS(-DQT_USE_QSTRINGBUILDER)

# Keep source identity separate from the numeric version used by installers.
set(SPEEDCRUNCH_SOURCE_REVISION "" CACHE STRING "Full source commit SHA for builds without Git metadata")
if(SPEEDCRUNCH_SOURCE_REVISION STREQUAL "")
    find_package(Git QUIET)
else()
    string(LENGTH "${SPEEDCRUNCH_SOURCE_REVISION}" speedcrunch_revision_length)
    if(NOT SPEEDCRUNCH_SOURCE_REVISION MATCHES "^[0-9a-fA-F]+$"
            OR NOT speedcrunch_revision_length EQUAL 40)
        message(FATAL_ERROR "SPEEDCRUNCH_SOURCE_REVISION must be a full 40-character commit SHA")
    endif()
endif()

set(buildversion_header "${CMAKE_CURRENT_BINARY_DIR}/buildversion.h")
add_custom_target(speedcrunch_buildversion
    COMMAND "${CMAKE_COMMAND}"
        "-DGIT_EXECUTABLE=${GIT_EXECUTABLE}"
        "-DSPEEDCRUNCH_SOURCE_REVISION=${SPEEDCRUNCH_SOURCE_REVISION}"
        "-DBUILDVERSION_HEADER=${buildversion_header}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/WriteBuildVersion.cmake"
    BYPRODUCTS "${buildversion_header}"
    VERBATIM)

include(SourceFiles.cmake)

if(BUILD_TESTING AND CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    set_source_files_properties(tests/math/testfloatnum.c PROPERTIES
        COMPILE_OPTIONS "-Wno-strict-prototypes")
endif()

if(APPLE)
    set(APP_ICON_FILE speedcrunch.icns)
    set(APP_ICON "${CMAKE_CURRENT_SOURCE_DIR}/resources/${APP_ICON_FILE}")
    set(APPLICATION_NAME SpeedCrunch)
    set(MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Info.plist.in")
    set(MACOSX_BUNDLE_ICON_FILE ${APP_ICON_FILE})
    # Bundle versions must be numeric, so pre-releases share their final release's.
    set(MACOSX_BUNDLE_SHORT_VERSION_STRING ${speedcrunch_version_core})
    set(MACOSX_BUNDLE_BUNDLE_VERSION ${speedcrunch_version_core})
    set(MACOSX_BUNDLE_LONG_VERSION_STRING "Version ${SPEEDCRUNCH_VERSION}")
    set_source_files_properties(${APP_ICON} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
elseif(HAIKU)
    set(APPLICATION_NAME SpeedCrunch)
else()
    set(APPLICATION_NAME speedcrunch)
endif()

if(WIN32)
    set(WIN32_RES_FILE ${CMAKE_CURRENT_BINARY_DIR}/speedcrunch.rc.obj)
    if(MINGW)
        add_custom_command(OUTPUT ${WIN32_RES_FILE}
                           COMMAND windres.exe ${CMAKE_CURRENT_BINARY_DIR}/speedcrunch.rc ${WIN32_RES_FILE}
                           DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/speedcrunch.rc"
                                   "${CMAKE_CURRENT_SOURCE_DIR}/resources/speedcrunch.ico"
                           VERBATIM)
    else()
        add_custom_command(OUTPUT ${WIN32_RES_FILE}
                           COMMAND rc.exe /fo ${WIN32_RES_FILE} ${CMAKE_CURRENT_BINARY_DIR}/speedcrunch.rc
                           DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/speedcrunch.rc"
                                   "${CMAKE_CURRENT_SOURCE_DIR}/resources/speedcrunch.ico"
                           VERBATIM)
    endif()
endif()

# Embedded manual
set(HTML_DOCS_DIR
    "${CMAKE_CURRENT_SOURCE_DIR}/../doc/build_html_embedded"
    CACHE PATH
    "Path to the HTML manual. Defaults to the bundled prebuilt copy.")
# Expression preview font. Distributions that package STIX Two Math can turn
# this off, so that the app looks up the font installed on the system.
option(SPEEDCRUNCH_BUNDLE_MATH_FONT "Embed the STIX Two Math font in the app" ON)
if(SPEEDCRUNCH_BUNDLE_MATH_FONT)
    list(APPEND speedcrunch_RESOURCE_SOURCES resources/mathfont.qrc)
else()
    message(WARNING
        "SpeedCrunch will use the system STIX Two Math font at runtime.\n"
        "If you package this build, add a runtime dependency on a system package "
        "that provides STIX Two Math.")
    set_property(SOURCE gui/display/mathpreviewlayout.cpp APPEND PROPERTY
        COMPILE_DEFINITIONS SPEEDCRUNCH_SYSTEM_MATH_FONT)
endif()

# App and test code use the same libraries. Each executable supplies its own
# settings paths, startup recorder, and logging policy.
add_library(speedcrunch_math STATIC ${speedcrunch_MATH_SOURCES})
target_link_libraries(speedcrunch_math PUBLIC Qt6::Core)

add_library(speedcrunch_core STATIC ${speedcrunch_CORE_SOURCES})
target_link_libraries(speedcrunch_core PUBLIC speedcrunch_math Qt6::Widgets Qt6::Network)

add_library(speedcrunch_color STATIC ${speedcrunch_COLOR_SOURCES})
target_link_libraries(speedcrunch_color PUBLIC Qt6::Gui)

add_library(speedcrunch_widgets STATIC ${speedcrunch_WIDGET_SOURCES})
target_link_libraries(speedcrunch_widgets PUBLIC speedcrunch_core speedcrunch_color)
if(WIN32)
    # Only Windows needs the app to apply its font smoothing setting.
    target_sources(speedcrunch_widgets PRIVATE gui/text/fontsmoothing.cpp)
    target_link_libraries(speedcrunch_widgets PUBLIC user32)
endif()

add_library(speedcrunch_window STATIC ${speedcrunch_WINDOW_SOURCES})
target_link_libraries(speedcrunch_window PUBLIC speedcrunch_widgets)
set_property(SOURCE gui/help/diagnosticsdialog.cpp APPEND PROPERTY COMPILE_DEFINITIONS
    $<$<BOOL:${SPEEDCRUNCH_APPIMAGE}>:SPEEDCRUNCH_APPIMAGE>)
add_dependencies(speedcrunch_window speedcrunch_buildversion)
if(APPLE)
    target_link_libraries(speedcrunch_window PUBLIC "-framework AppKit")
elseif(WIN32)
    target_link_libraries(speedcrunch_window PUBLIC user32)
elseif(TARGET PkgConfig::XCB)
    target_compile_definitions(speedcrunch_window PRIVATE SPEEDCRUNCH_X11_ACTIVATION)
    target_link_libraries(speedcrunch_window PUBLIC PkgConfig::XCB)
endif()

# Link resource objects directly so their Qt registration code is included.
add_library(speedcrunch_resources OBJECT ${speedcrunch_RESOURCE_SOURCES})
target_link_libraries(speedcrunch_resources PRIVATE Qt6::Core)
add_library(speedcrunch_manual OBJECT "${HTML_DOCS_DIR}/manual.qrc")
target_link_libraries(speedcrunch_manual PRIVATE Qt6::Core)
set_target_properties(speedcrunch_math speedcrunch_color speedcrunch_resources speedcrunch_manual
    PROPERTIES AUTOMOC OFF AUTOUIC OFF)

function(add_speedcrunch_policy target source)
    add_library(${target} OBJECT "${source}")
    target_link_libraries(${target} PRIVATE Qt6::Core)
    target_compile_definitions(${target} PRIVATE ${ARGN})
    set_target_properties(${target} PROPERTIES AUTOMOC OFF AUTOUIC OFF)
endfunction()

set(speedcrunch_RELEASE_LOGGING
    $<$<NOT:$<CONFIG:Debug>>:QT_NO_DEBUG_OUTPUT>
    $<$<NOT:$<CONFIG:Debug>>:QT_NO_INFO_OUTPUT>
    $<$<NOT:$<CONFIG:Debug>>:QT_NO_WARNING_OUTPUT>)
add_speedcrunch_policy(speedcrunch_storage core/settings/settingsstorage.cpp)
add_speedcrunch_policy(speedcrunch_app_logging base/applicationlogging.cpp ${speedcrunch_RELEASE_LOGGING})
if(ENABLE_STARTUP_DIAGNOSTICS OR BUILD_TESTING)
    add_speedcrunch_policy(speedcrunch_startup_recording base/startupdiagnostics.cpp
        SPEEDCRUNCH_ENABLE_STARTUP_DIAGNOSTICS)
endif()
if(NOT ENABLE_STARTUP_DIAGNOSTICS OR BUILD_TESTING)
    add_speedcrunch_policy(speedcrunch_startup_disabled base/startupdiagnostics.cpp)
endif()
if(ENABLE_STARTUP_DIAGNOSTICS)
    set(speedcrunch_APP_STARTUP speedcrunch_startup_recording)
else()
    set(speedcrunch_APP_STARTUP speedcrunch_startup_disabled)
endif()

if(WIN32)
    add_executable(${APPLICATION_NAME} WIN32 main.cpp ${WIN32_RES_FILE})
    if(MSVC)
        # Keep the Per-Monitor V2 DPI declaration for Store certification.
        target_sources(${APPLICATION_NAME} PRIVATE resources/speedcrunch.manifest)
    endif()
elseif(APPLE)
    add_executable(${APPLICATION_NAME} MACOSX_BUNDLE main.cpp ${APP_ICON})
    set_target_properties(${APPLICATION_NAME} PROPERTIES MACOSX_BUNDLE_INFO_PLIST "${MACOSX_BUNDLE_INFO_PLIST}")
else()
    add_executable(${APPLICATION_NAME} main.cpp)
endif()
target_link_libraries(${APPLICATION_NAME} PRIVATE speedcrunch_window speedcrunch_resources speedcrunch_manual
    speedcrunch_storage speedcrunch_app_logging ${speedcrunch_APP_STARTUP})
target_compile_definitions(${APPLICATION_NAME} PRIVATE ${speedcrunch_RELEASE_LOGGING}
    $<$<BOOL:${ENABLE_STARTUP_DIAGNOSTICS}>:SPEEDCRUNCH_ENABLE_STARTUP_DIAGNOSTICS>)

if(STRIP_BINARY)
    if(APPLE)
        if(NOT CMAKE_STRIP)
            message(FATAL_ERROR "The macOS toolchain must provide CMAKE_STRIP when STRIP_BINARY is ON")
        endif()
        # Native strip preserves the symbols needed by the dynamic loader.
        add_custom_command(TARGET ${APPLICATION_NAME} POST_BUILD
            COMMAND "${CMAKE_STRIP}" "$<TARGET_FILE:${APPLICATION_NAME}>"
            VERBATIM
        )
    elseif(MSVC)
        target_link_options(${APPLICATION_NAME} PRIVATE /DEBUG:NONE)
    else()
        target_link_options(${APPLICATION_NAME} PRIVATE "LINKER:-s")
    endif()
endif()

file(GLOB speedcrunch_TS_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/resources/locale/*.ts")
qt_add_translations(${APPLICATION_NAME}
    TS_FILES ${speedcrunch_TS_SOURCES}
    SOURCES main.cpp ${speedcrunch_MATH_SOURCES} ${speedcrunch_CORE_SOURCES} ${speedcrunch_COLOR_SOURCES}
        ${speedcrunch_WIDGET_SOURCES} ${speedcrunch_WINDOW_SOURCES} core/settings/settingsstorage.cpp
    INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}"
    LUPDATE_OPTIONS -no-obsolete
    QM_FILES_OUTPUT_VARIABLE speedcrunch_QM_FILES
)
set(speedcrunch_TRANSLATION_TARGETS ${APPLICATION_NAME})
# Qt creates this target later, so it can't be looked up here. Qt 6.7 and
# later name it after the project, older Qt after the target.
if(Qt6LinguistTools_VERSION VERSION_LESS 6.7)
    set(speedcrunch_LRELEASE_TARGET ${APPLICATION_NAME}_lrelease)
else()
    set(speedcrunch_LRELEASE_TARGET ${PROJECT_NAME}_lrelease)
endif()

add_custom_target(confclean
    COMMAND rm -rf Makefile CMakeFiles/ CMakeCache.txt cmake_install.cmake DartTestfile.txt install_manifest.txt
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")

if(BUILD_TESTING)
    enable_testing()

    foreach(variant IN ITEMS DEFAULT OFFICIAL_RELEASE OFFICIAL_PORTABLE_RELEASE MICROSOFT_STORE_RELEASE DEV_DEBUG)
        foreach(testing IN ITEMS DEFAULT ON OFF)
            set(build_testing_argument "-DBUILD_TESTING:BOOL=${testing}")
            set(expected_build_testing "${testing}")
            if(testing STREQUAL "DEFAULT")
                set(build_testing_argument "-UBUILD_TESTING")
                set(expected_build_testing OFF)
            endif()
            add_test(NAME build-variant-${variant}-testing-${testing}
                COMMAND "${CMAKE_COMMAND}"
                    -S "${CMAKE_CURRENT_SOURCE_DIR}/tests/cmake/buildvariants"
                    -B "${CMAKE_CURRENT_BINARY_DIR}/tests/buildvariants/${variant}-${testing}"
                    "-DTEST_BUILD_VARIANT=${variant}"
                    "-DEXPECTED_BUILD_TESTING:BOOL=${expected_build_testing}"
                    "${build_testing_argument}")
        endforeach()
    endforeach()

    qt_add_executable(testtranslations tests/translations/testtranslations.cpp)
    target_link_libraries(testtranslations PRIVATE Qt6::Test)
    target_compile_definitions(testtranslations PRIVATE
        SPEEDCRUNCH_TS_DIRECTORY="${CMAKE_CURRENT_SOURCE_DIR}/resources/locale")
    add_test(NAME testtranslations COMMAND testtranslations)
    list(APPEND speedcrunch_TRANSLATION_TARGETS testtranslations)

    add_speedcrunch_policy(speedcrunch_test_logging base/applicationlogging.cpp)
    add_speedcrunch_policy(speedcrunch_ui_test_storage core/settings/settingsstorage.cpp SPEEDCRUNCH_UI_TEST)

    foreach(math_test IN ITEMS testhmath testcmath testdmath)
        add_executable(${math_test} tests/math/${math_test}.cpp)
        target_link_libraries(${math_test} PRIVATE speedcrunch_math speedcrunch_startup_disabled)
    endforeach()

    add_executable(testalgebra tests/math/testalgebra.cpp)
    target_link_libraries(testalgebra PRIVATE speedcrunch_math speedcrunch_startup_disabled Qt6::Test)

    add_executable(testalgebraroots tests/math/testalgebraroots.cpp)
    target_link_libraries(testalgebraroots PRIVATE speedcrunch_math speedcrunch_startup_disabled Qt6::Test)

    add_executable(testfloatnum tests/math/testfloatnum.c ${speedcrunch_FLOAT_SOURCES})
    target_compile_definitions(testfloatnum PRIVATE _FLOATNUMTEST)

    add_executable(testevaluator tests/core/testevaluator.cpp)
    target_link_libraries(testevaluator PRIVATE speedcrunch_widgets
        speedcrunch_storage speedcrunch_startup_disabled speedcrunch_test_logging)

    add_executable(testfactorize tests/core/testfactorize.cpp)
    target_link_libraries(testfactorize PRIVATE speedcrunch_widgets Qt6::Test
        speedcrunch_storage speedcrunch_startup_disabled speedcrunch_test_logging)

    add_executable(testplotsampler tests/plots/testplotsampler.cpp)
    target_link_libraries(testplotsampler PRIVATE speedcrunch_widgets Qt6::Test
        speedcrunch_storage speedcrunch_startup_disabled speedcrunch_test_logging)

    qt_add_executable(testplotintersections tests/plots/testplotintersections.cpp)
    target_link_libraries(testplotintersections PRIVATE speedcrunch_widgets Qt6::Test
        speedcrunch_storage speedcrunch_startup_disabled speedcrunch_test_logging)

    add_executable(testplotaxis tests/plots/testplotaxis.cpp)
    target_link_libraries(testplotaxis PRIVATE speedcrunch_widgets Qt6::Test
        speedcrunch_storage speedcrunch_startup_disabled speedcrunch_test_logging)

    add_executable(testimplicitplotsampler tests/plots/testimplicitplotsampler.cpp)
    target_link_libraries(testimplicitplotsampler PRIVATE speedcrunch_widgets Qt6::Test
        speedcrunch_storage speedcrunch_startup_disabled speedcrunch_test_logging)

    add_executable(testparametricplot tests/plots/testparametricplot.cpp)
    target_link_libraries(testparametricplot PRIVATE speedcrunch_widgets Qt6::Test
        speedcrunch_storage speedcrunch_startup_disabled speedcrunch_test_logging)

    add_executable(testpolarplot tests/plots/testpolarplot.cpp)
    target_link_libraries(testpolarplot PRIVATE speedcrunch_widgets Qt6::Test
        speedcrunch_storage speedcrunch_startup_disabled speedcrunch_test_logging)

    add_executable(testplotpolargrid tests/plots/testplotpolargrid.cpp)
    target_link_libraries(testplotpolargrid PRIVATE speedcrunch_widgets Qt6::Test
        speedcrunch_storage speedcrunch_startup_disabled speedcrunch_test_logging)

    add_executable(testserial tests/core/testserial.cpp)
    target_link_libraries(testserial PRIVATE speedcrunch_core
        speedcrunch_storage speedcrunch_startup_disabled speedcrunch_test_logging)

    add_executable(testoklch tests/theme/testoklch.cpp)
    target_link_libraries(testoklch PRIVATE speedcrunch_color Qt6::Test)

    add_library(speedcrunch_ui_fixture OBJECT tests/ui/uitestfixture.cpp)
    target_link_libraries(speedcrunch_ui_fixture PRIVATE Qt6::Widgets Qt6::Test)
    target_compile_definitions(speedcrunch_ui_fixture PRIVATE SPEEDCRUNCH_UI_TEST)
    if(WIN32)
        target_link_libraries(speedcrunch_ui_fixture PUBLIC ole32)
    endif()

    foreach(ui_test IN ITEMS testeditorui testdocksui)
        add_executable(${ui_test} tests/ui/${ui_test}.cpp)
        target_link_libraries(${ui_test} PRIVATE speedcrunch_widgets Qt6::Test
            speedcrunch_ui_fixture speedcrunch_ui_test_storage
            speedcrunch_startup_disabled speedcrunch_test_logging)
    endforeach()

    foreach(test IN ITEMS testhmath testalgebra testalgebraroots testevaluator testfactorize testfloatnum testcmath testdmath testserial testoklch
            testplotsampler testplotaxis testparametricplot testplotpolargrid)
        add_test(NAME ${test} COMMAND ${test})
    endforeach()

    # The first group also runs new, untagged test functions.
    function(add_speedcrunch_test_groups target)
        foreach(group IN LISTS ARGN)
            set(job "${target}-${group}")
            if(group STREQUAL "native")
                set(job "${target}")
            endif()
            add_test(NAME ${job} COMMAND ${target} --test-group ${group} ${ARGN})
        endforeach()
    endfunction()

    add_speedcrunch_test_groups(testimplicitplotsampler logic equations chains solutions)
    add_speedcrunch_test_groups(testpolarplot curves regions)
    add_speedcrunch_test_groups(testplotintersections nearby search)

    set_tests_properties(testimplicitplotsampler-solutions PROPERTIES COST 38)
    set_tests_properties(testimplicitplotsampler-equations testimplicitplotsampler-chains
        testimplicitplotsampler-logic PROPERTIES COST 30)
    set_tests_properties(testpolarplot-curves testpolarplot-regions PROPERTIES COST 19)
    set_tests_properties(testplotintersections-nearby testplotintersections-search PROPERTIES COST 14)
    set_tests_properties(testfloatnum PROPERTIES COST 10)

    add_library(mainwindowuitest OBJECT tests/ui/mainwindowtesthelpers.cpp)
    target_sources(mainwindowuitest INTERFACE
        $<TARGET_OBJECTS:speedcrunch_ui_fixture>
        $<TARGET_OBJECTS:speedcrunch_resources>
        $<TARGET_OBJECTS:speedcrunch_ui_test_storage>
        $<TARGET_OBJECTS:speedcrunch_startup_recording>
        $<TARGET_OBJECTS:speedcrunch_test_logging>)
    target_link_libraries(mainwindowuitest PUBLIC speedcrunch_window Qt6::Test)
    target_compile_definitions(mainwindowuitest PUBLIC SPEEDCRUNCH_UI_TEST)
    if(ENABLE_STARTUP_DIAGNOSTICS)
        # Reuse the UI test objects, but enter the same main.cpp as the app in a
        # fresh process. Fixture generation stays outside the startup recording.
        qt_add_executable(teststartupload
            main.cpp
            tests/ui/teststartupload.cpp)
        target_link_libraries(teststartupload PRIVATE mainwindowuitest speedcrunch_manual)
        target_compile_definitions(teststartupload PRIVATE
            SPEEDCRUNCH_STARTUP_LOAD_TEST SPEEDCRUNCH_ENABLE_STARTUP_DIAGNOSTICS)
        # --language needs the catalogs the application embeds.
        list(APPEND speedcrunch_TRANSLATION_TARGETS teststartupload)
        foreach(workload IN ITEMS baseline heavy)
            foreach(preset IN ITEMS classic modern)
                add_test(NAME startup-load-${workload}-${preset}
                    COMMAND teststartupload --workload ${workload} --preset ${preset}
                        --overview-only
                        --report "${CMAKE_BINARY_DIR}/startup-diagnostics/${workload}-${preset}.txt")
                set_tests_properties(startup-load-${workload}-${preset} PROPERTIES
                    LABELS "ui;startup-load"
                    RUN_SERIAL TRUE
                    TIMEOUT 600)
            endforeach()
        endforeach()
    endif()
    # Start the longer suites first on a build without CTest timing history.
    set(mainwindow_ui_tests
        teststartupfocusui
        testfocusui
        testeditorfocusui
        testdockappearanceui
        testdocklayoutui
        testplotsui
        testprivatesessionsui
        testthemesui
        testkeypadui
        testeditorappearanceui
        testsettingsui
        testsettingsdialogui
        teststatusbarui
        testmenusui
        testbitfieldui
        testsessionsui
        testdisplayui
        testlaunchui
    )
    foreach(ui_test IN LISTS mainwindow_ui_tests)
        add_executable(${ui_test} tests/ui/${ui_test}.cpp)
        target_link_libraries(${ui_test} PRIVATE mainwindowuitest)
    endforeach()
    add_dependencies(testsettingsui speedcrunch_buildversion)
    list(APPEND speedcrunch_TRANSLATION_TARGETS testsettingsui)
    target_link_libraries(testmenusui PRIVATE speedcrunch_manual)
    target_compile_definitions(testmenusui PRIVATE
        $<$<BOOL:${SPEEDCRUNCH_APPIMAGE}>:SPEEDCRUNCH_APPIMAGE>)
    target_link_libraries(testsettingsui PRIVATE speedcrunch_manual)
    qt_add_executable(testkeybindingsui tests/ui/testkeybindingsui.cpp)
    target_link_libraries(testkeybindingsui PRIVATE mainwindowuitest)
    include(tests/ui/UiTestGroups.cmake)
    if(SPEEDCRUNCH_PARALLEL_UI_TESTS AND APPLE)
        # Only here does each group run on a set platform plugin.
        target_compile_definitions(speedcrunch_ui_fixture PRIVATE SPEEDCRUNCH_PARALLEL_UI_TESTS)
        # Keep a Cocoa job running alongside the longer offscreen jobs.
        set_tests_properties(testplotsui testdocklayoutui PROPERTIES COST 50)
        set_tests_properties(testplotsui-polarRegions testplotsui-curves testplotsui-intersections
            PROPERTIES COST 40)
        set_tests_properties(testplotsui-equations testplotsui-regions testplotsui-axes PROPERTIES COST 30)
        set_tests_properties(testdockappearanceui PROPERTIES COST 25)
        set_tests_properties(testeditorui-offscreen PROPERTIES COST 10)
    endif()
    if(APPLE)
        target_sources(testdocklayoutui PRIVATE tests/ui/macdocklayouttesthelpers.mm)
        target_sources(testplotsui PRIVATE tests/ui/macdocklayouttesthelpers.mm)
        target_sources(testlaunchui PRIVATE tests/ui/maclaunchtesthelpers.mm)
        target_link_libraries(testlaunchui PRIVATE "-framework Carbon")
    endif()
    foreach(ui_test IN ITEMS testeditorui testdocksui)
        target_compile_definitions(${ui_test} PRIVATE SPEEDCRUNCH_UI_TEST)
    endforeach()

    if(WIN32)
        # Windows 10 defaults to the Vista style and Windows 11 to its own. The
        # styles give dark mode different palettes, so test both on any Windows.
        add_executable(testwindowframeui tests/ui/testwindowframeui.cpp)
        target_link_libraries(testwindowframeui PRIVATE mainwindowuitest dwmapi)
        foreach(style IN ITEMS windowsvista windows11)
            add_test(NAME testwindowframeui-${style} COMMAND testwindowframeui)
            add_test(NAME testsettingsui-colormode-${style} COMMAND testsettingsui
                system_color_mode_actions_update_windows_and_preserve_theme
                system_color_mode_updates_native_palettes
                system_color_mode_refreshes_controls_without_platform_notifications)
            set_tests_properties(testwindowframeui-${style} testsettingsui-colormode-${style}
                PROPERTIES
                    LABELS "ui"
                    RUN_SERIAL TRUE
                    ENVIRONMENT "QT_QPA_PLATFORM=windows;QT_STYLE_OVERRIDE=${style}")
        endforeach()

        get_property(speedcrunch_tests DIRECTORY PROPERTY TESTS)
        if(CMAKE_VERSION VERSION_GREATER_EQUAL "3.22")
            set_property(TEST ${speedcrunch_tests} APPEND PROPERTY ENVIRONMENT_MODIFICATION
                "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
        else()
            # Older CTest versions require the full PATH as one escaped list entry.
            string(REPLACE ";" "\\;" speedcrunch_test_path "$ENV{PATH}")
            set_property(TEST ${speedcrunch_tests} APPEND PROPERTY ENVIRONMENT
                "PATH=$<TARGET_FILE_DIR:Qt6::Core>\\;${speedcrunch_test_path}")
        endif()
    endif()
endif()

# Embed the same generated catalogs in the application and test executables.
# Make and Visual Studio copy the lrelease rule into every target that embeds
# the catalogs. Build them once first, so the copies find them up to date
# instead of all writing the same files at the same time.
foreach(translation_target IN LISTS speedcrunch_TRANSLATION_TARGETS)
    add_dependencies(${translation_target} ${speedcrunch_LRELEASE_TARGET})
    qt_add_resources(${translation_target} "${translation_target}_translations"
        PREFIX "/locale"
        BASE "${CMAKE_CURRENT_BINARY_DIR}"
        FILES ${speedcrunch_QM_FILES}
    )
endforeach()

include_directories("${CMAKE_CURRENT_BINARY_DIR}" thirdparty)

################################# INSTALL ######################################

if(UNIX AND NOT APPLE AND NOT HAIKU)
    include(GNUInstallDirs)
    set(BIN_INSTALL_DIR "${CMAKE_INSTALL_BINDIR}")
    set(DOC_INSTALL_DIR "${CMAKE_INSTALL_DOCDIR}")

    set(MENU_DIR "${CMAKE_INSTALL_DATAROOTDIR}/applications")
    set(APP_DATA_DIR "${CMAKE_INSTALL_DATAROOTDIR}/metainfo")
    set(ICON_DIR "${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor")
elseif(APPLE)
    set(BIN_INSTALL_DIR ".")
    set(DOC_INSTALL_DIR ${APPLICATION_NAME}.app/Contents/Resources)
elseif(HAIKU)
    set(BIN_INSTALL_DIR "apps")
    set(DOC_INSTALL_DIR "documentation/SpeedCrunch")
else()
    set(BIN_INSTALL_DIR ".")
    set(DOC_INSTALL_DIR ".")
endif()

option(PORTABLE_SPEEDCRUNCH "Enable to build in portable mode" OFF)
if(PORTABLE_SPEEDCRUNCH)
    add_definitions(-DSPEEDCRUNCH_PORTABLE)
endif(PORTABLE_SPEEDCRUNCH)

install(TARGETS ${APPLICATION_NAME} DESTINATION "${BIN_INSTALL_DIR}")

if(UNIX AND NOT APPLE AND NOT HAIKU)
    install(FILES ../dist/org.speedcrunch.SpeedCrunch.desktop DESTINATION "${MENU_DIR}")
    install(FILES ../gfx/speedcrunch.svg
        DESTINATION "${ICON_DIR}/scalable/apps"
        RENAME org.speedcrunch.SpeedCrunch.svg)
    foreach(ICON_SIZE IN ITEMS 16 22 24 32 48 64 128 256)
        install(FILES "../gfx/icons/${ICON_SIZE}x${ICON_SIZE}/org.speedcrunch.SpeedCrunch.png"
            DESTINATION "${ICON_DIR}/${ICON_SIZE}x${ICON_SIZE}/apps")
    endforeach()
    install(FILES ../dist/org.speedcrunch.SpeedCrunch.metainfo.xml DESTINATION "${APP_DATA_DIR}")
endif()

if(WIN32)
    include(QtWin32Deploy)
endif()

include(InstallLicenses)

if(WIN32)
    # Only the update check uses TLS. Without it, Qt Network just carries the
    # single-instance local socket, so skip the TLS backend.
    if(NOT ENABLE_UPDATE_CHECKS)
        set(qtwin32_Qt6Network_PLUGINS)
    endif()
    qtwin32_deploy_modules(${BIN_INSTALL_DIR} qtwin32_Qt6Widgets qtwin32_Qt6Network)
    qtwin32_deploy_default_qt_conf(${BIN_INSTALL_DIR})
elseif(APPLE)
    include(MacdeployQt)
    macdeployqt(${APPLICATION_NAME}.app ${APPLICATION_NAME})
endif(WIN32)

set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ${BIN_INSTALL_DIR})
# Install the MSVC runtime ourselves, without the redist DLLs that no bundled binary imports
set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP TRUE)
include(InstallRequiredSystemLibraries)
list(FILTER CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS EXCLUDE REGEX "/(concrt140|msvcp140_atomic_wait|msvcp140_codecvt_ids)\\.dll$")
if(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS)
    install(PROGRAMS ${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS} DESTINATION ${CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION})
endif()
set(CMAKE_INSTALL_UCRT_LIBRARIES TRUE)

include(Msix)

include(SpeedCrunchCPack.cmake)

################################ UNINSTALL #####################################

configure_file( "${CMAKE_CURRENT_SOURCE_DIR}/cmake_uninstall.cmake.in"
                "${CMAKE_CURRENT_BINARY_DIR}/cmake_uninstall.cmake"
                IMMEDIATE @ONLY)

add_custom_target(uninstall "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_BINARY_DIR}/cmake_uninstall.cmake")

cmake_minimum_required(VERSION 3.20)
project(AppBooster VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    # Static CRT linkage for zero external dependencies (Windows Sandbox, etc.)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_compile_options(/W4 /WX /utf-8 /permissive-)
    add_compile_definitions(
        UNICODE
        _UNICODE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        _CRT_SECURE_NO_WARNINGS
    )
endif()

set(APPBOOSTER_SOURCES
    src/main.cpp
    src/App.cpp
    src/TrayIcon.cpp
    src/Log.cpp
    src/Json.cpp
    src/MainWindow.cpp
    src/SettingsManager.cpp
    src/RuleManager.cpp
    src/ProcessMonitor.cpp
    src/PriorityEnforcer.cpp
    src/ListSort.cpp
    src/ThemedMenu.cpp
)

set(APPBOOSTER_HEADERS
    include/appbooster/Constants.h
    include/appbooster/Log.h
    include/appbooster/Json.h
    include/appbooster/App.h
    include/appbooster/TrayIcon.h
    include/appbooster/MainWindow.h
    include/appbooster/SettingsManager.h
    include/appbooster/RuleManager.h
    include/appbooster/ProcessMonitor.h
    include/appbooster/PriorityEnforcer.h
    include/appbooster/ProcessEntry.h
    include/appbooster/ListSort.h
    include/appbooster/ThemedMenu.h
)

add_executable(AppBooster WIN32
    ${APPBOOSTER_SOURCES}
    ${APPBOOSTER_HEADERS}
    resources/appbooster.rc
)

target_include_directories(AppBooster PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/third_party
)

target_link_libraries(AppBooster PRIVATE
    dwmapi
    shcore
    comctl32
    shell32
    shlwapi
    uxtheme
    wbemuuid
    ole32
    oleaut32
    comdlg32
)

set_target_properties(AppBooster PROPERTIES
    WIN32_EXECUTABLE TRUE
    VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    LINK_FLAGS "/MANIFEST:EMBED /MANIFESTUAC:NO /MANIFESTINPUT:\"${CMAKE_SOURCE_DIR}/resources/appbooster.manifest\""
)

# ---- Unit tests (pure-logic units only; no UI code) ----
enable_testing()

add_executable(AppBoosterTests
    tests/test_listsort.cpp
    tests/test_rules.cpp
    src/ListSort.cpp
    src/RuleManager.cpp
)

target_include_directories(AppBoosterTests PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/tests
)

add_test(NAME unit COMMAND AppBoosterTests)

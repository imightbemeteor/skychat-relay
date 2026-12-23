cmake_minimum_required(VERSION 3.25)

project(SkyChat VERSION 0.5.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Flags shared by every target we own. Third-party headers come in as SYSTEM
# includes (vcpkg imported targets, extern/), so /W4 applies to our code only.
add_library(skychat_options INTERFACE)
target_compile_options(skychat_options INTERFACE
    /W4 /permissive- /Zc:preprocessor /Zc:__cplusplus /utf-8 /EHsc /external:W0)
target_compile_definitions(skychat_options INTERFACE
    WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)

# MSVC's static analysis, for scripts/check.ps1 (the "analyze" preset). Our code only.
option(SKYCHAT_ANALYZE "Build with /analyze, its warnings as errors" OFF)
if(SKYCHAT_ANALYZE)
    target_compile_options(skychat_options INTERFACE /analyze /analyze:external- /WX)
endif()

# ---------------------------------------------------------------------------
# skychat_core: game-free logic (no CommonLibSSE, no ImGui), unit-tested.
# ---------------------------------------------------------------------------
find_package(nlohmann_json CONFIG REQUIRED)
find_package(md4c CONFIG REQUIRED)
add_library(skychat_core STATIC
    src/ChatMode.cpp
    src/ChatModel.cpp
    src/Clock.cpp
    src/Command.cpp
    src/EnterKey.cpp
    src/Hotkey.cpp
    src/HotkeyHold.cpp
    src/Ini.cpp
    src/Json.cpp
    src/KeyGuard.cpp
    src/Layout.cpp
    src/Latin1.cpp
    src/LinkGate.cpp
    src/LinkProtocol.cpp
    src/LockUndo.cpp
    src/Markdown.cpp
    src/Placement.cpp
    src/SoftWrap.cpp
    src/Title.cpp
    src/Version.cpp
    src/Welcome.cpp
    src/Working.cpp)
target_include_directories(skychat_core PUBLIC src)
target_compile_definitions(skychat_core PRIVATE
    SKYCHAT_VERSION="${PROJECT_VERSION}")
target_link_libraries(skychat_core PUBLIC skychat_options)
target_link_libraries(skychat_core PRIVATE nlohmann_json::nlohmann_json md4c::md4c)

# ---------------------------------------------------------------------------
# SkyChat.dll: the SKSE plugin.
# ---------------------------------------------------------------------------
# CommonLibSSE's exported target links Microsoft::DirectXTK but its config does not
# find it, so find it first.
find_package(directxtk CONFIG REQUIRED)
find_package(CommonLibSSE CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)

add_commonlibsse_plugin(SkyChat
    NAME SkyChat
    VERSION ${PROJECT_VERSION}
    SOURCES
        src/main.cpp
        src/HotkeyInput.cpp
        src/KeyGuardHook.cpp
        src/Link.cpp
        src/Look.cpp
        src/MarkdownView.cpp
        src/Window.cpp)
target_include_directories(SkyChat SYSTEM PRIVATE extern)
target_precompile_headers(SkyChat PRIVATE src/PCH.h)
target_link_libraries(SkyChat PRIVATE skychat_options skychat_core spdlog::spdlog)

# ---------------------------------------------------------------------------
# Tests (Catch2, run through ctest).
# ---------------------------------------------------------------------------
enable_testing()
find_package(Catch2 3 CONFIG REQUIRED)
include(Catch)

add_executable(skychat_tests
    test/ChatMode.test.cpp
    test/ChatModel.test.cpp
    test/Clock.test.cpp
    test/Command.test.cpp
    test/EnterKey.test.cpp
    test/Hotkey.test.cpp
    test/HotkeyHold.test.cpp
    test/Ini.test.cpp
    test/KeyGuard.test.cpp
    test/Layout.test.cpp
    test/Latin1.test.cpp
    test/LinkGate.test.cpp
    test/LinkProtocol.test.cpp
    test/LockUndo.test.cpp
    test/Markdown.test.cpp
    test/Placement.test.cpp
    test/SoftWrap.test.cpp
    test/Title.test.cpp
    test/Version.test.cpp
    test/Welcome.test.cpp
    test/Working.test.cpp)
target_link_libraries(skychat_tests PRIVATE skychat_core nlohmann_json::nlohmann_json Catch2::Catch2WithMain)
catch_discover_tests(skychat_tests)

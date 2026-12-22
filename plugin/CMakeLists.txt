cmake_minimum_required(VERSION 3.25)

project(ClaudeChat VERSION 0.3.3 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Flags shared by every target we own. Third-party headers come in as SYSTEM
# includes (vcpkg imported targets, extern/), so /W4 applies to our code only.
add_library(claudechat_options INTERFACE)
target_compile_options(claudechat_options INTERFACE
    /W4 /permissive- /Zc:preprocessor /Zc:__cplusplus /utf-8 /EHsc /external:W0)
target_compile_definitions(claudechat_options INTERFACE
    WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)

# MSVC's static analysis, for scripts/check.ps1 (the "analyze" preset). Our code only.
option(CLAUDECHAT_ANALYZE "Build with /analyze, its warnings as errors" OFF)
if(CLAUDECHAT_ANALYZE)
    target_compile_options(claudechat_options INTERFACE /analyze /analyze:external- /WX)
endif()

# ---------------------------------------------------------------------------
# claudechat_core: game-free logic (no CommonLibSSE, no ImGui), unit-tested.
# ---------------------------------------------------------------------------
find_package(nlohmann_json CONFIG REQUIRED)
find_package(md4c CONFIG REQUIRED)
add_library(claudechat_core STATIC
    src/ChatMode.cpp
    src/ChatModel.cpp
    src/Clock.cpp
    src/EnterKey.cpp
    src/Hotkey.cpp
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
    src/Version.cpp
    src/Working.cpp)
target_include_directories(claudechat_core PUBLIC src)
target_compile_definitions(claudechat_core PRIVATE
    CLAUDECHAT_VERSION="${PROJECT_VERSION}")
target_link_libraries(claudechat_core PUBLIC claudechat_options)
target_link_libraries(claudechat_core PRIVATE nlohmann_json::nlohmann_json md4c::md4c)

# ---------------------------------------------------------------------------
# ClaudeChat.dll: the SKSE plugin.
# ---------------------------------------------------------------------------
# CommonLibSSE's exported target links Microsoft::DirectXTK but its config does not
# find it, so find it first.
find_package(directxtk CONFIG REQUIRED)
find_package(CommonLibSSE CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)

add_commonlibsse_plugin(ClaudeChat
    NAME ClaudeChat
    VERSION ${PROJECT_VERSION}
    SOURCES
        src/main.cpp
        src/HotkeyInput.cpp
        src/KeyGuardHook.cpp
        src/Link.cpp
        src/Look.cpp
        src/MarkdownView.cpp
        src/Window.cpp)
target_include_directories(ClaudeChat SYSTEM PRIVATE extern)
target_precompile_headers(ClaudeChat PRIVATE src/PCH.h)
target_link_libraries(ClaudeChat PRIVATE claudechat_options claudechat_core spdlog::spdlog)

# ---------------------------------------------------------------------------
# Tests (Catch2, run through ctest).
# ---------------------------------------------------------------------------
enable_testing()
find_package(Catch2 3 CONFIG REQUIRED)
include(Catch)

add_executable(claudechat_tests
    test/ChatMode.test.cpp
    test/ChatModel.test.cpp
    test/Clock.test.cpp
    test/EnterKey.test.cpp
    test/Hotkey.test.cpp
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
    test/Version.test.cpp
    test/Working.test.cpp)
target_link_libraries(claudechat_tests PRIVATE claudechat_core nlohmann_json::nlohmann_json Catch2::Catch2WithMain)
catch_discover_tests(claudechat_tests)

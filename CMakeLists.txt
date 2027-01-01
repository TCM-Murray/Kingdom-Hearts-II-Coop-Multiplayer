cmake_minimum_required(VERSION 3.20)
project(kh2coop C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Static CRT so the DLL needs no VC++ redistributable on the friend's PC.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# MinHook (BSD-2-Clause, github.com/TsudaKageyu/minhook): inline function hooks.
include(FetchContent)
FetchContent_Declare(minhook
    GIT_REPOSITORY https://github.com/TsudaKageyu/minhook.git
    GIT_TAG v1.3.4)
FetchContent_GetProperties(minhook)
if(NOT minhook_POPULATED)
    FetchContent_Populate(minhook)
endif()
add_library(minhook_lib STATIC
    ${minhook_SOURCE_DIR}/src/buffer.c
    ${minhook_SOURCE_DIR}/src/hook.c
    ${minhook_SOURCE_DIR}/src/trampoline.c
    ${minhook_SOURCE_DIR}/src/hde/hde64.c)
target_include_directories(minhook_lib PUBLIC ${minhook_SOURCE_DIR}/include)

add_library(kh2coop SHARED src/dll/kh2coop.cpp src/dll/avatar_link.cpp src/dll/puppet.cpp src/dll/crash_log.cpp src/dll/safe_read.cpp src/dll/save_guard.cpp src/dll/watch.cpp src/dll/aggro.cpp src/dll/follow.cpp src/dll/world_sync.cpp src/dll/pause_sync.cpp src/dll/spawn_sync.cpp src/dll/downed.cpp src/dll/fx_pool.cpp src/dll/event_block.cpp src/dll/companion_heal.cpp src/dll/game_over.cpp src/dll/load_barrier.cpp src/dll/party_hud.cpp src/dll/cutscene_twin.cpp src/dll/roxas_voice.cpp src/dll/spawn_step.cpp src/dll/crown.cpp src/dll/crowd_sync.cpp src/dll/solo_copy.cpp src/dll/skip_sync.cpp src/dll/link_watch.cpp src/dll/link_menu.cpp src/dll/scene_sync.cpp src/dll/title_menu.cpp src/dll/new_game_menu.cpp src/dll/coop_save.cpp src/dll/steam_link.cpp src/dll/world_census.cpp src/dll/world_mirror.cpp src/dll/motion_mirror.cpp src/dll/reaction_sync.cpp src/dll/grab_sync.cpp src/dll/shared_move.cpp src/dll/limit_sync.cpp src/dll/companion_sync.cpp src/dll/mission_sync.cpp src/dll/diag_hud.cpp src/dll/stand_in.cpp src/dll/summon_sync.cpp src/dll/form_look.cpp src/dll/copy_blade.cpp src/dll/peer_sora.cpp src/dll/gear_share.cpp src/dll/companion_kit.cpp src/dll/copy_sheet.cpp src/dll/mickey_sync.cpp src/dll/target_row.cpp src/dll/menu_sora.cpp src/dll/story_sync.cpp src/dll/auto_limit.cpp src/dll/gummi_menu.cpp src/dll/gummi_flight.cpp src/dll/liveness.cpp src/dll/game_files.cpp)
# The DLL's name, version and link in its Properties (TODO 7.14), the version from kModVersion.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS src/dll/common.hpp)
file(STRINGS src/dll/common.hpp KH2COOP_VERSION REGEX "kModVersion\\[\\] = \"[0-9.]+\"")
string(REGEX REPLACE ".*\"([0-9.]+)\".*" "\\1" KH2COOP_VERSION "${KH2COOP_VERSION}")
string(REPLACE "." "," KH2COOP_VERSION_COMMAS "${KH2COOP_VERSION}")
configure_file(src/dll/version.rc.in ${CMAKE_BINARY_DIR}/version.rc @ONLY)
target_sources(kh2coop PRIVATE ${CMAKE_BINARY_DIR}/version.rc)
target_link_libraries(kh2coop PRIVATE xinput ws2_32 gdi32 bcrypt minhook_lib)
target_compile_definitions(kh2coop PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
target_compile_options(kh2coop PRIVATE /W4 /permissive-)
# Symbols, so a crash line's kh2coop.dll+0x... can be read as a function and a line (tools/crash_symbol.py). The PDB stays
# on this PC (deploy.py keeps one per build); /DEBUG alone would turn /OPT:REF and /OPT:ICF off and change the code.
target_compile_options(kh2coop PRIVATE /Zi)
target_link_options(kh2coop PRIVATE /DEBUG /OPT:REF /OPT:ICF /PDBALTPATH:kh2coop.pdb)
# The reliable event channel's self-test (src/dll/reliable.hpp), no game needed: exit 0 = PASS.
add_executable(reliable_test tests/reliable_test.cpp)
target_compile_options(reliable_test PRIVATE /W4 /permissive-)
# The liveness registry's bookkeeping (src/dll/liveness.hpp, TODO 8.15), no game needed: exit 0 = PASS.
add_executable(liveness_test tests/liveness_test.cpp)
target_compile_options(liveness_test PRIVATE /W4 /permissive-)
# The UDP link's join code and session key (src/dll/link_key.hpp), no game needed: exit 0 = PASS.
add_executable(link_key_test tests/link_key_test.cpp)
target_compile_options(link_key_test PRIVATE /W4 /permissive-)
target_compile_definitions(link_key_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(link_key_test PRIVATE bcrypt)

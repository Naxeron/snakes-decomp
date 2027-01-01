cmake_minimum_required(VERSION 3.19)
project(snakes_decomp C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

find_package(SDL3 QUIET CONFIG)
if(NOT SDL3_FOUND)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(SDL3 REQUIRED IMPORTED_TARGET sdl3)
    set(SNAKES_SDL3_TARGET PkgConfig::SDL3)
else()
    set(SNAKES_SDL3_TARGET SDL3::SDL3)
endif()

find_package(ZLIB REQUIRED)

add_executable(snakes_decomp
    src/main.c
    src/runtime/mem.c
    src/runtime/hle.c
    src/runtime/hle_euser.c
    src/runtime/hle_fs.c
    src/runtime/hle_gfx.c
    src/runtime/hle_audio_net.c
    src/decomp/math3d.c
    src/decomp/camera3d.c
    src/decomp/mesh3d.c
    src/decomp/scene3d.c
    src/decomp/audio_groove.c
    src/decomp/utils_pak_crypto.c
    src/decomp/entities.c
    src/decomp/arena.c
    src/decomp/arena_loader.c
    src/decomp/bix_hud.c
    src/decomp/snake_core.c
    src/decomp/snake_draw.c
    src/decomp/engine_audio.c
    src/decomp/engine_mp.c
    src/decomp/engine_init.c
    src/decomp/engine_game.c
    src/decomp/engine_draw.c
    src/decomp/engine_tick.c
    src/decomp/engine_save.c
    src/decomp/sprite_loc.c
    src/decomp/app_shell.c
    src/decomp/view_core.c
    src/decomp/view_menu_actions.c
    src/decomp/view_menu_items.c
    src/decomp/ui_menu_mgr.c
    src/decomp/ui_widgets.c
    src/decomp/ui_create_menus.c
    src/decomp/score_record.c
    src/decomp/runtime_thunks.c
    src/decomp/particles.c
    src/decomp/rasterizer_sw.c
    src/decomp/platform_stubs.c
    src/decomp/decomp_dispatch.c
)

target_include_directories(snakes_decomp PRIVATE src)

target_link_libraries(snakes_decomp PRIVATE
    ${SNAKES_SDL3_TARGET}
    ZLIB::ZLIB
)

if(NOT WIN32)
    target_link_libraries(snakes_decomp PRIVATE m)
endif()

if(MSVC)
    target_compile_definitions(snakes_decomp PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_options(snakes_decomp PRIVATE /O2 /wd4101 /wd4102 /wd4244 /wd4267 /wd4018)
else()
    target_compile_options(snakes_decomp PRIVATE
        -O2
        -Wno-unused-label
        -Wno-unused-variable
    )
endif()

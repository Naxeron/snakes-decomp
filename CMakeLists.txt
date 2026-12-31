cmake_minimum_required(VERSION 3.19)
project(snakes_recomp C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(SNAKES_SOURCES
    src/main.c
    src/runtime/mem.c
    src/runtime/rodata_synth.c
    src/runtime/s60_assets.c
    src/runtime/hle.c
    src/runtime/hle_euser.c
    src/runtime/hle_fs.c
    src/runtime/hle_gfx.c
    src/runtime/hle_audio_net.c
    src/runtime/hooks.c
    src/runtime/interp.c
    src/renderer/gl_renderer.c
    src/audio/audio_hq.c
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

if(ANDROID)
    include(FetchContent)

    find_package(SDL3 REQUIRED CONFIG)

    # Build minimal static FreeType for crisp HD TTF rendering on Android
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    set(FT_DISABLE_ZLIB ON CACHE BOOL "" FORCE)
    set(FT_DISABLE_BZIP2 ON CACHE BOOL "" FORCE)
    set(FT_DISABLE_PNG ON CACHE BOOL "" FORCE)
    set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)
    set(FT_DISABLE_BROTLI ON CACHE BOOL "" FORCE)
    set(SKIP_INSTALL_ALL ON CACHE BOOL "" FORCE)

    FetchContent_Declare(
        freetype
        URL https://github.com/freetype/freetype/archive/refs/tags/VER-2-13-3.tar.gz
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_MakeAvailable(freetype)

    add_library(main SHARED
        ${SNAKES_SOURCES}
        src/platform/android_bridge.c
    )

    target_compile_definitions(main PRIVATE SNAKES_USE_GLES3=1)

    target_include_directories(main PRIVATE
        src
    )

    target_link_libraries(main PRIVATE
        SDL3::SDL3
        freetype
        GLESv3
        EGL
        z
        m
        log
        android
    )

    target_compile_options(main PRIVATE
        -O2
        -Wno-unused-label
        -Wno-unused-variable
    )

    # 16 KB page-size alignment for Android 15+ devices
    target_link_options(main PRIVATE
        -Wl,-z,max-page-size=16384
    )
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(SDL3 REQUIRED sdl3)
    pkg_check_modules(FREETYPE REQUIRED freetype2)
    find_package(OpenGL REQUIRED)
    find_package(ZLIB REQUIRED)

    add_executable(snakes_recomp ${SNAKES_SOURCES})

    target_include_directories(snakes_recomp PRIVATE
        src
        ${SDL3_INCLUDE_DIRS}
        ${FREETYPE_INCLUDE_DIRS}
    )

    target_link_directories(snakes_recomp PRIVATE
        ${SDL3_LIBRARY_DIRS}
        ${FREETYPE_LIBRARY_DIRS}
    )

    target_link_libraries(snakes_recomp PRIVATE
        ${SDL3_LIBRARIES}
        ${FREETYPE_LIBRARIES}
        OpenGL::GL
        ZLIB::ZLIB
        m
    )

    target_compile_options(snakes_recomp PRIVATE
        -O2
        -Wno-unused-label
        -Wno-unused-variable
    )
endif()

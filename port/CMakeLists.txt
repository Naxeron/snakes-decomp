cmake_minimum_required(VERSION 3.19)
project(snakeshd C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(SNAKES_LOCALE_FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/lang/en.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/lang/fr.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/lang/de.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/lang/es.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/lang/it.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/lang/ru.json"
)
set(SNAKES_LOCALE_HEADER "${CMAKE_CURRENT_BINARY_DIR}/generated/lang_embed.h")

add_custom_command(
    OUTPUT "${SNAKES_LOCALE_HEADER}"
    COMMAND "${CMAKE_COMMAND}"
        "-DINPUT_DIR=${CMAKE_CURRENT_SOURCE_DIR}/lang"
        "-DOUTPUT_FILE=${SNAKES_LOCALE_HEADER}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_locales.cmake"
    DEPENDS ${SNAKES_LOCALE_FILES} "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_locales.cmake"
    COMMENT "Embedding locale JSON files into lang_embed.h"
    VERBATIM
)

set(SNAKES_SOURCES
    "${SNAKES_LOCALE_HEADER}"
    src/main.c
    src/runtime/i18n.c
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
    src/renderer/gl_shaders.c
    src/renderer/gl_sprites.c
    src/renderer/gl_text.c
    src/renderer/gl_gpu3d.c
    src/renderer/gl_renderer.c
    src/renderer/xbrz_lite.c
    src/audio/audio_hq.c
    src/game/math3d.c
    src/game/camera3d.c
    src/game/mesh3d.c
    src/game/scene3d.c
    src/game/audio_groove.c
    src/game/utils_pak_crypto.c
    src/game/entities.c
    src/game/arena.c
    src/game/arena_loader.c
    src/game/bix_hud.c
    src/game/snake_core.c
    src/game/snake_draw.c
    src/game/engine_audio.c
    src/game/engine_mp.c
    src/game/engine_init.c
    src/game/engine_game.c
    src/game/engine_draw.c
    src/game/engine_tick.c
    src/game/engine_save.c
    src/game/sprite_loc.c
    src/game/app_shell.c
    src/game/view_core.c
    src/game/view_menu_actions.c
    src/game/view_menu_items.c
    src/game/ui_menu_mgr.c
    src/game/ui_widgets.c
    src/game/ui_create_menus.c
    src/game/score_record.c
    src/game/runtime_thunks.c
    src/game/particles.c
    src/game/platform_stubs.c
    src/game/decomp_dispatch.c
    src/ui/menu_port_options.c
    src/platform/touch_controls.c
    src/net/lan_comms.c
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
        "${CMAKE_CURRENT_BINARY_DIR}/generated"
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
elseif(EMSCRIPTEN)
    add_executable(snakeshd
        ${SNAKES_SOURCES}
        src/platform/web_bridge.c
    )

    set_target_properties(snakeshd PROPERTIES
        OUTPUT_NAME "snakeshd"
        SUFFIX ".mjs"
    )

    target_compile_definitions(snakeshd PRIVATE
        SNAKES_USE_GLES3=1
    )

    target_include_directories(snakeshd PRIVATE
        src
        "${CMAKE_CURRENT_BINARY_DIR}/generated"
    )

    set(SNAKES_WEB_PORTS
        --use-port=sdl3
        --use-port=freetype
        --use-port=zlib
    )

    target_compile_options(snakeshd PRIVATE
        -O3
        -msimd128
        -Wno-unused-label
        -Wno-unused-variable
        ${SNAKES_WEB_PORTS}
    )

    target_link_options(snakeshd PRIVATE
        -O3
        -msimd128
        ${SNAKES_WEB_PORTS}
        -lidbfs.js
        -sEXPORT_ES6
        -sENVIRONMENT=web
        -sMIN_WEBGL_VERSION=2
        -sMAX_WEBGL_VERSION=2
        -sALLOW_MEMORY_GROWTH
        -sINITIAL_MEMORY=96MB
        -sSTACK_SIZE=2MB
        -sFORCE_FILESYSTEM
        -sINVOKE_RUN=0
        -sEXIT_RUNTIME=0
        -sSUPPORT_LONGJMP=emscripten
        -sEXPORTED_FUNCTIONS=_main,_malloc,_free
        -sEXPORTED_RUNTIME_METHODS=FS,IDBFS,callMain,ccall,cwrap,UTF8ToString,stringToUTF8,lengthBytesUTF8,HEAPU8
    )

    set(SNAKES_WEB_DIST "${CMAKE_CURRENT_BINARY_DIR}/dist")
    add_custom_target(snakeshd_web_dist ALL
        DEPENDS snakeshd
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${SNAKES_WEB_DIST}"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "$<TARGET_FILE:snakeshd>"
            "${CMAKE_CURRENT_BINARY_DIR}/snakeshd.wasm"
            "${CMAKE_CURRENT_SOURCE_DIR}/web/index.html"
            "${CMAKE_CURRENT_SOURCE_DIR}/web/styles.css"
            "${CMAKE_CURRENT_SOURCE_DIR}/web/app.js"
            "${CMAKE_CURRENT_SOURCE_DIR}/web/extractor.js"
            "${SNAKES_WEB_DIST}/"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/web/fonts"
            "${SNAKES_WEB_DIST}/fonts"
        COMMENT "Staging clean-room Snakes HD Web bundle in ${SNAKES_WEB_DIST}"
    )
else()
    # Prefer CMake config packages (Windows/macOS/modern distros), falling back to pkg-config (Linux)
    find_package(SDL3 QUIET CONFIG)
    if(NOT SDL3_FOUND)
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(SDL3 REQUIRED IMPORTED_TARGET sdl3)
        set(SNAKES_SDL3_TARGET PkgConfig::SDL3)
    else()
        set(SNAKES_SDL3_TARGET SDL3::SDL3)
    endif()

    find_package(Freetype QUIET)
    if(Freetype_FOUND)
        set(SNAKES_FREETYPE_TARGET Freetype::Freetype)
    else()
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(FREETYPE REQUIRED IMPORTED_TARGET freetype2)
        set(SNAKES_FREETYPE_TARGET PkgConfig::FREETYPE)
    endif()

    find_package(OpenGL REQUIRED)
    find_package(ZLIB REQUIRED)

    add_executable(snakeshd
        ${SNAKES_SOURCES}
        src/platform/qr_encode.c
        src/platform/pc_send_game.c
    )

    target_include_directories(snakeshd PRIVATE
        src
        "${CMAKE_CURRENT_BINARY_DIR}/generated"
    )

    target_link_libraries(snakeshd PRIVATE
        ${SNAKES_SDL3_TARGET}
        ${SNAKES_FREETYPE_TARGET}
        OpenGL::GL
        ZLIB::ZLIB
    )

    if(WIN32)
        target_link_libraries(snakeshd PRIVATE ws2_32 shell32)
    else()
        target_link_libraries(snakeshd PRIVATE m)
    endif()

    if(MSVC)
        target_compile_definitions(snakeshd PRIVATE _CRT_SECURE_NO_WARNINGS)
        target_compile_options(snakeshd PRIVATE /O2 /wd4101 /wd4102 /wd4244 /wd4267 /wd4018)
    else()
        target_compile_options(snakeshd PRIVATE
            -O2
            -Wno-unused-label
            -Wno-unused-variable
        )
    endif()

    if(APPLE)
        target_compile_definitions(snakeshd PRIVATE GL_SILENCE_DEPRECATION)
    endif()
endif()

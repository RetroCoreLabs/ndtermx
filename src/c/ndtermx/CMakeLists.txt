# ndtermx: only where SDL 2 is found; nothing is downloaded. The key table of SDL is that of the
# examples, src/c/examples/common/sdl_keys.h.
find_package(SDL2 QUIET CONFIG)
if(SDL2_FOUND)
    add_executable(ndtermx main.c screen_view.c key_font.c screen_font.c)
    target_include_directories(ndtermx PRIVATE ${PROJECT_SOURCE_DIR}/examples/common)
    # On Windows SDL renames main and gives the real one in SDL2main (SDL_main.h). It comes
    # before SDL2 itself: MinGW needs the order -lmingw32 -lSDL2main -lSDL2 (sdl2-config.cmake).
    if(TARGET SDL2::SDL2main)
        target_link_libraries(ndtermx PRIVATE SDL2::SDL2main)
    endif()
    # SDL built into the program, so a release is one file with no SDL2.dll or libSDL2 beside it
    # (Ronny, 4 December 2026). SDL2::SDL2-static is the libSDL2.a of the SDL package; where the
    # package has none, the shared SDL is used. On Windows the MinGW runtime goes in as well.
    option(NDTERMX_STATIC_SDL "Build SDL 2 into ndtermx" ON)
    if(NDTERMX_STATIC_SDL AND TARGET SDL2::SDL2-static)
        target_link_libraries(ndtermx PRIVATE SDL2::SDL2-static)
        if(MINGW)
            target_link_options(ndtermx PRIVATE -static)
        endif()
        message(STATUS "ndtermx: SDL 2 built in")
    else()
        target_link_libraries(ndtermx PRIVATE SDL2::SDL2)
        message(STATUS "ndtermx: SDL 2 as a shared library")
    endif()
    # SDL_ttf for the text on the drawn keyboard and the TrueType screen: the git submodule
    # src/c/external/SDL_ttf (release-2.24.0) with its own FreeType, built here as a static library, so
    # it is the same on every system and ndtermx stays one file. HarfBuzz is left out: the labels
    # need no shaping. "git submodule update --init --recursive" fetches it.
    set(NDTERMX_TTF_DIR ${PROJECT_SOURCE_DIR}/external/SDL_ttf)
    if(NOT EXISTS ${NDTERMX_TTF_DIR}/external/freetype/CMakeLists.txt)
        message(FATAL_ERROR "ndtermx needs SDL_ttf and FreeType: run "
                            "\"git submodule update --init --recursive\" in the repository root")
    endif()
    # SDL_ttf built static asks for SDL2::SDL2-static; where the SDL package has only the
    # shared SDL, that name is made to stand for it.
    if(NOT TARGET SDL2::SDL2-static)
        add_library(SDL2::SDL2-static INTERFACE IMPORTED)
        set_target_properties(SDL2::SDL2-static PROPERTIES INTERFACE_LINK_LIBRARIES SDL2::SDL2)
    endif()
    set(BUILD_SHARED_LIBS OFF)
    set(SDL2TTF_VENDORED ON CACHE BOOL "" FORCE)
    set(SDL2TTF_HARFBUZZ OFF CACHE BOOL "" FORCE)
    set(SDL2TTF_SAMPLES OFF CACHE BOOL "" FORCE)
    set(SDL2TTF_INSTALL OFF CACHE BOOL "" FORCE)
    # The FreeType inside SDL_ttf asks for cmake_minimum_required(VERSION 3.0), which CMake 4.0
    # and later refuse ("Compatibility with CMake < 3.5 has been removed"; the GitHub runners
    # failed on it, run 48959383173). CMake's own page for CMAKE_POLICY_VERSION_MINIMUM says a
    # project may set it before add_subdirectory() of outside code, so the submodule is not
    # changed. Older CMake ignores it.
    set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
    add_subdirectory(${NDTERMX_TTF_DIR} ${CMAKE_BINARY_DIR}/external/SDL_ttf EXCLUDE_FROM_ALL)
    target_link_libraries(ndtermx PRIVATE SDL2_ttf::SDL2_ttf-static)
    # The fonts, built into the program as byte tables so nothing is looked for on disk at run
    # time: DejaVu Sans for the key labels and DejaVu Sans Mono for the TrueType screen
    # (fonts/, with their licence). Written at configure time, again when a file changes.
    set(NDTERMX_FONT_C ${CMAKE_CURRENT_BINARY_DIR}/ndtermx_font.c)
    file(WRITE ${NDTERMX_FONT_C}
         "/* ndtermx_font.c - the fonts as bytes; written by src/c/ndtermx/CMakeLists.txt. */\n"
         "#include \"ndtermx_font.h\"\n")
    foreach(font_pair "DejaVuSans.ttf:g_ndtermx_font" "DejaVuSansMono.ttf:g_ndtermx_mono")
        string(REPLACE ":" ";" font_pair "${font_pair}")
        list(GET font_pair 0 font_file)
        list(GET font_pair 1 font_name)
        set(font_path ${CMAKE_CURRENT_SOURCE_DIR}/fonts/${font_file})
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${font_path})
        file(READ ${font_path} font_hex HEX)
        string(LENGTH "${font_hex}" font_hex_length)
        math(EXPR font_bytes "${font_hex_length} / 2")
        string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," font_hex "${font_hex}")
        string(REGEX REPLACE "(0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,)"
                             "\\1\n" font_hex "${font_hex}")
        file(APPEND ${NDTERMX_FONT_C}
             "const uint8_t ${font_name}[] = {\n${font_hex}};\n"
             "const size_t ${font_name}_size = ${font_bytes}u;\n")
    endforeach()
    target_sources(ndtermx PRIVATE ${NDTERMX_FONT_C})
    target_include_directories(ndtermx PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(ndtermx PRIVATE app_common rt_warnings)
    set_target_properties(ndtermx PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${RT_PROGRAMS_DIR})
    install(TARGETS ndtermx RUNTIME DESTINATION bin COMPONENT programs)
else()
    message(STATUS "ndtermx is not built: SDL 2 is not found")
endif()

# Tests only when src/c is the project itself, as in src/c/CMakeLists.txt.
# The labels of the drawn keyboard in the real font: only where ndtermx is built.
if(TARGET ndtermx AND CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    add_executable(test_key_font ${PROJECT_SOURCE_DIR}/tests/apps/test_key_font.c
                                 key_font.c screen_font.c
                                 ${NDTERMX_FONT_C})
    target_include_directories(test_key_font PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(test_key_font PRIVATE SDL2_ttf::SDL2_ttf-static retroterm
                          test_support rt_warnings)
    if(NDTERMX_STATIC_SDL AND TARGET SDL2::SDL2-static)
        target_link_libraries(test_key_font PRIVATE SDL2::SDL2-static)
    else()
        target_link_libraries(test_key_font PRIVATE SDL2::SDL2)
    endif()
    if(TARGET SDL2::SDL2main)
        target_link_libraries(test_key_font PRIVATE SDL2::SDL2main)
    endif()
    add_test(NAME key_font COMMAND test_key_font)
    # --shot of ndtermx and rt_dump, fed the same bytes, give the same picture (PLAN item 7).
    if(RT_DUMP) # the target is made in src/c/CMakeLists.txt after this folder
        add_test(NAME shot
                 COMMAND ${CMAKE_COMMAND} -DNDTERMX=$<TARGET_FILE:ndtermx>
                         -DRT_DUMP=$<TARGET_FILE:rt_dump>
                         -DINPUT=${PROJECT_SOURCE_DIR}/tests/apps/shot_input.txt
                         -DOUT=${CMAKE_CURRENT_BINARY_DIR}/shot
                         -P ${PROJECT_SOURCE_DIR}/tests/apps/compare_shot.cmake)
    endif()
endif()

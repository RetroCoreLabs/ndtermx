# Runs an example without a window (SDL_VIDEODRIVER=dummy) and compares what it drew with rt_dump.
#   cmake -DNAME=... -DEXAMPLE=... -DRT_DUMP=... -DMODEL=... -DFOLDER=... -P check-example.cmake
string(ASCII 27 ESC)
set(ENV{SDL_VIDEODRIVER} dummy)
set(ENV{SDL_VIDEO_DRIVER} dummy)
set(ENV{SDL_RENDER_DRIVER} software)
set(AT ${FOLDER}/${NAME}_${MODEL})
# No line end: the pseudo terminal makes CR LF of it. 4 is RT_LANG_USASCII, as the example has.
file(WRITE ${AT}.bin "${MODEL} ${ESC}[7minverse${ESC}[0m ${ESC}[4munderline${ESC}[0m${ESC}[3;5Hx")
execute_process(COMMAND ${RT_DUMP} ${MODEL} ${AT}.bin ${AT}_want.ppm ${AT}_want_keys.ppm 4
    RESULT_VARIABLE status)
if(NOT status EQUAL 0)
    message(FATAL_ERROR "rt_dump: ${status}")
endif()
file(REMOVE ${AT}_got.ppm ${AT}_got_keys.ppm)
execute_process(COMMAND ${EXAMPLE} -m ${MODEL} -c "cat '${AT}.bin'"
        --shot ${AT}_got.ppm ${AT}_got_keys.ppm
    RESULT_VARIABLE status TIMEOUT 30)
if(NOT status EQUAL 0)
    message(FATAL_ERROR "example: ${status}")
endif()
set(parts ".ppm")
if(MODEL STREQUAL "tdv2200")
    list(APPEND parts "_keys.ppm")
endif()
foreach(part IN LISTS parts)
    execute_process(COMMAND ${CMAKE_COMMAND} -E compare_files ${AT}_want${part} ${AT}_got${part}
        RESULT_VARIABLE status)
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "picture ${AT}_got${part} differs from rt_dump's")
    endif()
endforeach()
message(STATUS "${NAME} ${MODEL}: pictures equal")

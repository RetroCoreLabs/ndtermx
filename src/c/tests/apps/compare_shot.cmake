# compare_shot.cmake - ndtermx --shot and rt_dump draw the same bytes to the same picture.
#
# Run by CTest as: cmake -DNDTERMX=... -DRT_DUMP=... -DINPUT=... -DOUT=... -P compare_shot.cmake
# XDG_CONFIG_HOME and HOME point into OUT, so no settings file of the person running the test is
# read: both programs then draw with the default look, the ROM font, a TDV 2200.
file(MAKE_DIRECTORY ${OUT})
set(ENV{XDG_CONFIG_HOME} ${OUT})
set(ENV{HOME} ${OUT})
execute_process(COMMAND ${NDTERMX} --feed ${INPUT} --shot ${OUT}/ndtermx.ppm RESULT_VARIABLE a)
execute_process(COMMAND ${RT_DUMP} tdv2200 ${INPUT} ${OUT}/rt_dump.ppm RESULT_VARIABLE b)
if(NOT a EQUAL 0 OR NOT b EQUAL 0)
    message(FATAL_ERROR "ndtermx ended with ${a}, rt_dump with ${b}")
endif()
file(SHA256 ${OUT}/ndtermx.ppm x)
file(SHA256 ${OUT}/rt_dump.ppm y)
if(NOT x STREQUAL y)
    message(FATAL_ERROR "the pictures differ: ${OUT}/ndtermx.ppm and ${OUT}/rt_dump.ppm")
endif()

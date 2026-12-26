# keep_elf.cmake - run after each link (CMakeLists.txt, POST_BUILD). Copies the ELF and the
# .map to <OUT_DIR>/elf/ndtermx_rp2350pc-<build id>.elf / .map, the id from build_id.txt
# (build_id.cmake). tools/rp2350pc_fault.sh finds the ELF of a logged FAULT by the build id in
# the log line. The folder is in the build folder, so it is never committed; delete old files by
# hand when it grows (one ELF is about 2 MB).
#
# Usage: cmake -DOUT_DIR=<build folder> -DELF=<elf file> -P keep_elf.cmake

file(READ "${OUT_DIR}/build_id.txt" RT_BUILD_ID)
file(MAKE_DIRECTORY "${OUT_DIR}/elf")
get_filename_component(RT_ELF_BASE "${ELF}" NAME_WE)
get_filename_component(RT_ELF_DIR "${ELF}" DIRECTORY)
file(COPY_FILE "${ELF}" "${OUT_DIR}/elf/${RT_ELF_BASE}-${RT_BUILD_ID}.elf")
if(EXISTS "${RT_ELF_DIR}/${RT_ELF_BASE}.elf.map")
    file(COPY_FILE "${RT_ELF_DIR}/${RT_ELF_BASE}.elf.map"
        "${OUT_DIR}/elf/${RT_ELF_BASE}-${RT_BUILD_ID}.map")
endif()
message(STATUS "kept elf/${RT_ELF_BASE}-${RT_BUILD_ID}.elf")

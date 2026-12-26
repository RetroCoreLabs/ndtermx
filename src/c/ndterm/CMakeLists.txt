# ndterm: the terminal inside a shell window. It uses no SDL.

# The part of ndterm without an operating system, so that the tests use it too.
add_library(shell_parts STATIC ansi_out.c)
target_include_directories(shell_parts PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(shell_parts PUBLIC retroterm app_common PRIVATE rt_warnings)

if(WIN32)
    add_executable(ndterm main.c tty_win.c)
else()
    add_executable(ndterm main.c tty_posix.c)
endif()
target_link_libraries(ndterm PRIVATE app_common shell_parts rt_warnings)
set_target_properties(ndterm PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${RT_PROGRAMS_DIR})

# "make install" in the repository root: the programs go to PREFIX/bin, nothing else.
install(TARGETS ndterm RUNTIME DESTINATION bin COMPONENT programs)

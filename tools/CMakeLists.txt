add_executable(wavinfo wavinfo.c)
target_link_libraries(wavinfo PRIVATE wsjtx wavutil)
target_compile_options(wavinfo PRIVATE ${WSJTX_STRICT_FLAGS})

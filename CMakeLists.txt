cmake_minimum_required(VERSION 3.14)
project(libwsjtx VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(WSJTX_BUILD_TESTS "Build libwsjtx tests" ON)

if(MSVC)
    set(WSJTX_STRICT_FLAGS /W4 /WX)
else()
    set(WSJTX_STRICT_FLAGS -Wall -Wextra -Werror)
endif()

add_library(kissfft OBJECT
    external/kissfft/kiss_fft.c
    external/kissfft/kiss_fftr.c
)
target_include_directories(kissfft PUBLIC external/kissfft)

add_library(rscode OBJECT
    external/rscode/init_rs.c
    external/rscode/encode_rs.c
    external/rscode/decode_rs.c
)
target_include_directories(rscode PUBLIC external/rscode)
target_compile_definitions(rscode PRIVATE BIGSYM)
if(MSVC)
    # Vendored code builds at default warning level; silence its known warnings.
    target_compile_options(kissfft PRIVATE /wd4267)
    target_compile_options(rscode PRIVATE /wd4005 /wd4018)
endif()

add_library(qra OBJECT
    external/qra/q65.c
    external/qra/qracodes.c
    external/qra/qra15_65_64_irr_e23.c
    external/qra/npfwht.c
    external/qra/pdmath.c
)
target_include_directories(qra PUBLIC external/qra)
if(MSVC)
    target_compile_options(qra PRIVATE /FI${CMAKE_CURRENT_SOURCE_DIR}/external/qra/namespace.h)
    target_compile_options(qra PRIVATE /wd4244 /wd4305)
else()
    target_compile_options(qra PRIVATE -include ${CMAKE_CURRENT_SOURCE_DIR}/external/qra/namespace.h)
endif()

add_library(wsjtx
    src/version.c
    src/fft.c
    src/window.c
    src/resample.c
    src/jt65code.c
    src/jt65sync.c
    src/jt65demod.c
    src/jt65decode.c
    src/jt65slot.c
    src/jt65sub.c
    src/jt77code.c
    src/jt9code.c
    src/jt9sync.c
    src/jt9demod.c
    src/jt9decode.c
    src/jt9slot.c
    src/q65code.c
    src/q65sync.c
    src/q65decode.c
    src/q65slot.c
    src/q65ap.c
    src/ft8code.c
    src/ft8sync.c
    src/ft8decode.c
    src/ft8demod.c
    src/ft8ap.c
    src/ft8sub.c
    src/ft8slot.c
    src/ft4code.c
    src/ft4sync.c
    src/ft4demod.c
    src/ft4ap.c
    src/ft4sub.c
    src/ft4slot.c
    src/fst4code.c
    src/fst4sync.c
    src/fst4demod.c
    src/fst4decode.c
    src/fst4ap.c
    src/fst4slot.c
    src/fst4wdecode.c
    src/wsprcode.c
    src/wsprsync.c
    src/wsprdemod.c
    src/wsprdecode.c
    src/wsprslot.c
    src/jt4code.c
    src/jt4sync.c
    src/jt4demod.c
    src/jt4decode.c
    src/jt4slot.c
    src/echocode.c
    src/echodecode.c
    src/echoslot.c
    src/jttycode.c
    src/jttyfec.c
    src/jttysync.c
    src/jttydemod.c
    src/jttydecode.c
    src/jttyslot.c
    src/js8code.c
    src/js8sync.c
    src/js8ldpc.c
    src/js8demod.c
    src/js8slot.c
    src/js8frame.c
    src/js8match.c
    src/js8text.c
    src/js8msg.c
    src/js8framer.c
    src/js8tx.c
    src/js8white.c
    src/js8jscmap.c
    src/js8jsclist.c
    src/mod.c
    src/msk144code.c
    src/msk144sync.c
    src/msk144demod.c
    src/msk144spd.c
    src/msk144lpd.c
    src/msk144slot.c
)
target_include_directories(wsjtx PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_link_libraries(wsjtx PRIVATE kissfft rscode qra)
if(UNIX)
    target_link_libraries(wsjtx PUBLIC m)
endif()

target_compile_options(wsjtx PRIVATE ${WSJTX_STRICT_FLAGS})
if(MSVC)
    # The JSC word tables exceed the object section limit.
    set_source_files_properties(src/js8jscmap.c
        src/js8jsclist.c PROPERTIES COMPILE_OPTIONS "/bigobj")
endif()
if(BUILD_SHARED_LIBS)
    # The vendored objects join the shared link, so they need
    # position-independent code too.
    set_target_properties(kissfft rscode qra PROPERTIES
        POSITION_INDEPENDENT_CODE ON)
endif()
if(BUILD_SHARED_LIBS AND MSVC)
    # No export annotations in the headers; export everything,
    # matching the Unix default visibility.
    set_target_properties(wsjtx PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
endif()

if(WSJTX_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
    add_subdirectory(tools)
endif()

include(GNUInstallDirs)
install(TARGETS wsjtx
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY include/wsjtx DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

cmake_minimum_required(VERSION 3.10)
#set(CMAKE_VERBOSE_MAKEFILE ON)

# add libcross2d library
set(OPTION_FREETYPE OFF CACHE BOOL "" FORCE)
add_subdirectory(libcross2d)

#############
# RetroDream
#############
project(retrodream)

enable_language(ASM)
set(CMAKE_CXX_STANDARD 17)

set(PROJECT_AUTHOR "Cpasjuste")
set(VERSION_MAJOR "5")
set(VERSION_MINOR "0")
set(VERSION_MICRO "0")

#############
# code
#############
file(GLOB SOURCES src/* src/flash/*)
set(INCLUDES src)
set(CFLAGS
        -DVERSION_MAJOR="${VERSION_MAJOR}"
        -DVERSION_MINOR="${VERSION_MINOR}"
        -DVERSION_MICRO="${VERSION_MICRO}"
        -D__RETRODREAM__)
set(LDFLAGS)

if (PLATFORM_DREAMCAST)
    # virtual gd-rom (src/vgd): the driver and the boot stage are built separately, with their own linker scripts
    set(VGD_DIR ${CMAKE_SOURCE_DIR}/src/vgd)
    set(VGD_OUT ${CMAKE_CURRENT_BINARY_DIR}/vgd)
    file(GLOB VGD_SOURCES CONFIGURE_DEPENDS ${VGD_DIR}/*)
    # without the kos wrappers, which add their own flags: "<toolchain>/bin/sh-elf-gcc" from "<toolchain>/sh-elf/bin/as"
    execute_process(COMMAND ${CMAKE_C_COMPILER} -print-prog-name=as OUTPUT_VARIABLE VGD_AS OUTPUT_STRIP_TRAILING_WHITESPACE)
    get_filename_component(VGD_TOOLCHAIN ${VGD_AS}/../../../bin ABSOLUTE)
    add_custom_command(OUTPUT ${VGD_OUT}/boot.bin ${VGD_OUT}/cd/boot.bin ${VGD_OUT}/chd/boot.bin
            COMMAND ${CMAKE_COMMAND} -E env CROSS=${VGD_TOOLCHAIN}/sh-elf- sh ${VGD_DIR}/build.sh ${VGD_OUT}
            DEPENDS ${VGD_SOURCES}
            COMMENT "Building virtual gd-rom")
    list(APPEND SOURCES ${VGD_DIR}/vgdload.c ${VGD_DIR}/launch.S)
    set_source_files_properties(${VGD_DIR}/launch.S PROPERTIES
            COMPILE_OPTIONS "-Wa,-I${VGD_OUT}"
            OBJECT_DEPENDS "${VGD_OUT}/boot.bin;${VGD_OUT}/cd/boot.bin;${VGD_OUT}/chd/boot.bin")
    # fat/exfat driver of the hard drive and sd card (src/fatfs git submodule)
    set(FATFS_DIR ${CMAKE_SOURCE_DIR}/src/fatfs)
    if (NOT EXISTS ${FATFS_DIR}/fatfs/src/ff.c)
        message(FATAL_ERROR "fatfs submodule missing, run: git submodule update --init --recursive")
    endif ()
    set(FATFS_SOURCES
            ${FATFS_DIR}/fatfs/src/ffunicode.c
            ${FATFS_DIR}/fatfs/src/ff.c
            ${FATFS_DIR}/fatfs/src/dc.c
            ${FATFS_DIR}/fatfs/src/dc_bdev.c
            )
    # FATFS_DEBUG: log every sector read/write (pio/dma, sector, count) to the debug console
    option(FATFS_DEBUG "Dreamcast: enable fatfs debug output" OFF)
    set(FATFS_OPTIONS "-DFATFS_USE_DMA_BUF=1")
    if (FATFS_DEBUG)
        message(STATUS "RetroDream: fatfs debug output enabled")
        list(APPEND FATFS_OPTIONS -DFATFS_DEBUG=1)
        list(APPEND CFLAGS -DRETRODREAM_FATFS_DEBUG)
    endif ()
    set_source_files_properties(${FATFS_SOURCES} PROPERTIES COMPILE_OPTIONS "${FATFS_OPTIONS}")
    # ide dma: don't use kos blocking transfers, they can hang (see src/g1dma.c)
    set_property(SOURCE ${FATFS_DIR}/fatfs/src/dc_bdev.c
            APPEND PROPERTY COMPILE_OPTIONS "-Dg1_ata_blockdev_for_device=g1dma_blockdev_for_device")
    list(APPEND SOURCES ${FATFS_SOURCES})
    list(APPEND INCLUDES ${FATFS_DIR}/include)
    list(APPEND LDFLAGS kallisti)
endif ()

#############
# executable
#############
add_executable(${PROJECT_NAME} ${SOURCES})
target_include_directories(${PROJECT_NAME} PRIVATE ${INCLUDES})
target_compile_options(${PROJECT_NAME} PRIVATE ${CFLAGS})
target_link_libraries(${PROJECT_NAME} cross2d ${LDFLAGS})
# dreamcast release builds are stripped (libcross2d targets.cmake), debug builds keep symbols for gdb
# (dc-tool only uploads loadable sections, debug info doesn't increase upload size)
#############
# targets
#############
include(${CMAKE_SOURCE_DIR}/libcross2d/cmake/targets.cmake)

# dreamcast: also copy the binary to "RD/retrodream.bin" (data_datadir), so it's in the release zip and cdi,
# and to "DS/DS_CORE.BIN", the file started by the dreamshell bioses (see data/common/datadir/DS/readme.txt)
if (PLATFORM_DREAMCAST)
    set(EXAMPLE_GAME "Marvel vs Capcom 2 - New Age of Heroes")
    add_custom_command(TARGET ${PROJECT_NAME}.bin POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/data_datadir/RD ${CMAKE_CURRENT_BINARY_DIR}/data_datadir/DS ${CMAKE_CURRENT_BINARY_DIR}/data_datadir/GAMES
            COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.bin ${CMAKE_CURRENT_BINARY_DIR}/data_datadir/RD/${PROJECT_NAME}.bin
            COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.bin ${CMAKE_CURRENT_BINARY_DIR}/data_datadir/DS/DS_CORE.BIN
            # the example game (and its medias) is only for development: not in the release zip and cdi
            COMMAND ${CMAKE_COMMAND} -E rm -rf
            "${CMAKE_CURRENT_BINARY_DIR}/data_datadir/GAMES/${EXAMPLE_GAME}"
            "${CMAKE_CURRENT_BINARY_DIR}/data_datadir/RD/medias/box-2D/${EXAMPLE_GAME}.png"
            "${CMAKE_CURRENT_BINARY_DIR}/data_datadir/RD/medias/video-normalized/${EXAMPLE_GAME}.roq"
            VERBATIM
    )
endif ()

# dreamcast release zip: the binary is only needed in "RD" and "DS" (not in the root folder)
if (PLATFORM_DREAMCAST)
    add_custom_command(TARGET ${PROJECT_NAME}_${TARGET_PLATFORM}_release POST_BUILD
            COMMAND ${ZIP} -q -d ${CMAKE_BINARY_DIR}/${PROJECT_NAME}-${VERSION_MAJOR}.${VERSION_MINOR}_${TARGET_PLATFORM}.zip
            "${PROJECT_NAME}/${PROJECT_NAME}.bin"
            VERBATIM
    )
endif ()

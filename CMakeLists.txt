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
set(VERSION_MAJOR "4")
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
        -D__RETRODREAM__ -D_NO_VIDEO_H -DMODULE_DEBUG)
set(LDFLAGS)

if (PLATFORM_DREAMCAST)
    set(DS_DIR ${CMAKE_SOURCE_DIR}/src/ds)
    # retrodream ds wrapper (ds core stubs, empty exports tables)
    list(APPEND SOURCES src/ds_wrapper/ds_wrapper.c)
    list(APPEND INCLUDES src/ds_wrapper) # for ciso.c "zlib/zlib.h"
    # ds gdplay
    list(APPEND SOURCES ${DS_DIR}/applications/gdplay/modules/exec.s)
    # ds core (fs, utils, irq, module)
    list(APPEND SOURCES
            ${DS_DIR}/src/fs/fs.c
            ${DS_DIR}/src/utils.c
            ${DS_DIR}/src/utils/memcpy.S
            ${DS_DIR}/src/utils/memmove.S
            ${DS_DIR}/src/utils/memset.S
            ${DS_DIR}/src/irq/exceptions.c
            ${DS_DIR}/src/irq/setjmp.s
            ${DS_DIR}/src/module.c
            # naomi bsram/jvs input map (isoldr)
            ${DS_DIR}/src/naomi/bsram.c
            ${DS_DIR}/src/naomi/input.c
            )
    # ds fatfs (lib/fatfs git submodule)
    set(DS_FATFS_SOURCES
            ${DS_DIR}/lib/fatfs/fatfs/src/ffunicode.c
            ${DS_DIR}/lib/fatfs/fatfs/src/ff.c
            ${DS_DIR}/lib/fatfs/fatfs/src/dc.c
            ${DS_DIR}/lib/fatfs/fatfs/src/dc_bdev.c
            )
    if (NOT EXISTS ${DS_DIR}/lib/fatfs/fatfs/src/ff.c)
        message(FATAL_ERROR "DreamShell fatfs submodule missing, run: git submodule update --init --recursive")
    endif ()
    # DS_FATFS_DEBUG: log every fatfs sector read/write (pio/dma, sector, count) to the debug console
    option(DS_FATFS_DEBUG "Dreamcast: enable dreamshell fatfs debug output" OFF)
    set(DS_FATFS_OPTIONS "-DFATFS_USE_DMA_BUF=1;-I${DS_DIR}/lib/fatfs/fatfs/src")
    if (DS_FATFS_DEBUG)
        message(STATUS "RetroDream: dreamshell fatfs debug output enabled")
        list(APPEND DS_FATFS_OPTIONS -DFATFS_DEBUG=1)
        list(APPEND CFLAGS -DDS_FATFS_DEBUG)
    endif ()
    set_source_files_properties(${DS_FATFS_SOURCES} PROPERTIES COMPILE_OPTIONS "${DS_FATFS_OPTIONS}")
    if (DS_FATFS_DEBUG)
        # ide multi-sector pio writes diagnostic: hook fatfs ide block devices (src/ds_wrapper/g1ata_debug.c)
        list(APPEND SOURCES src/ds_wrapper/g1ata_debug.c)
        # DS_G1DBG_NO_PAUSE: remove the 400ns pause after ata command/data writes (multi-sector writes should fail)
        option(DS_G1DBG_NO_PAUSE "Dreamcast: ide write diagnostic without ata 400ns pause" OFF)
        if (DS_G1DBG_NO_PAUSE)
            set_property(SOURCE src/ds_wrapper/g1ata_debug.c APPEND PROPERTY COMPILE_OPTIONS -DG1DBG_NO_PAUSE)
        endif ()
        set_property(SOURCE ${DS_DIR}/lib/fatfs/fatfs/src/dc_bdev.c APPEND PROPERTY COMPILE_OPTIONS
                "-Dg1_ata_blockdev_for_partition=rd_g1_ata_blockdev_for_partition"
                "-Dg1_ata_blockdev_for_device=rd_g1_ata_blockdev_for_device")
    endif ()
    list(APPEND SOURCES ${DS_FATFS_SOURCES})
    # ds libcfg (isofs)
    list(APPEND SOURCES
            ${DS_DIR}/lib/libcfg/src/cfg+.c
            ${DS_DIR}/lib/libcfg/src/parse.c
            ${DS_DIR}/lib/libcfg/src/props.c
            ${DS_DIR}/lib/libcfg/src/cmdline.c
            ${DS_DIR}/lib/libcfg/src/cfgfile.c
            ${DS_DIR}/lib/libcfg/src/shared.c
            ${DS_DIR}/lib/libcfg/src/platon/str/strplus.c
            ${DS_DIR}/lib/libcfg/src/platon/str/strdyn.c
            ${DS_DIR}/lib/libcfg/src/platon/str/strctype.c
            ${DS_DIR}/lib/libcfg/src/platon/str/dynfgets.c
            )
    list(APPEND CFLAGS
            # isofs (libcfg)
            -DHAVE_LIMITS_H -DHAVE_FLOAT_H -DHAVE_STRING_H -DHAVE_CTYPE_H -DHAVE_MATH_H -DHAVE_STDLIB_H
            )
    # ds embedded modules (debug) - START
    # each module is built in like a loadable one would be: own version (from module Makefile)
    # and own lib_get_name/lib_get_version/lib_open/lib_close symbols (renamed to avoid collisions)
    function(ds_embedded_module name major minor micro)
        set(files ${ARGN})
        set_source_files_properties(${files} PROPERTIES COMPILE_OPTIONS
                "-DVER_MAJOR=${major};-DVER_MINOR=${minor};-DVER_MICRO=${micro};-DVER_BUILD=0;\
-Dlib_get_name=${name}_lib_get_name;-Dlib_get_version=${name}_lib_get_version;\
-Dlib_open=${name}_lib_open;-Dlib_close=${name}_lib_close")
        set(SOURCES ${SOURCES} ${files} PARENT_SCOPE)
    endfunction()
    ds_embedded_module(minilzo 2 0 9
            ${DS_DIR}/modules/minilzo/minilzo.c
            )
    ds_embedded_module(isofs 1 8 0
            ${DS_DIR}/modules/isofs/cdi.c
            ${DS_DIR}/modules/isofs/ciso.c
            ${DS_DIR}/modules/isofs/fs_iso9660.c
            ${DS_DIR}/modules/isofs/gdi.c
            ${DS_DIR}/modules/isofs/map2dev.c
            ${DS_DIR}/modules/isofs/module.c
            )
    ds_embedded_module(isoldr 0 9 0
            ${DS_DIR}/modules/isoldr/module.c
            ${DS_DIR}/modules/isoldr/exec.c
            ${DS_DIR}/modules/isoldr/execasm.s
            ${DS_DIR}/modules/isoldr/vm2.c
            ${DS_DIR}/modules/isoldr/preset.c
            ${DS_DIR}/modules/isoldr/elf.c
            ${DS_DIR}/modules/isoldr/eeprom.c
            ${DS_DIR}/modules/isoldr/mie_pad.c
            ${DS_DIR}/modules/isoldr/input_map.c
            )
    ds_embedded_module(bflash 1 6 1
            ${DS_DIR}/modules/bflash/bflash.c
            ${DS_DIR}/modules/bflash/devices.c
            )
    # cdi.c/ciso.c use memcpy_sh4/memset_sh4 without including utils.h (implicit declaration is an error since gcc 14)
    set_property(SOURCE ${DS_DIR}/modules/isofs/cdi.c ${DS_DIR}/modules/isofs/ciso.c
            APPEND PROPERTY COMPILE_OPTIONS "-include;${DS_DIR}/include/utils.h")
    list(APPEND CFLAGS -D__EMBEDDED_MODULE_DEBUG__)
    # ds embedded modules (debug) - END
    list(APPEND CFLAGS
            -DDS_ARCH_DC
            # ds relies on legacy kos types (uint8, uint32...), provided by ds sdk
            -include ${DS_DIR}/sdk/include/arch/types.h
            )
    list(APPEND INCLUDES
            ${DS_DIR}/include
            ${DS_DIR}/include/minilzo
            ${DS_DIR}/lib/fatfs/include
            )
    list(APPEND LDFLAGS kallisti)
endif ()

#############
# executable
#############
add_executable(${PROJECT_NAME} ${SOURCES})
target_include_directories(${PROJECT_NAME} PRIVATE ${INCLUDES})
target_compile_options(${PROJECT_NAME} PRIVATE ${CFLAGS})
target_link_libraries(${PROJECT_NAME} cross2d ${LDFLAGS})
if (PLATFORM_DREAMCAST)
    # for dcload-serial binary size
    set_target_properties(${PROJECT_NAME} PROPERTIES LINK_FLAGS -s)
endif ()
#############
# targets
#############
include(${CMAKE_SOURCE_DIR}/libcross2d/cmake/targets.cmake)

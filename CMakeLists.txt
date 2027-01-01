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
        -D__RETRODREAM__ -D_NO_VIDEO_H -DMODULE_DEBUG)
set(LDFLAGS)

if (PLATFORM_DREAMCAST)
    set(DS_DIR ${CMAKE_SOURCE_DIR}/src/ds)
    # retrodream ds wrapper (ds core stubs, empty exports tables)
    list(APPEND SOURCES src/ds_wrapper/ds_wrapper.c)
    list(APPEND INCLUDES src/ds_wrapper)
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
    # input.c needs a newer kallistios (naomi only)
    set_property(SOURCE ${DS_DIR}/src/naomi/input.c
            APPEND PROPERTY COMPILE_OPTIONS "-include;${CMAKE_SOURCE_DIR}/src/ds_wrapper/mie_compat.h")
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
    # ide dma: don't use kos blocking transfers, they can hang (see src/g1dma.c)
    set_property(SOURCE ${DS_DIR}/lib/fatfs/fatfs/src/dc_bdev.c
            APPEND PROPERTY COMPILE_OPTIONS "-Dg1_ata_blockdev_for_device=g1dma_blockdev_for_device")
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
# dreamcast release builds are stripped (libcross2d targets.cmake), debug builds keep symbols for gdb
# (dc-tool only uploads loadable sections, debug info doesn't increase upload size)
#############
# targets
#############
include(${CMAKE_SOURCE_DIR}/libcross2d/cmake/targets.cmake)

# dreamcast: also copy the binary to "RD/retrodream.bin" (data_datadir), so it's in the release zip and cdi.
# retrodream is also booted in place of dreamshell ("DS/DS_CORE.BIN"), which is renamed to "DS/DS.BIN" (used by the
# "launch ds" option). data_datadir is recreated by the data target on each build, so DS_CORE.BIN is always dreamshell here
if (PLATFORM_DREAMCAST)
    set(EXAMPLE_GAME "Marvel vs Capcom 2 - New Age of Heroes")
    add_custom_command(TARGET ${PROJECT_NAME}.bin POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/data_datadir/RD ${CMAKE_CURRENT_BINARY_DIR}/data_datadir/GAMES
            COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.bin ${CMAKE_CURRENT_BINARY_DIR}/data_datadir/RD/${PROJECT_NAME}.bin
            COMMAND ${CMAKE_COMMAND} -E rename ${CMAKE_CURRENT_BINARY_DIR}/data_datadir/DS/DS_CORE.BIN ${CMAKE_CURRENT_BINARY_DIR}/data_datadir/DS/DS.BIN
            COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.bin ${CMAKE_CURRENT_BINARY_DIR}/data_datadir/DS/DS_CORE.BIN
            # the example game (and its medias) is only for development: not in the release zip and cdi
            COMMAND ${CMAKE_COMMAND} -E rm -rf
            "${CMAKE_CURRENT_BINARY_DIR}/data_datadir/GAMES/${EXAMPLE_GAME}"
            "${CMAKE_CURRENT_BINARY_DIR}/data_datadir/RD/medias/box-2D/${EXAMPLE_GAME}.png"
            "${CMAKE_CURRENT_BINARY_DIR}/data_datadir/RD/medias/video-normalized/${EXAMPLE_GAME}.roq"
            VERBATIM
    )
endif ()

# dreamcast: build dreamshell iso loaders (firmware/isoldr) and built-in presets romdisks (presets_*.romfs)
# from the dreamshell submodule, and add them to data_datadir (so they are always up to date in the release zip).
# the dreamshell sources are copied to the build directory (nothing is built inside the submodule).
if (PLATFORM_DREAMCAST)
    set(DS_GEN_DIR ${CMAKE_CURRENT_BINARY_DIR}/ds_generated)
    cmake_host_system_information(RESULT DS_GEN_JOBS QUERY NUMBER_OF_LOGICAL_CORES)

    # iso loaders (*.elf) and syscalls.bin
    file(GLOB_RECURSE DS_ISOLDR_SOURCES CONFIGURE_DEPENDS ${DS_DIR}/firmware/isoldr/*)
    set(DS_ISOLDR_OUT ${DS_GEN_DIR}/src/build/firmware/isoldr)
    add_custom_command(OUTPUT ${DS_ISOLDR_OUT}/syscalls.bin ${DS_ISOLDR_OUT}/ide.elf
            COMMAND ${CMAKE_COMMAND} -E remove_directory ${DS_GEN_DIR}/src
            COMMAND ${CMAKE_COMMAND} -E make_directory ${DS_GEN_DIR}/src/firmware
            COMMAND ${CMAKE_COMMAND} -E copy_directory ${DS_DIR}/firmware/isoldr ${DS_GEN_DIR}/src/firmware/isoldr
            # loaders makefiles include "../../../include" (dreamshell include directory)
            COMMAND ${CMAKE_COMMAND} -E create_symlink ${DS_DIR}/include ${DS_GEN_DIR}/src/include
            # workaround: windows ce games with cd music crash at startup when this function is not inlined, it moves the
            # loader code (dreamshell issue 148). only the copy is changed, remove this when it's fixed in dreamshell
            COMMAND sh -c "f=${DS_GEN_DIR}/src/firmware/isoldr/loader/utils.c; sed -i 's/^static void aica_clear_regs(/static inline __attribute__((always_inline)) void aica_clear_regs(/' $f; grep -q 'always_inline)) void aica_clear_regs(' $f || echo 'WARNING: isoldr workaround not applied (aica_clear_regs), dreamshell issue 148 may be fixed'"
            # syscalls is built without parallel jobs: its makefile "all: clean syscalls.bin" rule would run
            # clean while compiling, and delete the new objects
            # loaders use their own minimal kos headers, newlib (sys/_pthreadtypes.h) also needs kos headers (lower priority)
            COMMAND ${CMAKE_COMMAND} -E env "CPATH=${KOS_BASE}/include:${KOS_BASE}/kernel/arch/dreamcast/include"
            sh -c "{ make -C ${DS_GEN_DIR}/src/firmware/isoldr/syscalls -j1 && make -C ${DS_GEN_DIR}/src/firmware/isoldr/loader -j${DS_GEN_JOBS}; } > ${DS_GEN_DIR}/isoldr_build.log 2>&1 || { tail -30 ${DS_GEN_DIR}/isoldr_build.log; exit 1; }"
            COMMAND sh -c "make -C ${DS_GEN_DIR}/src/firmware/isoldr install > ${DS_GEN_DIR}/isoldr_install.log 2>&1"
            DEPENDS ${DS_ISOLDR_SOURCES}
            COMMENT "Building DreamShell iso loaders..."
            VERBATIM
    )

    # built-in presets romdisks (presets are stored in dreamshell "presets.tar.gz")
    set(DS_PRESETS_ARCHIVE ${DS_DIR}/applications/iso_loader/presets.tar.gz)
    set(DS_PRESETS_OUT ${DS_GEN_DIR}/presets/presets_ide.romfs ${DS_GEN_DIR}/presets/presets_sd.romfs ${DS_GEN_DIR}/presets/presets_cd.romfs)
    add_custom_command(OUTPUT ${DS_PRESETS_OUT}
            COMMAND ${CMAKE_COMMAND} -E remove_directory ${DS_GEN_DIR}/presets
            COMMAND ${CMAKE_COMMAND} -E make_directory ${DS_GEN_DIR}/presets
            COMMAND ${CMAKE_COMMAND} -E chdir ${DS_GEN_DIR}/presets ${CMAKE_COMMAND} -E tar xzf ${DS_PRESETS_ARCHIVE}
            COMMAND ${KOS_BASE}/utils/genromfs/genromfs -f ${DS_GEN_DIR}/presets/presets_ide.romfs -d ${DS_GEN_DIR}/presets/presets/ide -V presets_ide
            COMMAND ${KOS_BASE}/utils/genromfs/genromfs -f ${DS_GEN_DIR}/presets/presets_sd.romfs -d ${DS_GEN_DIR}/presets/presets/sd -V presets_sd
            COMMAND ${KOS_BASE}/utils/genromfs/genromfs -f ${DS_GEN_DIR}/presets/presets_cd.romfs -d ${DS_GEN_DIR}/presets/presets/cd -V presets_cd
            DEPENDS ${DS_PRESETS_ARCHIVE}
            COMMENT "Generating DreamShell presets romdisks..."
    )

    # copy them to data_datadir (after the data target, which recreates data_datadir)
    add_custom_target(${PROJECT_NAME}.ds_data ALL
            DEPENDS ${DS_ISOLDR_OUT}/syscalls.bin ${DS_ISOLDR_OUT}/ide.elf ${DS_PRESETS_OUT}
            COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/data_datadir/DS/firmware/isoldr
            COMMAND ${CMAKE_COMMAND} -E copy_directory ${DS_ISOLDR_OUT} ${CMAKE_CURRENT_BINARY_DIR}/data_datadir/DS/firmware/isoldr
            COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/data_datadir/DS/apps/iso_loader/resources
            COMMAND ${CMAKE_COMMAND} -E copy ${DS_PRESETS_OUT} ${CMAKE_CURRENT_BINARY_DIR}/data_datadir/DS/apps/iso_loader/resources
    )
    add_dependencies(${PROJECT_NAME}.ds_data ${PROJECT_NAME}.data)
    # the data target recreates data_datadir on each build: refresh them after it (and before the release zip, .bin target)
    add_dependencies(${PROJECT_NAME} ${PROJECT_NAME}.ds_data)
    add_dependencies(${PROJECT_NAME}.bin ${PROJECT_NAME}.ds_data)
endif ()

# dreamcast release zip: the binary is only needed in "RD/retrodream.bin" (not in the root folder)
if (PLATFORM_DREAMCAST)
    add_custom_command(TARGET ${PROJECT_NAME}_${TARGET_PLATFORM}_release POST_BUILD
            COMMAND ${ZIP} -q -d ${CMAKE_BINARY_DIR}/${PROJECT_NAME}-${VERSION_MAJOR}.${VERSION_MINOR}_${TARGET_PLATFORM}.zip
            "${PROJECT_NAME}/${PROJECT_NAME}.bin"
            VERBATIM
    )
endif ()

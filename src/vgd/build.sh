#!/bin/sh
# builds the resident driver (drv.bin) and the boot stage which contains it (boot.bin): build.sh [output directory]
# the ones for the images of a cd (VGD_CD) are in the directory "cd", for the .chd (VGD_CHD) in "chd"
set -e
P=${CROSS:-/opt/pacbrew/dc/host/sh-elf/bin/sh-elf-}
S=$(cd "$(dirname "$0")" && pwd)
mkdir -p "${1:-$S/out}"; cd "${1:-$S/out}"
M="-ml -m4-single-only"
F="$M -mrenesas -Os -ffreestanding -fomit-frame-pointer -fno-builtin -fno-common -fno-tree-loop-distribute-patterns -ffunction-sections -Wall -Wextra -Wno-unused-parameter -Wno-pointer-sign -I$S"
L="$M -nostdlib -Wl,--no-warn-rwx-segments"
addr() { ${P}nm drv.elf | while read -r a t n; do if [ "$n" = "$1" ]; then echo "0x$a"; fi; done; }

build() {
${P}gcc $F $2 -DNAME=cfg -c "$S/config.c" -o cfg.o
${P}gcc $F $2 -c "$S/drv.c" -o drv.o
${P}gcc $M -c "$S/entry.S" -o entry.o
${P}gcc $L -Wl,-T,"$S/drv.ld",-Map,drv.map,--gc-sections,-u,_functions,-u,_misc,-u,_sysinfo,-u,_flash entry.o drv.o cfg.o -o drv.elf
${P}objcopy -O binary drv.elf drv.bin

${P}gcc $F $2 -DNAME=config -DVGD_BOOT -c "$S/config.c" -o config.o
${P}gcc $F $2 -DDRV_CFG=$(addr _cfg) -DDRV_MISC=$(addr _misc) -DDRV_SYS=$(addr _sysinfo) -DDRV_FLASH=$(addr _flash) -c "$S/boot.c" -o boot.o
${P}gcc $M -Wa,-I. -c "$S/boot.S" -o boots.o
${P}gcc $L -Wl,-T,"$S/boot.ld",-Map,boot.map boots.o boot.o config.o -o boot.elf
${P}objcopy -O binary -R .bss boot.elf boot.bin
if ${P}objdump -d -j .text boot.elf | sed -n "/<_leave>:/,/^$/p" | grep -qi "! *\(0x\)\?8cff"; then echo "the exit code is not relocatable"; exit 1; fi
echo "$1: driver $(wc -c < drv.bin) of $((0x3b60 - 0x1000)) bytes, boot stage $(wc -c < boot.bin) bytes"
}

build "virtual gd-rom"
mkdir -p cd; cd cd
build "virtual cd-rom" -DVGD_CD
mkdir -p ../chd; cd ../chd
build "virtual gd-rom, chd" "-DVGD_CHD -fno-strict-aliasing"

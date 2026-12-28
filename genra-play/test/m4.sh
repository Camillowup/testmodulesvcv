#!/bin/sh
# test/m4.sh [GENRA CHOP's checkout]: the audio's cost on an emulated Cortex-M4F
set -e; cd "$(dirname "$0")/.."; G=${1:-/home/claude/camillowup/umbau}; O=${TMPDIR:-/tmp}/genra-play-m4; mkdir -p $O
C="-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard -ffunction-sections -fdata-sections -g"
X="$C -std=c++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics -fsingle-precision-constant -DGP_SMALL -Icore -I$G/chop/src -w"
arm-none-eabi-gcc $C -O1 -c test/m4start.c -o $O/start.o
for f in App Panel Draw Store Lib; do arm-none-eabi-g++ $X -Os -c core/$f.cpp -o $O/$f.o & done
for f in Core Motiv Song Styles; do arm-none-eabi-g++ $X -Os -c $G/chop/src/hh/$f.cpp -o $O/hh$f.o & done
arm-none-eabi-g++ $X -O3 -c core/Dsp.cpp -o $O/Dsp.o & arm-none-eabi-g++ $X -O1 -c test/m4.cpp -o $O/m4.o & wait
arm-none-eabi-g++ $C -nostartfiles --specs=rdimon.specs -Ttest/m4.ld -Wl,--gc-sections $O/*.o -lm -o $O/m4.elf
exec qemu-system-arm -M mps2-an386 -cpu cortex-m4 -icount shift=0 -nographic -semihosting -kernel $O/m4.elf

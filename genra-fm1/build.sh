#!/bin/sh
# GENRA FM, the browser version: web/index.html + core -> genra-fm.html (one file).
# Needs: python3 with ziglang and pillow (pip install ziglang pillow), and Genra-for-Vcv (branch umbau) for the generator,
# SPLITTER and the JIANT core (DRUM-X, FM6). GENRA=/path/to/genra-for-vcv sh build.sh [test]
set -e
cd "$(dirname "$0")"
G=${GENRA:-../../genra-for-vcv}
B=${BUILD:-/tmp/genra-fm1-build}
[ -d "$G/chop/src/hh" ] || { echo "Genra-for-Vcv not found at $G (set GENRA=...)"; exit 1; }
G=$(cd "$G" && pwd)
mkdir -p "$B/src"
[ -d "$B/src/jiant" ] || tar xzf "$G/jiant.tar.gz" -C "$B/src"
rm -rf "$B/src/jiantcore"; cp -r "$G/jiantcore" "$B/src/"
JI="-I$B/src/jiantcore -I$B/src/jiant/build/gen -I$B/src/jiant/firmware/src"
INC="-Icore -I$G/chop/src -I$G/shared/src"
HH="$G/chop/src/hh"
if [ "$1" = test ]; then
	gcc -std=gnu11 -O2 -w -ffp-contract=off '-DFELUCCA_VERSION="GENRA"' $JI -c core/jcore.c -o "$B/jcore.o"
	g++ -std=c++17 -O2 $INC core/App.cpp test/fm1_test.cpp "$HH"/Core.cpp "$HH"/Styles.cpp "$HH"/Motiv.cpp "$HH"/Song.cpp "$B/jcore.o" -o "$B/test"
	exec "$B/test" $2
fi
Z="python3 -m ziglang"
T="-target wasm32-wasi -O2 -fno-sanitize=undefined"
[ "$B/jcore.wasm.o" -nt core/jcore.c ] || $Z cc $T -std=gnu11 -w -ffp-contract=off -D_WASI_EMULATED_PROCESS_CLOCKS -D_WASI_EMULATED_SIGNAL '-DFELUCCA_VERSION="GENRA"' -Iwasi $JI -c core/jcore.c -o "$B/jcore.wasm.o"
$Z c++ $T -std=c++17 -fno-exceptions -fno-rtti -mexec-model=reactor $INC web/glue.cpp core/App.cpp \
	"$HH"/Core.cpp "$HH"/Styles.cpp "$HH"/Motiv.cpp "$HH"/Song.cpp "$B/jcore.wasm.o" \
	-lwasi-emulated-process-clocks -lwasi-emulated-signal -Wl,--strip-all -Wl,-z,stack-size=524288 -o "$B/genra-fm.wasm"
python3 tools/page.py web/index.html "$B/genra-fm.wasm" genra-fm.html
ls -l "$B/genra-fm.wasm" genra-fm.html

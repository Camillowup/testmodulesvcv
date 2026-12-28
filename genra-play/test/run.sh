#!/bin/sh
# test/run.sh [GENRA CHOP's checkout] : the core on a PC, with the address and undefined behaviour sanitizers
set -e; S=${S--fsanitize=address,undefined}
cd "$(dirname "$0")/.."; G=${1:-/home/claude/camillowup/umbau}; O=${TMPDIR:-/tmp}/genra-play-test; mkdir -p $O
for f in core/*.cpp $G/chop/src/hh/Core.cpp $G/chop/src/hh/Motiv.cpp $G/chop/src/hh/Song.cpp $G/chop/src/hh/Styles.cpp $G/chop/src/hh/Chop.cpp $G/chop/src/hh/Break.cpp test/host.cpp; do
 g++ -std=c++17 -O1 -g $S -Icore -I$G/chop/src -c $f -o $O/$(basename $f .cpp).o &
done; wait
g++ $S $O/*.o -o $O/host
rm -rf $O/card; python3 test/mkcard.py $O/card
echo "$O/host"

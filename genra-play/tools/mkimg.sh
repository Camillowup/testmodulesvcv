#!/bin/sh
# mkimg.sh <folder> <image> [MB]: a FAT32 card image with a partition table, as the Play's card, for the simulator
set -e; MB=${3:-300}
dd if=/dev/zero of="$2" bs=1M count=0 seek=$MB 2>/dev/null
python3 - "$2" "$MB" <<'P'
import sys,struct
f=open(sys.argv[1],'r+b'); n=int(sys.argv[2])*2048-2048
f.seek(446); f.write(struct.pack('<B3sB3sII',0,b'\0\0\0',0x0C,b'\0\0\0',2048,n)); f.seek(510); f.write(b'\x55\xaa')
P
mkfs.fat -F 32 -s 8 --offset 2048 "$2" $((MB*1024-1024)) >/dev/null
mcopy -i "$2@@1M" -s "$1"/* ::/

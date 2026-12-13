#!/bin/sh
set -eu
: "${VITASDK:?Set VITASDK to your VitaSDK directory}"
bs=$(realpath "$1")
runner=$(realpath "$2")
game=$(realpath "$3")
cd "$(dirname "$0")"
mkdir -p build
cd build
export PATH="$VITASDK/bin:$PATH"
python3 ../registry.py "$game" "$runner" .
python3 ../extract.py "$runner" >events.S
# Leave room for the module metadata vita-elf-create appends to the RX segment.
# Keep ARM relocations so startup works when the Vita rebases each segment.
sed '/^[[:space:]]*\. = DATA_SEGMENT_ALIGN/i\  . += 0x1000;' "$(arm-vita-eabi-gcc -print-file-name=ldscripts)/armvita.x" > native.ld
arm-vita-eabi-gcc -I. -I../lz4 -DENABLE_WAD17 -std=gnu23 -marm -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections,--emit-relocs,-T,native.ld \
    -I"$bs/src" -I"$bs/vendor/stb/ds" ../probe.c ../object.c ../lifts.c ../math_bridge.c ../registry.c ../scene_access.c ../collision.c ../rooms.c ../audio.c ../graphics.c ../zone.c ../startup.c ../lifecycle.c ../boot.c ../yyc_values.c ../save.c ../lz4/lz4.c "$bs/src/data_win.c" "$bs/src/binary_reader.c" "$bs/src/stb_ds.c" "$bs/src/event_table.c" "$bs/src/int_rvalue_hashmap.c" "$bs/src/log.c" events.S -lvita2d -lsndfile -lvorbisfile -lvorbis -lvorbisenc -lFLAC -lopus -lmpg123 -lmp3lame -logg -lSceAudio_stub -lSceCtrl_stub -lSceGxm_stub -lSceDisplay_stub -lSceSysmodule_stub -lSceAppMgr_stub -lSceCommonDialog_stub -lm -lSceIofilemgr_stub -o probe.elf
vita-elf-create probe.elf probe.velf
vita-make-fself -s probe.velf eboot.bin
vita-mksfoex -s TITLE_ID=STYP00002 'Sonic Triple Trouble 16-bit' param.sfo
set --
for asset in ../../sce_sys/icon0.png ../../sce_sys/pic0.png ../../sce_sys/livearea/contents/* ../../sce_sys/manual/*.png; do
    set -- "$@" -a "$asset=${asset#../../}"
done
vita-pack-vpk "$@" -s param.sfo -b eboot.bin Butterscotch-YYC.vpk

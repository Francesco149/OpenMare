#!/usr/bin/env bash
# Build rhost.exe into build/rhost/. The host links at 0x200000 without ASLR, with rhost.x putting
# .bss FIRST: its RETAIL_HOLE (rhost.h) covers 0x201000..0x05401000 whatever the code size, and
# rh_load.c maps retail's modules into it (exe 0x400000, game DLLs 0x05000000..). Port code for
# hooks is compiled with the port's own -std (src/Makefile CFLAGS).
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd); S=$ROOT/src; H=$ROOT/tools/rhost; B=$ROOT/build/rhost
CC=${RHOST_CC:-i686-w64-mingw32-gcc}
LDF=(-Wl,--image-base,0x200000 -Wl,--large-address-aware -Wl,--disable-dynamicbase -Wl,-T,"$H/rhost.x" -static-libgcc)
PORT_STD=${PORT_STD:-$(sed -n 's/^CFLAGS *?= *\(-std=[a-z0-9]*\).*/\1/p' "$S/Makefile")}
mkdir -p "$B"
# port modules linked into rhost for --hook (compiled exactly as the port is)
PORT_MODS=${RHOST_PORT_MODS:-economy econ_tick worldtick ships warehouse trade_op trade_book worldsave office mtrack stats worldwrite worldcam career}
PORT_OBJS=()
for f in $PORT_MODS; do
    $CC $PORT_STD -O2 -fno-omit-frame-pointer -I"$S" -include "$H/rh_hostalloc.h" -DUNICODE=0 -D_UNICODE=0 -DWINVER=0x0500 -D_WIN32_WINNT=0x0500 \
        -c -o "$B/$f.o" "$S/$f.c"
    PORT_OBJS+=("$B/$f.o")
done
$CC -std=gnu11 -O2 -Wall -I"$H" -c -o "$B/rh_hostalloc.o" "$H/rh_hostalloc.c"
# the --headless fake D3D9's method tables (gen_dev9.py: default stubs + vtables + signature asserts)
python3 "$H/gen_dev9.py" "$H/rh_dev9.c" > "$B/rh_dev9_gen.h.tmp" && mv "$B/rh_dev9_gen.h.tmp" "$B/rh_dev9_gen.h"
# the own DirectDraw's method tables (gen_ddraw.py, same scheme)
python3 "$H/gen_ddraw.py" "$H/rh_ddraw.c" > "$B/rh_ddraw_gen.h.tmp" && mv "$B/rh_ddraw_gen.h.tmp" "$B/rh_ddraw_gen.h"
LINK=($CC -std=gnu11 -O2 -Wall -Wno-unused-function -Wno-format-truncation -Wno-cast-function-type -I"$S" -I"$H" -I"$B"
    -include "$H/rh_hostalloc.h" "${LDF[@]}" -o "$B/rhost.exe"
    "$H"/rhost.c "$H"/rh_load.c "$H"/rh_heap.c "$H"/rh_files.c "$H"/rh_handles.c "$H"/rh_thread.c "$H"/rh_miles.c
    "$H"/rh_display.c "$H"/rh_input.c "$H"/rh_state.c "$H"/rh_shot.c "$H"/rh_gdi.c "$H"/rh_hooks.c "$H"/rh_views.c "$H"/rh_wscheck.c "$H"/rh_wwcheck.c "$H"/rh_scrub.c "$H"/rh_dev9.c "$H"/rh_ddraw.c "$H"/rh_snap.c "$H"/rh_live.c
    "$B/rh_hostalloc.o" "${PORT_OBJS[@]}" -luser32 -lgdi32 -lwinmm -ladvapi32 -lws2_32)
"${LINK[@]}"
# a FIXED SizeOfImage: the system allocations Windows / wine place right after the image (heaps retail's
# pointers may lead into) must not move when rhost grows — pad .bss up to IMG_SIZE, relink
IMG_SIZE=0x5800000
img_size() { python3 -c "import struct,sys; b=open(sys.argv[1],'rb').read(4096); pe=struct.unpack_from('<I',b,0x3c)[0]; print(struct.unpack_from('<I',b,pe+80)[0])" "$1"; }
CUR=$(img_size "$B/rhost.exe")
PAD=$(( IMG_SIZE - CUR ))
if (( PAD < 0 )); then echo "rhost.exe SizeOfImage $(printf 0x%x $CUR) > $IMG_SIZE: raise IMG_SIZE (re-bless)" >&2; exit 1; fi
if (( PAD > 0 )); then
    for try in 1 2 3; do
        echo "unsigned char rh_img_pad[$PAD] __attribute__((used, aligned(4096)));" > "$B/rh_pad.c"
        $CC -c -o "$B/rh_pad.o" "$B/rh_pad.c"
        "${LINK[@]}" "$B/rh_pad.o"
        NOW=$(img_size "$B/rhost.exe")
        (( NOW == IMG_SIZE )) && break
        PAD=$(( PAD + IMG_SIZE - NOW ))
    done
    (( NOW == IMG_SIZE )) || { echo "rhost.exe: cannot pin SizeOfImage ($(printf 0x%x $NOW))" >&2; exit 1; }
fi
HOLE=$(i686-w64-mingw32-nm "$B/rhost.exe" | awk '$3=="_g_retail_hole"{print $1}')
if (( 0x$HOLE > 0x400000 )); then echo "rhost.exe: the retail hole starts at 0x$HOLE, past 0x400000: retail cannot map" >&2; exit 1; fi
if (( 0x$HOLE + 0x5200000 < 0x05400000 )); then echo "rhost.exe: the retail hole ends below the game DLL slots" >&2; exit 1; fi
echo "built $B/rhost.exe (port std: $PORT_STD, SizeOfImage pinned $IMG_SIZE, retail hole 0x$HOLE..)"

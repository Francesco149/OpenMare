#!/usr/bin/env bash
# record.sh SCENARIO DIR WINDOW..: whole frames of a recorded game as streams for scene.py: every call with every picture and palette.   WINDOW: "1200 1201" (frames from, to)
# display/mirror/record.c, with one more thing: before a recorded frame the town's ground is thrown away, so the frame holds the tiles too, not only the buffer they once went into.
# Run it from the checkout's root inside `nix develop`, after tools/port/emit.py.  The streams hold the game's pictures: DIR is outside of the repo.
set -euo pipefail
s=$1; d=$2/$1; shift 2
mkdir -p "$d/src"; m=loader/display/mirror
cp $m/record.c $m/stream.h "$d/src/"
python3 - "$d/src/record.c" <<'P'
import sys
s = open(sys.argv[1]).read()
at = "    g_rec = in;\n"
assert s.count(at) == 1
s = s.replace(at, at + """    int *v = in ? *(int **)0x6e51ac : NULL;                               /* the town's view, as in display/zoom.c: anew() */
    if (v && v[332] && v[12485] > 0) {
        int **b = (int **)(uintptr_t)v[332];
        v[12691] = v[12689]; v[12690] = v[12688]; ((uint8_t *)v)[0xc5f4] = 0;
        ((void (__attribute__((thiscall)) *)(void *))(uintptr_t)(*b)[13])(b);
    }
""")
open(sys.argv[1], "w").write(s)
P
printf 'EXPORTS\n Start @1000 NONAME\n' > "$d/src/record.def"
i686-w64-mingw32-gcc -std=gnu11 -O2 -w -Iloader/third_party/minhook/include -shared -static-libgcc -s -o "$d/record.dll" "$d/src/record.c" "$d/src/record.def" loader/third_party/minhook/src/*.c loader/third_party/minhook/src/hde/hde32.c
{ echo full; for w in "$@"; do echo "window $w"; done; } > "$d/record.ini"
python3 tools/rhost/rhost.py run "$s" --target wine -j 1 --wine-timeout 3000 --extra="--attach Z:$d/record.dll"
ls -la "$d"/stream_*.bin

#!/bin/bash
# ccheck.sh DIR — compile (syntax only) every file emit.py wrote to DIR, group the errors; exit 1 if there are any.  All errors: DIR/err.txt
#   python3 tools/port/emit.py --target sgl --hi ffffffff --out DIR && tools/port/ccheck.sh DIR
set -u
D=${1:?usage: ccheck.sh DIR}
HERE=$(cd "$(dirname "$0")" && pwd)
ulimit -v 3000000
FL="-std=gnu11 -O2 -fwrapv -fwrapv-pointer -fno-strict-aliasing -fno-aggressive-loop-optimizations -fno-tree-pta -fno-delete-null-pointer-checks -mno-sse -mfpmath=387 -fexcess-precision=standard -frounding-math -fno-omit-frame-pointer -w -fmax-errors=0"
ls "$D"/*.c | xargs -P "${JOBS:-5}" -I{} sh -c "i686-w64-mingw32-gcc $FL -I$D -I$HERE/../../src/p3 -fsyntax-only {} 2>&1 | grep -a 'error:'" > "$D/err.txt"
n=$(wc -l < "$D/err.txt")
echo "$D: $(ls "$D"/*.c | wc -l) files, $n errors"
[ "$n" = 0 ] && exit 0
sed -E "s/^[^ ]+ error: //; s/‘[^’]*’/X/g; s/[0-9]+/N/g" "$D/err.txt" | sort | uniq -c | sort -rn | head -25
exit 1

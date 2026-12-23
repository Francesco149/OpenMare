#!/usr/bin/env python3
"""gen_sym.py KB_DIR OUT_DIR: what the mods get of kb/: OUT_DIR/sym.bin, the names, addresses and types (read by host/sym.c), and OUT_DIR/types.min.h, the
records without their comments, for LuaJIT's ffi.cdef.  Left out: static initialisers and exit handlers of the compiler (nobody hooks them)."""
import os
import re
import struct
import sys

kb, out = sys.argv[1:3]


def table(name):
    with open(os.path.join(kb, name), encoding="utf-8") as f:
        head = f.readline().rstrip("\n").split("\t")
        return [dict(zip(head, l.rstrip("\n").split("\t"))) for l in f]


this = {r["va"]: r["struct"] for r in table("this.tsv")}
recs = []
for r in table("names.tsv"):
    if re.search(r"_(init|exit)_w?ios(_\d+)?$|_(init|exit)_static(_\d+)?$|^static_(init|exit)_", r["name"]):
        continue
    t = r["type"] or (f"this:{this[r['va']]}" if r["kind"] == "func" and r["va"] in this else "")
    recs.append((r["name"].encode(), int(r["va"], 16), r["kind"] == "data", t.encode()))
recs.sort()
assert len(recs) < 65536 and len({r[0] for r in recs}) == len(recs)

text, at = bytearray(), {}


def put(s):
    if s not in at:
        at[s] = len(text)
        text.extend(s + b"\0")
    return at[s]


body = b"".join(struct.pack("<III", va, put(n) | data << 31, put(t)) for n, va, data, t in recs)
order = sorted(range(len(recs)), key=lambda i: recs[i][1])
with open(os.path.join(out, "sym.bin"), "wb") as f:
    f.write(struct.pack("<I", len(recs)) + body + struct.pack(f"<{len(order)}H", *order) + text)

h = open(os.path.join(kb, "types.h"), encoding="utf-8").read()
h = re.sub(r"/\*.*?\*/", " ", h, flags=re.S)
h = re.sub(r"#ifndef OPENMARE_KB_HAVE_STDINT.*?#endif", "", h, flags=re.S)
lines = [re.sub(r"\s*([{};,=*\[\]()])\s*", r"\1", re.sub(r"\s+", " ", l)).strip() for l in h.splitlines()]
lines = [l for l in lines if l and not re.match(r"#(ifndef|define|endif)", l)]
assert not [l for l in lines if l.startswith("#") and not l.startswith("#pragma pack")]
s = re.sub(r"(?<=[;{},])\n(?!#)", "", "\n".join(lines))
with open(os.path.join(out, "types.min.h"), "w") as f:
    f.write(s + "\n")
print(f"  {len(recs)} names, {os.path.getsize(os.path.join(out, 'sym.bin'))} bytes; types {len(s)} bytes")

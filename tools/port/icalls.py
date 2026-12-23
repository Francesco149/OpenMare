#!/usr/bin/env python3
"""icalls.py — the truth about calls through pointers.

  icalls.py sites -o FILE            every `call r/m32` in Patrician3.exe's functions (from all_ida.asm / the ctree export) → for
                                     `rhost.py coverage --list FILE` (each hit site logs its real targets)
  icalls.py merge BATCHDIR           coverage.txt of every run → $EPHE/decompiled-ida/p3/icalls.tsv: site, targets, bytes the callee pops

The decompiler GUESSES how many bytes an indirect callee pops; saved registers pushed just before such a call then look like
arguments and every later stack offset shifts.  om_ctree.py applies this table (`icalls=`) before decompiling."""
import collections, glob, json, os, re, struct, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import memcap
if __name__ == "__main__":
    memcap.hard(3000)

EPHE = os.environ.get("OPENMARE_EPHE", "/mnt/ephemeral/openmare")
D = os.path.join(EPHE, "decompiled-ida")
GAME = os.path.join(os.environ.get("OPENMARE_GAME", "/mnt/ephemeral/gog/Patrician 3"), "")


def image(fn):
    b = open(GAME + fn, "rb").read()
    pe = struct.unpack_from("<I", b, 0x3c)[0]
    n, opt = struct.unpack_from("<H", b, pe + 6)[0], struct.unpack_from("<H", b, pe + 20)[0]
    base = struct.unpack_from("<I", b, pe + 52)[0]
    out = []
    for i in range(n):
        o = pe + 24 + opt + 40 * i
        vs, va, rs, ro = struct.unpack_from("<IIII", b, o + 8)
        out.append((base + va, b[ro:ro + min(rs, vs)], struct.unpack_from("<I", b, o + 36)[0]))
    return out


def funcs(t):
    out = {}
    for l in open(os.path.join(D, t, "ctree.jsonl")):
        m = re.match(r'\{"va":(\d+),.*?"chunks":(\[\[.*?\]\])', l)
        out[int(m.group(1))] = json.loads(m.group(2))
    return out


def sites(argv):
    import subprocess
    exe = GAME + "Patrician3.exe"
    txt = subprocess.run(["i686-w64-mingw32-objdump", "-d", "--no-show-raw-insn", "-M", "intel", exe], capture_output=True, text=True).stdout
    vas = re.findall(r"^\s*([0-9a-f]+):\s+call\s+(?:DWORD PTR|e[a-ds][xpi])", txt, re.M)
    cov = set()
    for ch in funcs("p3").values():
        for a, b in ch:
            cov.update(range(a, b))
    vas = [v for v in vas if int(v, 16) in cov]
    open(argv[argv.index("-o") + 1], "w").write("\n".join(vas) + "\n")
    print(len(vas), "sites")


def purge_map(t, fn):
    """function entry → bytes popped, from the first `ret` its linear code reaches (objdump over its chunks)"""
    import subprocess
    txt = subprocess.run(["i686-w64-mingw32-objdump", "-d", "--no-show-raw-insn", "-M", "intel", GAME + fn], capture_output=True, text=True).stdout
    rets = sorted((int(a, 16), int(n, 16) if n else 0) for a, n in re.findall(r"^\s*([0-9a-f]+):\s+ret\s*(?:0x([0-9a-f]+))?\s*$", txt, re.M))
    return rets, txt


def merge(argv):
    import bisect
    tg = collections.defaultdict(set)
    for p in glob.glob(os.path.join(argv[0], "*", "coverage.txt")):
        for l in open(p):
            if ">" in l:
                a, t = l.split(">")
                tg[int(a.split()[0], 16)].update(int(x, 16) for x in t.split())
    R = {}
    for t, fn in (("p3", "Patrician3.exe"), ("sgl", "ddraw_Dll.dll")):
        rets, _ = purge_map(t, fn)
        argsize = {}
        if os.path.exists(os.path.join(D, t, "ctree.jsonl")):
            for l in open(os.path.join(D, t, "ctree.jsonl")):
                m = re.match(r'\{"va":(\d+),.*?"argsize":(\d+)', l)
                argsize[int(m.group(1))] = int(m.group(2))
        fs = funcs(t) if os.path.exists(os.path.join(D, t, "ctree.jsonl")) else {}
        keys = [r[0] for r in rets]
        for va, ch in fs.items():
            s = set()
            for a, b in ch:
                i = bisect.bisect_left(keys, a)
                while i < len(keys) and keys[i] < b:
                    s.add(rets[i][1])
                    i += 1
            if len(s) == 1:
                R[va] = s.pop()
            elif va in argsize:      # ends in a tail jump: what IDA found its target pops
                R[va] = argsize[va]
        if not fs:                      # no function list: the first ret after the entry
            R[t] = (keys, rets)
    n = c = 0
    with open(os.path.join(D, "p3", "icalls.tsv"), "w") as f:
        f.write("site\tpop\ttargets\n")
        for s, ts in sorted(tg.items()):
            pops = set()
            for t in ts:
                if t in R:
                    pops.add(R[t])
                elif 0x05000000 <= t < 0x050a8000 and "sgl" in R:
                    import bisect as bb
                    keys, rets = R["sgl"]
                    i = bb.bisect_left(keys, t)
                    pops.add(rets[i][1] if i < len(rets) else -1)
            c += len(pops) > 1
            f.write("%x\t%s\t%s\n" % (s, pops.pop() if len(pops) == 1 else "?", ",".join("%x" % t for t in sorted(ts))))
            n += 1
    print(n, "sites with targets,", c, "with callees that pop different amounts")


if __name__ == "__main__":
    {"sites": sites, "merge": merge}[sys.argv[1]](sys.argv[2:])

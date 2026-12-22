"""keys.py — one key per generated port function: it changes when the function's C changes, not when something is renamed.

  keys(SRCDIR, KBDIR) -> {va: 12 hex digits}

The key is a hash of the function's tokens without comments, where
  * an engine function, global or import is its address, followed by its declared type;
  * a local, parameter or label is its number in order of first use;
  * a record or enum name is its size, a member name is the offset and type it has in the records the function can reach,
    an enum constant is its value.
So a rename keeps the key, and a change of code or of a type the function uses changes it.  Record layouts are read from
the compiler's debug information of types.gen.h + kb/types.h (i686-w64-mingw32-gcc and objdump; well under a second).
src/p3/p3rt.h is not part of the key: after a change there, run the gates again.
A hand-written function (PORT_MANUAL(0xVA) in src/p3/manual/) has the hash of its file."""
import glob
import hashlib
import json
import multiprocessing
import os
import re
import subprocess
import tempfile
from concurrent.futures import ProcessPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CC = os.environ.get("RHOST_CC", "i686-w64-mingw32-gcc")
OBJDUMP = CC[:-3] + "objdump" if CC.endswith("gcc") else "i686-w64-mingw32-objdump"

TOKEN = re.compile(r'("(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\')|(/\*[\s\S]*?\*/|//[^\n]*)|([A-Za-z_]\w*)|(\.\d\w*|\d[\w.]*|->|\S)')
FUNC = re.compile(r"^/\* (0x[0-9a-f]+)", re.M)
KEYWORDS = set("""auto break case char const continue default do double else enum extern float for goto if inline int long register restrict return
short signed sizeof static struct union typedef switch unsigned void volatile while asm typeof bool __typeof__ __attribute__ packed _Static_assert""".split())


def lex(text):
    """the tokens of C text, comments dropped"""
    return [a or c or d for a, b, c, d in TOKEN.findall(text) if not b]


def rt(src):
    """p3rt.h is src/p3's; the DLLs' sources beside it (src/sgl ..) include that one"""
    p = os.path.join(src, "p3rt.h")
    return p if os.path.exists(p) else os.path.join(src, "..", "p3", "p3rt.h")


def read(p):
    with open(p, encoding="utf-8", errors="replace") as f:
        return f.read()


# ---------------------------------------------------------------------------------------------------------------- record layouts
class Layouts:
    def __init__(self, src, kb):
        types = read(os.path.join(src, "types.gen.h")).replace('"../../kb/types.h"', '"%s"' % os.path.join(kb, "types.h"))
        with tempfile.TemporaryDirectory() as d:
            o = os.path.join(d, "t.o")
            r = subprocess.run([CC, "-w", "-gdwarf-4", "-fno-eliminate-unused-debug-types", "-c", "-x", "c", "-I", src, "-I", os.path.dirname(rt(src)), "-o", o, "-"],
                               input=types, capture_output=True, text=True)
            if r.returncode:
                raise RuntimeError("types.gen.h does not compile:\n" + r.stderr[:2000])
            dump = subprocess.run([OBJDUMP, "--dwarf=info", o], capture_output=True, text=True, check=True).stdout
        self.die = {}                    # offset -> [tag, attrs, children]
        stack, cur = [], None
        head = re.compile(r"^ *<(\d+)><([0-9a-f]+)>: Abbrev Number: \d+(?: \(DW_TAG_(\w+)\))?")
        attr = re.compile(r"^ *<[0-9a-f]+> +DW_AT_(\w+) *: (.*)$")
        for line in dump.splitlines():
            m = head.match(line)
            if m:
                depth, off, tag = int(m.group(1)), int(m.group(2), 16), m.group(3)
                if not tag:
                    cur = None
                    continue
                cur = [tag, {}, []]
                self.die[off] = cur
                del stack[depth:]
                if stack:
                    stack[-1][2].append(off)
                stack.append(cur)
                continue
            m = attr.match(line)
            if m and cur:
                v = m.group(2)
                if v.startswith("(indirect"):
                    v = v.split("): ", 1)[1]
                cur[1][m.group(1)] = v.strip()
        self.typedef, self.tag, self.enum = {}, {}, {}
        for off, (tag, a, kids) in self.die.items():
            if tag == "typedef":
                self.typedef.setdefault(a.get("name"), off)
            elif tag in ("structure_type", "union_type") and "name" in a:
                if a["name"] not in self.tag or "byte_size" in a:
                    self.tag[a["name"]] = off
            elif tag == "enumerator":
                self.enum[a["name"]] = a.get("const_value", "?")
        self._sig, self._mem = {}, {}

    def num(self, s):
        return int(s.split()[0], 0)

    def ref(self, a):
        return int(a["type"].strip("<>"), 16) if "type" in a else None

    def sig(self, off):
        """(signature string, records it names) of a type; records are shallow: their size only"""
        if off is None:
            return "v", ()
        r = self._sig.get(off)
        if r is not None:
            return r
        self._sig[off] = ("rec", ())
        tag, a, kids = self.die[off]
        if tag == "base_type":
            r = "b%s.%s" % (a.get("byte_size"), a.get("encoding", "").split()[0]), ()
        elif tag in ("typedef", "const_type", "volatile_type", "restrict_type"):
            r = self.sig(self.ref(a))
        elif tag == "pointer_type":
            s, u = self.sig(self.ref(a))
            r = "*" + s, u
        elif tag == "array_type":
            s, u = self.sig(self.ref(a))
            dims = []
            for k in kids:
                ka = self.die[k][1]
                dims.append(self.num(ka["upper_bound"]) + 1 if "upper_bound" in ka else self.num(ka["count"]) if "count" in ka else 0)
            r = "%s%s" % (dims, s), u
        elif tag in ("structure_type", "union_type"):
            full = off if "byte_size" in a else self.tag.get(a.get("name"), off)
            r = "{%s%s}" % (tag[0], self.die[full][1].get("byte_size", "0")), (full,)
        elif tag == "enumeration_type":
            r = "e%s" % a.get("byte_size"), ()
        elif tag == "subroutine_type":
            s, u = self.sig(self.ref(a))
            parts, used = [], list(u)
            for k in kids:
                if self.die[k][0] == "formal_parameter":
                    ps, pu = self.sig(self.ref(self.die[k][1]))
                    parts.append(ps)
                    used += pu
                else:
                    parts.append("...")
            r = "f%s:%s(%s)" % (a.get("calling_convention", ""), s, ",".join(parts)), tuple(used)
        else:
            r = tag, ()
        self._sig[off] = r
        return r

    def members(self, off, base=0):
        """name -> [(offset, bit offset, bit size, type offset)], unnamed members flattened"""
        if base == 0 and off in self._mem:
            return self._mem[off]
        out = {}
        for k in self.die[off][2]:
            tag, a, _ = self.die[k]
            if tag != "member":
                continue
            at = base + (self.num(a["data_member_location"]) if "data_member_location" in a else 0)
            if "name" in a:
                out.setdefault(a["name"], []).append((at, a.get("data_bit_offset", a.get("bit_offset", "")), a.get("bit_size", ""), self.ref(a)))
            else:
                t = self.ref(a)
                if self.die[t][0] in ("structure_type", "union_type"):
                    for n, v in self.members(t, at).items():
                        out.setdefault(n, []).extend(v)
        if base == 0:
            self._mem[off] = out
        return out


# ---------------------------------------------------------------------------------------------------------------- keys
class Keys:
    def __init__(self, src, kb):
        self.src, self.L = src, Layouts(src, kb)
        self.fixed = set(KEYWORDS)
        self.fixed |= set(lex(read(rt(src))))
        self.va = {}                     # symbol -> va
        with open(os.path.join(src, "syms.tsv"), encoding="utf-8") as f:
            next(f)
            for line in f:
                n, va = line.split("\t")[:2]
                self.va[n] = va
        self.decl = {}                   # symbol -> tokens of its declaration
        for line in read(os.path.join(src, "globals.h")).splitlines():
            m = re.match(r"#define (\w+) \(\*\((.*)\)(0x[0-9a-f]+)\)", line)
            if m:
                self.va[m.group(1)] = m.group(3)[2:]
                self.decl[m.group(1)] = lex(m.group(2))
        for line in read(os.path.join(src, "funcs.h")).splitlines():
            if line.startswith(("#", "/*")):
                continue
            t = lex(line)
            for x in t:
                if x in self.va:
                    self.decl[x] = t
                    break
        self._decl = {}

    def type_token(self, t, prev):
        L = self.L
        off = L.tag.get(t) if prev in ("struct", "union") else L.typedef.get(t)
        return None if off is None else L.sig(off)

    def symbol(self, name):
        """the normalised declaration of an engine symbol and the records it names"""
        r = self._decl.get(name)
        if r is None:
            out, used, prev = [], [], ""
            for t in self.decl.get(name, []):
                if t == name:
                    out.append("S")
                else:
                    s = self.type_token(t, prev)
                    if s:
                        out.append(s[0])
                        used += s[1]
                    else:
                        out.append(t)
                prev = t
            r = self._decl[name] = " ".join(out), used
        return r

    def key(self, tokens):
        L = self.L
        out, used, syms, local, members = [], [], set(), {}, []
        prev = prev2 = ""
        va = self.va
        for t in tokens:
            c = t[0]
            if not (c.isalpha() or c == "_"):
                out.append(t)
            elif (prev == "." or prev == "->") and not (prev == "." and prev2[:2] in ("fr", "ar") and re.fullmatch(r"(fr|args)\d+", prev2)):
                members.append((len(out), t))
                out.append(t)
            elif t in va:
                out.append("S" + va[t])
                syms.add(t)
            elif t in self.fixed:
                out.append(t)
            else:
                s = self.type_token(t, prev)
                if s:
                    out.append(s[0])
                    used += s[1]
                elif t in L.enum:
                    out.append("#" + L.enum[t])
                else:
                    out.append("v%d" % local.setdefault(t, len(local)))
            prev2, prev = prev, t
        decls = []
        for n in sorted(syms, key=va.get):
            d, u = self.symbol(n)
            decls.append(va[n] + " " + d)
            used += u
        if members:
            names = {n for _, n in members}
            found = {n: set() for n in names}
            seen, todo = set(), list(used)
            while todo:
                s = todo.pop()
                if s in seen:
                    continue
                seen.add(s)
                m = L.members(s)
                for n in names & m.keys():
                    for off, bo, bs, ty in m[n]:
                        sig, u = L.sig(ty)
                        found[n].add("%d.%s.%s:%s" % (off, bo, bs, sig))
                        todo += u
            for i, n in members:
                # not a member of any record: a local of the frame struct
                out[i] = "@" + "|".join(sorted(found[n])) if found[n] else "v%d" % local.setdefault(n, len(local))
        return hashlib.sha1(("\n".join(decls) + "\n" + " ".join(out)).encode()).hexdigest()[:12]

    def file(self, p):
        parts = FUNC.split(read(p))
        return {int(va, 16): self.key(lex("/*" + body)) for va, body in zip(parts[1::2], parts[2::2])}

    def all(self):
        global _KEYS
        out = {}
        _KEYS = self
        cs = sorted(glob.glob(os.path.join(self.src, "*.c")), key=os.path.getsize, reverse=True)
        with ProcessPoolExecutor(min(8, os.cpu_count() or 1), mp_context=multiprocessing.get_context("fork")) as ex:
            for d in ex.map(_one, cs):
                out.update(d)
        for p in glob.glob(os.path.join(self.src, "manual", "*.c")):
            t = read(p)
            h = hashlib.sha1(" ".join(lex(t)).encode()).hexdigest()[:12]
            for v in re.findall(r"^PORT_MANUAL\(0x([0-9a-fA-F]+)\)", t, re.M):
                out[int(v, 16)] = h
        return out


_KEYS = None


def _one(p):
    return _KEYS.file(p)


def files(src, kb):
    return sorted(glob.glob(os.path.join(src, "*.c")) + glob.glob(os.path.join(src, "*.h")) + glob.glob(os.path.join(src, "syms.tsv"))
                  + glob.glob(os.path.join(src, "manual", "*.c"))) + [os.path.join(kb, "types.h"), os.path.abspath(__file__)]


def kb_of(src):
    """the knowledge base of the checkout that holds `src`, else ours"""
    k = os.path.normpath(os.path.join(src, "..", "..", "kb"))
    return k if os.path.exists(os.path.join(k, "types.h")) else os.path.join(ROOT, "kb")


def keys(src, kb=None):
    """{va: key} of the generated sources in `src`, cached in build/ by the content of every input"""
    kb = kb or kb_of(src)
    h = hashlib.sha1()
    for p in files(src, kb):
        with open(p, "rb") as f:
            h.update(os.path.basename(p).encode() + b"\0" + f.read())
    stamp = h.hexdigest()
    cache = os.path.join(ROOT, "build", "port-keys-%s.json" % hashlib.sha1(os.path.abspath(src).encode()).hexdigest()[:8])
    if os.path.exists(cache):
        c = json.loads(read(cache))
        if c["stamp"] == stamp:
            return {int(k, 16): v for k, v in c["keys"].items()}
    out = Keys(src, kb).all()
    os.makedirs(os.path.dirname(cache), exist_ok=True)
    with open(cache + ".tmp", "w") as f:
        json.dump({"stamp": stamp, "keys": {"%x" % k: v for k, v in out.items()}}, f)
    os.replace(cache + ".tmp", cache)
    return out

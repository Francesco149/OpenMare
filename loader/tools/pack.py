#!/usr/bin/env python3
"""pack.py: the zip a player unzips into the folder of his Patrician3.exe.

  nix develop .#loader --command python3 loader/tools/pack.py [--nightly] [--dirty] [--game DIR]

-> build/loader/openmare-mod-loader-VERSION.zip: winmm.dll, the same as openmare\\openmare.dll with Patrician3.exe.manifest (the way in under Proton, core/winmm.c), openmare\\pictures.dat (display/fine.cpp), openmare\\README.txt (docs/player-readme.txt), openmare\\licenses\\, openmare\\mods\\ from mods/.
VERSION is OM_VERSION of core/om.h; --nightly adds -nightly-DATE-COMMIT.  The DLL is built anew, and the same commit gives the same bytes: the date of
the files is the commit's.  Nothing is packed from a tree with changes that are not committed (--dirty: all the same, and the name says so; new files in
mods/ are still left out).  Nothing is packed if a file holds a path or a name of this machine, if the DLL has a library in it that no licence here covers,
or if a file shares code or data with the original game (--game, else $OM_GOG; without a game, as in CI, that check is skipped and says so)."""
import argparse
import datetime
import getpass
import hashlib
import io
import os
import re
import shutil
import socket
import subprocess
import sys
import tarfile
import zipfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "build", "loader")
ISSUES = b"github.com/Francesco149/OpenMare"           # the one place where the account's name belongs
MANIFEST = "Patrician3.exe.manifest"
MOD_FILES = (".lua", ".toml", ".txt", ".md", ".json")
# every library the linker may take members from -> the licence file that covers it (None: stubs that only name a function of Windows)
LIBRARIES = {"libluajit.a": "LuaJIT.txt", "libgcc.a": "gcc-runtime.txt", "libmingw32.a": "mingw-w64-runtime.txt", "libmingwex.a": "mingw-w64-runtime.txt",
             "libmsvcrt.a": "mingw-w64-runtime.txt", **{f"lib{n}.a": None for n in ("kernel32", "user32", "gdi32", "ws2_32", "ntdll", "advapi32", "shell32")}}
GCC_NOTE = """GCC runtime library (libgcc, crtbegin, crtend)

Parts of GCC's runtime library are linked into winmm.dll. They are under the GNU General Public License version 3 or later with the GCC Runtime Library
Exception 3.1, which allows distributing a program built with GCC under the program's own terms.
https://www.gnu.org/licenses/gcc-exception-3.1.html
"""


def stop(why):
    sys.exit("pack.py: NOT PACKED: " + why)


def git(*a):
    return subprocess.run(["git", "-C", ROOT, *a], capture_output=True, text=True, check=True).stdout


def read(*p):
    with open(os.path.join(*p), "rb") as f:
        return f.read()


def crlf(b):
    return b.replace(b"\r\n", b"\n").replace(b"\n", b"\r\n")


def build():
    b = os.path.join(OUT, "pack")
    shutil.rmtree(b, ignore_errors=True)
    r = subprocess.run(["make", "-C", os.path.join(ROOT, "loader"), f"-j{os.cpu_count() or 4}", f"B={b}"], capture_output=True, text=True)
    if r.returncode:
        print(r.stdout[-3000:] + r.stderr[-6000:])
        stop("the build failed")
    dll, linked, pictures = read(b, "winmm.dll"), read(b, "winmm.map").decode("latin1"), read(b, "pictures.dat")
    shutil.rmtree(b)
    libs = {os.path.basename(p) for p in re.findall(r"^(\S+\.a)\(", linked, re.M)}
    if not libs:
        stop("the linker's map names no library: its format is not the one read here")
    if libs - set(LIBRARIES):
        stop(f"linked in without a licence in pack.py's LIBRARIES: {', '.join(sorted(libs - set(LIBRARIES)))}")
    ours = sorted(os.listdir(os.path.join(ROOT, "loader", "third_party")))
    if ours != ["luajit", "minhook"]:
        stop(f"loader/third_party has {ours}: pack.py knows the licences of luajit and minhook")
    print("linked in: " + ", ".join(sorted(x for x in libs if LIBRARIES[x])) + " (and import stubs), MinHook")
    return dll, pictures


def licenses():
    src = os.environ.get("MINGW_W64_SRC")
    with tarfile.open(src) as t:
        m = [n for n in t if n.name.endswith("/COPYING.MinGW-w64-runtime.txt")]
        if len(m) != 1:
            stop(f"{src}: no COPYING.MinGW-w64-runtime.txt")
        mingw = t.extractfile(m[0]).read()
    lj = os.path.join(ROOT, "loader", "third_party", "luajit", "COPYRIGHT")
    if read(lj) != read(os.environ["LUAJIT_SRC"], "COPYRIGHT"):
        stop("third_party/luajit/COPYRIGHT is not that of the LuaJIT that is built ($LUAJIT_SRC): copy it again")
    return {"OpenMare.txt": read(ROOT, "LICENSE"), "MinHook.txt": read(ROOT, "loader", "third_party", "minhook", "LICENSE.txt"),
            "LuaJIT.txt": read(lj), "mingw-w64-runtime.txt": mingw, "gcc-runtime.txt": GCC_NOTE.encode(),
            "Real-ESRGAN.txt": read(ROOT, "loader", "display", "weights", "LICENSE-Real-ESRGAN.txt")}


def mods():
    """the committed files of mods/NAME/ -> {path in the zip: bytes}; whatever is left out is said"""
    for f in git("ls-files", "-o", "--", "mods").splitlines():
        print(f"mods: LEFT OUT, not committed: {f}")
    files = git("ls-files", "--", "mods").splitlines()
    have = {f.split("/")[1] for f in files if f.count("/") == 2 and f.endswith("/mod.toml")}
    out = {}
    for f in files:
        part = f.split("/")
        if len(part) < 3:
            print(f"mods: LEFT OUT, not in the folder of a mod: {f}")
        elif part[1] not in have:
            stop(f"mods/{part[1]} has no mod.toml")
        elif not f.lower().endswith(MOD_FILES):
            stop(f"{f}: not a kind of file a mod is shipped with here ({' '.join(MOD_FILES)}); a mod in C needs a build rule first")
        else:
            out["openmare/" + f] = read(ROOT, f)
    print("mods: " + (", ".join(sorted(have)) or "none"))
    return out


# two letters at least before the dot and an ending in one case: a table of code addresses reads "f.l@f.lPf.l"
MAIL = re.compile(rb"[A-Za-z0-9._%+-]{2,}@(?:[A-Za-z0-9-]{2,}\.)+(?:[a-z]{2,10}|[A-Z]{2,10})(?![A-Za-z])")


def private(files):
    """no path and no name of the machine that packs, nor of who works on it"""
    paths = [rb"/(?:home|Users|opt/src|mnt|nix/store|tmp|root)/", rb"[A-Za-z]:\\+(?:Users|om-|Documents and Settings)", re.escape(ROOT.encode())]
    log = git("log", "--format=%an%n%ae%n%cn%n%ce").splitlines()
    names = {getpass.getuser(), socket.gethostname().split(".")[0], *log}
    names -= {"", "root", "runner", "nobody", "user", "nixos", "localhost", "GitHub", "noreply@github.com", "noreply@anthropic.com"}
    names = [n.encode() for n in names if len(n) >= 4 and not n.startswith("Claude")]
    for name, data in files.items():
        body = data.replace(ISSUES, b"")
        for text in (body, body[::2], body[1::2]):      # as bytes, and as the two readings of UTF-16
            for p in paths:
                m = re.search(p, text)
                if m:
                    stop(f"{name} holds a path of a developer's machine: {text[m.start():m.start() + 60]!r}")
            low = text.lower()
            if any(n.lower() in low for n in names):
                stop(f"{name} holds a user, host or author name of this checkout (the {len(names)} looked for are not printed)")
            if not name.startswith("openmare/licenses/") and MAIL.search(text):
                stop(f"{name} holds a mail address")
    print("no paths, names or addresses of people in the files")


def counting(w):
    """a table 1, 2, 3, .. (the export table's ordinals, lists of numbers): whoever writes it, it has these bytes"""
    for k in (2, 4):
        for o in range(k):
            v = [int.from_bytes(w[i:i + k], "little") for i in range(o, len(w) - k + 1, k)]
            if sum(y - x != 1 for x, y in zip(v, v[1:])) <= 2:
                return True
    return False


def retail(files, game):
    """no file shares a long run of bytes with the original's code or data (the check of tools/standalone/prove_no_retail_code.py)"""
    sys.path.insert(0, os.path.join(ROOT, "tools", "standalone"))
    import prove_no_retail_code as proof
    have = [(t, os.path.join(game, f), base) for t, (f, base) in proof.MODULES.items() if os.path.exists(os.path.join(game, f))]
    if len(have) != len(proof.MODULES):
        print(f"SKIPPED: no check against the original: {len(have)} of its {len(proof.MODULES)} programs are in {game} (--game DIR). Do this check before a release.")
        return
    pes = [proof.Pe(p, b) for _, p, b in have]
    code = [s for m in pes for s in m.code()]
    data = [s for m in pes for s in m.data() if s[0] != ".reloc"]
    for name, raw in files.items():
        parts = [raw]
        if name.endswith(".dll"):
            o = os.path.join(OUT, "pack-check.dll")
            with open(o, "wb") as f:
                f.write(raw)
            parts = [s[3] for s in proof.Pe(o).secs]
            os.remove(o)
        for part in parts:
            for i, at, n in proof.shared(part, code):
                stores = sum(len(x.group(0)) for x in proof.STORES.finditer(part[i:i + n])) >= n - 32
                if n >= 128 and not stores:
                    stop(f"{name} shares {n} bytes of code with the original at {at:08x}")
            d = [x for x in proof.shared(part, data, 40) if not counting(part[x[0]:x[0] + x[2]])]
            if d:
                stop(f"{name} shares {d[0][2]} bytes of data with the original at {d[0][1]:08x}")
    print(f"nothing of the original in the {len(files)} files: compared with its {len(pes)} programs (code and data)")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--nightly", action="store_true")
    ap.add_argument("--dirty", action="store_true", help="pack a tree with changes (the name says so)")
    ap.add_argument("--game", default=os.environ.get("OM_GOG", "/mnt/ephemeral/gog/Patrician 3"))
    a = ap.parse_args()
    if not (os.environ.get("LUAJIT_SRC") and os.environ.get("MINGW_W64_SRC")):
        stop("run it in the flake's shell: nix develop .#loader --command python3 loader/tools/pack.py")
    changed = git("status", "--porcelain", "--", "loader", "kb", "mods", "LICENSE", "flake.nix", "flake.lock").rstrip()
    if changed and not a.dirty:
        stop("changes that are not committed (--dirty packs them):\n" + changed)
    m = re.search(r'#define OM_VERSION "([^"]+)"', read(ROOT, "loader", "core", "om.h").decode())
    if not m:
        stop("no OM_VERSION in loader/core/om.h")
    stamp = datetime.datetime.fromtimestamp(int(git("log", "-1", "--format=%ct")), datetime.timezone.utc)
    version = m[1]
    if a.nightly:
        version += f"-nightly-{stamp:%Y-%m-%d}-{git('rev-parse', '--short=8', 'HEAD').strip()}"
    if changed:
        version += "-dirty"
    readme = read(ROOT, "loader", "docs", "player-readme.txt").replace(b"{VERSION}", version.encode())
    if len(readme.splitlines()) > 60:
        stop("docs/player-readme.txt is longer than 60 lines")
    os.makedirs(OUT, exist_ok=True)
    dll, pictures = build()
    files = {"winmm.dll": dll, "openmare/pictures.dat": pictures, "openmare/README.txt": crlf(readme), MANIFEST: crlf(read(ROOT, "loader", "core", MANIFEST))}
    files["openmare/openmare.dll"] = files["winmm.dll"]             # the same for Wine and Proton: core/winmm.c
    files.update({"openmare/licenses/" + n: crlf(b) for n, b in licenses().items()})
    files.update(mods())
    private(files)
    retail(files, a.game)
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w") as z:
        for name in sorted(files):
            i = zipfile.ZipInfo(name, stamp.timetuple()[:6])
            i.create_system, i.external_attr, i.compress_type = 3, 0o100644 << 16, zipfile.ZIP_DEFLATED
            z.writestr(i, files[name], compresslevel=9)
    out = os.path.join(OUT, f"openmare-mod-loader-{version}.zip")
    with open(out, "wb") as f:
        f.write(buf.getvalue())
    for name in sorted(files):
        print(f"  {len(files[name]):8}  {name}")
    print(f"{out}: {os.path.getsize(out)} bytes, sha256 {hashlib.sha256(buf.getvalue()).hexdigest()}")


if __name__ == "__main__":
    main()

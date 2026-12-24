#!/usr/bin/env python3
"""run.py: tests of the mod host without the game, under wine (seconds).  nix develop --command python3 loader/tests/run.py [--keep]

The program is host_test.c with the host and the core linked in; the mods are tests/mods.  Work folder: $OM_LOADER_WORK or /tmp, then om-host-test."""
import fcntl
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
L = os.path.dirname(HERE)
B = os.path.join(os.path.dirname(L), "build", "loader")
W = os.path.join(os.environ.get("OM_LOADER_WORK", "/tmp"), "om-host-test")
OM = os.path.join(W, "openmare")
CC = "i686-w64-mingw32-gcc"
bad = 0


def check(what, ok):
    global bad
    print(("ok    " if ok else "FAIL  ") + what)
    bad += not ok


def run(*args, timeout=30):
    env = dict(os.environ, WINEDEBUG="-all", WINEDLLOVERRIDES="mscoree,mshtml,winemenubuilder.exe=", WINEPREFIX=os.environ.get("OM_TEST_PREFIX", os.path.join(W, "prefix")))
    env.pop("DISPLAY", None)
    env.pop("WAYLAND_DISPLAY", None)
    r = subprocess.run(["wine", os.path.join(W, "host_test.exe"), *map(str, args)], cwd=W, env=env, capture_output=True, text=True, timeout=timeout)
    return r.returncode, r.stdout, open(os.path.join(OM, "openmare.log"), encoding="latin1").read()


def settings(text):
    open(os.path.join(OM, "settings.ini"), "w").write(text)


os.makedirs(W, exist_ok=True)
turn = open(os.path.join(W, "lock"), "w")
fcntl.flock(turn, fcntl.LOCK_EX)                         # two at once in one folder: the second waits
shutil.rmtree(OM, ignore_errors=True)
os.makedirs(OM)
subprocess.run(["make", "-C", L, "-j8"], check=True, stdout=subprocess.DEVNULL)
objs = [os.path.join(B, "obj", p) for p in ("core/log.o", "core/settings.o", "core/hook.o", "core/imports.o", "core/crash.o", "core/pad.o", "ui/notice.o")]
objs += [os.path.join(B, "obj", "host", f) for f in sorted(os.listdir(os.path.join(B, "obj", "host"))) if f.endswith(".o")]
for d, _, fs in os.walk(os.path.join(B, "obj", "third_party")):
    objs += [os.path.join(d, f) for f in fs if f.endswith(".o")]
subprocess.run([CC, "-O2", "-Wall", "-Wextra", "-fno-ipa-ra", f"-I{L}/core", "-static", "-o", os.path.join(W, "host_test.exe"), os.path.join(HERE, "host_test.c"), *objs,
                os.path.join(B, "luajit", "src", "libluajit.a"), "-lws2_32", "-lgdi32", "-luser32", "-Wl,--kill-at"], check=True)

settings("; the player's remark\n[checks]\nspeed = 99 ; fast\nmode = nonsense\n")
rc, out, log = run(50)
check("no mods: the host sleeps", rc == 0 and "twice 10 add 105 half 2.5 site 4 pops 111 nested 3 name the game" in out and "mods:" not in log)

shutil.copytree(os.path.join(HERE, "mods"), os.path.join(OM, "mods"))
os.remove(os.path.join(OM, "mods", "no-manifest", "mod.toml")) if os.path.exists(os.path.join(OM, "mods", "no-manifest", "mod.toml")) else None
subprocess.run([CC, "-O2", "-Wall", "-shared", "-static-libgcc", f"-I{L}/host", "-o", os.path.join(OM, "mods", "native", "native.dll"), os.path.join(HERE, "native.c")], check=True)
with open(os.path.join(os.path.dirname(L), "kb", "layout.tsv")) as f, open(os.path.join(OM, "mods", "checks", "layout.txt"), "w") as g:
    next(f)
    g.writelines("\t".join(l.split("\t")[:4]) + "\n" for l in f)
settings("; the player's remark\n[checks]\nspeed = 99 ; fast\nmode = nonsense\n\n[mods]\nswitched-off = off\nendless = off\n")
rc, out, log = run(400)
if "--keep" in sys.argv:
    print(log)
print("\n".join(l for l in log.splitlines() if "FAIL" in l))
has = lambda s: re.search(s, log) is not None
check("everything a mod can call", has(r"\[checks\] ALL RIGHT"))
check("clean end", rc == 0 and has("the game ends, code 0") and not os.path.exists(os.path.join(OM, "start.state")))
check("mod.main: one frame later when asked from a job", has("main at frame 1") and has("main again at frame 2"))
check("on_frame", has("a hundred frames"))
check("early start", has(r"\[early\] start at frame 0"))
check("order: z-first, checks, a-last", 0 <= log.find("[z-first] here") < log.find("[checks]") < log.find("[a-last] here"))
check("a syntax error", has(r"\[syntax\] error in its start: syntax/init.lua:2:") and not has(r"\[syntax\] one"))
check("the mod that needs it", has("mod needs-syntax is not started: syntax, which it needs, has failed"))
check("an error in every frame", log.count("[every-frame] error in mod.on_frame: every-frame/init.lua:1:") == 3 and has("mod every-frame is switched off"))
check("errors in a typed hook are counted", log.count("on purpose") == 2)
check("nonsense hooks", log.count("[nonsense] refused:") == 10)
for m, w in (("no-manifest", "no mod.toml"), ("bad-manifest", "mod.toml, line 2: the text has no end"), ("wrong-api", "it needs API 1.7"), ("needs-missing", "it needs the mod nobody"),
             ("rival", "it does not go together with checks"), ("switched-off", "switched off in settings.ini")):
    check(f"{m}: {w}", has(f"mod {m} is not started: " + re.escape(w)))
check("native mod", has(r"\[native\] abi 1, size 12, frame_limiter 4bd180, bad read 0, hook 1, entry 1") and has(r"\[native\] 60 frames, \d+ entries") and has(r"\[native\] main"))
check("hooks in the program itself", "half 25" in out and "nested 103" in out and "name a mod" in out and "pops 7" in out)
check("another thread goes past the hooks", "other thread:" in out and not has("CRASH"))
check("pages of settings", all(s in out for s in ("row Checks # 1/speed kind 2 [checks] speed = 3, 1..10 by 1", "row Checks # 1/mode kind 1 [checks] mode = slow, 0..0 by 0, Fast", "row Checks # 1/on kind 0",
                                                  "row Mods/switched-off kind 0 [mods] switched-off = on", "help Not started: no mod.toml", "help Not started because of an error")))
check("a row of the options screen reaches the mod", has(r"\[checks\] from the screen: speed=7"))
check("no folder of the player in the log", "\\openmare\\" not in log and W not in log)
ini = open(os.path.join(OM, "settings.ini")).read()
check("settings.ini", all(s in ini for s in ("; the player's remark", "speed = 7 ; fast", "on = off", "mode = fast", "[native]\nsize = 13")))

settings("[mods]\n" + "".join(f"{m} = off\n" for m in os.listdir(os.path.join(OM, "mods")) if m != "endless"))
rc, out, log = run(400)
check("a loop without an end", rc == 0 and has("ran for 10 seconds without an end") and has("mod endless is switched off") and has("the game ends, code 0"))

settings("[mods]\nendless = off\n[loader]\nsafe_start = skip\n")
for i in (1, 2):
    rc, out, log = run(40, 3)
check("bad starts are counted", has(r"the last 1 start\(s\) with mods did not come to their end; the last one stopped at: the first frames"))
rc, out, log = run(400)
check("the third start is without mods", has("this start is without mods") and "ALL RIGHT" not in log)
settings("[mods]\nendless = off\n[loader]\nsafe_start = off\n")
rc, out, log = run(400)
rc, out, log = run(40)
check("a good start clears the count", "did not come" not in log and "checks 2.10.1 started" in log)
print(f"{bad} failed" if bad else "all passed")
sys.exit(bad != 0)

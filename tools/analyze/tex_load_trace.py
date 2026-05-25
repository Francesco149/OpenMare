#!/usr/bin/env python3
"""
tex_load_trace.py — capture filename↔texture_ptr pairs for every SGL
texture-load call during startup, then snapshot the texture cache once
fill completes.  Goal: map cache keys (e.g. 6, 15000) to source asset
filenames.

Hooks (in ddraw_Dll.dll, all exported):
    sgl_LoadTexture(name, slot, flags)        → texture *
    sgl_LoadTextureImage(name)                 → count
    sgl_LoadMemoryTexture(name, mode)         → texture *
    sgl_LoadTextureFromMem(name, ...)         → texture *

Plus the engine wrappers in Patrician3.exe:
    FUN_004bca00(name, mode)  — font/memory loader bracketed by SetArchive
    FUN_004bcb90(name)        — preferred image loader with archive-fallback

Strategy:
    1. Resolve SGL DLL exports (Module.findExportByName, with LoadLibrary
       fallback for early-startup races).
    2. On every enter: read filename arg (latin1 C string), stash.
    3. On leave: read retval, emit {fn, filename, retval, t_ms}.
    4. Watch the cache.count poll loop.  Once count is stable for >=200ms
       AND we've crossed the first main_loop_body call, snapshot the cache
       and emit per-entry texture_ptr values for correlation.

Usage:
    nix develop --command python3 tools/analyze/tex_load_trace.py \\
        --remote cutestation.soy:27042 --out runs/tex_load_trace.json
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
import threading
from pathlib import Path

import frida

ROOT       = Path(__file__).resolve().parent.parent.parent
RETAIL_EXE = ROOT / "vendor" / "original" / "Patrician3.exe"
ASSET_CWD  = ROOT / "vendor" / "original"

AGENT_JS = r"""
const CACHE_RVA      = 0x002da820;     // texture cache singleton
const MAIN_LOOP_RVA  = 0x000b8a40;     // FUN_004b8a40
const WRAP_LOAD_RVA  = 0x000bcb90;     // FUN_004bcb90 (sgl_LoadTextureImage wrapper)
const WRAP_MEM_RVA   = 0x000bca00;     // FUN_004bca00 (sgl_LoadMemoryTexture wrapper)

// SGL DLL exports we want to hook — entries dropped silently if absent.
const SGL_EXPORTS = [
    ['sgl_LoadTexture',        'cdecl_name'],   // (name, slot, flags) → texture*
    ['sgl_LoadTextureImage',   'cdecl_name'],   // (name)              → count
    ['sgl_LoadMemoryTexture',  'cdecl_name'],   // (name, mode)        → texture*
    ['sgl_LoadTextureFromMem', 'cdecl_name'],   // (name, ...)         → texture*
    ['sgl_ReLoadTexture',      'cdecl_name'],   // (name, slot, flags) → texture*
    ['sgl_ReLoadMemoryTexture','cdecl_name'],   // (name, mode)        → texture*
];

let g_mod = null;
let g_sgl = null;
let g_t0  = 0;
let g_loads = [];       // ordered load events
let g_last_load_ms = 0;
let g_main_loop_fired = false;
let g_dump_done = false;

function nowMs() { return Date.now() - g_t0; }

function safeCStr(p) {
    if (p === null || p.isNull()) return null;
    try {
        // -1 → null-terminated.  Engine filenames are short NUL-ended paths.
        const s = p.readCString();
        return (s === null || s.length === 0) ? null : s;
    } catch (e) {
        try { return '<unreadable@' + p.toString() + '>'; }
        catch (_) { return null; }
    }
}

function safeReadU32(p) {
    try { return p.readU32(); } catch (e) { return null; }
}

function readEntry(entryPtr) {
    if (entryPtr === null || entryPtr.isNull()) return null;
    return {
        vtable:      safeReadU32(entryPtr),
        texture_ptr: safeReadU32(entryPtr.add(0x04)),
        meta_base:   safeReadU32(entryPtr.add(0x0c)),
        sub_count:   safeReadU32(entryPtr.add(0x14)),
    };
}

function dumpCache(label) {
    const cache = g_mod.base.add(CACHE_RVA);
    const entriesU = safeReadU32(cache.add(0x04));
    const keysU    = safeReadU32(cache.add(0x08));
    const refsU    = safeReadU32(cache.add(0x0c));
    const count    = safeReadU32(cache.add(0x10)) || 0;

    const keys = [];
    const refs = [];
    const entries = [];
    if (keysU) {
        const kp = ptr('0x' + keysU.toString(16));
        for (let i = 0; i < count; i++) keys.push(safeReadU32(kp.add(i * 4)));
    }
    if (refsU) {
        const rp = ptr('0x' + refsU.toString(16));
        for (let i = 0; i < count; i++) refs.push(safeReadU32(rp.add(i * 4)));
    }
    if (entriesU) {
        const ep = ptr('0x' + entriesU.toString(16));
        for (let i = 0; i < count; i++) {
            const evp = safeReadU32(ep.add(i * 4));
            entries.push(evp ? readEntry(ptr('0x' + evp.toString(16))) : null);
        }
    }

    send({
        kind: 'cache_snapshot',
        label: label,
        t_ms: nowMs(),
        count: count,
        keys: keys,
        refcounts: refs,
        entries: entries,
    });
}

function recordLoad(fn, filename, extraArgs, retval) {
    const rec = {
        kind: 'load',
        t_ms: nowMs(),
        fn: fn,
        filename: filename,
        retval: retval >>> 0,
        extra: extraArgs,
    };
    g_loads.push(rec);
    g_last_load_ms = Date.now();
    send(rec);
}

function attachLoader(name, address, argShape) {
    Interceptor.attach(address, {
        onEnter: function (args) {
            // All loaders pass filename as first arg.
            this._fn       = name;
            this._filename = safeCStr(args[0]);
            this._arg1     = (name === 'sgl_LoadTexture' ||
                              name === 'sgl_ReLoadTexture')
                              ? args[1].toInt32() : null;   // slot
            this._arg2     = (name === 'sgl_LoadTexture' ||
                              name === 'sgl_ReLoadTexture')
                              ? args[2].toInt32() :
                             (name === 'sgl_LoadMemoryTexture' ||
                              name === 'sgl_ReLoadMemoryTexture')
                              ? args[1].toInt32() : null;
        },
        onLeave: function (retval) {
            recordLoad(this._fn, this._filename, {
                slot:  this._arg1,
                arg2:  this._arg2,
            }, retval.toInt32());
        },
    });
}

function attachEngineWrappers() {
    const wrapLoad = g_mod.base.add(WRAP_LOAD_RVA);
    Interceptor.attach(wrapLoad, {
        onEnter: function (args) {
            this._filename = safeCStr(args[0]);
        },
        onLeave: function (retval) {
            recordLoad('FUN_004bcb90', this._filename, {}, retval.toInt32());
        },
    });

    const wrapMem = g_mod.base.add(WRAP_MEM_RVA);
    Interceptor.attach(wrapMem, {
        onEnter: function (args) {
            this._filename = safeCStr(args[0]);
            this._mode = args[1].toInt32();
        },
        onLeave: function (retval) {
            recordLoad('FUN_004bca00', this._filename,
                       { mode: this._mode }, retval.toInt32());
        },
    });
}

function tryAttachSGL() {
    if (g_sgl) return true;
    const m = Process.findModuleByName('ddraw_Dll.dll')
           || Process.findModuleByName('ddraw_dll.dll');
    if (!m) return false;
    g_sgl = m;
    send({ kind: 'log', msg: 'SGL DLL @ ' + m.base.toString() });
    for (const [name, shape] of SGL_EXPORTS) {
        // Frida 17 removed the static Module.findExportByName form;
        // use the instance method on the resolved module.
        const addr = m.findExportByName(name);
        if (!addr) {
            send({ kind: 'log', msg: 'no export: ' + name });
            continue;
        }
        attachLoader(name, addr, shape);
        send({ kind: 'log', msg: 'hooked ' + name + ' @ ' + addr.toString() });
    }
    return true;
}

rpc.exports = {
    init: function () {
        g_mod = Process.findModuleByName('Patrician3.exe');
        if (!g_mod) {
            send({ kind: 'fatal', reason: 'Patrician3.exe not found' });
            return;
        }
        g_t0 = Date.now();
        g_last_load_ms = Date.now();
        send({ kind: 'ready', base: g_mod.base.toString() });

        attachEngineWrappers();

        // SGL DLL may not be loaded yet at agent-init time.  Try now and
        // fall back to LoadLibrary watcher.
        if (!tryAttachSGL()) {
            const k32 = Process.getModuleByName('kernel32.dll');
            ['LoadLibraryA','LoadLibraryW',
             'LoadLibraryExA','LoadLibraryExW'].forEach(function (nm) {
                const exp = k32.findExportByName(nm);
                if (!exp) return;
                Interceptor.attach(exp, {
                    onLeave: function () { tryAttachSGL(); }
                });
            });
        }

        // Snapshot the cache after the first main_loop_body call AND >=300ms
        // of no new loads.  Belt and braces — we want fill to be settled.
        const mainLoop = g_mod.base.add(MAIN_LOOP_RVA);
        Interceptor.attach(mainLoop, {
            onEnter: function () {
                if (!g_main_loop_fired) {
                    g_main_loop_fired = true;
                    send({ kind: 'main_loop_first', t_ms: nowMs() });
                    dumpCache('main_loop_first');
                }
            },
        });

        setInterval(function () {
            if (g_dump_done) return;
            if (!g_main_loop_fired) return;
            const quiet_ms = Date.now() - g_last_load_ms;
            if (quiet_ms < 300) return;
            g_dump_done = true;
            dumpCache('final');
            send({ kind: 'done' });
        }, 100);
    },
};
"""


def wslpath_w(p: Path) -> str:
    return subprocess.run(
        ["wslpath", "-w", str(p)],
        capture_output=True, text=True, check=True,
    ).stdout.strip()


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    ap.add_argument("--remote", default="cutestation.soy:27042")
    ap.add_argument("--timeout-s", type=float, default=60.0)
    ap.add_argument("--out", type=Path, default=None)
    args = ap.parse_args(argv)

    dm = frida.get_device_manager()
    try:
        device = dm.add_remote_device(args.remote)
    except frida.InvalidArgumentError:
        device = dm.get_device(args.remote)

    win_exe = wslpath_w(RETAIL_EXE)
    win_cwd = wslpath_w(ASSET_CWD)

    loads:     list[dict] = []
    snapshots: list[dict] = []
    log_lines: list[str]  = []
    done = threading.Event()

    def on_message(message, _data):
        if message.get("type") != "send":
            if message.get("type") == "error":
                print(f"[frida-error] {message}", file=sys.stderr)
            return
        p = message.get("payload") or {}
        kind = p.get("kind")
        if kind == "ready":
            print(f"[ready] base={p.get('base')}", file=sys.stderr)
        elif kind == "log":
            log_lines.append(p.get("msg", ""))
            print(f"[agent] {p.get('msg')}", file=sys.stderr)
        elif kind == "main_loop_first":
            print(f"  +{p['t_ms']:>5}ms  main_loop first", file=sys.stderr)
        elif kind == "load":
            loads.append(p)
            extra = p.get("extra") or {}
            extras = " ".join(f"{k}={v}" for k, v in extra.items() if v is not None)
            print(f"  +{p['t_ms']:>5}ms  {p['fn']:<22} "
                  f"ret={p['retval']:#010x}  {extras}  "
                  f"{p.get('filename')!r}",
                  file=sys.stderr)
        elif kind == "cache_snapshot":
            snapshots.append(p)
            print(f"  +{p['t_ms']:>5}ms  cache snapshot: {p['label']} count={p['count']}",
                  file=sys.stderr)
        elif kind == "done":
            done.set()
        elif kind == "fatal":
            print(f"[fatal] {p.get('reason')}", file=sys.stderr)
            done.set()

    pid = device.spawn([win_exe, "/nointro"], cwd=win_cwd)
    session = device.attach(pid)
    script = session.create_script(AGENT_JS)
    script.on("message", on_message)
    script.load()
    script.exports_sync.init()
    device.resume(pid)

    done.wait(timeout=args.timeout_s)

    try:
        script.unload()
        session.detach()
        device.kill(pid)
    except Exception as e:
        print(f"[teardown-warn] {e}", file=sys.stderr)

    out = {
        "loads": loads,
        "snapshots": snapshots,
        "log": log_lines,
    }
    blob = json.dumps(out, indent=2)
    if args.out:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(blob)
        print(f"wrote {args.out}  ({len(loads)} loads, "
              f"{len(snapshots)} snapshots)", file=sys.stderr)
    else:
        print(blob)
    return 0 if loads and snapshots else 1


if __name__ == "__main__":
    sys.exit(main())

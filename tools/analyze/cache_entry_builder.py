#!/usr/bin/env python3
"""
cache_entry_builder.py — identify the function that BUILDS Entry structs
for the texture-cache singleton at 0x006da820.

Background: the cache fills with 162 Entry instances during init (5
bursts, ~83 ms total window).  Each Entry has a vtable at offset 0,
texture_ptr at +0x04, meta_array at +0x0c, sub_count at +0x14.  Static
RE of the cache class found 6 methods but NONE inserts into the primary
buffer — so the Entry-builder must live OUTSIDE the cache class.

Strategy:
1. Hook `operator new` (FUN_0064f7b9) onLeave — record (retval, caller,
   size) for every heap allocation.
2. Hook sgl_LoadMemoryTexture (the SGL DLL export) onLeave — record
   (retval, caller, t_ms).
3. Poll cache.entries[] for non-NULL transitions every 1 ms during
   the early-init window.  When a slot fills, look up which recent
   operator-new return matches the Entry pointer.  That gives us the
   Entry struct's size + the caller VA of operator new = the
   Entry-builder.

Output: JSON with cache transitions, candidate Entry-builders ranked
by hit count, and a sample backtrace per builder.

Usage:
    nix develop --command python3 tools/analyze/cache_entry_builder.py \\
        --remote cutestation.soy:27042 --out runs/cache_entry_builder.json
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
import threading
from collections import Counter
from pathlib import Path

import frida

ROOT       = Path(__file__).resolve().parent.parent.parent
RETAIL_EXE = ROOT / "vendor" / "original" / "Patrician3.exe"
ASSET_CWD  = ROOT / "vendor" / "original"

AGENT_JS = r"""
const CACHE_RVA       = 0x002da820;     // texture-cache singleton
const OP_NEW_RVA      = 0x0024f7b9;     // FUN_0064f7b9 (operator new)
const ENTRY_VTABLE_VA = 0x00670b28;     // all 162 entries share this vtable
const WRAP_LMT_RVA    = 0x000bca00;     // FUN_004bca00 — sgl_LoadMemoryTexture wrapper
const WRAP_LTI_RVA    = 0x000bcb90;     // FUN_004bcb90 — sgl_LoadTextureImage wrapper

let g_mod = null;
let g_t0  = 0;
let g_recent_news = [];                 // ring buffer of recent ops
let g_max_recent = 4000;
let g_entries_seen = {};                // entry_ptr → { caller, size }
let g_loads = [];                       // SGL load events
let g_cache_transitions = [];           // count transitions
let g_done = false;

function nowMs() { return Date.now() - g_t0; }

function safeReadU32(p) {
    try { return p.readU32(); } catch (e) { return null; }
}

function classifyAddr(addr) {
    if (!g_mod) return 'unknown';
    const baseU = g_mod.base.toUInt32();
    const sizeU = g_mod.size || 0x2f9000;
    if (addr >= baseU && addr < baseU + sizeU) {
        return 'Patrician3.exe+0x' + (addr - baseU).toString(16);
    }
    return 'extern@0x' + addr.toString(16);
}

function pushNew(retval, caller, size) {
    g_recent_news.push({
        addr: retval, caller: caller, size: size, t_ms: nowMs(),
    });
    if (g_recent_news.length > g_max_recent) g_recent_news.shift();
}

function findNew(addr) {
    // Scan from newest to oldest for a match.
    for (let i = g_recent_news.length - 1; i >= 0; i--) {
        if (g_recent_news[i].addr === addr) return g_recent_news[i];
    }
    return null;
}

rpc.exports = {
    init: function () {
        g_mod = Process.findModuleByName('Patrician3.exe');
        if (!g_mod) { send({kind:'fatal', reason:'no module'}); return; }
        g_t0 = Date.now();
        send({kind:'ready', base: g_mod.base.toString()});

        // Hook operator new.
        Interceptor.attach(g_mod.base.add(OP_NEW_RVA), {
            onEnter: function () {
                this._size = this.context.esp.add(4).readU32();
                this._caller = this.context.esp.readU32();
            },
            onLeave: function (rv) {
                const retU = rv.toUInt32();
                if (retU !== 0) {
                    pushNew(retU, this._caller, this._size);
                }
            },
        });

        // Texture-load capture for the init burst.
        //
        // Two layers:
        //
        //   A. Engine-side wrappers (FUN_004bca00, FUN_004bcb90).  These
        //      are the ACTUAL load-event source: every cache-fill texture
        //      goes through one of them, and they're hookable from the
        //      moment Patrician3.exe is mapped.  No race to worry about.
        //
        //   B. SGL-DLL export hooks, kept for completeness but EXPECTED
        //      to capture nothing.  See openmare-agent.js §"SGL call
        //      trace": attaching to 171 DLL-side fn pointers via Frida's
        //      inline trampolines corrupted the SGL DLL enough that
        //      boot-init failed (2026-05-24 control run); on Frida 17
        //      they don't crash, they silently no-op.  The canonical
        //      workaround is to hook engine-side `ff 25 <slot>` thunks
        //      instead — which is what layer A does in practice for the
        //      two wrappers we care about.
        //
        // The original race ("LoadLibrary fallback missed the static-IAT
        // chain") is now also closed via the ntdll!LdrLoadDll latch
        // below — three latches in priority order:
        //   1. Synchronous check at script-init time.
        //   2. ntdll!LdrLoadDll  — catches static-IAT chains too.
        //   3. Tight 1ms setInterval poll backstop.

        // ── Layer A: engine wrappers ──────────────────────────────────
        function attachEngineWrappers() {
            function hookWrapper(rva, fnLabel, hasMode) {
                Interceptor.attach(g_mod.base.add(rva), {
                    onEnter: function () {
                        const esp = this.context.esp;
                        this._caller = esp.readU32();
                        let nameStr = null;
                        try {
                            const a0 = esp.add(4).readPointer();
                            nameStr = a0.readCString();
                        } catch (e) {}
                        this._name = nameStr;
                        this._mode = hasMode
                            ? esp.add(8).readU32() : null;
                        this._fn = fnLabel;
                    },
                    onLeave: function (rv) {
                        g_loads.push({
                            t_ms: nowMs(),
                            fn: this._fn,
                            name: this._name,
                            mode: this._mode,
                            retval: rv.toUInt32(),
                            caller: this._caller,
                            caller_cls: classifyAddr(this._caller),
                        });
                    },
                });
            }
            hookWrapper(WRAP_LMT_RVA, 'FUN_004bca00', /*hasMode=*/true);
            hookWrapper(WRAP_LTI_RVA, 'FUN_004bcb90', /*hasMode=*/false);
        }
        attachEngineWrappers();

        // ── Layer B: SGL DLL exports (race-fixed but expected no-op) ──
        // Texture-load surface of the SGL DLL.  The init-burst entry-
        // builder lives in the engine, not the SGL DLL, so it could be
        // calling any of these — we hook them all and let the data
        // tell us which (if any) drive the burst.
        const SGL_LOAD_FNS = [
            'sgl_LoadMemoryTexture',
            'sgl_LoadTexture',
            'sgl_LoadTextureFromMem',
            'sgl_LoadTextureImage',
            'sgl_ReLoadMemoryTexture',
            'sgl_ReLoadTexture',
        ];
        let g_sgl_hooked = false;
        function attachSGL(why) {
            if (g_sgl_hooked) return true;
            const m = Process.findModuleByName('ddraw_Dll.dll')
                   || Process.findModuleByName('ddraw_dll.dll');
            if (!m) return false;
            // Mark hooked BEFORE the forEach so a thrown Interceptor.attach
            // on a 1-byte-stub export (some sgl_*Load*s have a bare `ret`
            // body, same shape as sgl_Begin3D / sgl_Finish3D) doesn't
            // restart the latch loop and re-throw forever.
            g_sgl_hooked = true;
            const hooked = [];
            const skipped = [];
            SGL_LOAD_FNS.forEach(function (nm) {
                const addr = m.findExportByName(nm);
                if (!addr) { skipped.push(nm+'(no-export)'); return; }
                try {
                    Interceptor.attach(addr, {
                        onEnter: function () {
                            // arg0 is usually a name (char*) but for
                            // sgl_LoadTextureFromMem it's a memory pointer.
                            // Best-effort readCString and capture the raw
                            // arg as well.
                            const a0 = this.context.esp.add(4).readPointer();
                            let nameStr = null;
                            try { nameStr = a0.readCString(); } catch (e) {}
                            this._name = nameStr;
                            this._arg0 = a0.toUInt32();
                            this._caller = this.context.esp.readU32();
                            this._fn = nm;
                        },
                        onLeave: function (rv) {
                            g_loads.push({
                                t_ms: nowMs(),
                                fn: this._fn,
                                name: this._name,
                                arg0: this._arg0,
                                retval: rv.toUInt32(),
                                caller: this._caller,
                                caller_cls: classifyAddr(this._caller),
                            });
                        },
                    });
                    hooked.push(nm);
                } catch (e) {
                    skipped.push(nm+'@'+addr+'('+String(e).split('\n')[0]+')');
                }
            });
            send({kind:'log',
                  msg: 'attachSGL('+why+'): SGL DLL @ '+m.base+
                       ' hooked=['+hooked.join(',')+'] '+
                       'skipped=['+skipped.join(',')+']'});

            // Diagnostic: dump the engine's runtime-resolved thunk slot
            // for sgl_LoadMemoryTexture, so we can tell whether the
            // engine actually routes calls to the same address Frida
            // hooked.  Slot VAs come from tools/analyze/dump_sgl_table.py.
            // Read slowly via setInterval — the engine resolves names
            // via GetProcAddress somewhere during init; the slot may
            // be 0 until then.
            const SLOT_LMT     = ptr('0x006da990');  // sgl_LoadMemoryTexture
            const SLOT_LT      = ptr('0x006da97c');  // sgl_LoadTexture
            const SLOT_LTFM    = ptr('0x006da978');  // sgl_LoadTextureFromMem
            const SLOT_LTI     = ptr('0x006da974');  // sgl_LoadTextureImage
            const SLOT_RLT     = ptr('0x006da948');  // sgl_ReLoadTexture
            const SLOT_RLMT    = ptr('0x006da94c');  // sgl_ReLoadMemoryTexture
            const SLOT_SA      = ptr('0x006da924');  // sgl_SetArchive
            const slot_pairs = [
                ['sgl_LoadMemoryTexture',   SLOT_LMT],
                ['sgl_LoadTexture',         SLOT_LT],
                ['sgl_LoadTextureFromMem',  SLOT_LTFM],
                ['sgl_LoadTextureImage',    SLOT_LTI],
                ['sgl_ReLoadTexture',       SLOT_RLT],
                ['sgl_ReLoadMemoryTexture', SLOT_RLMT],
                ['sgl_SetArchive',          SLOT_SA],
            ];
            const slotPoll = setInterval(function () {
                let all_set = true;
                const snapshot = {};
                slot_pairs.forEach(function (p) {
                    let v;
                    try { v = p[1].readU32(); } catch (e) { v = -1; }
                    snapshot[p[0]] = v;
                    if (!v) all_set = false;
                });
                if (all_set) {
                    send({kind:'slot_snapshot', slots: snapshot});
                    clearInterval(slotPoll);
                }
            }, 5);
            // Bail out the slot poll after 5s so we always get a snapshot.
            setTimeout(function () {
                const snapshot = {};
                slot_pairs.forEach(function (p) {
                    try { snapshot[p[0]] = p[1].readU32(); }
                    catch (e) { snapshot[p[0]] = 'err:'+String(e); }
                });
                send({kind:'slot_snapshot', slots: snapshot, partial: true});
                clearInterval(slotPoll);
            }, 5000);

            return true;
        }

        if (!attachSGL('init')) {
            // Latch #2: LdrLoadDll catches static-IAT chains too.
            const ntdll = Process.getModuleByName('ntdll.dll');
            const ldrLoadDll = ntdll.findExportByName('LdrLoadDll');
            if (ldrLoadDll) {
                Interceptor.attach(ldrLoadDll, {
                    onLeave: function () { attachSGL('LdrLoadDll'); }
                });
            }
            // Latch #2b: kernel32.LoadLibrary* (legacy path, kept for
            // belt-and-braces — does no harm if LdrLoadDll already fired).
            const k32 = Process.getModuleByName('kernel32.dll');
            ['LoadLibraryA','LoadLibraryW',
             'LoadLibraryExA','LoadLibraryExW'].forEach(function (nm) {
                const exp = k32.findExportByName(nm);
                if (!exp) return;
                Interceptor.attach(exp, { onLeave: function () { attachSGL(nm); } });
            });
            // Latch #3: 1ms poll backstop.
            const poll = setInterval(function () {
                if (attachSGL('poll') || g_done) clearInterval(poll);
            }, 1);
        }

        // Poll the cache's entries[] + count.  When a new entry slot
        // appears, look up its allocator.
        const cache = g_mod.base.add(CACHE_RVA);
        const last_keys_buf = {};
        let last_count = 0;

        const poll = setInterval(function () {
            if (g_done) { clearInterval(poll); return; }
            const count = safeReadU32(cache.add(0x10)) || 0;
            const entriesU = safeReadU32(cache.add(0x04));
            if (count > last_count && entriesU) {
                const ep = ptr('0x' + entriesU.toString(16));
                for (let i = last_count; i < count; i++) {
                    const slot = safeReadU32(ep.add(i * 4));
                    if (!slot) continue;
                    if (g_entries_seen[slot]) continue;
                    const m = findNew(slot);
                    const entry_vtable = safeReadU32(ptr('0x' + slot.toString(16)));
                    const tex_ptr = safeReadU32(ptr('0x' + slot.toString(16)).add(4));
                    g_entries_seen[slot] = {
                        slot_idx: i,
                        entry_va: slot,
                        entry_vtable: entry_vtable,
                        tex_ptr: tex_ptr,
                        op_new: m,
                        t_ms: nowMs(),
                    };
                    g_cache_transitions.push(g_entries_seen[slot]);
                }
                last_count = count;
            }
        }, 1);

        // Stop after cache fill completes (count stable for >300ms past 162).
        let stable_count = 0;
        let stable_t = Date.now();
        const stopper = setInterval(function () {
            if (g_done) { clearInterval(stopper); return; }
            const count = safeReadU32(cache.add(0x10)) || 0;
            if (count === stable_count) {
                if (count > 0 && Date.now() - stable_t > 600) {
                    g_done = true;
                    send({kind: 'done', count: count, entries_seen:
                          Object.keys(g_entries_seen).length});
                    clearInterval(stopper);
                }
            } else {
                stable_count = count;
                stable_t = Date.now();
            }
        }, 100);

        // Bail-out timer.
        setTimeout(function () {
            if (!g_done) {
                g_done = true;
                send({kind: 'done', count: safeReadU32(cache.add(0x10)),
                      reason: 'timeout'});
            }
        }, 10000);
    },
    drain: function () {
        return {
            transitions: g_cache_transitions,
            loads: g_loads,
        };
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
    ap.add_argument("--timeout-s", type=float, default=30.0)
    ap.add_argument("--out", type=Path, default=None)
    args = ap.parse_args(argv)

    dm = frida.get_device_manager()
    try:
        device = dm.add_remote_device(args.remote)
    except frida.InvalidArgumentError:
        device = dm.get_device(args.remote)

    win_exe = wslpath_w(RETAIL_EXE)
    win_cwd = wslpath_w(ASSET_CWD)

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
            print(f"[agent] {p.get('msg')}", file=sys.stderr)
        elif kind == "slot_snapshot":
            partial = " (partial)" if p.get("partial") else ""
            print(f"[slots]{partial}:", file=sys.stderr)
            for name, val in p["slots"].items():
                if isinstance(val, int):
                    print(f"  {name:32s} = 0x{val:08x}", file=sys.stderr)
                else:
                    print(f"  {name:32s} = {val}", file=sys.stderr)
        elif kind == "done":
            print(f"[done] count={p.get('count')} entries_seen={p.get('entries_seen')}"
                  f" reason={p.get('reason', 'natural')}", file=sys.stderr)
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

    findings: dict = {}
    try:
        findings = script.exports_sync.drain()
    except Exception as e:
        print(f"[drain-warn] {e}", file=sys.stderr)

    try:
        script.unload()
        session.detach()
        device.kill(pid)
    except Exception as e:
        print(f"[teardown-warn] {e}", file=sys.stderr)

    transitions = findings.get("transitions", [])
    loads = findings.get("loads", [])

    print(f"\n=== {len(transitions)} cache-entry transitions ===",
          file=sys.stderr)
    fn_counts = Counter(l.get("fn", "?") for l in loads)
    print(f"=== {len(loads)} SGL texture-load calls "
          f"({dict(fn_counts)}) ===", file=sys.stderr)

    # Rank by operator-new caller — the Entry-builder shows up here.
    new_callers = Counter()
    new_size_by_caller = {}
    for t in transitions:
        m = t.get("op_new")
        if not m:
            continue
        c = m["caller"]
        new_callers[c] += 1
        new_size_by_caller.setdefault(c, set()).add(m["size"])
    print(f"\nTop operator-new callers that produced Entry pointers:",
          file=sys.stderr)
    base_u = 0x00400000
    for c, n in new_callers.most_common(10):
        sizes = sorted(new_size_by_caller.get(c, set()))
        print(f"  caller=Patrician3.exe+0x{c - base_u:x} (VA=0x{c:x})"
              f" hits={n} entry_sizes={sizes}", file=sys.stderr)

    # Distribution of SGL texture-load callers, broken out per function.
    by_fn_caller: dict[str, Counter] = {}
    for l in loads:
        fn = l.get("fn", "?")
        by_fn_caller.setdefault(fn, Counter())[l.get("caller_cls", "?")] += 1
    for fn, ctr in by_fn_caller.items():
        print(f"\nTop {fn} callers:", file=sys.stderr)
        for c, n in ctr.most_common(10):
            print(f"  {c}: {n}", file=sys.stderr)
    if not by_fn_caller:
        print(f"\n(no SGL texture-load calls captured — entries built "
              "outside the SGL DLL's *Load* surface)", file=sys.stderr)

    # Show transitions per ~ms window (the 5-burst evidence).
    if transitions:
        windows: dict[int, int] = {}
        for t in transitions:
            w = int(t["t_ms"] // 10) * 10
            windows[w] = windows.get(w, 0) + 1
        print(f"\nEntry-add density (10ms windows):", file=sys.stderr)
        for w in sorted(windows):
            bar = "█" * windows[w]
            print(f"  +{w:>5}ms: {windows[w]:>3} {bar}", file=sys.stderr)

    if args.out:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(json.dumps(findings, indent=2))
        print(f"\nwrote {args.out}", file=sys.stderr)
    return 0 if transitions else 1


if __name__ == "__main__":
    sys.exit(main())

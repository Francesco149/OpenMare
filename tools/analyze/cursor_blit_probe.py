#!/usr/bin/env python3
"""
cursor_blit_probe.py — dump the SGL DLL blit-worker state at the feather-cursor
blit, for BOTH retail and the OpenMare drop-in, so the two can be diffed.

The blit worker is FUN_05014740 (ddraw_Dll.dll, image base 0x05000000 →
RVA 0x14740).  Per docs/decompiled-sgl/by-address/5014740.c:
    - source texture = global DAT_0506e980  (RVA 0x6e980)
        +0x20 u16 width, +0x22 u16 height, +0x28 pitch, +0x37 blend byte
    - dest surface   = ECX (__thiscall this)
        +0x34 byte format flags (&0x20 = 8bpp palettized, clear = 32bpp),
        +0x24 dword, vtable[0]
    - DAT_0508d085   = copied source blend byte (RVA 0x8d085)

We filter to the cursor blit by source dims == 40x40 (feder0003.tga).

Usage:
    nix develop --command python3 tools/analyze/cursor_blit_probe.py --target retail
    nix develop --command python3 tools/analyze/cursor_blit_probe.py --target dropin
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
import threading
import time
from pathlib import Path

import frida

ROOT       = Path(__file__).resolve().parent.parent.parent
RETAIL_EXE = ROOT / "vendor" / "original" / "Patrician3.exe"
RETAIL_CWD = ROOT / "vendor" / "original"
DROPIN_EXE = ROOT / "build" / "openmare-debug.exe"
DROPIN_CWD = ROOT / "vendor" / "original"   # needs the game assets/CPRs on cwd

# Proven M0b force-windowed prologue (from force_windowed.py) — keeps retail
# in an 806x629 window instead of an exclusive-fullscreen display takeover.
WINDOWED_JS = r"""
const W=800, H=600, CW=806, CH=629, DESKW=1920, DESKH=1080;
function fromDDraw(ctx){
  return Thread.backtrace(ctx, Backtracer.ACCURATE).slice(0,4)
    .some(a=>{const m=Process.findModuleByAddress(a); return m && /ddraw\.dll/i.test(m.name);});
}
const u = Process.getModuleByName('user32.dll');
const WANT_STYLE = 0x10C80000;
Interceptor.attach(u.findExportByName('SetWindowLongA'), { onEnter(a){
  if (a[1].toInt32() === -16 && fromDDraw(this.context)) a[2] = ptr(WANT_STYLE);
}});
Interceptor.attach(u.findExportByName('SetWindowPos'), { onEnter(a){
  const cx=a[4].toInt32(), cy=a[5].toInt32();
  if (fromDDraw(this.context) && (cx>1000 || cy>800)) {
    a[2]=ptr(((DESKW-CW)/2)|0); a[3]=ptr(((DESKH-CH)/2)|0); a[4]=ptr(CW); a[5]=ptr(CH);
  }
}});
function patchPP(pp){ if (pp.isNull()) return; pp.writeU32(W); pp.add(4).writeU32(H);
  pp.add(0x20).writeU32(1); pp.add(0x30).writeU32(0); }
const seen = new Set();
function attachOnce(fn, cbs){ const k=fn.toString(); if(seen.has(k))return; seen.add(k); Interceptor.attach(fn,cbs); }
function hookDevice(dptr){ if(dptr.isNull())return; const vt=dptr.readPointer();
  attachOnce(vt.add(0x40).readPointer(), {onEnter(a){ patchPP(a[1]); }}); }
let d3dHooked=false;
function hookD3D(){ if(d3dHooked)return true; const m=Process.findModuleByName('d3d9.dll'); if(!m)return false;
  d3dHooked=true;
  Interceptor.attach(m.findExportByName('Direct3DCreate9'), { onLeave(r){ if(r.isNull())return;
    const vt=r.readPointer();
    attachOnce(vt.add(0x40).readPointer(), { onEnter(a){ patchPP(a[5]); this.ppRet=a[6]; },
      onLeave(){ try{ if(this.ppRet && !this.ppRet.isNull()) hookDevice(this.ppRet.readPointer()); }catch(e){} } });
  }}); return true; }
if(!hookD3D()){ const k=Process.getModuleByName('kernel32.dll');
  ['LoadLibraryA','LoadLibraryW','LoadLibraryExA','LoadLibraryExW'].forEach(function(n){
    const e=k.findExportByName(n); if(e) Interceptor.attach(e, { onLeave(){ hookD3D(); } }); }); }
send({kind:'log', msg:'[force_windowed] hooks installed'});
"""

AGENT_JS = r"""
const BLIT_RVA   = 0x14740;     // FUN_05014740 (DLL image base 0x05000000)
const SRC_RVA    = 0x6e980;     // DAT_0506e980 — active source texture ptr
const DSTBLEND   = 0x8d085;     // DAT_0508d085 — copied blend byte
let g_sgl = null;
let g_hits = 0;
 let g_loose = false;
const MAX_HITS = 3;

function hex(buf) {
    const b = new Uint8Array(buf);
    let s = '';
    for (let i = 0; i < b.length; i++) {
        s += ('0' + b[i].toString(16)).slice(-2);
        if ((i & 15) === 15) s += '\n';
        else if ((i & 3) === 3) s += ' ';
    }
    return s;
}

const rpc_exports = {
    init: function (loose) {
        g_loose = !!loose;
        let tries = 0;
        const arm = function () {
            g_sgl = Process.findModuleByName('ddraw_Dll.dll')
                 || Process.findModuleByName('ddraw_dll.dll');
            if (!g_sgl) {
                if (tries++ < 200) { setTimeout(arm, 50); return; }
                send({kind:'fatal', reason:'ddraw_Dll.dll not loaded'});
                return;
            }
            send({kind:'log', msg:'SGL DLL @ ' + g_sgl.base});
            const blit = g_sgl.base.add(BLIT_RVA);
            const srcGlobal = g_sgl.base.add(SRC_RVA);
            const blendGlobal = g_sgl.base.add(DSTBLEND);
            let g_calls = 0;
            Interceptor.attach(blit, {
                onEnter: function (args) {
                    if (g_hits >= MAX_HITS) return;
                    let src;
                    try { src = srcGlobal.readPointer(); } catch (e) { return; }
                    let w = -1, h = -1;
                    if (!src.isNull()) {
                        try { w = src.add(0x20).readU16(); h = src.add(0x22).readU16(); } catch(e){}
                    }
                    if (g_loose && g_calls < 25) {
                        g_calls++;
                        send({kind:'log', msg:'blit call #'+g_calls+' src='+src+' dims='+w+'x'+h+' ecx='+this.context.ecx});
                        return;
                    }
                    if (src.isNull()) return;
                    if (w !== 40 || h !== 40) return;   // not the cursor
                    g_hits++;
                    const dst = this.context.ecx;
                    const rec = { kind:'blit', hit:g_hits, src:src.toString(), dst:dst.toString() };
                    try { rec.src_hex = hex(src.readByteArray(0x40)); } catch(e){ rec.src_hex='?'; }
                    try { rec.dst_hex = hex(dst.readByteArray(0x60)); } catch(e){ rec.dst_hex='?'; }
                    try { rec.src_blend_37 = src.add(0x37).readU8(); } catch(e){}
                    try { rec.src_pitch_28 = src.add(0x28).readU32(); } catch(e){}
                    try { rec.dst_fmt_34 = dst.add(0x34).readU8(); } catch(e){}
                    try { rec.dst_24 = dst.add(0x24).readU32(); } catch(e){}
                    try { rec.dst_vtable = dst.readPointer().toString(); } catch(e){}
                    try { rec.blend_global_8d085 = blendGlobal.readU8(); } catch(e){}
                    send(rec);
                    if (g_hits >= MAX_HITS) send({kind:'done'});
                },
            });
            send({kind:'ready'});
        };
        arm();
    },
};
rpc.exports = rpc_exports;
"""


def wslpath_w(p: Path) -> str:
    return subprocess.run(["wslpath", "-w", str(p)],
                          capture_output=True, text=True, check=True).stdout.strip()


def main(argv=None) -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--target", choices=["retail", "dropin"], required=True)
    ap.add_argument("--remote", default="cutestation.soy:27042")
    ap.add_argument("--timeout-s", type=float, default=40.0)
    ap.add_argument("--extra", default="", help="extra child args (dropin)")
    ap.add_argument("--loose", action="store_true", help="log first N raw blit calls")
    args = ap.parse_args(argv)

    if args.target == "retail":
        exe, cwd, argv_child = RETAIL_EXE, RETAIL_CWD, [None, "/nointro"]
    else:
        exe, cwd, argv_child = DROPIN_EXE, DROPIN_CWD, [None, "--hide-window", "--frames", "200", "--mouse", "600,300"]

    dm = frida.get_device_manager()
    try:
        device = dm.add_remote_device(args.remote)
    except frida.InvalidArgumentError:
        device = dm.get_device(args.remote)

    win_exe = wslpath_w(exe)
    win_cwd = wslpath_w(cwd)
    argv_child[0] = win_exe
    if args.extra:
        argv_child += args.extra.split()

    recs: list[dict] = []
    done = threading.Event()

    def on_message(message, _data):
        if message.get("type") == "error":
            print(f"[frida-error] {message}", file=sys.stderr); return
        if message.get("type") != "send":
            return
        p = message.get("payload") or {}
        k = p.get("kind")
        if k == "ready":
            print("[ready] hook armed", file=sys.stderr)
        elif k == "log":
            print(f"[agent] {p.get('msg')}", file=sys.stderr)
        elif k == "fatal":
            print(f"[fatal] {p.get('reason')}", file=sys.stderr); done.set()
        elif k == "blit":
            recs.append(p)
            print(f"\n=== cursor blit hit #{p['hit']}  src={p['src']} dst={p['dst']} ===", file=sys.stderr)
            print(f"  src +0x37 blend = {p.get('src_blend_37')}   src pitch+0x28 = {p.get('src_pitch_28')}", file=sys.stderr)
            print(f"  dst +0x34 fmt   = {p.get('dst_fmt_34')} (&0x20={ (p.get('dst_fmt_34') or 0) & 0x20 })   dst +0x24 = {p.get('dst_24')}", file=sys.stderr)
            print(f"  dst vtable      = {p.get('dst_vtable')}", file=sys.stderr)
            print(f"  DAT_0508d085    = {p.get('blend_global_8d085')}", file=sys.stderr)
            print(f"  src[0x00..0x40]:\n{p.get('src_hex')}", file=sys.stderr)
            print(f"  dst[0x00..0x60]:\n{p.get('dst_hex')}", file=sys.stderr)
        elif k == "done":
            done.set()

    pid = device.spawn(argv_child, cwd=win_cwd)
    session = device.attach(pid)
    agent = (WINDOWED_JS + AGENT_JS) if args.target == "retail" else AGENT_JS
    script = session.create_script(agent)
    script.on("message", on_message)
    script.load()
    script.exports_sync.init(args.loose)
    device.resume(pid)
    done.wait(timeout=args.timeout_s)
    try:
        script.unload(); session.detach(); device.kill(pid)
    except Exception as e:
        print(f"[teardown-warn] {e}", file=sys.stderr)

    print("\n" + json.dumps({"target": args.target, "recs": recs}, indent=2))
    return 0 if recs else 1


if __name__ == "__main__":
    sys.exit(main())

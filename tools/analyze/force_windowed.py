#!/usr/bin/env python3
"""
force_windowed.py — run the OpenMare drop-in in a true 1:1 800x600 window
by overriding the GOG ddraw.dll wrapper at runtime (Frida).

This is the **proven M0b recipe** (user-confirmed: perfect 800x600 window,
background 1:1). See docs/findings/gog-ddraw-wrapper.md.  The GOG wrapper
forces the game window to a borderless desktop-size WS_POPUP *and* makes a
desktop-size D3D9 swapchain, so a true small window needs TWO overrides:

  1. Window  — intercept the wrapper's own user32!SetWindowLongA /
     SetWindowPos calls and rewrite the style to WS_CAPTION and the size
     to an 800x600 client.
  2. Swapchain — intercept d3d9!Direct3DCreate9 -> IDirect3D9::CreateDevice
     (and IDirect3DDevice9::Reset) and rewrite D3DPRESENT_PARAMETERS
     BackBufferWidth/Height to 800x600 (Windowed is already 1; only the
     size is wrong).

This is a *dev/visual aid* and the reference for the eventual in-process
implementation in src/ (an inline/IAT hook of the same three calls — the
wrapper, not us, issues them).  It runs the drop-in VISIBLE.

Usage:
    nix develop --command python3 tools/analyze/force_windowed.py
    nix develop --command python3 tools/analyze/force_windowed.py --frames 0 --timeout-s 60
"""
from __future__ import annotations

import argparse
import shutil
import subprocess
import sys
import threading
from pathlib import Path

import frida

ROOT       = Path(__file__).resolve().parent.parent.parent
DROPIN_EXE = ROOT / "build"  / "openmare-debug.exe"
ASSET_CWD  = ROOT / "vendor" / "original"   # symlink -> real game dir (C:\...)

# Client 800x600 + caption/frame insets on a typical 1080p desktop.  806x629
# matches the uxtheme-placed frame we observed; the exact inset is cosmetic.
AGENT_JS = r"""
const W=800, H=600, CW=806, CH=629, DESKW=1920, DESKH=1080;
function fromDDraw(ctx){
  return Thread.backtrace(ctx, Backtracer.ACCURATE).slice(0,4)
    .some(a=>{const m=Process.findModuleByAddress(a); return m && /ddraw\.dll/i.test(m.name);});
}

// (1) window override — the wrapper's SetWindowLongA(WS_POPUP)/SetWindowPos(desktop)
const u = Process.getModuleByName('user32.dll');
const WANT_STYLE = 0x10C80000;  // WS_CAPTION|WS_SYSMENU|WS_VISIBLE
Interceptor.attach(u.findExportByName('SetWindowLongA'), { onEnter(a){
  if (a[1].toInt32() === -16 /*GWL_STYLE*/ && fromDDraw(this.context)) a[2] = ptr(WANT_STYLE);
}});
Interceptor.attach(u.findExportByName('SetWindowPos'), { onEnter(a){
  const cx=a[4].toInt32(), cy=a[5].toInt32();
  if (fromDDraw(this.context) && (cx>1000 || cy>800)) {
    a[2]=ptr(((DESKW-CW)/2)|0); a[3]=ptr(((DESKH-CH)/2)|0); a[4]=ptr(CW); a[5]=ptr(CH);
  }
}});

// (2) swapchain override — D3DPRESENT_PARAMETERS BackBufferWidth/Height
function patchPP(pp, tag){
  if (pp.isNull()) return;
  send({s: tag+' present-params '+pp.readU32()+'x'+pp.add(4).readU32()+' -> '+W+'x'+H});
  pp.writeU32(W); pp.add(4).writeU32(H);   // BackBufferWidth/Height
  pp.add(0x20).writeU32(1);                // Windowed = TRUE
  pp.add(0x30).writeU32(0);                // FullScreen_RefreshRateInHz = 0 (windowed)
}
const seen = new Set();
function attachOnce(fn, cbs, label){
  const k = fn.toString(); if (seen.has(k)) return; seen.add(k);
  Interceptor.attach(fn, cbs); send({s:'hooked '+label});
}
function hookDevice(dptr){
  if (dptr.isNull()) return;
  const vt = dptr.readPointer();
  attachOnce(vt.add(0x40).readPointer(),  // IDirect3DDevice9::Reset
             {onEnter(a){ patchPP(a[1], 'Device::Reset'); }}, 'IDirect3DDevice9::Reset');
}
let d3dHooked = false;
function hookD3D(){
  if (d3dHooked) return true;
  const m = Process.findModuleByName('d3d9.dll'); if (!m) return false;
  d3dHooked = true;
  Interceptor.attach(m.findExportByName('Direct3DCreate9'), { onLeave(r){
    if (r.isNull()) return;
    const vt = r.readPointer();
    attachOnce(vt.add(0x40).readPointer(), {   // IDirect3D9::CreateDevice
      onEnter(a){ patchPP(a[5], 'CreateDevice'); this.ppRet = a[6]; },
      onLeave(){ try { if (this.ppRet && !this.ppRet.isNull()) hookDevice(this.ppRet.readPointer()); } catch(e){} }
    }, 'IDirect3D9::CreateDevice');
  }});
  send({s:'hooked Direct3DCreate9'});
  return true;
}
if (!hookD3D()) {
  const k = Process.getModuleByName('kernel32.dll');
  ['LoadLibraryA','LoadLibraryW','LoadLibraryExA','LoadLibraryExW'].forEach(function(n){
    const e = k.findExportByName(n); if (e) Interceptor.attach(e, { onLeave(){ hookD3D(); } });
  });
}
send({s:'[force_windowed] hooks installed'});
"""


def wslpath_w(p: Path) -> str:
    return subprocess.run(["wslpath", "-w", str(p)],
                          capture_output=True, text=True, check=True).stdout.strip()


def main(argv=None) -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--remote", default="cutestation.soy:27042")
    ap.add_argument("--frames", type=int, default=700,
                    help="drop-in --frames (0 = run until timeout)")
    ap.add_argument("--timeout-s", type=float, default=14.0)
    args = ap.parse_args(argv)

    dm = frida.get_device_manager()
    try:
        device = dm.add_remote_device(args.remote)
    except frida.InvalidArgumentError:
        device = dm.get_device(args.remote)

    staged = ASSET_CWD / "openmare-probe.exe"
    shutil.copy2(DROPIN_EXE, staged)
    win_exe = wslpath_w(staged)
    win_cwd = wslpath_w(ASSET_CWD)

    def on_output(_pid, fd, data):
        for ln in data.decode("utf-8", "replace").splitlines():
            if ln.strip():
                print(f"[child fd{fd}] {ln}", file=sys.stderr)

    def on_message(message, _data):
        if message.get("type") == "send":
            print(message["payload"].get("s"), file=sys.stderr)
        elif message.get("type") == "error":
            print(f"[frida-error] {message.get('description')}", file=sys.stderr)

    device.on("output", on_output)
    # --frames 0 means run-forever; the drop-in treats 0 as "until WM_QUIT".
    target_args = ["--allow-multi"]
    if args.frames:
        target_args += ["--frames", str(args.frames)]
    # NB: console-subsystem mingw exe needs stdio='pipe' under frida spawn.
    pid = device.spawn([win_exe, *target_args], cwd=win_cwd, stdio="pipe")
    session = device.attach(pid)
    script = session.create_script(AGENT_JS)
    script.on("message", on_message)
    script.load()
    device.resume(pid)
    print(f"[force_windowed] running {args.timeout_s}s — watch the screen", file=sys.stderr)
    threading.Event().wait(timeout=args.timeout_s)
    try:
        script.unload(); session.detach(); device.kill(pid)
    except Exception as e:
        print(f"[teardown-warn] {e}", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())

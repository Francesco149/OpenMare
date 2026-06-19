#!/usr/bin/env python3
"""blit_source_probe.py — resolve the 565 'OPEN puzzle' (findings/render-565-quantization.md).

Spawns the PORT (openmare-debug.exe --render-town) under frida and hooks the SGL
blit worker FUN_05014050 (ddraw_Dll.dll RVA 0x14050). At each of the first few
blits it dumps the actual blit-source the kernel reads — answering whether the
source is 1-byte palettized or 32-bit, and 565 or 888:

  blend=[0x508d085]  src=[0x506e980]  src.bpp(+0x24) src.flags(+0x34) src.+0x37
  blitbuf=[0x508d024]  first 16 bytes  | palette=[0x508d034]  first 4 ARGB

Safe: port only, no retail replay. Throwaway probe (staged exe auto-removed).
"""
import frida, sys, time, shutil, subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PORT_EXE = ROOT / "build/openmare-debug.exe"
GAME = Path("/mnt/c/GOG Games/Patrician 3")
REMOTE = "cutestation.soy:27042"

def winpath(p): return subprocess.run(["wslpath","-w",str(p)],capture_output=True,text=True,check=True).stdout.strip()

JS = r"""
const RVA_WORKER = 0x14050;      // FUN_05014050
const G_BLEND = 0x8d085, G_SRC = 0x6e980, G_BLITBUF = 0x8d024, G_PAL = 0x8d034;
let base = null, n = 0;
function hook() {
  const m = Process.findModuleByName("ddraw_Dll.dll");
  if (!m) return false;
  base = m.base;
  Interceptor.attach(base.add(RVA_WORKER), { onEnter() {
    if (n >= 24) return;
    try {
      const blend = base.add(G_BLEND).readU8();
      const src = base.add(G_SRC).readPointer();
      let bpp=-1, flags=0, b37=0, w=0, h=0;
      if (!src.isNull()) {
        bpp = src.add(0x24).readU8(); flags = src.add(0x34).readU32();
        b37 = src.add(0x37).readU8(); w = src.add(0x20).readU16(); h = src.add(0x22).readU16();
      }
      const blit = base.add(G_BLITBUF).readPointer();
      let bytes = "";
      if (!blit.isNull()) { const a = blit.readByteArray(16); bytes = Array.from(new Uint8Array(a)).map(x=>("0"+x.toString(16)).slice(-2)).join(" "); }
      const palp = base.add(G_PAL).readPointer();
      let pal = "";
      if (!palp.isNull() && palp.compare(ptr(0x10000))>0) { for (let i=0;i<4;i++) pal += "0x"+("00000000"+palp.add(i*4).readU32().toString(16)).slice(-8)+" "; }
      send({k:"blit", i:n, blend, bpp, flags:"0x"+flags.toString(16), b37, w, h, blit:blit.toString(), bytes, pal});
      n++;
    } catch(e) { send({k:"err", e:String(e)}); }
  }});
  send({k:"hooked", base: base.toString()});
  return true;
}
if (!hook()) {   // ddraw_Dll.dll not mapped yet at script load — poll for it
  const iv = setInterval(()=>{ if (hook()) clearInterval(iv); }, 50);
}
"""

def main():
    stage = GAME / "openmare-probe.exe"
    shutil.copy2(PORT_EXE, stage)
    dm = frida.get_device_manager()
    try: dev = dm.add_remote_device(REMOTE)
    except frida.InvalidArgumentError: dev = dm.get_device(REMOTE)
    msgs = []
    try:
        pid = dev.spawn([winpath(stage), "--render-town", "--hide-window", "--frames", "90"], cwd=winpath(GAME))
        s = dev.attach(pid)
        scr = s.create_script(JS)
        scr.on("message", lambda m,d: msgs.append(m.get("payload") or m))
        scr.load()
        dev.resume(pid)
        t0 = time.monotonic()
        while time.monotonic()-t0 < 40:
            time.sleep(0.5)
            if sum(1 for x in msgs if isinstance(x,dict) and x.get("k")=="blit") >= 24: break
        try: dev.kill(pid)
        except Exception: pass
    finally:
        for _ in range(40):
            try: stage.unlink(missing_ok=True); break
            except OSError: time.sleep(0.25)
    for m in msgs:
        if not isinstance(m,dict): print(m); continue
        if m.get("k")=="hooked": print(f"[hooked] base={m['base']}")
        elif m.get("k")=="err": print(f"[err] {m['e']}")
        elif m.get("k")=="blit":
            key=(m['bpp'],m['flags'],m['w'],m['h'])
            tag=" <-- TERRAIN?" if (m['bpp']==1 and (int(m['flags'],16)&7)==7) else ""
            print(f"[{m['i']:2}] blend={m['blend']} bpp={m['bpp']} flags={m['flags']} +0x37={m['b37']} {m['w']}x{m['h']}{tag}")
            print(f"      blitbuf={m['blit']}  bytes: {m['bytes']}")
            print(f"      palette: {m['pal']}")
    if not any(isinstance(x,dict) and x.get('k')=='blit' for x in msgs):
        print("[no blits captured] msgs:", msgs[:6])

if __name__=="__main__": main()

#!/usr/bin/env python3
"""blit_source_probe.py — RESOLVED the port-wide 565 (findings/render-565-quantization.md).

Spawns the PORT (openmare-debug.exe --render-town) under frida and hooks the SGL
non-stretch blit dispatch (`jmp [eax*4+0x501449c]`, RVA 0x14219). Per blit it
logs the switch CASE + the source the kernel reads, and one-shot the two key
surface formats. Findings (pm69):

  • terrain blits are case 12 (palettized; the +11 offset = `[0x508d034]` palette
    non-null), source = 1-byte indices, palette = 888 → kernel `0x508e12b` writes
    `palette[index]` as a 32-bit dword. The 2D render is 888-FAITHFUL.
  • DEST secondary (`DAT_0506e984`, the 2D render target): bpp=4 (32-bit).
  • BACK_BUFFER (`*(DAT_05080b3c)+0x6c`, the grab/present source): bpp=2 (16-bit)
    — THIS is the 565. The "565 render gap" is the back_buffer, not the render.

Safe: port only, no retail replay. Throwaway probe (staged exe auto-removed).
Runs are timing-flaky (sometimes only the first blit); re-run if no [DEST] line.
"""
import frida, sys, time, shutil, subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PORT_EXE = ROOT / "build/openmare-debug.exe"
GAME = Path("/mnt/c/GOG Games/Patrician 3")
REMOTE = "cutestation.soy:27042"

def winpath(p): return subprocess.run(["wslpath","-w",str(p)],capture_output=True,text=True,check=True).stdout.strip()

JS = r"""
const RVA_DISP = 0x14219;      // non-stretch switch jmp [eax*4 + 0x501449c] -> 0x508d4xx kernels
const G_BLEND = 0x8d085, G_SRC = 0x6e980, G_BLITBUF = 0x8d024, G_PAL = 0x8d034;
let base = null, n = 0;
function hook() {
  const m = Process.findModuleByName("ddraw_Dll.dll");
  if (!m) return false;
  base = m.base;
  Interceptor.attach(base.add(RVA_DISP), { onEnter(args) {
    if (n >= 24) return;
    try {
      const kase = this.context.eax.toInt32();   // switch index → case handler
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
      send({k:"blit", i:n, kase, blend, bpp, flags:"0x"+flags.toString(16), b37, w, h, blit:blit.toString(), bytes, pal});
      n++;
      if (n === 1) {  // one-shot: the ACTIVE DEST (secondary, the 2D RENDER target)
        const dst = base.add(0x6e984).readPointer();   // DAT_0506e984 active dest
        const dbpp = dst.add(0x24).readU8(), dbuf = dst.add(0x18).readPointer();
        const dstr = dst.add(0x28).readU32(), dw = dst.add(0x20).readU16(), dh = dst.add(0x22).readU16();
        let n565=0, ntot=0;
        if (!dbuf.isNull() && dbpp===4) {   // sample the just-rendered top-left terrain (0..120)
          for (let y=4; y<120; y+=5) for (let x=4; x<120; x+=5) {
            const p = dbuf.add(y*dstr + x*4).readU32();
            const r=(p>>16)&0xff,g=(p>>8)&0xff,b=p&0xff;
            if ((r&7)===0 && (g&3)===0 && (b&7)===0) n565++; ntot++;
          }
        }
        // the GRAB target = *(DAT_05080b3c)+0x6c (back_buffer) — is the PRESENT path 16-bit?
        let bbpp=-1, bw=0, bh=0;
        try { const scr = base.add(0x80b3c).readPointer();
              const bb = scr.add(0x6c).readPointer();
              bbpp = bb.add(0x24).readU8(); bw = bb.add(0x20).readU16(); bh = bb.add(0x22).readU16();
        } catch(e) {}
        send({k:"dest", dbpp, dw, dh, dstr, n565, ntot, bbpp, bw, bh});
      }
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
        elif m.get('k')=='dest': print(f"[DEST secondary] bpp={m['dbpp']} {m['dw']}x{m['dh']} stride={m['dstr']}  topleft-terrain 565sig={100*m['n565']/max(1,m['ntot']):.1f}% (n={m['ntot']})  ||  BACK_BUFFER bpp={m.get('bbpp')} {m.get('bw')}x{m.get('bh')}")
        elif m.get("k")=="blit":
            key=(m['bpp'],m['flags'],m['w'],m['h'])
            tag=" <-- TERRAIN?" if (m['bpp']==1 and (int(m['flags'],16)&7)==7) else ""
            print(f"[{m['i']:2}] case={m.get('kase')} blend={m['blend']} bpp={m['bpp']} flags={m['flags']} +0x37={m['b37']} {m['w']}x{m['h']}{tag}")
            print(f"      blitbuf={m['blit']}  bytes: {m['bytes']}")
            print(f"      palette: {m['pal']}")
    if not any(isinstance(x,dict) and x.get('k')=='blit' for x in msgs):
        print("[no blits captured] msgs:", msgs[:6])

if __name__=="__main__": main()

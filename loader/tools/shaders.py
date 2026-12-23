#!/usr/bin/env python3
"""shaders.py: display/present.hlsl and mirror.hlsl -> display/shaders.h (bytecode, in git), with the d3dcompiler_47.dll of wine.  Only after a change of the shader.

  nix develop --command python3 loader/tools/shaders.py"""
import os
import subprocess
import tempfile

D = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "display"))
C = r"""
#include <windows.h>
#include <d3dcompiler.h>
#include <stdio.h>
int main(int n, char **a) {
    static char src[65536]; ID3DBlob *b = NULL, *e = NULL; (void)n;
    FILE *f = fopen(a[1], "rb"); size_t k = fread(src, 1, sizeof src, f); fclose(f);
    if (D3DCompile(src, k, NULL, NULL, NULL, a[2], a[3], D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &b, &e) < 0) { fprintf(stderr, "%s", e ? (char *)e->lpVtbl->GetBufferPointer(e) : "?"); return 1; }
    f = fopen(a[4], "wb"); fwrite(b->lpVtbl->GetBufferPointer(b), 1, b->lpVtbl->GetBufferSize(b), f); fclose(f); return 0;
}"""

with tempfile.TemporaryDirectory() as t:
    open(f"{t}/c.c", "w").write(C)
    subprocess.run(["i686-w64-mingw32-gcc", "-DCOBJMACROS", f"{t}/c.c", "-o", f"{t}/c.exe", "-static", "-ld3dcompiler_47"], check=True)
    out = "/* made by tools/shaders.py from present.hlsl and mirror.hlsl */\n"
    e = {k: v for k, v in os.environ.items() if k not in ("DISPLAY", "WAYLAND_DISPLAY")}
    e.update(WINEPREFIX=os.environ.get("OM_SHADER_PREFIX", f"{t}/prefix"), WINEDEBUG="-all", WINEDLLOVERRIDES="mscoree,mshtml,winemenubuilder.exe=")
    for src, fn, prof in (("present", "vs", "vs_4_0"), ("present", "ps", "ps_4_0"), ("mirror", "draw", "cs_5_0"), ("mirror", "show", "cs_5_0"), ("mirror", "enlarge", "cs_5_0"), ("mirror", "check", "cs_5_0")):
        subprocess.run(["wine", "c.exe", "Z:" + D + f"/{src}.hlsl", fn, prof, fn + ".bin"], cwd=t, env=e, check=True)
        b = open(f"{t}/{fn}.bin", "rb").read()
        out += f"static const unsigned char {fn}_code[{len(b)}] = {{\n" + "".join("    " + ",".join(map(str, b[i:i + 40])) + ",\n" for i in range(0, len(b), 40)) + "};\n"
    subprocess.run(["wineserver", "-k"], env=e)
open(f"{D}/shaders.h", "w").write(out)
print("shaders.h:", len(out))

#!/usr/bin/env python3
"""win.py — openmare-standalone.exe on the Windows box, beside a copy of the game of its own (C:\\om-rhost\\product, made from rhost's pristine one).

  python3 tools/product/win.py --next   stage into C:\\om-rhost\\product-next and check there: hashes, image, audit (no window, any session)
  python3 tools/product/win.py          the same into C:\\om-rhost\\product, which the owner may be playing: ask first
Then, at the box or over remote desktop, for the live test: C:\\om-rhost\\product\\openmare-standalone.exe   (log: openmare-standalone\\openmare.log there)
Nothing is started on the desktop from here.  Refuses below 8 GB free on C:."""
import os
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "tools", "rhost"))
import rhost  # noqa: E402

D = rhost.WROOT + ("\\product-next" if "--next" in sys.argv else "\\product")

if __name__ == "__main__":
    free = float(rhost.ssh_win("[math]::Round((Get-PSDrive C).Free / 1GB, 1).ToString([cultureinfo]::InvariantCulture); exit 0").strip())
    if free < 8:
        rhost.disk_refuse("win", "C:", free, 8)
        raise SystemExit(75)
    rhost.ssh_win(f"robocopy {rhost.WROOT}\\game {D} /E /XO /NFL /NDL /NJH /NJS | Out-Null; exit 0")
    rhost.scp(os.path.join(rhost.BUILD, "openmare-standalone.exe"), f"{rhost.WIN}:" + D.replace("\\", "/") + "/openmare-standalone.exe")
    print(rhost.ssh_win(f"$p = Start-Process -FilePath {D}\\openmare-standalone.exe -ArgumentList '--check','--no-box' -WorkingDirectory {D} -PassThru; "
                        f"if (-not $p.WaitForExit(120000)) {{ $p.Kill(); 'the check hung' }}; "
                        f"Get-Content {D}\\openmare-standalone\\openmare.log; Select-String -Path {D}\\openmare-standalone\\standalone_audit.txt -Pattern '^(verdict|process|identical|executable)' | ForEach-Object Line; exit 0"))

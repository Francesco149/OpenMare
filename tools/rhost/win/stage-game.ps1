# One-time (idempotent): a pristine copy of the GOG install for rhost — never the user's saves,
# config edits or the Frida-era leftovers (openmare-debug.exe, ddraw_Dll_orig.dll, *.seg.jsonl,
# grabs\). P2.cfg / dxcfg.ini / gl.cfg come from rhost's own canonical copies (C:\om-rhost\bin\cfg\)
# so a run never depends on how the owner last configured the real game.
$ErrorActionPreference = 'Stop'
$src = 'C:\GOG Games\Patrician 3'
$dst = 'C:\om-rhost\game'
New-Item -ItemType Directory -Force $dst | Out-Null
$skip = '^(openmare-debug\.exe|ddraw_Dll_orig\.dll|.*\.seg\.jsonl|unins000\..*|goglog\.ini|P2\.cfg|dxcfg\.ini|gl\.cfg)$'
Get-ChildItem $src -File | Where-Object { $_.Name -notmatch $skip } | ForEach-Object {
    $d = Join-Path $dst $_.Name
    if (!(Test-Path $d) -or (Get-Item $d).Length -ne $_.Length) { Copy-Item $_.FullName $d }
}
foreach ($dir in @('Ascman', 'Maps', 'Musik', 'Videos', 'Win32')) {
    robocopy (Join-Path $src $dir) (Join-Path $dst $dir) /E /NFL /NDL /NJH /NJS /NP | Out-Null
}
New-Item -ItemType Directory -Force "$dst\save" | Out-Null
foreach ($f in @('P2.cfg', 'dxcfg.ini', 'gl.cfg')) { Copy-Item "C:\om-rhost\bin\cfg\$f" "$dst\$f" -Force }
(Get-FileHash "$dst\Patrician3.exe").Hash
Get-ChildItem $dst | Select Name,Length | ft -AutoSize | Out-String -Width 200

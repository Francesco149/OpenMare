# The editions: GOG and Steam sell the same program

From the two installs' files, byte for byte (2026-12-23). `kb/` and every address in this repository are GOG's English build; **they hold for Steam's too**.

| file | GOG | Steam |
|---|---|---|
| `Patrician3.exe` | 2,961,408 bytes, sha256 `fe436dc5f8addc4d..` | 3,313,664 bytes, `21aca7ae64ab3b8c..`: SteamStub 2.1 around the same program: a section `.bind`, entry `0x6f92ed`, `.text` encrypted on disk; the import table is plain |
| link date in the header | `0x3f544d3c` (2003-09-02) | the same |
| `ddraw_Dll.dll` (the SGL) | `694497deddb53faa..` | `c3572cc4ae450e23..`: 87 bytes differ |
| `AIM.dll`, `archiver.dll`, `Vto.dll`, `Schnelltransfer.dll`, archives | | the same code and data |
| `ddraw.dll` ([the wrapper](gog-ddraw-wrapper.md)) | yes | none: Windows' own DirectDraw |

## What GOG changed

`Patrician3.exe`, ten bytes of `.text` and one of `.data`; `.rdata` is identical:

| address | Steam (original) | GOG | effect |
|---|---|---|---|
| `0x402e3e`, `0x69299b` | `HKEY_LOCAL_MACHINE`, `SOFTWARE\Ascaron\Patrizier 2` | `HKEY_CURRENT_USER`, `..\Patrizier 3` | where the display modes tested by `P3Setup.exe` are read (`display_opts_*`) |
| `0x4634b9` | `je` | `nop nop` | `/norescheck` is ignored and always on at the start |
| `0x45cf29` | `neg eax` | `xor eax, eax` | .. and in the options (`ui_options_load@0x45ce70`) |
| `0x4bcce6`, `0x4c0b01` | `je` | `jmp` | the window's style is left alone when the screen mode is set and when the window is made |
| `0x4bd63c`, `0x4bd640` | `jmp +4`, `je` | `nop nop`, `jmp` | the pointer is no longer pushed back when it leaves the picture |

`ddraw_Dll.dll`: nine calls of DirectDraw are replaced by "success" (`xor eax, eax`; `0x50245f8`, `0x50247da`, `0x5024884`, `0x502491a`, `0x5024af9`, `0x502513c`, `0x50251d3`, `0x5025cba`, `0x5025d8a`): the window
functions around the mode switch, which the wrapper does itself.

Steam's edition therefore needs `P3Setup.exe` to have run (as administrator, it writes to `HKEY_LOCAL_MACHINE`; Steam's install script does it), or `/norescheck`.

The mod loader writes GOG's eleven bytes into Steam's copy in memory (`loader/core/edition.c`): after that both have the same code, FNV-1a-64 of `.text` = `4ea8277334ea5a0e`.

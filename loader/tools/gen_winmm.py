#!/usr/bin/env python3
"""gen_winmm.py NAMES OUT.S OUT.def: a jump for every export of winmm.dll, resolved on its first call (core/winmm.c)."""
import sys

rows = [l.split() for l in open(sys.argv[1]) if l.strip() and l[0] != "#"]
s = [".data", ".globl _om_wm_fn", "_om_wm_fn:"] + [f"  .long om_wm_r{i}" for i in range(len(rows))]
s += [".globl _om_wm_name", "_om_wm_name:"] + [f"  .long {'om_wm_n%d' % i if n != '-' else 0}" for i, (o, n) in enumerate(rows)]
s += [".globl _om_wm_ordinal", "_om_wm_ordinal:"] + [f"  .long {o}" for o, _ in rows]
s += [".globl _om_wm_count", f"_om_wm_count: .long {len(rows)}"]
s += [f"om_wm_n{i}: .asciz \"{n}\"" for i, (o, n) in enumerate(rows) if n != "-"]
s += [".text"]
for i in range(len(rows)):
    s += [f".globl _om_wm_{i}", f"_om_wm_{i}: jmp *_om_wm_fn+{4 * i}", f"om_wm_r{i}: pushl ${i}", "  jmp om_wm_first"]
# registers and stack stay as the caller left them: the number on the stack becomes the function's address, and `ret` goes there
s += ["om_wm_first: pushal", "  pushl 32(%esp)", "  call _om_wm_resolve", "  addl $4, %esp", "  movl %eax, 32(%esp)", "  popal", "  ret"]
open(sys.argv[2], "w").write("\n".join(s) + "\n")
open(sys.argv[3], "w").write("LIBRARY winmm.dll\nEXPORTS\n" + "".join(
    f"  {n if n != '-' else 'om_ordinal_' + o} = om_wm_{i} @{o}{' NONAME' if n == '-' else ''}\n" for i, (o, n) in enumerate(rows)) + "  OpenMareAttach @1000\n  OpenMareShot @1001\n  OpenMareZoom @1002\n")

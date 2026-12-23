/* embed.S: the Lua part of the host, and what gen_sym.py made of kb/, inside the DLL. */
    .section .rdata, "dr"
    .globl _host_api_lua, _host_types, _host_sym
_host_api_lua:
    .incbin "host/lua/api.lua"
    .byte 0
_host_types:
    .incbin "types.min.h"
    .byte 0
    .balign 4
_host_sym:
    .incbin "sym.bin"

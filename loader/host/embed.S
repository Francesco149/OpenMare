/* embed.S: the Lua part of the host, and what gen_sym.py made of kb/, inside the DLL. */
    .section .rdata, "dr"
    .globl _host_api_lua, _host_game_lua, _host_window_lua, _host_targets_lua, _host_rows_lua, _host_places_lua, _host_types, _host_sym
_host_api_lua:
    .incbin "host/lua/api.lua"
    .byte 0
_host_game_lua:
    .incbin "host/lua/game.lua"
    .byte 0
_host_window_lua:
    .incbin "host/lua/window.lua"
    .byte 0
_host_targets_lua:
    .incbin "host/lua/targets.lua"
    .byte 0
_host_rows_lua:
    .incbin "host/lua/rows.lua"
    .byte 0
_host_places_lua:
    .incbin "host/lua/places.lua"
    .byte 0
_host_types:
    .incbin "types.min.h"
    .byte 0
    .balign 4
_host_sym:
    .incbin "sym.bin"

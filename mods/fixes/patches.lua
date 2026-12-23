-- patches.lua: the fixes that are a few bytes of the game's code.
--
-- { at = address, old = bytes that must be there, new = bytes }  or  { at =, old =, code = } : a jump to `code`, a piece of our own; { at =, old =, call = } : a
-- call instruction that goes to our piece instead.  In `code` each line is bytes ; what they are, and @ADDRESS is the distance to a place in the game.
-- loader/tests/fixes/check_code.py assembles the right column again and compares.  Read the entry of the quirk (docs/findings/engine-quirks.md) first.
local P = {}

P.siege = {
  { at = 0x55ed04, old = 'e8 37 20 0d 00', call = true, code = [[
    85 c9                    ; test ecx, ecx
    0f 85 @630d40            ; jne 0x630d40
    c2 0c 00                 ; ret 12
  ]] },
  { at = 0x55ed21, old = 'e8 1a 20 0d 00', call = true, code = [[
    85 c9                    ; test ecx, ecx
    0f 85 @630d40            ; jne 0x630d40
    c2 0c 00                 ; ret 12
  ]] },
}

-- The lists of texts move as raw memory to a new place, one longer or one shorter; the old ones may then destroy only what has not moved: nothing, or the first
P.events = {
  { at = 0x46a534, old = '8b 50 fc', new = '6a 00 5a' },         -- mov edx, [eax-4]: how many the list has -> push 0; pop edx
  { at = 0x46a559, old = '8b 48 fc', new = '6a 00 59' },
  { at = 0x4699c7, old = '8b 50 fc', new = '6a 01 5a' },         -- .. -> push 1; pop edx
  { at = 0x4699ec, old = '8b 48 fc', new = '6a 01 59' },
}

P.captain = {
  { at = 0x4ddc9f, old = '8b 74 24 10 8d 14 40 c1 e2 07 33 c9 66 8b 4c 32 42 3b cd 75 fc', code = [[
    8d 14 40                 ; 1: lea edx, [eax+eax*2]
    c1 e2 07                 ; shl edx, 7
    03 54 24 10              ; add edx, [esp+0x10]
    0f b7 4a 42              ; movzx ecx, word ptr [edx+0x42]
    39 e9                    ; cmp ecx, ebp
    0f 84 @4ddcb4            ; je 0x4ddcb4
    0f b7 42 04              ; movzx eax, word ptr [edx+4]
    0f b7 0d 94 d8 6d 00     ; movzx ecx, word ptr ds:[0x6dd894]
    39 c8                    ; cmp eax, ecx
    72 db                    ; jb 1b
    e9 @4ddc99               ; jmp 0x4ddc99
  ]] },
}

P.patrol = {
  { at = 0x4ed4ca, old = '8b 46 0c 33 d2 8a 57 02', code = [[
    8b 46 0c                 ; mov eax, [esi+0xc]
    0f b6 57 02              ; movzx edx, byte ptr [edi+2]
    8b 4e 08                 ; mov ecx, [esi+8]
    66 3b 51 02              ; cmp dx, [ecx+2]
    72 02                    ; jb 1f
    31 d2                    ; xor edx, edx
    e9 @4ed4d2               ; 1: jmp 0x4ed4d2
  ]] },
}

P.cargo = {
  { at = 0x4908d1, old = '03 ca 33 d2 f7 f1', code = [[
    01 d1                    ; add ecx, edx
    75 01                    ; jne 1f
    41                       ; inc ecx
    31 d2                    ; 1: xor edx, edx
    f7 f1                    ; div ecx
    e9 @4908d7               ; jmp 0x4908d7
  ]] },
}

P.diet = {
  { at = 0x4dbe9f, old = '0f af c7 99 f7 fd', code = [[
    0f af c7                 ; imul eax, edi
    99                       ; cdq
    85 ed                    ; test ebp, ebp
    75 01                    ; jne 1f
    45                       ; inc ebp
    f7 fd                    ; 1: idiv ebp
    e9 @4dbea5               ; jmp 0x4dbea5
  ]] },
}

P.convoy_speed = {
  { at = 0x50c506, old = '8b 4b 0c 8d 7e 06', code = [[
    8b 4b 0c                 ; mov ecx, [ebx+0xc]
    8d 7e 06                 ; lea edi, [esi+6]
    50                       ; push eax
    52                       ; push edx
    89 c8                    ; mov eax, ecx
    c1 e0 06                 ; shl eax, 6
    31 d2                    ; xor edx, edx
    b9 73 00 00 00           ; mov ecx, 115
    f7 f1                    ; div ecx
    8d 48 04                 ; lea ecx, [eax+4]
    5a                       ; pop edx
    58                       ; pop eax
    e9 @50c50c               ; jmp 0x50c50c
  ]] },
}

P.weekly = {
  { at = 0x5dea3d, old = 'db 84 ae c4 00 00 00', code = [[
    51                       ; push ecx
    6b 8c ae c4 00 00 00 07  ; imul ecx, [esi+ebp*4+0xc4], 7
    89 4c 24 24              ; mov [esp+0x24], ecx
    59                       ; pop ecx
    db 44 24 20              ; fild dword ptr [esp+0x20]
    e9 @5dea44               ; jmp 0x5dea44
  ]] },
  { at = 0x5dea98, old = 'db 84 ae c4 00 00 00', code = [[
    51                       ; push ecx
    6b 8c ae c4 00 00 00 07  ; imul ecx, [esi+ebp*4+0xc4], 7
    89 4c 24 24              ; mov [esp+0x24], ecx
    59                       ; pop ecx
    db 44 24 20              ; fild dword ptr [esp+0x20]
    e9 @5dea9f               ; jmp 0x5dea9f
  ]] },
}

P.debt = {
  { at = 0x4f6626, old = '33 c0 66 8b 07', new = '8b 07 90 90 90' },
}

P.route_file = {
  { at = 0x4d5fcb, old = '33 d2 b9 dc 00 00 00 56 8b 00 25 ff ff ff 3f', new = 'b9 dc 00 00 00 56 8b 00 99 33 c2 2b c2 33 d2' },
}

P.convoy_buy = {
  { at = 0x539584, old = '0f af c6 99 f7 ff', new = 'f7 ee f7 ff 90 90' },
}

P.weapons = {
  { at = 0x5384ad, old = 'e8 fe fd fd ff', call = true, code = [[
    e8 @5182b0               ; call 0x5182b0
    85 c0                    ; test eax, eax
    79 02                    ; jns 1f
    31 c0                    ; xor eax, eax
    c3                       ; 1: ret
  ]] },
  { at = 0x53852a, old = 'e8 81 fd fd ff', call = true, code = [[
    e8 @5182b0               ; call 0x5182b0
    85 c0                    ; test eax, eax
    79 02                    ; jns 1f
    31 c0                    ; xor eax, eax
    c3                       ; 1: ret
  ]] },
}

P.bribe_refused = {
  { at = 0x53ad85, old = 'c6 01 01', new = 'c6 01 ff' },
}

P.beggars = {
  { at = 0x629a32, old = 'ba 04 00 00 00', new = 'ba 03 00 00 00' },
}

P.new_town = {
  { at = 0x532ff1, old = '83 e9 03', new = '83 e9 04' },
}

P.hull_sides = {
  { at = 0x60adab, old = '79 ad 60 00 88 ad 60 00 88 ad 60 00 99 ad 60 00 79 ad 60 00', new = '79 ad 60 00 79 ad 60 00 88 ad 60 00 88 ad 60 00 99 ad 60 00' },
}

P.gun_mounts = {
  { at = 0x61fdd8, old = '8b 45 10 25 ff 00 00 00 d1 e0', new = '0f b6 45 10 8d 44 00 fe 90 90' },
  { at = 0x61fe8b, old = '8b 4d 10 81 e1 ff 00 00 00 d1 e1', new = '0f b6 4d 10 8d 4c 09 fe 90 90 90' },
}

P.feast = {
  { at = 0x500524, old = 'c1 e0 02', new = 'c1 e0 01' },
  { at = 0x500529, old = '03 c0', new = '90 90' },
}

P.mayor_vote = {
  { at = 0x53b144, old = '76 04', new = '72 04' },
}

P.expedition = {
  { at = 0x4e6d95, old = '2b c2 f7 e1 52 50', code = [[
    29 d0                    ; sub eax, edx
    73 02                    ; jae 1f
    31 c0                    ; xor eax, eax
    f7 e1                    ; 1: mul ecx
    52                       ; push edx
    50                       ; push eax
    e9 @4e6d9b               ; jmp 0x4e6d9b
  ]] },
}

P.sailors = {
  { at = 0x5d4cdd, old = 'd9 86 a0 1c 00 00 d8', new = 'b8 32 00 00 00 eb 10' },
}

P.winter_storms = {
  { at = 0x4e45a5, old = '83 c5 02', new = '83 c5 0e' },
  { at = 0x4e45a8, old = '81 fd e0 27 67 00', new = '81 fd 28 28 67 00' },
  { at = 0x4e4430, old = '0f 8c 82 01 00 00', new = '0f 8c 6f 01 00 00' },
  { at = 0x4e4460, old = '0f 8d 52 01 00 00', new = '0f 8d 3f 01 00 00' },
}

P.shading = {
  { dll = 'ddraw_Dll.dll', at = 0x92a2e, old = '0f 67 c2 0f 67 cb 0f 7f 47 f0 0f 7f 4f f8', new = '0f 67 c1 0f 67 d3 0f 7f 47 f0 0f 7f 57 f8' },
  { dll = 'ddraw_Dll.dll', at = 0x92b15, old = '0f 67 c2 0f 67 cb 0f e7 47 f0 0f e7 4f f8', new = '0f 67 c1 0f 67 d3 0f e7 47 f0 0f e7 57 f8' },
}

return P

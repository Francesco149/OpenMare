"""fixes.py — what the decompiler's tree says wrongly about single functions, corrected in the emitted text (emit.py applies it).

{va: (evidence, [(regular expression, replacement[, matches: 1]), ..])}.  Every expression must match that often or the emitter stops: a new export that
says it right, or differently, does not pass unnoticed.  Only for what no rule can find; a cause that several functions share belongs into emit.py."""

NAN = r'__builtin_nanf\(""\)'

FIXES = {
    0x4d6780: ("the switch at 0x4d685e (byte table 0x6c0198, five targets) is missing in the tree: how long a letter is kept, by its code", [
        (r"(\w+)->code == 70 \? -1 : (\w+)\[\*\(uint8_t \*\)\((\w+) \+ 57\)\]",
         r"""({
                uint8_t code = \1->code;
                uint32_t keep = 0;
                switch (((uint8_t *)0x6c0198)[code]) {
                case 1:
                    keep = \2[*(uint8_t *)(\3 + 56)];
                    break;
                case 2:
                    keep = code == 70 ? -1 : \2[*(uint8_t *)(\3 + 57)];
                    break;
                case 3:
                    keep = code == 17 ? 0x700 : \2[*(uint8_t *)(\3 + 58)];
                    break;
                case 4:
                    keep = code == 15 || code == 16 ? 0x700 : code == 114 ? 0x1c00 : code == 113 && g_game_world.tick >= *(uint32_t *)(*(int32_t *)((uint8_t *)\1 + 8) + 4) ? 0 : -1;
                    break;
                }
                keep;
            })""")]),
    0x53d6d0: ("`mov edx, [edx+ebp*4+124h]`: the town's stock is indexed with the weapon; the tree has the weight, which takes the same register one line on", [
        (r"(v13 = v6->storage\.ship_weapons)\[v12\]", r"\1[v11]")]),
    0x58f360: ("`lea ebp, [esp+1Ch]; sub ebp, ecx`: the third argument's bytes are counted from the second argument, the tree lost the subtraction", [
        (r"\(\(uint8_t \*\)&a3 \+ \(int32_t\)a2\)", r"((uint8_t *)&a3 + ((int32_t)a2 - (a1 - v4)))")]),
    0x4a2ab0: ("`mov edi, 7FFFFFFFh`: the start value of a minimum, in a variable that is an integer until its last use, for the tree a float", [
        (r"\bv4 = " + NAN, r"((int32_t *)&v4)[0] = 0x7fffffff"),
        (r"\bv28 = " + NAN, r"((int32_t *)&v28)[0] = 0x7fffffff"),
        (r"\bv4 == " + NAN, r"((int32_t *)&v4)[0] == 0x7fffffff")]),
    0x595ca0: ("`lea edi, [esp+eax+5Ch]; push ebx; lea ebp, [esp+eax+5Ch]`: x and y of a cell, four bytes apart; the tree has y twice", [
        (r"(\(int32_t \*\)this, \(int32_t \*\)\(\(int8_t \*\)&fr0\.v140\[)4(\] \+ v121\))", r"\g<1>3\2", 2),
        (r"(4 \* \(\*\(int32_t \*\)\(\(int8_t \*\)&fr0\.v140\[)4(\] \+ v121\) \+ \*)", r"\g<1>3\2", 2)]),
    0x5da020: ("`mov [esp+20h], 0FF960000h`: a colour, for the tree a float", [
        (r"\*\(float \*\)&fr0\.v17 = " + NAN, r"fr0.v17 = 0xff960000")]),
}

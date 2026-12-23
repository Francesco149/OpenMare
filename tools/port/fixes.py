"""fixes.py — what the decompiler's tree says wrongly about single functions, corrected in the emitted text (emit.py applies it).

{va: (evidence, [(regular expression, replacement[, matches: 1; None: one or none]), ..])}.  Every expression must match that often or the emitter stops: a new export that
says it right, or differently, does not pass unnoticed.  Only for what no rule can find; a cause that several functions share belongs into emit.py."""

NAN = r'__builtin_nanf\(""\)'

FLAGS = "`fcomp; fld; fnstsw`: the tree reads status flags nobody set. An export with flags_first() (om_ctree.py) says it itself: then these match nothing"




def float_text(call, crop, point, text, ch, digits, flags, at, length):
    """printf's %e %f %g: the tree ends at the call that formats the number; what follows gives `#` its point, `%g` its zeros' removal, the sign and the length"""
    return ("__output: the tree loses the code behind the indirect call of _cfltcvt", [
        (r"( +)(\(%s\)\(.*\);)\n" % call, r"\1\2\n" + "".join(r"\1" + x + "\n" for x in (
            "if ((%s & 128) != 0 && %s == 0) {" % (flags, digits), "    (%s)(%s);" % (point, text), "}",
            "if (%s == 103 && (%s & 128) == 0) {" % (ch, flags), "    (%s)(%s);" % (crop, text), "}",
            "%s = %s;" % at(text),
            "if (*(%s) == 45) {" % text, "    %s |= 256;" % flags, "    ++%s;" % at(text)[0], "}",
            "%s = _strlen((int8_t *)%s);" % (length, at(text)[0]))))])


def narrow(call, crop, point, name):
    return float_text(call, crop, point, "&fr0.%s" % name, "v4", "fr0.v51", "fr0.v54", lambda t: ("fr0.p_" + name, "(int32_t)" + t), "fr0.v52")


FIXES = {
    0x446f20: (FLAGS, [
        (r"\(v14 \| v15\) != 0", "v78 < v79", None),
        (r"\(v20 \| v21\) != 0", "!(v66 > v47)", None),
        (r"\(v26 \| v27\) != 0", "!(v68 > v48)", None),
        (r"\(v31 \| v32\) != 0", "!(v70 > v47)", None),
        (r"\(v37 \| v38\) != 0", "!(lpMemb > v48)", None)]),
    0x52a9e0: (FLAGS, [(r"\(v7 \| v8\) != 0", "yard_quality < 8.0f", None)]),
    0x52b670: (FLAGS, [(r"\(v33 \| v34\) != 0", "yard_quality < 8.0f", None)]),
    0x5143970: ("AIM.dll 0x10003970, jump tables 0x1001c2a4, 0x1001c280, 0x1001c21c: their last cases are an abort() for the tree", [
        (r"(case 8:\s+(f_514c4c0\(a1\);)\s+return 1;\s+case 9:\s+case 10:\s+case 11:\s+case 12:\s+)abort\(\);", r"\1\2 return 1;"),
        (r"(case 9:\s+(f_514c410\(a1\);)\s+return 1;\s+case 10:\s+case 11:\s+case 12:\s+)abort\(\);", r"\1\2 return 1;"),
        (r"case 15:\s+case 16:\s+case 17:\s+abort\(\);", """case 15:
            case 17:
                if (a1[21] != 4) {
                    goto LABEL_52;
                }
                if (a1[5] == 15) {
                    f_514b580(a1);
                } else {
                    f_514b5f0(a1);
                }
                return 1;""")]),
    0x55fff0: ("56071c, 560723: the whole dwords of the cell go to creature_soldier_head_for_cell (kb/protos.tsv); the tree cut them to 16 bits for its own prototype", [
        (r"head_for_cell\(\(int32_t\)this, v47, v48, a2\)", "head_for_cell((int32_t)this, fr0.v58, fr0.v59, a2)")]),
    0x45a6b0: ("`mov eax, [esp+1Ch]; and eax, 0FFFFh` (45ae62, 45ae93): the order gets the ship's 16 bits; the tree lost the cut, and the variable's "
               "upper half is that of a pointer", [
        (r"= fr0\.v53 \| 0xffffffff00000000ull", "= (uint16_t)fr0.v53 | 0xffffffff00000000ull", 2)]),
    0x4dd530: ("4dd61b, 4dd62d: retail asks merchant_at twice and takes a byte each time; the tree made one 16-bit read of it", [
        (r"= \*\(uint16_t \*\)\(merchant_at\(&g_game_world, v7\) \+ 28\);",
         "= ({ uint8_t lo = *(uint8_t *)(merchant_at(&g_game_world, v7) + 28); lo | *(uint8_t *)(merchant_at(&g_game_world, v7) + 29) << 8; });")]),
    0x4ea594: ("4ea6f2, 4ea70c and 4ea757, 4ea76f: the alderman's town and the byte behind it, asked for twice, like 0x4dd530", [
        (r"= \*\(uint16_t \*\)\(merchant_at\(&g_game_world, g_game_world\.alderman\) \+ 28\);",
         "= ({ uint8_t lo = *(uint8_t *)(merchant_at(&g_game_world, g_game_world.alderman) + 28); "
         "lo | *(uint8_t *)(merchant_at(&g_game_world, g_game_world.alderman) + 29) << 8; });", 2)]),
    0x5145770: ("AIM.dll 0x10005770: the jump table 0x1001c480 lies in writable data, the tree has only its first five cases", [
        (r"( +)(case 5:\s+result = 38;\s+break;\n)", r"""\1\2\1case 20: case 21: case 22: case 23:
\1    result = 18;
\1    break;
\1case 24: case 25: case 26: case 27: case 28:
\1    result = 14;
\1    break;
\1case 29: case 30: case 31:
\1    result = 19;
\1    break;
\1case 33: case 34:
\1    result = 21;
\1    break;
""")]),
    0x514ba30: ("AIM.dll 0x1000ba41: `std`: the rows are spread out in place, from the last byte down; the tree copies them upwards", [
        (r"P3_qmemcpy\(v8, v7, a3\);\n( +)v7 = &v7\[a3 - result\];\n +v8 = &v8\[a3 - \(a5 - a3\)\];",
         r"for (uint32_t n = a3; n != 0; --n) {\n\1    *v8-- = *v7--;\n\1}\n\1v7 -= result;\n\1v8 -= a5 - a3;")]),
    # battle_hull_nearest_edge leaves *a9 alone when the line crosses no edge of the hull, and battle_collide_ships then takes what stands in its
    # stack slot as the edge: the frame of the last battle_unit_avoid_box, called from the same height (seen in retail: 0x6a = its radius, rd-sink-ship
    # f12165).  p3_battle_stale (p3rt.h) = the bytes of the four slots, kept by whoever writes them; engine-quirks.md
    0x60bcda: ("[ebp-18h], [ebp-10h], [ebp-38h], [ebp-30h] of its frame are read by the next battle_collide_ships", [
        (r"( +)(v17 = a4 \+ [^;]*;)\n", r"\1\2\n\1p3_battle_stale[1] = v17;\n"),
        (r"( +)(v9 = 256 - v10;)\n", r"\1\2\n\1p3_battle_stale[2] = v10;\n\1p3_battle_stale[3] = v16 - v17 * v17;\n"),
        (r"( +)(if \(\*\(uint8_t \*\)\(\(uint8_t\)\(v20 - i\) \+ v22\) < )", r"\1p3_battle_stale[0] = (uint8_t)(v20 - i) + v22;\n\1\2")]),
    0x6197f0: ("what the four slots hold when a sweep begins: zeros in rhost, which clears the stack under system calls (4434 of 4467 ticks of rd-battle-won; "
               "the ticks run from a deeper caller find other leftovers there)", [
        (r"\A((?:.*\n)*?)\n( +)(?=\S)", r"\1\n\2__builtin_memset(p3_battle_stale, 0, 4);\n\2")]),
    0x609ba0: ("its call of battle_collide_ships stands 32 bytes deeper; the return address (609bbb) covers the radius' slot, then the pushes and return addresses "
               "of the two boarding tests cover both, and what the second test pushes the two of a deeper collision", [
        (r"if \(\(uint8_t\)battle_collide_ships\(this, a2, a3\) != 0", "if ((uint8_t)({ p3_battle_stale[1] = 0xbb; p3_battle_deep = 2; int8_t hit = battle_collide_ships(this, a2, a3); p3_battle_deep = 0; hit; }) != 0"),
        (r"( +)(v6 = 4 \* a3;)\n", r"\1\2\n\1p3_battle_stale[0] = this;\n\1p3_battle_stale[1] = 0x81;\n\1p3_battle_board = 2;\n"),
        (r"if \(\((\(uint8_t\)battle_unit_wants_boarding\([^;{]*?, 0\) != 0) && \(", r"if ((\1 && (p3_battle_stale[1] = 0x96, 1) && (")]),
    0x608850: ("what it calls itself: a boarding test at the height of the slots; a shot's hit ends with the shot's `delete`, which leaves -1 and a return "
               "address (64f7eb) there; damage by a rock its `this`", [
        (r"\(uint8_t\)battle_unit_wants_boarding\(v7, v45, 0\)", "({ p3_battle_board = 0; (uint8_t)battle_unit_wants_boarding(v7, v45, 0); })"),
        (r"( +)(battle_shot_hit_unit\([^;]*;)\n", r"\1\2\n\1p3_battle_stale[0] = 0xff;\n\1p3_battle_stale[1] = 0xeb;\n"),
        (r"( +)(battle_unit_damage\(v11, [^;]*;)\n", r"\1\2\n\1p3_battle_stale[3] = v11;\n")]),
    0x61f02f: ("its call of battle_unit_will_capture, which pushes esi (`this`) and ebx (bl = 20h) into two of the slots: [esp-18h], [esp-20h] here", [
        (r"\(uint8_t\)battle_unit_will_capture\(this, enemy, 0\)", "({ p3_battle_stale[p3_battle_board + 1] = this; p3_battle_stale[p3_battle_board] = 0x20; "
         "p3_battle_capture = p3_battle_board; uint8_t yes = battle_unit_will_capture(this, enemy, 0); p3_battle_capture = -1; yes; })")]),
    0x6212fb: ("the return address (6213d4) of its virtual call takes the place of the ebx it pushed before", [
        (r"\(\*\(\(uint8_t \(THISCALL \*\*\)\(battle_t \*\)\)v6->base\.vtable \+ 10\)\)\(v6\)", r"({ if (p3_battle_capture >= 0) p3_battle_stale[p3_battle_capture] = 0xd4; \g<0>; })")]),
    0x600770: ("the push off the shore: [ebp-40h], [ebp-48h] (only for headings below 80h), in a battle that is watched [ebp-60h] or [ebp-68h] of its frame", [
        (r"( +)(\*\(int32_t \*\)&this->base\.base\.units\[a2\]->mover\.x_frac -= v16 )", r"\1p3_battle_stale[1] = v16;\n\1\2"),
        (r"( +)(v13 = v14;)\n", r"\1\2\n\1p3_battle_stale[0] = v14;\n"),
        (r"( +)(v7 = v8;)\n", r"\1\2\n\1p3_battle_stale[3] = v8;\n"),
        (r"( +)(v7 = -v6;)\n", r"\1\2\n\1p3_battle_stale[2] = v6;\n")]),
    0x60a73c: ("its frame, called from the height of battle_unit_avoid_box: [ebp-24h], [ebp-1Ch], [ebp-44h], [ebp-3Ch]", [
        (r"( +)(v26 = 0;)\n", r"\1\2\n\1p3_battle_stale[3] = this;\n"),
        (r"( +)(v21 = \*\(int16_t \*\))", r"\1p3_battle_stale[2] = v8;\n\1\2"),
        (r"( +)(v15 = v14;)\n", r"\1\2\n\1p3_battle_stale[0] = v15;\n"),
        (r"( +)(if \(v24 <= v19 && v24 >= 0\))", r"\1p3_battle_stale[1] = v19;\n\1\2"),
        (r"( +)(if \(v25 <= v20 && v25 >= 0\))", r"\1p3_battle_stale[1] = v20;\n\1\2")]),
    0x60b357: ("its frame, likewise: [ebp-38h]", [
        (r"( +)(v37 = v12 \* )", r"\1p3_battle_stale[3] = v21;\n\1\2")]),
    0x608f70: ("[esp+2Ch] and [esp+34h], the edges hit, are not set before battle_hull_nearest_edge, which may leave them alone; a direct call's ebx and "
               "4 * a3 cover the two slots of a deeper one, a deeper call's X the first slot of a direct one", [
        (r"( +)(if \(\(uint32_t\)a2 >= \(uint32_t\)a3\) \{)\n", r"\1if (p3_battle_deep == 0) {\n\1    p3_battle_stale[2] = a3;\n\1}\n\1\2\n"),
        (r"( +)(v111 = 4 \* a3;)\n", r"\1\2\n\1if (p3_battle_deep == 0) {\n\1    p3_battle_stale[3] = v111;\n\1}\n"),
        (r"( +)(fr0\.X = \(double\)a2a;)\n", r"\1\2\n\1if (p3_battle_deep != 0) {\n\1    p3_battle_stale[0] = 0;\n\1}\n"),
        (r"( +)(\(\(uint8_t \*\)&fr0\.X\)\[0\] = g_ships[^;]*;)\n", r"\1\2\n\1if (p3_battle_deep != 0) {\n\1    p3_battle_stale[0] = ((uint8_t *)&fr0.X)[0];\n\1}\n"),
        (r"( +)(battle_hull_nearest_edge\(\(int32_t \*\)this, a2, [^;]*;)\n", r"\1((uint8_t *)&fr0.v119)[0] = p3_battle_stale[p3_battle_deep];\n\1\2\n\1p3_battle_stale[p3_battle_deep] = fr0.v119;\n"),
        (r"( +)(battle_hull_nearest_edge\(\(int32_t \*\)this, v3, [^;]*;)\n", r"\1((uint8_t *)&fr0.v121)[0] = p3_battle_stale[p3_battle_deep + 1];\n\1\2\n\1p3_battle_stale[p3_battle_deep + 1] = fr0.v121;\n")]),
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
    0x642cb1: float_text("g_6c8748", "g_6c874c", "g_6c8754", "(int8_t *)DstCh", "v5", "fr0.v50", "fr0.v53", lambda t: ("fr0.v51", t), "fr0.j"),
    0x642234: narrow("g_6c8748", "g_6c874c", "g_6c8754", "Str"),
    0x503429a: narrow("g_50650d8", "g_50650dc", "g_50650e4", "MbCh"),
    0x510c42f: narrow("g_511e390", "g_511e394", "g_511e39c", "Str"),
    0x5186ddf: narrow("g_5198dc8", "g_5198dcc", "g_5198dd4", "Str"),
}

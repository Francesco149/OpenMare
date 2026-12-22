"""fixes.py — what the decompiler's tree says wrongly about single functions, corrected in the emitted text (emit.py applies it).

{va: (evidence, [(regular expression, replacement[, matches: 1; None: one or none]), ..])}.  Every expression must match that often or the emitter stops: a new export that
says it right, or differently, does not pass unnoticed.  Only for what no rule can find; a cause that several functions share belongs into emit.py."""

NAN = r'__builtin_nanf\(""\)'

FLAGS = "`fcomp; fld; fnstsw`: the tree reads status flags nobody set. An export with flags_first() (om_ctree.py) says it itself: then these match nothing"

SLOT = "the town's name is pushed for `%s` and the slot becomes the string of the next call: the tree has the store, not the argument"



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
    0x4e94a4: (SLOT, [(r"(cstring_format\(fr0\.str, g_6b05bc)\)", r"\1, fr0.v2)")]),
    0x4e45c4: (SLOT, [(r"(cstring_format\(&fr0\.str, g_6b05b8)\)", r"\1, fr0.v23[0])")]),
    0x4e2cd4: (SLOT, [(r"(cstring_format\(&str, g_6c34cc)\)", r"\1, fr0.v86[0])")]),
    0x642cb1: float_text("g_6c8748", "g_6c874c", "g_6c8754", "(int8_t *)DstCh", "v5", "fr0.v50", "fr0.v53", lambda t: ("fr0.v51", t), "fr0.j"),
    0x642234: narrow("g_6c8748", "g_6c874c", "g_6c8754", "Str"),
    0x503429a: narrow("g_50650d8", "g_50650dc", "g_50650e4", "MbCh"),
    0x510c42f: narrow("g_511e390", "g_511e394", "g_511e39c", "Str"),
    0x5186ddf: narrow("g_5198dc8", "g_5198dcc", "g_5198dd4", "Str"),
}

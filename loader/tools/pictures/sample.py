"""sample.py: the pieces the methods are compared on, from the player's archives.  `python3 sample.py ARCHIVE DIR` writes DIR/NAME.npy (R G B A) and list.json.  DIR stays out of git."""
import json, sys
from pathlib import Path
import numpy as np
import aim, pictures as P

T, C, I = "images/module_stadtkarte/", "images/creatures/", "images/"
# what: (label, file, piece): None = whole, (x, y, w, h), or n = the n-th figure of a sheet; n..m = several of them, for flicker
SAMPLE = [
    ("house", T + "8bitkomplett_reichs1.aim", None), ("house snow", T + "schnee_reichs1_4.aim", None), ("house snow 2", T + "schnee_reichs1_2.aim", None),
    ("house half-timbered", T + "8bitkomplett_mittelstands2.aim", None), ("house poor", T + "8bitkomplett_armenhauss1.aim", None), ("town hall", T + "8bit_rathaus.aim", None),
    ("smithy", T + "8bitkomplettstadtschmiede.aim", None), ("inn", T + "8bit_kneipe.aim", None), ("weaver", T + "8bit_weberei.aim", None), ("winery", T + "8bitkomplett_weingut.aim", None),
    ("lighthouse", T + "8bit_leuchtturm.aim", None), ("tower", T + "8bit_eckturm1.aim", None), ("tower snow", T + "schnee_8bit_eckturm1_03.aim", None),
    ("gate left", T + "8bit_stadttor_links.aim", None), ("gate middle", T + "8bit_stadttor_mitte1.aim", None), ("gate right", T + "8bit_stadttor_rechts.aim", None),
    ("wall", T + "8bit_mauer1.aim", None), ("quay", T + "8bitkomplett_kaimauer180.aim", None), ("jetty", T + "8bit_steg.aim", None), ("planks", T + "32bit_holzstafel.aim", None),
    ("grass", T + "29_03_rasen_variationen.aim", (0, 0, 204, 84)), ("cliffs", T + "klippen_flut.bmp", (0, 800, 204, 128)),
    ("tree", T + "baum1_1x2.aim", None), ("bush", T + "busch3_1x2.aim", None), ("vegetables", T + "8bit_gemuese90.aim", None), ("barrow", T + "8bit_karren.aim", None),
    ("shadow", T + "schatten_rathaus.aim", None),
    ("beggar", C + "_x_bettler_tp_8.aim", (0, 0, 60, 102)), ("official", C + "_x_beamter_neu_tp_ncw.aim", (0, 0, 126, 72)), ("poor man", C + "_x_arme_mann_karren_neu_tp_ncw.aim", (0, 0, 64, 100)), ("dog", C + "_x_hund01_tp.aim", 4),
    ("tree 1", T + "laubbaum04_tp.aim", (0, 0, 85, 83)), ("tree 2", T + "laubbaum04_tp.aim", (85, 0, 85, 83)), ("beekeeper 1", T + "imker_arbeitet_tp.aim", (0, 0, 102, 114)), ("beekeeper 2", T + "imker_arbeitet_tp.aim", (102, 0, 102, 114)),
    ("crane", T + "8bikomplett_kran.aim", None), ("water", T + "wasser_neu.aim", (0, 0, 204, 84)),
    ("cog N", C + "_x_kogge_schaden00_segel04.aim", 0), ("cog SO", C + "_x_kogge_schaden00_segel04.aim", 5), ("hulk", C + "_x_holk_schaden00_segel04.aim", 3), ("catapult", C + "_x_blide.aim", 2),
    ("smoke", C + "_x_kanonenqualm_b_tp.aim", (0, 256, 256, 128)), ("fire", C + "_x_feuer_gross.aim", (0, 0, 128, 128)),
    ("sea map", I + "vollansichtskarte1280.bmp", (560, 380, 220, 160)), ("sea map coast", I + "vollansichtskarte1280.bmp", (380, 520, 220, 160)),
    ("panel", I + "hauptscreene1024.bmp", (0, 0, 284, 140)), ("top bar", I + "hauptscreena1024.bmp", (0, 0, 280, 42)), ("frame", I + "hauptscreen_rahmenhoch.tga", (0, 0, 24, 200)),
    ("button", I + "bttn_standard.tga", None), ("list icon", I + "frames_listen/waren0001.tga", None), ("goods", I + "ware_normal.bmp", None), ("seal", I + "briefsiegel/siegel_luebeck.tga", None),
    ("paper", I + "dialogparchment/papier.tga", None), ("office", I + "gebaeude_innen/innenbild_kontor01.aim", (200, 260, 220, 200)), ("ship page", I + "schiffe/page_schiffe.aim", (0, 0, 220, 160)),
]


def figures(a, gap=2):
    """boxes of what lies apart on a sheet, in reading order"""
    m = a[..., 3] > 0
    out, seen = [], np.zeros(m.shape, bool)
    g = m.copy()
    for _ in range(gap):
        q = np.pad(g, 1)
        g = q[1:-1, 1:-1] | q[:-2, 1:-1] | q[2:, 1:-1] | q[1:-1, :-2] | q[1:-1, 2:]
    for y, x in zip(*np.nonzero(g)):
        if seen[y, x]:
            continue
        todo, box = [(y, x)], [x, y, x, y]
        seen[y, x] = True
        while todo:
            j, i = todo.pop()
            box = [min(box[0], i), min(box[1], j), max(box[2], i), max(box[3], j)]
            for v, u in ((j - 1, i), (j + 1, i), (j, i - 1), (j, i + 1)):
                if 0 <= v < g.shape[0] and 0 <= u < g.shape[1] and g[v, u] and not seen[v, u]:
                    seen[v, u] = True
                    todo.append((v, u))
        if (box[2] - box[0]) * (box[3] - box[1]) > 40:
            out.append((box[0], box[1], box[2] - box[0] + 1, box[3] - box[1] + 1))
        if len(out) > 40:
            break
    return out


def load(archive, sample=SAMPLE):
    A = aim.Archive(archive)
    for label, file, piece in sample:
        try:
            a = A.picture(file).rgba
        except KeyError:
            print("not there:", file)
            continue
        if isinstance(piece, int):
            f = figures(a[:1400])
            piece = f[min(piece, len(f) - 1)]
        if piece:
            x, y, w, h = piece
            a = a[y:y + h, x:x + w]
        a = a.copy()
        a[a[..., 3] == 0] = 0
        yield label, a


if __name__ == "__main__":
    out = Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    rows = []
    for label, a in load(sys.argv[1]):
        k = P.kind(a)
        np.save(out / (P.name(a, k) + ".npy"), a)
        rows.append({"label": label, "id": P.name(a, k), "kind": k, "size": a.shape[1::-1]})
        print(label, k, a.shape[1], "x", a.shape[0])
    (out / "list.json").write_text(json.dumps(rows, indent=1))

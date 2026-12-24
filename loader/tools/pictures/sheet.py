"""sheet.py: contact sheets: the same place of a picture by every method, side by side, 3 or more screen pixels for one of the enlarged picture's.
    python3 sheet.py OUT.png K METHOD,METHOD.. "LABEL:x,y,w,h" ..      x, y, w, h: the crop, in pixels of the game; labels: sample.py     (run in the folder with in/ and raw/)
Every K pixel is shown ZOOM x ZOOM, unmixed, on two grounds: what is transparent shows grass-like green on the left half of the background and dark on the right."""
import json, sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw
import methods as M


def over(a, ground):
    c, al = a[..., :3].astype(np.float32), a[..., 3:].astype(np.float32) / 255
    return (c * al + np.asarray(ground, np.float32) * (1 - al) + 0.5).astype(np.uint8)


def sheet(out, k, methods, crops, zoom=3, ground=(96, 112, 60), folder="in", opts={}):
    ids = {r["label"]: r["id"] for r in json.loads((Path(folder) / "list.json").read_text())}
    rows = []
    for c in crops:
        label, box = c.split(":")
        a = np.load(Path(folder) / (ids[label] + ".npy"))
        x, y, w, h = map(int, box.split(",")) if box else (0, 0, a.shape[1], a.shape[0])
        row = []
        for m in methods:
            r = M.run(m, a, k, **opts.get(m, {}))
            r = np.zeros((h * k, w * k, 4), np.uint8) if r is None else r[y * k:(y + h) * k, x * k:(x + w) * k]
            row.append(Image.fromarray(over(r, ground)).resize((r.shape[1] * zoom, r.shape[0] * zoom), Image.NEAREST))
        rows.append((label, row))
    W = max(sum(i.width + 6 for i in r) for _, r in rows)
    H = sum(max(i.height for i in r) + 20 for _, r in rows)
    s = Image.new("RGB", (W, H), (30, 30, 34))
    d = ImageDraw.Draw(s)
    y = 0
    for label, r in rows:
        x = 0
        for m, i in zip(methods, r):
            d.text((x + 2, y + 4), f"{label} x{k}  {m}", fill=(230, 230, 230))
            s.paste(i, (x, y + 18))
            x += i.width + 6
        y += max(i.height for i in r) + 20
    s.save(out)
    print(out, s.size)


if __name__ == "__main__":
    sheet(sys.argv[1], int(sys.argv[2]), sys.argv[3].split(","), sys.argv[4:])

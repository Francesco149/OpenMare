"""check.py: what a machine can say about a method.   python3 check.py K METHOD..      (in the folder with in/ and raw/)
Per method, over all pieces of sample.py (median, worst): colour, patch, pixel, outline, area as in pictures.check; then
  frames   two frames that follow each other (bee-keeper, tree in the wind, clerk): how much the large picture changes for each step the small one changes; 1 = the game's own flicker
  season   the outline of a house in summer and with snow, large pixels that differ (%)"""
import json, sys
import numpy as np
import methods as M, pictures as P

k, names = int(sys.argv[1]), sys.argv[2:]
FRAMES = [("beekeeper 1", 0, 36, 36), ("tree 1", 0, 51, 34), ("official", 0, 18, 18)]
ids = {r["label"]: r["id"] for r in json.load(open("in/list.json"))}
A = {l: np.load(f"in/{i}.npy") for l, i in ids.items()}


def rest(m):
    out = []
    for label, x, step, w in FRAMES:
        a, L = A[label], M.run(m, A[label], k).astype(np.float32)
        both = (a[:, x:x + w, 3] > 0) & (a[:, x + step:x + step + w, 3] > 0)
        s = np.abs(a[:, x:x + w, :3].astype(np.float32) - a[:, x + step:x + step + w, :3]).mean(-1)
        d = P.shrink(np.abs(L[:, x * k:(x + w) * k] - L[:, (x + step) * k:(x + step + w) * k])[..., :3].mean(-1), k)
        out.append(d[both].mean() / s[both].mean())
    return " ".join("%.2f" % o for o in out)


print("x%d %-22s %-13s %-13s %-13s %-13s %-13s frames         | season" % (k, "", "colour", "patch", "pixel", "outline %", "area %"))
for m in names:
    R = [P.check(a, M.run(m, a, k), k) for a in A.values()]
    c = lambda q: "%.1f / %.1f" % (np.median([abs(r[q]) for r in R]), max(abs(r[q]) for r in R))
    h = [M.run(m, A[l], k)[..., 3] for l in ("house", "house snow", "house snow 2")]
    print("%-25s %-13s %-13s %-13s %-13s %-13s %s | %.2f %.2f" % (m, *(c(q) for q in ("colour", "patch", "pixel", "outline", "area")), rest(m), *(100 * (np.abs(h[0].astype(int) - x) > 64).mean() for x in h[1:])), flush=True)

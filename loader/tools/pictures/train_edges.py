"""train_edges.py: a very small network for the outline of a keyed picture: coverage of 0 or 1 in, coverage 4 times as large out.   python3 train_edges.py DATA OUT.pth STEPS
Learnt from outlines whose larger form is known: Poly Haven's renders of models (CC0, they come with alpha) and polygons, bent lines and strips made here; made small with area and cut at one half,
as the game's artists' tools did.  Used as (1 + f(a) - f(1 - a)) / 2: what is given to one side is taken from the other, so pictures that meet leave no gap (pictures.coverage says why)."""
import glob, os, random, sys, time
import numpy as np
import torch
import torch.nn as nn
import torch.nn.functional as F
from PIL import Image, ImageDraw
from train import busy, pause


class Edge(nn.Module):
    def __init__(self, f=16, n=4, k=4):
        super().__init__()
        self.k = k
        b = [nn.Conv2d(1, f, 3, 1, 1), nn.ReLU()]
        for _ in range(n):
            b += [nn.Conv2d(f, f, 3, 1, 1), nn.ReLU()]
        self.body = nn.Sequential(*b, nn.Conv2d(f, k * k, 3, 1, 1))

    def one(self, a):
        return F.pixel_shuffle(self.body(a), self.k)

    def forward(self, a):                                   # a: n x 1 x h x w
        return 0.5 + (self.one(a) - self.one(1 - a)) * 0.5


SIZE = 40
DEV = os.environ.get("DEVICE") or ("cuda" if torch.cuda.is_available() else "cpu")


def shape(r, files):
    n = SIZE * 4 * 2                                        # drawn at 8 times the small size
    if r.random() < 0.6 and files:
        a = Image.open(r.choice(files)).convert("RGBA").getchannel("A")
        s = r.uniform(0.35, 1.6)
        a = a.resize((max(int(a.width * s), n), max(int(a.height * s), n)), Image.BICUBIC)
        for _ in range(6):
            x, y = r.randint(0, a.width - n), r.randint(0, a.height - n)
            c = a.crop((x, y, x + n, y + n))
            if 10 < np.asarray(c).mean() < 245:
                break
        return np.asarray(c, np.float32) / 255
    im = Image.new("L", (n, n), 0)
    d = ImageDraw.Draw(im)
    for _ in range(r.randint(1, 5)):
        v = 0 if r.random() < 0.25 else 255
        k = r.random()
        if k < 0.4:                                         # polygons, often with the slopes of the game's view
            x, y = r.uniform(0, n), r.uniform(0, n)
            p = [(x, y)]
            for _ in range(r.randint(2, 5)):
                l, t = r.uniform(20, 200), r.choice([26.565, -26.565, 153.435, 206.565, 90, 270, 0, 45, r.uniform(0, 360)])
                x, y = x + l * np.cos(np.radians(t)), y + l * np.sin(np.radians(t))
                p.append((x, y))
            d.polygon(p, v)
        elif k < 0.6:
            x, y, a, b = r.uniform(0, n), r.uniform(0, n), r.uniform(8, 150), r.uniform(8, 150)
            d.ellipse((x - a, y - b, x + a, y + b), v)
        else:
            d.line([(r.uniform(0, n), r.uniform(0, n)) for _ in range(r.randint(2, 4))], v, width=int(r.uniform(7, 40)), joint="curve")
    return np.asarray(im, np.float32) / 255


class Shapes(torch.utils.data.IterableDataset):
    def __init__(self, data):
        self.files = glob.glob(data + "/2_*.webp")

    def __iter__(self):
        r = random.Random(torch.utils.data.get_worker_info().seed)
        while True:
            a = shape(r, self.files)
            large = a.reshape(SIZE * 4, 2, SIZE * 4, 2).mean((1, 3))
            small = (large.reshape(SIZE, 4, SIZE, 4).mean((1, 3)) >= r.choice([0.5, 0.5, 0.35, 0.65])).astype(np.float32)
            yield small[None], large[None]


if __name__ == "__main__":
    data, out, steps = sys.argv[1], sys.argv[2], int(sys.argv[3])
    net = Edge().to(DEV)
    f = net.body[0].out_channels
    print("parameters", sum(p.numel() for p in net.parameters()), "multiplications a small pixel", 2 * sum(m.weight.numel() for m in net.body if isinstance(m, nn.Conv2d)), flush=True)
    opt = torch.optim.AdamW(net.parameters(), 2e-3, weight_decay=0)
    sched = torch.optim.lr_scheduler.OneCycleLR(opt, 4e-3, total_steps=steps, pct_start=0.05)
    t, seen, first = time.time(), 0, 1
    if os.path.exists(out + ".state"):
        s = torch.load(out + ".state", map_location=DEV, weights_only=False)
        net.load_state_dict(s["net"]), opt.load_state_dict(s["opt"]), sched.load_state_dict(s["sched"])
        first = s["i"] + 1
    for i, (a, b) in enumerate(torch.utils.data.DataLoader(Shapes(data), 64, num_workers=5, pin_memory=True), first):
        if i % 10 == 0 and busy():
            pause({"net": net.state_dict(), "opt": opt.state_dict(), "sched": sched.state_dict(), "i": i - 1}, out)
        a, b = a.to(DEV), b.to(DEV)
        y = net(a)
        loss = F.l1_loss(y, b) + 0.5 * F.mse_loss(y, b) + 0.5 * (F.l1_loss(y[..., 1:, :] - y[..., :-1, :], b[..., 1:, :] - b[..., :-1, :]) + F.l1_loss(y[..., 1:] - y[..., :-1], b[..., 1:] - b[..., :-1]))
        opt.zero_grad()
        loss.backward()
        opt.step()
        sched.step()
        seen += F.l1_loss(y.detach().clamp(0, 1), b).item()
        if i % 500 == 0:
            print(i, "%.4f" % (seen / 500), "%.0f s" % (time.time() - t), flush=True)
            seen = 0
            torch.save(net.state_dict(), out)
        if i == steps:
            break
    print("done", flush=True)

"""train.py: a small network that does what a larger published one does, for slow graphics cards.   python3 train.py DATA TEACHER.pth OUT.pth FEATURES LAYERS STEPS
Without a card: `train.py DATA TEACHER.pth ANSWERS.pt 0 0 BATCHES` first, then ANSWERS.pt in the place of TEACHER.pth.
DATA: free pictures only (CC0: Poly Haven's renders and photographs, by its public API); no picture of the game is used.  They are treated the way the game's were:
made small (area), often sharpened, then reduced to 24 .. 256 colours chosen for a larger piece, mostly with error diffusion.  Wanted is the teacher's answer to the same input.
The result has the published layers (SRVGGNetCompact: 3 x 3 convolutions with PReLU, pixel shuffle, the repeated picture added), so nets.py and spandrel read it."""
import glob, os, random, sys, time, urllib.request
import numpy as np
import torch
import torch.nn as nn
import torch.nn.functional as F
from PIL import Image, ImageFilter

SIZE, BATCH = 72, 32
DEV = os.environ.get("DEVICE") or ("cuda" if torch.cuda.is_available() else "cpu")


class Net(nn.Module):
    def __init__(self, f, n, k=4):
        super().__init__()
        self.k = k
        b = [nn.Conv2d(3, f, 3, 1, 1), nn.PReLU(f)]
        for _ in range(n):
            b += [nn.Conv2d(f, f, 3, 1, 1), nn.PReLU(f)]
        self.body = nn.ModuleList(b + [nn.Conv2d(f, 3 * k * k, 3, 1, 1)])

    def forward(self, x):
        y = x
        for m in self.body:
            y = m(y)
        return F.pixel_shuffle(y, self.k) + F.interpolate(x, scale_factor=self.k, mode="nearest")


class Pieces(torch.utils.data.IterableDataset):
    def __iter__(self):
        w = torch.utils.data.get_worker_info()
        r = random.Random(w.seed)
        files = glob.glob(data + "/*.webp")
        while True:
            try:
                im = Image.open(r.choice(files))
                if im.mode != "RGB":                         # models stand on nothing: put on a plain colour
                    im = im.convert("RGBA")
                    im = Image.alpha_composite(Image.new("RGBA", im.size, tuple(r.randrange(256) for _ in range(3)) + (255,)), im)
                im = im.convert("RGB")
            except Exception:
                continue
            for _ in range(3):
                s = r.uniform(0.16, 0.7)
                n = int(min(192 / s, im.width, im.height))
                x, y = r.randint(0, im.width - n), r.randint(0, im.height - n)
                a = im.crop((x, y, x + n, y + n))
                if r.random() < 0.3:
                    a = a.rotate(r.uniform(-35, 35), Image.BICUBIC).crop((n // 6, n // 6, n - n // 6, n - n // 6))
                m = max(int(a.width * s), SIZE + 4)
                a = a.resize((m, m), r.choice([Image.BOX, Image.LANCZOS, Image.BICUBIC, Image.HAMMING]))
                if r.random() < 0.6:
                    a = a.filter(ImageFilter.UnsharpMask(r.uniform(0.5, 1.2), r.randint(30, 160), 0))
                if r.random() < 0.8:
                    q = a.quantize(int(2 ** r.uniform(4.6, 8)), method=Image.Quantize.MEDIANCUT)
                    a = a.quantize(palette=q, dither=Image.Dither.FLOYDSTEINBERG if r.random() < 0.8 else Image.Dither.NONE).convert("RGB")
                b = np.asarray(a)
                for _ in range(3):
                    x, y = r.randint(0, m - SIZE), r.randint(0, m - SIZE)
                    p = b[y:y + SIZE, x:x + SIZE]
                    if r.random() < 0.5:
                        p = p[:, ::-1]
                    if p.std() > 3 or r.random() < 0.1:
                        yield torch.from_numpy(p.copy()).permute(2, 0, 1)


def busy():
    """a card shared with other work: BUSY_URL is a ComfyUI's /queue; while it has something to do the training ends with exit 3 and goes on later from its state"""
    url = os.environ.get("BUSY_URL")
    return bool(url) and '"queue_running": []' not in urllib.request.urlopen(url, timeout=10).read(200).decode()


def pause(state, out):
    torch.save(state, out + ".state")
    print("busy: later", flush=True)
    os._exit(3)


def edges(x):
    return x[..., 1:, :] - x[..., :-1, :], x[..., 1:] - x[..., :-1]


if __name__ == "__main__":
    torch.backends.cudnn.benchmark = True
    data, teacher, out = sys.argv[1:4]
    features, layers, steps = map(int, sys.argv[4:7])
    from spandrel import ModelLoader
    HALF = torch.float16 if DEV == "cuda" else torch.float32
    if not teacher.endswith(".pt"):
        T = ModelLoader().load_from_file(teacher).model.eval().to(DEV, HALF)
    if features == 0:                                        # only the teacher's answers to STEPS batches, into OUT.pt: for a machine where he is the slow part
        dl = iter(torch.utils.data.DataLoader(Pieces(), BATCH, num_workers=3))
        xs, ys, t = [], [], time.time()
        for i in range(steps):
            x = next(dl)
            with torch.inference_mode():
                y = (T(x.to(DEV, HALF) / 255).clamp(0, 1) * 255 + 0.5).byte().cpu()
            xs.append(x), ys.append(y[..., 16:-16, 16:-16].clone())
            if i % 50 == 49:
                print(i + 1, "%.0f s" % (time.time() - t), flush=True)
        torch.save((torch.cat(xs), torch.cat(ys)), out)
        os._exit(0)
    net = Net(features, layers).to(DEV)
    print("parameters", sum(p.numel() for p in net.parameters()), "multiplications a small pixel", 9 * features * (3 + features * layers + 48), flush=True)
    opt = torch.optim.AdamW(net.parameters(), 1e-3, betas=(0.9, 0.99), weight_decay=0)
    sched = torch.optim.lr_scheduler.OneCycleLR(opt, 2e-3, total_steps=steps, pct_start=0.05, final_div_factor=100)
    ema = {k: v.detach().clone() for k, v in net.state_dict().items()}
    if teacher.endswith(".pt"):
        X, Y = torch.load(teacher)
    else:
        dl = iter(torch.utils.data.DataLoader(Pieces(), BATCH, num_workers=5, pin_memory=True, prefetch_factor=6))
    t, seen, first = time.time(), 0.0, 1
    if os.path.exists(out + ".state"):
        s = torch.load(out + ".state", map_location=DEV, weights_only=False)
        net.load_state_dict(s["net"]), opt.load_state_dict(s["opt"]), sched.load_state_dict(s["sched"])
        ema, first = s["ema"], s["i"] + 1
    for i in range(first, steps + 1):
        if i % 10 == 0 and busy():
            pause({"net": net.state_dict(), "opt": opt.state_dict(), "sched": sched.state_dict(), "ema": ema, "i": i - 1}, out)
        c = slice(16, -16)
        if teacher.endswith(".pt"):
            j = torch.randint(len(X), (BATCH // 2,))
            x, want = X[j].to(DEV).float() / 255, Y[j].to(DEV).float() / 255
            if random.random() < 0.5:
                x, want = x.flip(3), want.flip(3)
        else:
            x = next(dl).to(DEV).float() / 255
            with torch.no_grad():
                want = T(x.to(HALF)).float().clamp(0, 1)[..., c, c]
        y = net(x)[..., c, c]
        loss = F.l1_loss(y, want) + sum(F.l1_loss(a, b) for a, b in zip(edges(y), edges(want))) + 0.02 * (torch.fft.rfft2(y, norm="ortho") - torch.fft.rfft2(want, norm="ortho")).abs().mean()
        opt.zero_grad(set_to_none=True)
        loss.backward()
        nn.utils.clip_grad_norm_(net.parameters(), 1.0)
        opt.step()
        sched.step()
        d = min(0.999, i / (i + 100))
        for k, v in net.state_dict().items():
            ema[k].lerp_(v, 1 - d)
        seen += F.l1_loss(y.detach(), want).item()
        if i % 500 == 0:
            print(i, "of 255: %.3f" % (seen / 500 * 255), "%.0f s" % (time.time() - t), flush=True)
            seen = 0.0
            torch.save({"params": ema}, out)
    torch.save({"params": ema}, out)
    print("done", flush=True)

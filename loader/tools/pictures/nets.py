"""nets.py: the networks, on a machine with torch and spandrel (MIT: reads the published weights and knows their layers).
    python3 nets.py JOBS.npz MODEL.pth OUT.npz [--cpu]
JOBS: id -> h x w x 3, 8 bits, the surroundings already there (pictures.prepare).  OUT: id -> (h f) x (w f) x 3, f = the network's own factor.  Prints time and multiplications.
ArtCNN (.onnx, brightness only) goes through onnxruntime; its colours are enlarged with a cubic curve."""
import sys, time
import numpy as np

jobs, model, out = sys.argv[1:4]
J = np.load(jobs)
res = {}
if model.endswith(".onnx"):
    import onnxruntime as ort
    s = ort.InferenceSession(model, providers=["CPUExecutionProvider"])
    from pictures import grow
    n = s.get_inputs()[0].name
    t = time.time()
    M = np.array([[0.299, 0.587, 0.114], [-0.168736, -0.331264, 0.5], [0.5, -0.418688, -0.081312]], np.float32)
    for k in J.files:
        a = J[k].astype(np.float32) / 255
        yc = a @ M.T
        y = s.run(None, {n: yc[None, None, ..., 0]})[0][0, 0]
        c = grow(yc[..., 1:], y.shape[0] // a.shape[0])
        res[k] = (np.clip(np.dstack([y, c]) @ np.linalg.inv(M).T, 0, 1) * 255 + 0.5).astype(np.uint8)
    print("cpu %.1f s" % (time.time() - t))
else:
    import torch
    from spandrel import ModelLoader
    dev = "cpu" if "--cpu" in sys.argv or not torch.cuda.is_available() else "cuda"
    m = ModelLoader().load_from_file(model)
    net = m.model.eval().to(dev)
    half = dev == "cuda" and m.supports_half and "--full" not in sys.argv
    if half:
        net = net.half()
    macs = [0]

    def count(mod, i, o):
        w = mod.weight
        macs[0] += w.numel() // (1 if isinstance(mod, torch.nn.Linear) else 1) * (o.shape[-2] * o.shape[-1] if isinstance(mod, torch.nn.Conv2d) else o.numel() // o.shape[-1])
    hooks = [x.register_forward_hook(count) for x in net.modules() if isinstance(x, (torch.nn.Conv2d, torch.nn.Linear))]
    with torch.inference_mode():
        net(torch.zeros(1, 3, 64, 64, device=dev, dtype=torch.float16 if half else torch.float32))
        for h in hooks:
            h.remove()
        print(m.architecture.name, "x%d" % m.scale, "parameters", sum(p.numel() for p in net.parameters()), "multiplications a small pixel", macs[0] // 4096)
        t, px = time.time(), 0
        for k in J.files:
            x = torch.from_numpy(J[k].astype(np.float32) / 255).permute(2, 0, 1)[None].to(dev)
            ph, pw = -x.shape[2] % 16, -x.shape[3] % 16
            x = torch.nn.functional.pad(x, (0, pw, 0, ph), mode="replicate")
            y = net(x.half() if half else x).float().clamp(0, 1)[0].permute(1, 2, 0)
            y = y[:J[k].shape[0] * m.scale, :J[k].shape[1] * m.scale]
            if not torch.isfinite(y).all():
                print("not a number in", k)
            res[k] = (y * 255 + 0.5).byte().cpu().numpy()
            px += x.shape[2] * x.shape[3]
        print(dev, "%d pieces, %.2f million pixels, %.2f s" % (len(res), px / 1e6, time.time() - t))
np.savez(out, **res)

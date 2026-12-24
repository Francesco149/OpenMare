"""export.py: weights of a SRVGGNetCompact (realesr-*, train.py) for net.hlsl, on a machine with torch.   python3 export.py MODEL.pth OUT.net [CHECK.bin]
OUT: 4 x u32 (features, layers, factor, 0), then half floats, layer by layer (first, the middle ones, last): for each group of 4 outputs, each of the 9 places (row by row), each group of 4
inputs: 4 x 4 numbers, one row for each input; then the bias of 4 outputs a group; then (not after the last) the 4 slopes a group.
CHECK: u32 w, h, then a picture of floats (h x w x 3) and the network's answer before the shuffle (h x w x 3 k k), to compare the shader with."""
import sys
import numpy as np
import torch

s = torch.load(sys.argv[1], map_location="cpu")
s = s.get("params_ema", s.get("params", s))
s = {k: v.float() for k, v in s.items()}
convs = sorted({int(k.split(".")[1]) for k, v in s.items() if v.dim() == 4})
f, n = s["body.0.weight"].shape[0], len(convs) - 2
k = int(round((s[f"body.{convs[-1]}.weight"].shape[0] / 3) ** 0.5))
out = [np.array([f, n, k, 0], np.uint32).tobytes()]
for c in convs:
    w, b = s[f"body.{c}.weight"].numpy(), s[f"body.{c}.bias"].numpy()
    o, i = -(-w.shape[0] // 4) * 4, -(-w.shape[1] // 4) * 4
    W = np.zeros((o, i, 3, 3), np.float32)
    W[:w.shape[0], :w.shape[1]] = w
    out.append(W.reshape(o // 4, 4, i // 4, 4, 9).transpose(0, 4, 2, 3, 1).astype(np.float16).tobytes())
    out.append(np.pad(b, (0, o - len(b))).astype(np.float16).tobytes())
    if c != convs[-1]:
        out.append(s[f"body.{c + 1}.weight"].numpy().astype(np.float16).tobytes())
open(sys.argv[2], "wb").write(b"".join(out))
print(f, "features,", n, "layers, x", k, sum(map(len, out)), "bytes")
if len(sys.argv) > 3:
    x = torch.rand(1, 3, 96, 128, generator=torch.Generator().manual_seed(1))
    x = torch.nn.functional.interpolate(x[..., ::8, ::8], size=(96, 128), mode="bicubic").clamp(0, 1)
    y = x
    for c in convs:
        y = torch.nn.functional.conv2d(y, s[f"body.{c}.weight"], s[f"body.{c}.bias"], padding=1)
        if c != convs[-1]:
            y = torch.nn.functional.prelu(y, s[f"body.{c + 1}.weight"])
    with open(sys.argv[3], "wb") as h:
        h.write(np.array([128, 96], np.uint32).tobytes() + x[0].permute(1, 2, 0).numpy().tobytes() + y[0].permute(1, 2, 0).contiguous().numpy().tobytes())

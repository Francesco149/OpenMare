"""edges.py: the outline network of train_edges.py for pieces, on the machine with torch.   python3 edges.py JOBS.npz EDGES.pt OUT.npz      JOBS: id -> h x w, 0 or 255; OUT: 4 times as large"""
import sys
import numpy as np
import torch
from train_edges import Edge

J = np.load(sys.argv[1])
net = Edge()
net.load_state_dict(torch.load(sys.argv[2], map_location="cpu"))
with torch.inference_mode():
    np.savez(sys.argv[3], **{k: (net(torch.from_numpy(J[k].astype(np.float32) / 255)[None, None])[0, 0].clamp(0, 1) * 255 + 0.5).byte().numpy() for k in J.files})
if len(sys.argv) > 4:                                        # the same numbers as export.py writes, slopes 0: net.hlsl reads them
    c = [m for m in net.body if isinstance(m, torch.nn.Conv2d)]
    f = c[0].out_channels
    out = [np.array([f, len(c) - 2, 4, 1], np.uint32).tobytes()]
    for m in c:
        w, b = m.weight.detach().numpy(), m.bias.detach().numpy()
        o, i = -(-w.shape[0] // 4) * 4, -(-w.shape[1] // 4) * 4
        W = np.zeros((o, i, 3, 3), np.float32)
        W[:w.shape[0], :w.shape[1]] = w
        out += [W.reshape(o // 4, 4, i // 4, 4, 9).transpose(0, 4, 2, 3, 1).astype(np.float16).tobytes(), np.pad(b, (0, o - len(b))).astype(np.float16).tobytes()]
        if m is not c[-1]:
            out.append(np.zeros(o, np.float16).tobytes())
    open(sys.argv[4], "wb").write(b"".join(out))

/* weights.S: what fine.cpp enlarges with, inside the DLL.
 * weights/pictures.net: `realesr-general-x4v3` of Real-ESRGAN, Copyright (c) 2021 Xintao Wang, BSD-3-Clause (weights/LICENSE-Real-ESRGAN.txt, goes into the release), numbers rounded to 16 bits:
 *   https://github.com/xinntao/Real-ESRGAN/releases/download/v0.2.5.0/realesr-general-x4v3.pth   sha256 8dc7edb9ac80ccdc30c3a5dca6616509367f05fbc184ad95b731f05bece96292
 *   made by tools/pictures/export.py: 2,427,760 bytes, sha256 184b5b0105d40ba9feee4235b82439d964604b00ad7d09950ae168ceb14dd6e6
 * weights/edges16.net: the outlines, ours (tools/pictures/train_edges.py), 24,560 bytes. */
    .section .rdata, "dr"
    .globl _fine_net, _fine_net_end, _fine_edges, _fine_edges_end
    .balign 4
_fine_net:
    .incbin "display/weights/pictures.net"
_fine_net_end:
    .balign 4
_fine_edges:
    .incbin "display/weights/edges16.net"
_fine_edges_end:

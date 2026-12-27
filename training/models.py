"""
Quantization-aware FastFunnelNet model and binary dataset memmap loader.

Quantization parameters are bit-exact dyadic rationals matching C++ FastFunnelIntNet
in src/nn/funnel_net.hpp (3-bit or 4-bit embeddings, int8 dense weights with uint8
[0, 255/64] clipped activations for _mm256_maddubs_epi16).
"""
import math
import numpy as np
import torch
import torch.nn as nn
import torch.nn.functional as F


def load_bin_memmap(path: str):
    """Memory-map a feature dump written by dump_features (header: int32[4] N,K,V,OUT)."""
    with open(path, "rb") as f:
        hd = np.fromfile(f, dtype="<i4", count=4)
    N, K, V, OUT = int(hd[0]), int(hd[1]), int(hd[2]), int(hd[3])
    X = np.memmap(path, dtype="<u2", mode="r", offset=16, shape=(N, K))
    y = np.memmap(path, dtype=np.uint8, mode="r", offset=16 + N * K * 2, shape=(N,))
    return N, K, V, OUT, X, y


def ste_round(x: torch.Tensor, scale: float, lo: float = None, hi: float = None) -> torch.Tensor:
    y = torch.round(x * scale)
    if lo is not None and hi is not None:
        y = torch.clamp(y, lo, hi)
    y = y / scale
    return x + (y - x).detach()


def act_crelu_cap(x: torch.Tensor, cap: float, floor64: bool) -> torch.Tensor:
    c = torch.clamp(x, 0.0, cap)
    in_r = (x > 0.0) & (x < cap)
    gp = torch.where(in_r, x, 0.03 * x)
    if floor64:
        q = torch.floor(c * 64.0) / 64.0
        return gp + (q - gp).detach()
    return gp + (c - gp).detach()


class FastFunnelNet(nn.Module):
    """Quantized EmbeddingBag + 2-hidden-layer funnel MLP (H -> W1 -> W2 -> OUT)."""

    def __init__(self, V: int, K: int, H: int, widths, OUT: int = 3,
                 ebits: int = 4, cap: float = 255.0 / 64.0):
        super().__init__()
        self.V = V
        self.K = K
        self.H = H
        self.widths = list(widths)
        self.OUT = OUT
        self.ebits = ebits
        self.cap = cap
        self.es = {3: 4.0, 4: 8.0, 5: 16.0}[ebits]
        self.elim = float((1 << (ebits - 1)) - 1)

        self.E = nn.Parameter(torch.randn(V, H) * (0.25 / math.sqrt(K)))
        self.b1 = nn.Parameter(torch.full((H,), 0.25))
        self.fcs = nn.ModuleList()
        in_d = H
        for w in self.widths:
            lin = nn.Linear(in_d, w)
            nn.init.normal_(lin.weight, 0.0, math.sqrt(2.0 / in_d))
            nn.init.constant_(lin.bias, 0.15)
            self.fcs.append(lin)
            in_d = w
        self.head = nn.Linear(in_d, OUT)
        nn.init.normal_(self.head.weight, 0.0, 0.5 / math.sqrt(in_d))
        nn.init.zeros_(self.head.bias)
        self.register_buffer("alive", torch.ones(V, dtype=torch.bool))

    def weight_bytes(self) -> int:
        nal = int(self.alive.sum().item())
        emb_b = (nal * self.H * self.ebits + 7) // 8 + 16
        dense_b = 0
        bias_b = 2 * self.H
        in_d = self.H
        for w in self.widths:
            dense_b += in_d * w
            bias_b += 4 * w
            in_d = w
        dense_b += in_d * self.OUT
        bias_b += 4 * self.OUT
        return emb_b + dense_b + bias_b + ((self.V + 63) // 64) * 10

    def forward(self, x_idx: torch.Tensor) -> torch.Tensor:
        Eq = ste_round(self.E, self.es, -self.elim - 1.0, self.elim) * self.alive.unsqueeze(1).float()
        h = act_crelu_cap(F.embedding_bag(x_idx, Eq, mode="sum") + ste_round(self.b1, 64.0),
                          self.cap, floor64=False)
        for lin in self.fcs:
            h = act_crelu_cap(
                F.linear(h, ste_round(lin.weight, 64.0, -128.0, 127.0), ste_round(lin.bias, 4096.0)),
                self.cap,
                floor64=True,
            )
        return F.linear(h, ste_round(self.head.weight, 64.0, -128.0, 127.0), ste_round(self.head.bias, 4096.0))

#!/usr/bin/env python3
"""
Streaming Quantization-Aware Fast-Funnel Cascade Trainer for nadir.

Trains a 2-stage quantized cascade (compact Stage-1 Gate + higher-capacity Stage-2 Specialist)
and exports bit-exact .fmeta / .alive / .fq files for C++ FastFunnelIntNet packing.

Supports:
  - 3p, 4p, 5p, and 6p endgames (e.g. KRRvKRR ~955M positions via NVMe block-shuffled streaming)
  - OUT=1 (binary Rule-50 overlay), OUT=3 (unbounded WDL), and OUT=5 (direct 5-valued WDL)
  - 3-bit or 4-bit quantized embeddings (--gate-ebits, --spec-ebits)
  - Gate-only mode (--gate-only) for Mode-A BTM gates or tiny 4v1 endgames
"""
import argparse
import math
import os
import queue
import threading
import time
import numpy as np
import torch
import torch.nn.functional as F

from fast_emb_bag import fast_embedding_bag, HAS_TRITON
from models import FastFunnelNet, act_crelu_cap, load_bin_memmap, ste_round


@torch.no_grad()
def clamp_net_(net: FastFunnelNet):
    net.E.clamp_(-(net.elim + 1.0) / net.es, net.elim / net.es)
    net.E.mul_(net.alive.unsqueeze(1))
    for lin in net.fcs:
        lin.weight.clamp_(-2.0, 127.0 / 64.0)
    net.head.weight.clamp_(-2.0, 127.0 / 64.0)


@torch.no_grad()
def make_quant_params(net: FastFunnelNet):
    Eq = ste_round(net.E, net.es, -net.elim - 1.0, net.elim) * net.alive.unsqueeze(1).float()
    b1q = ste_round(net.b1, 64.0)
    w1q = ste_round(net.fcs[0].weight, 64.0, -128.0, 127.0)
    b2q = ste_round(net.fcs[0].bias, 4096.0)
    w2q = ste_round(net.fcs[1].weight, 64.0, -128.0, 127.0)
    b3q = ste_round(net.fcs[1].bias, 4096.0)
    w4q = ste_round(net.head.weight, 64.0, -128.0, 127.0)
    b4q = ste_round(net.head.bias, 4096.0)
    return Eq, b1q, w1q, b2q, w2q, b3q, w4q, b4q


@torch.no_grad()
def eval_forward_cached(net: FastFunnelNet, x_idx: torch.Tensor, qp):
    Eq, b1q, w1q, b2q, w2q, b3q, w4q, b4q = qp
    h = act_crelu_cap(fast_embedding_bag(x_idx, Eq) + b1q, net.cap, floor64=False)
    h = act_crelu_cap(F.linear(h, w1q, b2q), net.cap, floor64=True)
    h = act_crelu_cap(F.linear(h, w2q, b3q), net.cap, floor64=True)
    return F.linear(h, w4q, b4q)


def load_or_build_used_mask(X_mm, N: int, V: int):
    if N > 8_000_000:
        return np.ones(V, dtype=bool)
    used_mask = np.zeros(V, dtype=bool)
    for s0 in range(0, N, 2_000_000):
        used_mask[X_mm[s0 : s0 + 2_000_000].ravel()] = True
    return used_mask


def compute_loss(logits, yb, OUT, alpha, mpen, mth):
    if OUT == 1:
        o = logits.squeeze(1)
        so = torch.where(yb != 0, o, -o)
        mult = torch.where(so <= 0.0, alpha, 1.0)
        if mpen > 0.0:
            mult = mult + mpen * torch.clamp(-so - mth, min=0.0)
        return (F.softplus(-so) * mult * (so <= 5.0).float()).mean()
    ce = F.cross_entropy(logits, yb, reduction="none")
    z_true = logits.gather(1, yb.unsqueeze(1)).squeeze(1)
    z_other = logits.masked_fill(F.one_hot(yb, OUT).bool(), -1e9).max(dim=1).values
    margin = z_true - z_other
    mult = torch.where(margin <= 0.0, alpha, 1.0)
    if mpen > 0.0:
        mult = mult + mpen * torch.clamp(-margin - mth, min=0.0)
    return (ce * mult * (margin <= 5.0).float()).mean()


@torch.no_grad()
def export_funnel(net: FastFunnelNet, prefix: str):
    os.makedirs(os.path.dirname(os.path.abspath(prefix)), exist_ok=True)
    alive_np = net.alive.cpu().numpy().astype(np.uint8)
    nal = int(alive_np.sum())
    W1, W2 = net.widths[0], net.widths[1]
    with open(f"{prefix}.fmeta", "w") as f:
        f.write(f"{net.V} {net.K} {net.H} {W1} {W2} {net.OUT} {net.ebits} {nal}\n")
    alive_np.tofile(f"{prefix}.alive")

    qp = make_quant_params(net)
    parts = [p.cpu().numpy().astype(np.float32).ravel() for p in qp]
    np.concatenate(parts).astype("<f4").tofile(f"{prefix}.fq")


def train_stage(X_store, y_store, on_gpu, N, K, V, OUT, used_mask, out_prefix,
                H, W1, W2, ebits, keep, epochs, polish_epochs, ep_sub, active_hard,
                batch, lr, mpen, mth, stream_block, seed, dev, init_prefix="",
                use_compile=True, use_triton=True):
    torch.manual_seed(seed)
    np.random.seed(seed)
    nused = int(used_mask.sum())
    net = FastFunnelNet(V, K, H, (W1, W2), OUT=OUT, ebits=ebits, cap=255.0 / 64.0).to(dev)
    if init_prefix:
        q = np.fromfile(f"{init_prefix}.fq", dtype="<f4")
        off = 0
        for p, sz in [
            (net.E, V * H), (net.b1, H),
            (net.fcs[0].weight, W1 * H), (net.fcs[0].bias, W1),
            (net.fcs[1].weight, W2 * W1), (net.fcs[1].bias, W2),
            (net.head.weight, OUT * W2), (net.head.bias, OUT),
        ]:
            p.data.copy_(torch.from_numpy(q[off : off + sz].reshape(p.shape)).to(dev))
            off += sz
        net.alive.copy_(torch.from_numpy(np.fromfile(f"{init_prefix}.alive", dtype=np.uint8).astype(bool)).to(dev))
        print(f"  Warm-started weights from {init_prefix} (alive={int(net.alive.sum())})", flush=True)
    else:
        net.alive.copy_(torch.from_numpy(used_mask).to(dev))
    clamp_net_(net)
    opt = torch.optim.Adam(net.parameters(), lr=lr, eps=1e-6)

    can_triton = use_triton and HAS_TRITON and dev.type == "cuda" and (H & (H - 1)) == 0 and 16 <= H <= 256

    def eager_quant_E():
        return ste_round(net.E, net.es, -net.elim - 1.0, net.elim) * net.alive.unsqueeze(1).float()

    def eager_tail_loss(emb_sum, yb):
        h = act_crelu_cap(emb_sum + ste_round(net.b1, 64.0), net.cap, floor64=False)
        for lin in net.fcs:
            h = act_crelu_cap(
                F.linear(h, ste_round(lin.weight, 64.0, -128.0, 127.0), ste_round(lin.bias, 4096.0)),
                net.cap, floor64=True,
            )
        lo = F.linear(h, ste_round(net.head.weight, 64.0, -128.0, 127.0), ste_round(net.head.bias, 4096.0))
        return compute_loss(lo, yb, OUT, 2.0, mpen, mth)

    def eager_step_loss(xb, yb):
        return compute_loss(net(xb if xb.dtype == torch.int32 else xb.to(torch.int32)), yb, OUT, 2.0, mpen, mth)

    quant_E_fn, tail_loss_fn, step_loss = eager_quant_E, eager_tail_loss, eager_step_loss
    if use_compile and dev.type == "cuda" and hasattr(torch, "compile"):
        try:
            if can_triton:
                quant_E_fn = torch.compile(eager_quant_E)
                tail_loss_fn = torch.compile(eager_tail_loss)
                print(f"  Triton fast_embedding_bag + torch.compile enabled (batch={batch})", flush=True)
            else:
                step_loss = torch.compile(eager_step_loss)
                print(f"  torch.compile enabled (batch={batch})", flush=True)
        except Exception as e:
            print(f"  torch.compile disabled ({e})", flush=True)
            quant_E_fn, tail_loss_fn, step_loss = eager_quant_E, eager_tail_loss, eager_step_loss

    best_err = N + 1
    hard_buf = None
    total_eps = epochs + polish_epochs
    t0 = time.time()

    def iter_batches(is_polish=False):
        if on_gpu:
            if not is_polish and ep_sub > 0 and ep_sub < N:
                if active_hard and hard_buf is not None and hard_buf.numel() > 0:
                    nh = ep_sub // 2
                    nu = ep_sub - nh
                    ih = hard_buf[torch.randint(0, hard_buf.numel(), (nh,), device=dev)]
                    iu = torch.randint(0, N, (nu,), device=dev)
                    perm = torch.cat([ih, iu])
                    perm = perm[torch.randperm(perm.numel(), device=dev)]
                else:
                    perm = torch.randint(0, N, (ep_sub,), device=dev)
            else:
                perm = torch.randperm(N, device=dev)
            for s0 in range(0, perm.numel(), batch):
                idx = perm[s0 : s0 + batch]
                yield X_store[idx], y_store[idx].to(torch.int64)
        else:
            blk = max(batch, (stream_block // batch) * batch)
            starts = list(range(0, N, blk))
            np.random.shuffle(starts)
            if not is_polish and ep_sub > 0 and ep_sub < N:
                starts = starts[: max(1, (ep_sub + blk - 1) // blk)]
            q = queue.Queue(maxsize=2)

            def _prefetch():
                try:
                    for b0 in starts:
                        b1 = min(N, b0 + blk)
                        xb_cpu = torch.from_numpy(np.array(X_store[b0:b1], dtype=np.int16, copy=True))
                        yb_cpu = torch.from_numpy(np.array(y_store[b0:b1], dtype=np.uint8, copy=True))
                        if dev.type == "cuda":
                            xb_cpu = xb_cpu.pin_memory()
                            yb_cpu = yb_cpu.pin_memory()
                        q.put((xb_cpu, yb_cpu))
                finally:
                    q.put(None)

            th = threading.Thread(target=_prefetch, daemon=True)
            th.start()
            while True:
                item = q.get()
                if item is None:
                    break
                xb_cpu, yb_cpu = item
                xb_blk = xb_cpu.to(dev, non_blocking=True)
                yb_blk = yb_cpu.to(dev, non_blocking=True)
                bperm = torch.randperm(xb_blk.shape[0], device=dev)
                for s0 in range(0, xb_blk.shape[0], batch):
                    idx = bperm[s0 : s0 + batch]
                    yield xb_blk[idx], yb_blk[idx].to(torch.int64)
            th.join()

    for ep in range(1, total_eps + 1):
        is_polish = ep > epochs
        if not is_polish:
            frac = ep / epochs
            warm = min(1.0, 0.25 + ep / 2.0)
            if frac <= 0.35:
                decay = 1.0
            else:
                df = (frac - 0.35) / 0.65
                decay = 0.05 + 0.95 * 0.5 * (1.0 + math.cos(math.pi * df))
            cur_lr = lr * warm * decay
        else:
            pfrac = (ep - epochs) / max(1, polish_epochs)
            cur_lr = lr * (0.005 + 0.045 * 0.5 * (1.0 + math.cos(math.pi * pfrac)))
        for pg in opt.param_groups:
            pg["lr"] = cur_lr

        if not is_polish and on_gpu and active_hard and ep >= 6 and (ep % 6 == 0):
            net.eval()
            with torch.no_grad():
                qp = make_quant_params(net)
                pn = min(5_000_000, N)
                pi_all = torch.randint(0, N, (pn,), device=dev) if pn < N else torch.arange(N, device=dev)
                hparts = []
                for s0 in range(0, pn, 65536):
                    pi = pi_all[s0 : s0 + 65536]
                    lo = eval_forward_cached(net, X_store[pi].to(torch.int32), qp)
                    yb = y_store[pi].to(torch.int64)
                    if OUT == 1:
                        o = lo.squeeze(1)
                        pred = (o > 0.0).long()
                        m = o.abs()
                    else:
                        t2 = torch.topk(lo, 2, dim=1)
                        pred = t2.indices[:, 0]
                        m = t2.values[:, 0] - t2.values[:, 1]
                    kp = (pred != yb) | (m <= 1.8)
                    if kp.any():
                        hparts.append(pi[kp])
                if hparts:
                    hard_buf = torch.cat(hparts)

        net.train()
        for xb, yb in iter_batches(is_polish=is_polish):
            opt.zero_grad(set_to_none=True)
            if can_triton:
                Eq = quant_E_fn() if xb.shape[0] == batch else eager_quant_E()
                es = fast_embedding_bag(xb, Eq)
                loss = (tail_loss_fn if xb.shape[0] == batch else eager_tail_loss)(es, yb)
            else:
                fn = step_loss if xb.shape[0] == batch else eager_step_loss
                loss = fn(xb, yb)
            loss.backward()
            torch.nn.utils.clip_grad_norm_(net.parameters(), 1.0)
            opt.step()
            clamp_net_(net)

        if not is_polish and keep > 0 and keep < nused:
            s = min(1.0, max(0.0, (frac - 0.10) / 0.50))
            target = keep + int((nused - keep) * ((1.0 - s) ** 3))
            ai = torch.nonzero(net.alive, as_tuple=False).squeeze(1)
            if ai.numel() > target:
                st = opt.state[net.E]
                v2 = st["exp_avg_sq"][ai] if "exp_avg_sq" in st else torch.ones_like(net.E[ai])
                sal = (net.E[ai].detach() ** 2 * torch.sqrt(v2 + 1e-12)).sum(dim=1)
                net.alive[ai[torch.topk(sal, k=ai.numel() - target, largest=False).indices]] = False
                clamp_net_(net)

        do_full = on_gpu or (ep == epochs) or is_polish
        if ep == 1 or (ep % 10 == 0) or ep == epochs or is_polish:
            net.eval()
            err = 0
            n_eval = N if do_full else min(N, 2_000_000)
            with torch.no_grad():
                qp = make_quant_params(net)
                eb = max(65536, batch * 2)
                if do_full:
                    for s0 in range(0, N, eb):
                        if on_gpu:
                            xb = X_store[s0 : s0 + eb].to(torch.int32)
                            yb = y_store[s0 : s0 + eb].to(torch.int64)
                        else:
                            xb = torch.from_numpy(np.array(X_store[s0 : s0 + eb], dtype=np.int16, copy=True)).to(dev).to(torch.int32)
                            yb = torch.from_numpy(np.array(y_store[s0 : s0 + eb], dtype=np.uint8, copy=True)).to(dev).to(torch.int64)
                        lo = eval_forward_cached(net, xb, qp)
                        pred = (lo.squeeze(1) > 0.0).long() if OUT == 1 else lo.argmax(dim=1)
                        err += int((pred != yb).sum().item())
                else:
                    n_chunks = min(128, max(1, N // eb))
                    stride = max(eb, N // n_chunks)
                    n_eval = 0
                    for ci in range(n_chunks):
                        s0 = ci * stride
                        s1 = min(N, s0 + eb)
                        if s0 >= s1:
                            break
                        n_eval += (s1 - s0)
                        xb = torch.from_numpy(np.array(X_store[s0:s1], dtype=np.int16, copy=True)).to(dev).to(torch.int32)
                        yb = torch.from_numpy(np.array(y_store[s0:s1], dtype=np.uint8, copy=True)).to(dev).to(torch.int64)
                        lo = eval_forward_cached(net, xb, qp)
                        pred = (lo.squeeze(1) > 0.0).long() if OUT == 1 else lo.argmax(dim=1)
                        err += int((pred != yb).sum().item())
            scaled = int(round(err * (N / float(n_eval))))
            if do_full:
                if not on_gpu and ep == epochs:
                    best_err = N + 1
                if err < best_err:
                    best_err = err
                    export_funnel(net, out_prefix)
            elif scaled < best_err:
                best_err = scaled
                export_funnel(net, out_prefix)
            tag = "" if do_full else " [2M-est]"
            print(f"  ep {ep:3d}/{total_eps} lr={cur_lr:.4f} t={time.time()-t0:5.1f}s "
                  f"alive={int(net.alive.sum())} err={scaled:,}/{N:,} ({100*err/n_eval:.4f}%) "
                  f"best={best_err:,}{tag}", flush=True)

    q = np.fromfile(f"{out_prefix}.fq", dtype="<f4")
    off = 0
    for p, sz in [
        (net.E, V * H), (net.b1, H),
        (net.fcs[0].weight, W1 * H), (net.fcs[0].bias, W1),
        (net.fcs[1].weight, W2 * W1), (net.fcs[1].bias, W2),
        (net.head.weight, OUT * W2), (net.head.bias, OUT),
    ]:
        p.data.copy_(torch.from_numpy(q[off : off + sz].reshape(p.shape)).to(dev))
        off += sz
    net.alive.copy_(torch.from_numpy(np.fromfile(f"{out_prefix}.alive", dtype=np.uint8).astype(bool)).to(dev))
    return net


def main():
    ap = argparse.ArgumentParser(description="Train a 2-stage quantized Fast-Funnel cascade for nadir.")
    ap.add_argument("data", help="Feature dump (.bin) produced by dump_features")
    ap.add_argument("out_prefix", help="Output prefix (writes _gate/_spec .fmeta/.alive/.fq and _cascade.info)")
    ap.add_argument("--gate-H", type=int, default=32)
    ap.add_argument("--gate-W1", type=int, default=64)
    ap.add_argument("--gate-W2", type=int, default=32)
    ap.add_argument("--gate-ebits", type=int, default=4, choices=[3, 4])
    ap.add_argument("--gate-keep", type=int, default=2400)
    ap.add_argument("--gate-epochs", type=int, default=45)
    ap.add_argument("--gate-ep-sub", type=int, default=4000000)
    ap.add_argument("--gate-th", type=float, default=0.0, help="Margin threshold for specialist slice (0 = auto)")
    ap.add_argument("--gate-only", action="store_true", help="Train only Stage-1 Gate (e.g. Mode-A BTM or tiny 4v1)")
    ap.add_argument("--max-hard-gb", type=float, default=3.8)
    ap.add_argument("--spec-H", type=int, default=128)
    ap.add_argument("--spec-W1", type=int, default=128)
    ap.add_argument("--spec-W2", type=int, default=64)
    ap.add_argument("--spec-ebits", type=int, default=4, choices=[3, 4])
    ap.add_argument("--spec-keep", type=int, default=5500)
    ap.add_argument("--spec-epochs", type=int, default=70)
    ap.add_argument("--spec-polish", type=int, default=2)
    ap.add_argument("--spec-ep-sub", type=int, default=3500000)
    ap.add_argument("--spec-lr", type=float, default=0.004)
    ap.add_argument("--gate-batch", type=int, default=32768)
    ap.add_argument("--spec-batch", type=int, default=16384)
    ap.add_argument("--no-compile", action="store_true")
    ap.add_argument("--no-triton", action="store_true")
    ap.add_argument("--resume-spec-from", type=str, default="")
    ap.add_argument("--binarize-class", type=int, default=-1)
    ap.add_argument("--vram-gb", type=float, default=4.5)
    ap.add_argument("--seed", type=int, default=1)
    args = ap.parse_args()

    dev = torch.device("cuda" if torch.cuda.is_available() else "cpu")
    if dev.type == "cuda":
        torch.backends.cuda.matmul.allow_tf32 = False
        torch.backends.cudnn.allow_tf32 = False

    N, K, V, OUT, X_mm, y_mm = load_bin_memmap(args.data)
    if args.binarize_class >= 0:
        y_mm = (np.asarray(y_mm) == args.binarize_class).astype(np.uint8)
        OUT = 1
        print(f"Binarized: target=(y=={args.binarize_class}), pos={int(y_mm.sum()):,} ({100*y_mm.mean():.2f}%)", flush=True)

    if args.resume_spec_from:
        used_mask = np.fromfile(f"{args.resume_spec_from}.alive", dtype=np.uint8).astype(bool)
        data_gb = (N * K * 2 + N) / (1024**3)
        s2_on_gpu = (dev.type == "cuda") and (data_gb <= args.vram_gb + 0.5)
        X_s2 = torch.from_numpy(np.array(X_mm, dtype=np.int16, copy=True)).to(dev) if s2_on_gpu else X_mm
        y_s2 = torch.from_numpy(np.array(y_mm, dtype=np.uint8, copy=True)).to(dev) if s2_on_gpu else y_mm
        spec_prefix = f"{args.out_prefix}_spec"
        train_stage(X_s2, y_s2, s2_on_gpu, N, K, V, OUT, used_mask, spec_prefix,
                    H=args.spec_H, W1=args.spec_W1, W2=args.spec_W2, ebits=args.spec_ebits,
                    keep=args.spec_keep, epochs=args.spec_epochs,
                    polish_epochs=args.spec_polish if s2_on_gpu else 0,
                    ep_sub=min(N, args.spec_ep_sub), active_hard=s2_on_gpu,
                    batch=args.spec_batch, lr=args.spec_lr, mpen=1.5, mth=1.25,
                    stream_block=262144, seed=args.seed + 200, dev=dev,
                    init_prefix=args.resume_spec_from,
                    use_compile=not args.no_compile, use_triton=not args.no_triton)
        return

    used_mask = load_or_build_used_mask(X_mm, N, V)
    nused = int(used_mask.sum())
    data_gb = (N * K * 2 + N) / (1024**3)
    on_gpu = (dev.type == "cuda") and (data_gb <= args.vram_gb)
    print(f"=== FAST FUNNEL CASCADE: {args.data} (N={N:,}, K={K}, V={V}, used={nused}, OUT={OUT}, "
          f"{data_gb:.2f}GB, dev={dev}, on_gpu={on_gpu}) ===", flush=True)

    if on_gpu:
        X_s1 = torch.from_numpy(np.array(X_mm, dtype=np.int16, copy=True)).to(dev)
        y_s1 = torch.from_numpy(np.array(y_mm, dtype=np.uint8, copy=True)).to(dev)
    else:
        X_s1, y_s1 = X_mm, y_mm

    gate_prefix = f"{args.out_prefix}_gate"
    print(f"[Stage 1] Gate H={args.gate_H}->{args.gate_W1}->{args.gate_W2} {args.gate_ebits}b "
          f"keep={args.gate_keep} -> {gate_prefix}", flush=True)
    gate = train_stage(X_s1, y_s1, on_gpu, N, K, V, OUT, used_mask, gate_prefix,
                       H=args.gate_H, W1=args.gate_W1, W2=args.gate_W2, ebits=args.gate_ebits,
                       keep=args.gate_keep, epochs=args.gate_epochs, polish_epochs=0,
                       ep_sub=args.gate_ep_sub, active_hard=on_gpu, batch=args.gate_batch,
                       lr=0.005, mpen=2.0, mth=1.25, stream_block=262144, seed=args.seed, dev=dev,
                       use_compile=not args.no_compile, use_triton=not args.no_triton)
    if args.gate_only:
        print(f"GATE-ONLY COMPLETE -> {gate_prefix}", flush=True)
        return

    t_sc = time.time()
    gate.eval()
    margins = np.empty(N, dtype=np.float16)
    wrongs = np.empty(N, dtype=bool)
    with torch.no_grad():
        qp_g = make_quant_params(gate)
        eb = 65536
        for s0 in range(0, N, eb):
            if on_gpu:
                xb = X_s1[s0 : s0 + eb].to(torch.int32)
                yb = y_s1[s0 : s0 + eb].to(torch.int64)
            else:
                xb = torch.from_numpy(np.array(X_mm[s0 : s0 + eb], dtype=np.int16, copy=True)).to(dev).to(torch.int32)
                yb = torch.from_numpy(np.array(y_mm[s0 : s0 + eb], dtype=np.uint8, copy=True)).to(dev).to(torch.int64)
            lo = eval_forward_cached(gate, xb, qp_g)
            if OUT == 1:
                o = lo.squeeze(1)
                pred = (o > 0.0).long()
                m = o.abs()
            else:
                t2 = torch.topk(lo, 2, dim=1)
                pred = t2.indices[:, 0]
                m = t2.values[:, 0] - t2.values[:, 1]
            margins[s0 : s0 + eb] = m.cpu().numpy()
            wrongs[s0 : s0 + eb] = (pred != yb).cpu().numpy()
    print(f"[Stage 1] Scored {N:,} rows in {time.time()-t_sc:.1f}s: "
          f"gate_err={int(wrongs.sum()):,} ({100*wrongs.mean():.3f}%)", flush=True)
    del gate
    if on_gpu:
        del X_s1, y_s1
        torch.cuda.empty_cache()

    row_bytes = K * 2 + 1
    chosen_th = args.gate_th
    prev_go = None
    th = 1.5
    while th <= 6.01:
        hm = margins <= th
        nh = int(hm.sum())
        go = int((wrongs & (~hm)).sum())
        gb = nh * row_bytes / (1024**3)
        print(f"  th={th:.1f}: hard={nh:10,} ({100*nh/N:5.2f}%, {gb:.2f}GB) | gate_out={go:7,}", flush=True)
        if args.gate_th <= 0.0:
            marginal_ok = (prev_go is None) or (th <= 3.5) or ((prev_go - go) >= max(1500, int(0.00003 * N)))
            if gb <= args.max_hard_gb and (nh / N <= 0.38 or th <= 2.0) and marginal_ok:
                chosen_th = th
            elif th >= 3.5:
                break
        elif th >= 3.5:
            break
        prev_go = go
        th = round(th + 0.5, 2)
    if chosen_th <= 0.0:
        chosen_th = 2.0
    print(f"[Stage 2] Selected gate_th = {chosen_th:.2f}", flush=True)

    hard_mask = margins <= chosen_th
    n_hard = int(hard_mask.sum())
    hard_gb = n_hard * row_bytes / (1024**3)
    s2_on_gpu = (dev.type == "cuda") and (hard_gb <= args.vram_gb + 0.5)
    t_ex = time.time()
    if s2_on_gpu:
        X_hard_np = np.empty((n_hard, K), dtype=np.int16)
        y_hard_np = np.empty(n_hard, dtype=np.uint8)
        pos = 0
        for s0 in range(0, N, 2_000_000):
            s1 = min(N, s0 + 2_000_000)
            mb = hard_mask[s0:s1]
            c = int(mb.sum())
            if c > 0:
                X_hard_np[pos : pos + c] = np.asarray(X_mm[s0:s1], dtype=np.int16)[mb]
                y_hard_np[pos : pos + c] = np.asarray(y_mm[s0:s1], dtype=np.uint8)[mb]
                pos += c
        X_s2 = torch.from_numpy(X_hard_np).to(dev)
        y_s2 = torch.from_numpy(y_hard_np).to(dev)
        del X_hard_np, y_hard_np
    else:
        hpath = f"{args.out_prefix}_hard.bin"
        y_parts = []
        with open(hpath, "wb") as f:
            np.array([n_hard, K, V, OUT], dtype="<i4").tofile(f)
            for s0 in range(0, N, 2_000_000):
                s1 = min(N, s0 + 2_000_000)
                mb = hard_mask[s0:s1]
                if mb.any():
                    np.asarray(X_mm[s0:s1], dtype="<u2")[mb].tofile(f)
                    y_parts.append(np.asarray(y_mm[s0:s1], dtype=np.uint8)[mb])
            for yp in y_parts:
                yp.tofile(f)
        del y_parts
        _, _, _, _, X_s2, y_s2 = load_bin_memmap(hpath)
    del margins, wrongs, hard_mask
    print(f"[Stage 2] Extracted {n_hard:,} hard rows ({100*n_hard/N:.2f}%, {hard_gb:.2f}GB) "
          f"in {time.time()-t_ex:.1f}s -> VRAM={s2_on_gpu}", flush=True)

    spec_prefix = f"{args.out_prefix}_spec"
    print(f"[Stage 2] Spec H={args.spec_H}->{args.spec_W1}->{args.spec_W2} {args.spec_ebits}b "
          f"keep={args.spec_keep} -> {spec_prefix}", flush=True)
    train_stage(X_s2, y_s2, s2_on_gpu, n_hard, K, V, OUT, used_mask, spec_prefix,
                H=args.spec_H, W1=args.spec_W1, W2=args.spec_W2, ebits=args.spec_ebits,
                keep=args.spec_keep, epochs=args.spec_epochs,
                polish_epochs=args.spec_polish if s2_on_gpu else 0,
                ep_sub=min(n_hard, args.spec_ep_sub), active_hard=s2_on_gpu,
                batch=args.spec_batch, lr=args.spec_lr, mpen=1.5, mth=1.25,
                stream_block=262144, seed=args.seed + 100, dev=dev,
                use_compile=not args.no_compile, use_triton=not args.no_triton)

    with open(f"{args.out_prefix}_cascade.info", "w") as f:
        f.write(f"gate_th={chosen_th:.4f}\ngate_prefix={gate_prefix}\nspec_prefix={spec_prefix}\n"
                f"gate_ebits={args.gate_ebits}\nspec_ebits={args.spec_ebits}\n")
    print(f"FAST CASCADE COMPLETE! gate_th={chosen_th:.2f} -> {args.out_prefix}_cascade.info", flush=True)


if __name__ == "__main__":
    main()

# Neural Tablebase Training Pipeline (5-Piece & 6-Piece)

This directory contains the self-contained C++ and PyTorch pipeline used to train, pack, and exhaustively verify exact `.nndec` neural decoders and `.r50` 50-move-rule overlays for 5-piece and 6-piece endgames.

Every trained model is converted into a **0-error exact decoder** by combining:
1. A compact quantized **Fast-Funnel neural cascade** (`FastFunnelNet`: 3-bit or 4-bit pruned embeddings + `int8` dense layers with `[0, 255/64]` `uint8` activations matching `_mm256_maddubs_epi16`).
2. A **56-bit sharded Margin-Band Ribbon** static retrieval filter (`~1.04 bits/key`) covering ambiguous low-margin states.
3. A **bucketed sorted `OutlierTable`** covering the rare high-margin misclassifications.

Because every legal position is checked exhaustively during packing (`pack_nndec`), the resulting `.nndec` file is **mathematically exact (0 errors)** against Syzygy `.rtbw` — never an approximation.

## Prerequisites

- C++17 compiler (`g++` with OpenMP) and `make`
- Syzygy `.rtbw` files for the target endgame (and any reachable sub-endgames not already in `tables/`)
- Python 3.10+ with PyTorch (CUDA GPU recommended; Triton optional for ~2.6× faster `EmbeddingBag`):

```bash
pip install -r training/requirements.txt
make AVX2=1 -j$(nproc) all training
```

## Tools

| Tool | Purpose |
|---|---|
| `enumerate_corpus` | Multi-threaded canonical enumerator & Fathom prober (`<out>.pos64`, `.wdl8`, optional `.wdl5`) |
| `dump_features` | Streams unresolved quiet positions with O(1) static features to `[N, K, V, OUT] + X + y` binary |
| `train_cascade.py` | PyTorch QAT trainer for 2-stage Gate + Specialist cascades (VRAM-resident or NVMe-streaming) |
| `pack_nndec` | Packs `.fmeta/.alive/.fq` + 56-bit Ribbon + `OutlierTable` into standalone `.nndec` and exhaustively verifies 0 errors |
| `pack_r50_overlay` | Packs Tier-3 1-bit neural `.r50` overlays (`R50OVL01 kind=2`, external base + Mode-A) and exhaustively verifies 0 errors |
| `build_r50_tier2` | Zero-training exact sparse `.r50` (`R50OVL01 kind=1`) builder for classes with few BL/CW states |

## Example 1: Training a 5-Piece Unbounded Endgame (e.g. `KBPvKR`)

```bash
# 1. Enumerate canonical positions + Syzygy WDL labels
./build/enumerate_corpus --material KBPvKR --wdl-dir /path/to/syzygy --out work/cache/KBPvKR

# 2. Extract unresolved quiet positions for WTM and BTM
./build/dump_features --material KBPvKR --cache work/cache/KBPvKR --tables tables \
  --wdl-dir /path/to/syzygy --task wtm3 --out work/data/KBPvKR_wtm3.bin
./build/dump_features --material KBPvKR --cache work/cache/KBPvKR --tables tables \
  --wdl-dir /path/to/syzygy --task btm3 --out work/data/KBPvKR_btm3.bin

# 3. Train WTM 2-stage cascade and BTM Mode-A Gate (RTX 4060: ~5-7 min total)
python3 training/train_cascade.py work/data/KBPvKR_wtm3.bin work/models/KBPvKR_wtm \
  --gate-H 32 --gate-W1 64 --gate-W2 32 --gate-keep 2400 --gate-epochs 45 \
  --spec-H 128 --spec-W1 128 --spec-W2 64 --spec-keep 7000 --spec-epochs 70
python3 training/train_cascade.py work/data/KBPvKR_btm3.bin work/models/KBPvKR_btm \
  --gate-only --gate-H 32 --gate-W1 64 --gate-W2 32 --gate-keep 2400 --gate-epochs 45

# 4. Pack exact .nndec and exhaustively verify 0 errors across all 504.8M canonical states
./build/pack_nndec --material KBPvKR --mode 3val --tables tables --wdl-dir /path/to/syzygy \
  --cache work/cache/KBPvKR --wtm-prefix work/models/KBPvKR_wtm --btm-prefix work/models/KBPvKR_btm \
  --no-mode-b --save-bin work/out/KBPvKR
```

## Example 2: Training a 6-Piece Endgame (`KRRvKRR`)

See [docs/TRAINING_6P.md](../docs/TRAINING_6P.md) for the full 6-piece streaming workflow, disk/VRAM requirements, and verified `KRRvKRR` benchmark (`955.2M` canonical WTM states compressed from `49.77 MiB` `.rtbw` into a `5.55 MiB` exact `.nndec` file using `--mode sym6p`).

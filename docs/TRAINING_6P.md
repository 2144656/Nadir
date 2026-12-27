# Training 5-Piece and 6-Piece Exact Neural Tablebases

The `training/` toolkit lets you train, pack, and exhaustively verify exact `.nndec` decoders for new 5-piece or 6-piece endgames on a single consumer GPU (tested on an 8 GB NVIDIA RTX 4060 Laptop GPU and 24-thread CPU).

Unlike standard neural network evaluation, **every `.nndec` table produced by this pipeline is exhaustively checked for 0 errors** across 100% of legal canonical positions by pairing the quantized cascade with a 56-bit sharded Ribbon filter and exact `OutlierTable`.

---

## 1. Case Study: 6-Piece `KRRvKRR` (Exact WDL + 50-Move Rule)

`KRRvKRR` is a classic, tactically rich 6-piece rook endgame:
- **Canonical WTM legal positions:** `955,246,782` (color-symmetric, so BTM maps identically to WTM via `flip_color_dual`).
- **50-move rule census:** `0 / 955,246,782` CursedWin / BlessedLoss states — meaning unbounded 3-valued `KRRvKRR` is **already 100% exact under the 50-move rule**.
- **Syzygy `.rtbw` size:** `49.77 MiB` (`52,189,648 B`).
- **Verified `nadir` `.nndec` result (`--mode sym6p`):**
  - Stage-1 Gate (`H64 -> 64 -> 32`, `133.7 KiB`) + Stage-2 Specialist (`H256 -> 256 -> 128`, `1.14 MiB`, 4-bit embeddings) + 56-bit Ribbon (`2.40 MiB`) + Outliers (`1.89 MiB`): **`5.55 MiB` (`5,818,522 B`, `8.97×` smaller** than `.rtbw`; `8.28×` across its full 5-class self-contained closure incl. runtime), **0 errors** across all `955,246,782` canonical + `59,702,924` symmetry/color-dual states, direct-bitboard latency **`1,749 ns` Hot / `3,586 ns` Interleaved / `9,184 ns` Cold-L3 (AVX2)** vs `1,198 / 1,847 / 4,050 ns` Fathom, with captures resolved by the built-in 5-piece `KRRvKR` symbolic decoder (zero Fathom at runtime).

---

## 2. Resource Requirements for 6-Piece Training

| Resource | 5-Piece Class (~150M–500M) | 6-Piece `KRRvKRR` (~955M WTM) |
|---|---|---|
| Disk (temporary `.pos64` + `.wdl8` + `.bin` feature dump) | 4–15 GB | ~55–75 GB (NVMe SSD strongly recommended) |
| System RAM | 4–8 GB | 16–32 GB (streaming chunked I/O) |
| GPU VRAM | 8 GB (most stages fit in VRAM) | 8 GB (NVMe block-shuffled streaming) |
| Wall-clock time (RTX 4060 + 24-thread CPU) | ~5–12 min per class | ~1.5–2 hours end-to-end |

---

## 3. Step-by-Step: Training 6-Piece `KRRvKRR`

### Step 1: Build the C++ training tools and install Python dependencies

```bash
make AVX2=1 -j$(nproc) all training
pip install -r training/requirements.txt
```

Make sure you have `KRRvKRR.rtbw` (and the 5-piece subtable `KRRvKR.rtbw` if not using `nadir`'s built-in tables) in `/path/to/syzygy`.

### Step 2: Enumerate canonical WTM positions

Because `KRRvKRR` is color-symmetric, pass `--wtm-only` to cut corpus disk space in half (~8.1 GB total for `.pos64` + `.wdl8`):

```bash
./build/enumerate_corpus \
  --material KRRvKRR \
  --wdl-dir /path/to/syzygy \
  --out work/cache/KRRvKRR \
  --mode unbounded \
  --wtm-only \
  --threads 16
```

### Step 3: Dump unresolved quiet features

Positions resolved immediately by a winning capture or checkmate/stalemate are filtered out using `nadir`'s 5-piece `KRRvKR` decoder, leaving only unresolved quiet positions:

```bash
./build/dump_features \
  --material KRRvKRR \
  --cache work/cache/KRRvKRR \
  --tables tables \
  --wdl-dir /path/to/syzygy \
  --task wtm3 \
  --out work/data/KRRvKRR_wtm3.bin \
  --threads 16
```

### Step 4: Train the 2-stage quantized Fast-Funnel cascade

When the feature dump exceeds `--vram-gb` (default `4.5 GB`), `train_cascade.py` automatically switches to asynchronous pinned-memory block-shuffled NVMe streaming:

```bash
python3 training/train_cascade.py \
  work/data/KRRvKRR_wtm3.bin \
  work/models/KRRvKRR_wtm \
  --gate-H 64 --gate-W1 64 --gate-W2 32 --gate-keep 4000 --gate-epochs 30 --gate-ep-sub 16000000 \
  --spec-H 256 --spec-W1 256 --spec-W2 128 --spec-keep 8512 --spec-epochs 45 --spec-ep-sub 16000000 \
  --vram-gb 4.5
```

This writes:
- `work/models/KRRvKRR_wtm_gate.{fmeta,alive,fq}`
- `work/models/KRRvKRR_wtm_spec.{fmeta,alive,fq}`
- `work/models/KRRvKRR_wtm_cascade.info` (including auto-selected `gate_th`)

### Step 5: Pack exact `.nndec` and exhaustively verify 0 errors

```bash
./build/pack_nndec \
  --material KRRvKRR \
  --mode sym6p \
  --tables tables \
  --wdl-dir /path/to/syzygy \
  --cache work/cache/KRRvKRR \
  --wtm-prefix work/models/KRRvKRR_wtm \
  --save-bin work/out/KRRvKRR
```

This builds the 56-bit sharded Ribbon + `OutlierTable`, exhaustively checks **all 955,246,782 canonical positions** plus 59.7M random D8/color-dual transforms, asserts **0 errors**, and saves `work/out/KRRvKRR.nndec`.

### Step 6: Load into `nadir` immediately

Drop the resulting file into your tables directory as `tables/unbounded/KRRvKRR.nndec` (or `tables/KRRvKRR.nndec`):

```bash
cp work/out/KRRvKRR.nndec tables/unbounded/KRRvKRR.nndec
./build/nadir_cli info --tables tables
./build/nadir_cli eval --tables tables --fen "7k/rr6/8/8/8/8/RR6/K7 w - - 0 1"
```

`Tablebase::init()` automatically discovers any valid `<MATERIAL>.nndec` file in `tables/` (including 6-piece materials) with zero code changes or recompilation.

---

## 4. Extending to Asymmetric 6-Piece Endgames

For an asymmetric 6-piece endgame (e.g. `KQPvKRQ` or `KRRvKBN`):
1. Enumerate **both turns** (omit `--wtm-only`).
2. Dump both `--task wtm3` and `--task btm3`.
3. Train a full 2-stage cascade for WTM and a `--gate-only` BTM gate (for Mode-A compact storage), then pack with `--mode 3val --no-mode-b`.
4. Note that any reachable 5-piece capture/promotion sub-endgames are already covered by `nadir`'s complete 145-class 3–5 piece tablebase; 6-piece pawnful endgames that promote into another 6-piece class require that target 6-piece `.nndec` (or Fathom during packing) to be available as well.

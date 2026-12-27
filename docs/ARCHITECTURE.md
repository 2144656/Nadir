# Architecture of `nadir`

`nadir` is a **WDL-only** exact chess endgame tablebase engine covering all **145** 3-, 4-, and 5-piece endgames (plus dynamic loading of trained 6-piece `.nndec` tables). It achieves **0 errors** relative to Syzygy `.rtbw` tables while shrinking the `377.76 MiB` 3–5 piece Syzygy WDL corpus to **`57.62 MiB`** unbounded (`6.56×`) or **`60.15 MiB`** with exact 50-move rule (`6.28×`), with sub-microsecond random-access probing and **no Fathom dependency at runtime**.

> **Scope note:** `nadir` computes exact **WDL** (3-valued unbounded or 5-valued 50-move-rule aware). It does **not** store or compute **DTZ** (distance-to-zeroing) tables.

---

## 1. Exactness Contract

Every position returned by `nadir` is backed by either a **proved/exhaustively-checked symbolic rule** or a **neural classifier plus exact residual retrieval** whose union has been exhaustively verified against Syzygy `.rtbw` across every canonical legal position (plus symmetry, color-dual, and en passant checks):

- **No statistical approximation:** A neural network never makes an uncertified final prediction. Every position where the network is uncertain or wrong is explicitly corrected by a static retrieval structure (`Ribbon1Bit` + `OutlierTable`).
- **One canonical decoder per class:** Each of the 145 material classes has exactly one active unbounded decoder — either a built-in symbolic decoder, an external `.syzbin` symbolic table, or a `.nndec` neural decoder — chosen strictly by best representation efficiency.
- **Exact recursive boundary handling:** Captures, pawn promotions (including under-promotions), en passant captures (including horizontal discovered-check legality), and terminal checkmate/stalemate positions are resolved recursively using lower-piece or fewer-pawn decoders inside `EndgameRegistry`.

---

## 2. Hybrid Unbounded Representation (3p + 4p + 5p)

### 2.1 Built-In Symbolic Decoders (Compiled Directly Into `libnadir.a`)
- **All 5 three-piece classes** (`KQvK`, `KRvK`, `KBvK`, `KNvK`, `KPvK`)
- **All 30 four-piece classes** (`KQQvK` through `KPvKP`)
- **72 compact five-piece classes** (small symbolic decoders requiring zero external files)

These 107 classes require **no external table files on disk**: calling `Tablebase::init("")` immediately provides complete 3-piece and 4-piece coverage (`TB_LARGEST = 4`) plus 72 five-piece classes.

Symbolic decoders combine chess endgame invariants (king-pawn squares, fortress predicates, rook cut-offs, shallow exact capture/check closure, and compact bit-packed/Huffman exception tables).

### 2.2 External Symbolic Tables (`.syzbin`)
Larger symbolic five-piece decoders store their static lookup arrays outside the C++ source tree in compact binary `SYZBIN01` multi-section containers loaded at `init()` time. This keeps the Git source repository lightweight (~6 MB) and avoids bloated compiled object files.

### 2.3 Quantized Fast-Funnel Neural Decoders (`.nndec`)
For the largest and multi-pawn 5-piece endgames (and 6-piece endgames such as `KRRvKRR`), hand-crafted symbolic rules grow into multi-megabyte exception tables. Instead, `nadir` uses a generic piece-list neural architecture (`src/nn/`):

1. **O(1) Canonicalizer & Static Feature Extractor (`src/nn/generic_feat.hpp`):**
   - Pawnless endgames map the Black King into the 10-square `a1-d1-d4` triangle via `D8` symmetry; pawnful endgames mirror the leading pawn to files `a–d`.
   - Extracts ~36–48 integer sparse feature indices (anchor-relative squares, pairwise relative vectors, king-distance triples, slider line alignments & cut-offs, pawn races, in-check evasion summaries, square-color parities, and piece-pair coordination) in O(1) without 1-ply move loops.
2. **2-Stage Quantized Fast-Funnel Cascade (`src/nn/funnel_net.hpp`):**
   - **Stage 1 (Gate):** Small `H=32 -> 64 -> 32 -> OUT` quantized network (`~45 KB`). Confident predictions (`margin > gth`) exit immediately after a single tiny forward pass (checked against a tiny high-margin `OutlierTable`).
   - **Stage 2 (Specialist):** Higher-capacity `H=128 -> 128 -> 64 -> OUT` network (`~480 KB`) evaluated only on ambiguous Gate positions.
   - **Bit-exact integer arithmetic:** 3-bit or 4-bit pruned embeddings (`alive` bitset + popcount rank indexing), `int8` dense weights, and activations clipped to `[0, 255/64]` (`uint8`).
   - **Portable Scalar + AVX2 parity:** Compiles cleanly as portable C++17 on any architecture (x86, ARM64, RISC-V) and accelerates dense layers with `_mm256_maddubs_epi16` when built with `AVX2=1`. Both paths are bit-for-bit identical (verified by `test_core`).
3. **Exact Residual Correction (`src/nn/ribbon.hpp`, `src/nn/outlier.hpp`):**
   - **56-bit Sharded Margin-Band Ribbon:** On the low-margin specialist band (`margin <= sth`), almost all errors are swaps between the top-1 and top-2 classes. A 1-bit sharded Ribbon filter (~1.04 bits/key) flips `pred -> second`, while the tiny set of top-3 errors sits in a small `top3_out` table.
   - **Bucketed `OutlierTable`:** Stores the sparse high-margin errors (`margin > sth`) using optimal `(high-bucket, bit-packed low-key)` splitting (~2.5–3.5 bytes/entry).
4. **Mode-A Two-Turn Asymmetry:**
   - WTM stores the full cascade (`Gate + Spec + Ribbon + Outliers`).
   - BTM stores only a compact 3-Way Gate (`~50–350 KB`); on low-margin BTM states, `eval()` performs a fast 1-ply minimax over quiet moves into WTM (pruned early by a certified `NoWin` bound), avoiding a second multi-megabyte specialist table.

---

## 3. Exact 50-Move Rule Additive Overlay (`.r50`)

Syzygy's 5-valued WDL (`0=Loss`, `1=BlessedLoss`, `2=Draw`, `3=CursedWin`, `4=Win`) differs from unbounded 3-valued WDL (`0=Loss`, `1=Draw`, `2=Win`) **only** when a forced win requires more than 50 moves without a capture or pawn push (`DTZ > 100` ply).

An exhaustive census of all 145 3–5 piece classes reveals extreme sparsity:

- **Tier 1 — 125 of 145 classes (zero overhead):**
  - All 5 three-piece classes (`0` R50 states)
  - All 30 four-piece classes (`0` R50 states)
  - 90 of 110 five-piece classes (`0` R50 states)
  - Unbounded `{0, 1, 2}` maps directly to `{0, 2, 4}` with zero extra bytes.
- **Tier 2 — 16 five-piece classes (zero training, `R50OVL01 kind=1`):**
  - Together these 16 classes contain only **396,064** unique BL/CW positions (`KBNvKN`, `KRPvKQ`, `KQPvKQ`, `KNNvKQ`, `KRPvKP`, `KPPvKP`, `KQPvKP`, `KRBvKR`, `KPPvKQ`, `KQRvKQ`, `KBPvKN`, `KBNvKP`, `KNPvKN`, `KRPvKB`, `KQRvKP`, `KNPvKQ`).
  - Each class stores an exact sparse `OutlierTable` of its canonical BL/CW keys (`0.99 MiB` total across all 16 classes), plus exact 5-valued en passant resolution on EP positions.
- **Tier 3 — 4 five-piece classes (`98.91%` of all 5p R50 states, `R50OVL01 kind=2`):**
  - `KBBvKN` (`11.54M`), `KNNvKP` (`20.14M`), `KBBvKQ` (`2.56M`), `KBBvKP` (`1.56M`).
  - Uses a 1-bit neural overlay (`Cascade1Bit`) conditioned on the external unbounded base decoder (`use_external_base=1`, zero duplicated base weights!), classifying `CW vs W` on winning states, paired with Mode-A 1-ply minimax over the opposite turn.
  - **Exact DTZ=100 parity property:** When evaluating BTM by 1-ply minimax over WTM's exact 5-valued WDL, a `Win` (`DTZ <= 100`) only shifts to `CursedWin` (`DTZ = 101`) at the exact 100-ply boundary shell (`mode_a_exc`), which is tiny or empty depending on side to move.
  - **Recursive 5-valued promotions:** Pawn promotions and captures inside `R50Overlay::eval` call back into `Tablebase::probe_wdl5` (for example, `KNNvKP` promoting into `KNNvKQ`, which itself has 15,427 R50 states), keeping the entire 5-valued evaluator 100% Fathom-free.

---

## 4. Runtime Dispatch & Fathom Compatibility

- **`nadir::Tablebase` (`include/nadir/tablebase.hpp`):**
  - Pre-builds a flat `uint32_t mat_sig -> FastSlot` hash table for both canonical materials and their color duals at `init()` time, eliminating string construction on the hot probe path.
  - Supports both flat Syzygy-style table directories (`tables/*.nndec`, `tables/*.syzbin`, `tables/*.r50`) and structured layouts (`tables/unbounded/`, `tables/rule50/`).
  - Thread-safe and lock-free during probing after `init()`.
- **Drop-In Fathom C API (`include/nadir/fathom_compat.h`):**
  - Provides `TB_LARGEST`, `tb_init`, `tb_init_unbounded`, `tb_free`, `tb_probe_wdl`, and `tb_probe_root_wdl` with Fathom's exact bitboard and return-value conventions (`TB_LOSS=0 .. TB_WIN=4`, `TB_RESULT_FAILED`).
  - Compiled as a separate static archive (`libnadir_fathom.a`) so optional verification tools can link `libnadir.a` alongside upstream Fathom without symbol collisions.

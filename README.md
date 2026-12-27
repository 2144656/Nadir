# Nadir

**Nadir** is an exact, WDL-only chess endgame tablebase engine for all **145** 3-, 4-, and 5-piece endgames (plus a 5-piece and 6-piece neural training pipeline), achieving **0 errors** against Syzygy `.rtbw` tables in roughly **6× less space** with sub-microsecond random-access probing and **no Fathom dependency at runtime**.

---

## What It Is (and What It Isn't)

- **Exact WDL (0 errors):** Every position returned by `nadir` is exhaustively verified against Syzygy `.rtbw` via Fathom — never a lossy neural approximation. Neural decoders pair quantized networks with exact 56-bit sharded Ribbon filters and bucketed outlier tables.
- **Two release modes:**
  1. **Unbounded 3-valued WDL** (`LOSS / DRAW / WIN`) — complete 3-, 4-, and 5-piece coverage (`145/145` classes, `TB_LARGEST = 5`).
  2. **50-Move Rule 5-valued WDL** (`LOSS / BLESSED_LOSS / DRAW / CURSED_WIN / WIN`) — additive `.r50` overlay pack matching Fathom's `tb_probe_wdl` bit-for-bit across all 145 classes.
- **WDL-only (no DTZ):** `nadir` does **not** store or compute distance-to-zeroing (DTZ) tables. Root move probing (`tb_probe_root_wdl`) ranks moves by exact WDL.
- **Portable C++17 + optional AVX2:** Compiles cleanly as pure portable C++17 (`make`) and accelerates neural layers with `_mm256_maddubs_epi16` (`make AVX2=1`). Scalar and AVX2 outputs are bit-for-bit identical.
- **Drop-in Fathom-compatible C API:** Ships `include/nadir/fathom_compat.h` (`TB_LARGEST`, `tb_init`, `tb_free`, `tb_probe_wdl`, `tb_probe_root_wdl`) alongside a modern C++17 API (`include/nadir/tablebase.hpp`).
- **6-piece neural training pipeline:** Includes clean C++ and PyTorch scripts (`training/`) for training, packing, and exhaustively verifying 5-piece and 6-piece `.nndec` decoders on a single consumer GPU (e.g. 6-piece `KRRvKRR`: `49.77 MiB` `.rtbw` → `5.55 MiB` exact `.nndec`, `8.97×` smaller).
- **Transparency note:** This project was designed and implemented iteratively with AI coding assistants. Every decoder and release table has been independently audited and exhaustively verified for 0 errors against upstream Syzygy/Fathom.

---

## Size & Performance Snapshot

Full 146-class representation cost, dependency closures, and multi-cache probe latency breakdown in [docs/BENCHMARKS.md](docs/BENCHMARKS.md) and [docs/benchmarks_all_endgames.csv](docs/benchmarks_all_endgames.csv) (direct bitboard API vs Fathom's `tb_probe_wdl`, `100,000` random legal probes/class across all 146 classes on Intel i7-14650HX, P-core 0 pinned):

| Deliverable | Coverage | Syzygy `.rtbw` | `nadir` (Full) | Compression | Download (`.tar.xz`) | AVX2 Hot / Interleaved / Cold-L3 (vs Fathom) | Verification |
|---|---|---:|---:|---:|---:|---:|---|
| Built-in only (`tables=""`) | 107 / 145 (all 3p + 4p + 72 5p) | 47.9 MiB | **1.69 MiB** | **28.4×** | Compiled in | **204 / 412 / 1,036 ns** (`0.36×` / `0.48×` / `0.50×`) | Exhaustive, 0 errors |
| **Unbounded 3p–5p Pack** | **145 / 145 (`TB_LARGEST = 5`)** | 377.76 MiB | **57.62 MiB** | **6.56×** | **46.05 MiB** | **390 / 733 / 1,865 ns** (`0.64×` / `0.75×` / `0.81×`) | 0 errors |
| **+ 50-Move Rule Overlay** | **145 / 145 exact 5-valued WDL** | 377.76 MiB | **60.15 MiB** (`+2.53 MiB`) | **6.28×** | **+1.99 MiB** | **452 / 833 / 2,073 ns** (`0.74×` / `0.85×` / `0.90×`) | 0 errors vs `tb_probe_wdl` |
| Optional 6p Demo (`KRRvKRR`) | 1 × 6p (`955.2M` canonical, 0 R50) | 49.77 MiB | **5.55 MiB** | **8.97×** | **5.29 MiB** | **1,749 / 3,586 / 9,184 ns** (`1.46×` / `1.94×` / `2.27×`) | Exhaustive, 0 errors |

All reported sizes account for **full representation cost** (compiled core + NN + R50 runtime ELF `513.7 KiB`, all 128 compiled symbolic decoder `.o` files, external `.syzbin` / `.nndec` files, Ribbon filters, outlier tables, and `.r50` overlays). Portable scalar C++17 (no AVX2) averages `1,006 ns` Hot / `1,460 ns` Interleaved across all 145 classes.

### Tradeoffs & Known Limitations

- **Practical 5-piece endgames are slightly slower than warm Fathom:** Although `nadir` is faster than Fathom across all 145 classes unweighted, the 21 most common real-game 5-piece endgames (`KRPvKR`, `KQPvKQ`, `KBPvKR`, `KNPvKR`, `KPPvKR`, `KBPvKP`, `KNPvKP`, `KPPvKP`, `KRPvKP`, `KRPvKQ`, `KBPvKB`, `KBPvKN`, `KNPvKN`, etc. — `233.5 MiB → 42.8 MiB`, `5.46×` smaller) average **`1.64×–1.71×` slower** than Fathom on AVX2 (`1,348` vs `802 ns` Hot; `2,265` vs `1,380 ns` Interleaved; `5,528` vs `3,237 ns` Cold-L3).
- **Mode-A tail latencies (`p99`):** Median (`p50`) latencies on neural and Tier-3 Rule-50 classes are ~`480–1,100 ns`, but `p99` spikes to **`14–84 µs`** (vs Fathom's `2–3 µs`) on rare ambiguous positions that fall back to 1-ply minimax over quiet moves.
- **Runtime RAM & startup:** External tables expand to **`83.6 MiB` RSS** (unbounded) / **`89.3 MiB` RSS** (+Rule-50) in RAM after `init()` (peak `122 MiB` during parallel init; `4.97 MiB` built-in only). Eager `init()` takes **`~169 ms`** multi-threaded (`~462 ms` single-threaded) and holds all loaded tables in RAM upfront rather than lazy-`mmap`ping on demand.
- **No ARM64 NEON / AVX-512 SIMD yet:** Without AVX2, the 17 neural 5p classes run scalar C++17 (`~3.3×` slower than AVX2).
- **WDL-only & platform status:** No DTZ (`.rtbz`) tables. Tested on Linux x86_64 (`g++`); binary table formats assume little-endian CPUs.

---

## Quickstart

### 1. Build

Using `make` (no CMake required):

```bash
# Portable scalar C++17 (Linux / macOS / ARM64 / x86_64)
make -j$(nproc)

# With AVX2 neural acceleration (x86_64)
make AVX2=1 -j$(nproc)

# Run self-contained unit tests (no .rtbw files required)
make test
```

Or using CMake:

```bash
cmake -B build -DENABLE_AVX2=ON
cmake --build build -j
./build/test_core tables
```

### 2. Download Prebuilt Table Packs

The Git repository contains source code and compact built-in decoders (all 3p, all 4p, and 72 small 5p classes). External 5-piece binary tables are distributed via GitHub Releases:

```bash
# Unbounded 3p-5p tables (145/145, TB_LARGEST = 5)
./scripts/download_tables.sh

# Unbounded + exact 50-move rule overlays (145/145 5-valued WDL)
./scripts/download_tables.sh --rule50
```

### 3. Use the CLI

```bash
# Inspect loaded classes, table sizes, and backend
./build/nadir_cli info --tables tables

# Evaluate a FEN (shows both unbounded and 50-move WDL)
./build/nadir_cli eval --tables tables --fen "8/8/8/8/8/8/4P3/4K2k w - - 0 1"

# Benchmark warm random-access probes across all loaded classes
./build/nadir_cli bench --tables tables --samples 100000
```

---

## C++17 API Example

```cpp
#include <nadir/tablebase.hpp>
#include <cstdio>

int main() {
    nadir::Tablebase tb;
    if (!tb.init("tables")) return 1;  // Loads unbounded + rule50 overlays if present

    auto w3 = tb.probe_fen("8/8/8/8/8/8/4P3/4K2k w - - 0 1", /*use_rule50=*/false);
    auto w5 = tb.probe_fen("8/8/8/8/8/8/4P3/4K2k w - - 0 1", /*use_rule50=*/true);
    std::printf("Unbounded: %s | Rule-50: %s\n",
                nadir::wdl5_to_string(w3),
                nadir::wdl5_to_string(w5));
}
```

Link against `build/libnadir.a` (with `-pthread`).

## Drop-In Fathom C API Example

```c
#include <nadir/fathom_compat.h>
#include <stdio.h>

int main(void) {
    if (!tb_init("tables")) return 1;
    printf("TB_LARGEST = %u\n", TB_LARGEST);

    // KQvK: WK=f1, WQ=g1, BK=h8, WTM
    uint64_t white  = (1ULL << 5) | (1ULL << 6);
    uint64_t black  = (1ULL << 63);
    uint64_t kings  = (1ULL << 5) | (1ULL << 63);
    uint64_t queens = (1ULL << 6);
    unsigned wdl = tb_probe_wdl(white, black, kings, queens, 0, 0, 0, 0, 0, 0, 0, true);
    printf("WDL = %u (TB_WIN=%u)\n", wdl, TB_WIN);

    tb_free();
    return 0;
}
```

Link against `build/libnadir_fathom.a build/libnadir.a` (with `-pthread -lstdc++`).

---

## Independent Verification Against Syzygy `.rtbw`

The core library has **zero Fathom dependency**. Optional verification tools live under `verify/` (using MIT-licensed Fathom) so anyone with Syzygy `.rtbw` files can independently audit every class:

```bash
make AVX2=1 -j$(nproc) verify

# Sampled verification across all 145 classes (unbounded)
./build/verify_all --tables tables --wdl-dir /path/to/syzygy --material ALL --mode unbounded --sample 10000

# Exhaustive verification of any class (unbounded or 5-valued rule-50)
./build/verify_all --tables tables --wdl-dir /path/to/syzygy --material KNNvKP --mode rule50 --exhaustive

# Apples-to-apples probe latency benchmark vs Fathom
./build/bench_vs_fathom --tables tables --wdl-dir /path/to/syzygy --probes 100000
```

---

## Repository Layout

```text
nadir/
├── include/nadir/     # Public C++17 (tablebase.hpp) & Fathom C (fathom_compat.h) headers
├── src/
│   ├── core/               # Bitboards, canonicalization, legality, SyzBin loader, registry
│   ├── nn/                 # Unified portable+AVX2 FastFunnelIntNet, 56-bit Ribbon, OutlierTable, R50Overlay
│   ├── compat/             # Tablebase dispatcher & Fathom C shim
│   └── decoders/{3p,4p,5p} # Clean symbolic decoders (zero dead profiles, zero Fathom includes)
├── cli/                    # nadir_cli (info, eval, bench)
├── tests/                  # Self-contained unit tests (no .rtbw required)
├── verify/                 # Optional Fathom-based exhaustive verifier & latency benchmark
├── training/               # Clean C++ & PyTorch 5p/6p neural training & Tier-2 R50 pipeline
├── scripts/                # GitHub Releases download + SHA256 verification script
└── docs/                   # Architecture, verified 145-class benchmarks, and 6p training guide
```

---

## Documentation

- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) — Hybrid symbolic + quantized Fast-Funnel NN + 56-bit Margin-Band Ribbon + 3-tier Rule-50 design
- [docs/BENCHMARKS.md](docs/BENCHMARKS.md) — Full 145-class representation cost and probe latency ledger
- [docs/TRAINING_6P.md](docs/TRAINING_6P.md) — Training and packing 5-piece and 6-piece (`KRRvKRR`) exact neural tables
- [training/README.md](training/README.md) — CLI reference for `enumerate_corpus`, `dump_features`, `train_cascade.py`, `pack_nndec`, and `build_r50_tier2`

## License

MIT License — see [LICENSE](LICENSE). Optional verification code under `verify/third_party/fathom/` retains its original MIT license attribution.

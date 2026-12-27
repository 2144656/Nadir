# Benchmarks & Full 146-Class Representation Cost Ledger

> **Machine-readable spreadsheet:** Download the complete per-endgame table (all 145 3–5p classes + 6p `KRRvKRR` + summary rows, exact compression methods, both marginal and self-contained dependency-closure sizes, and all 3 CPU cache modes at 100,000 probes/class) in [benchmarks_all_endgames.csv](benchmarks_all_endgames.csv).

All size numbers report **full random-access representation cost**, explicitly accounting for compiled core + NN + R50 runtime ELF (`513,734 B` / `0.49 MiB`, compared against Fathom's `tbprobe.o` `38,535 B` / `37.6 KiB`), all 128 compiled symbolic decoder object files, all external `.syzbin` and `.nndec` tables, and all additive `.r50` overlays.

> **Scope note:** Both `nadir` and the Syzygy `.rtbw` baseline measured here are **WDL-only** (no `.rtbz` DTZ tables).

---

## 1. Full Representation Cost Summary (All 145 3p + 4p + 5p Classes)

| Component | Count | Bytes | MiB | Share / Ratio |
|---|---:|---:|---:|---:|
| **Syzygy `.rtbw` baseline (+ Fathom `tbprobe.o`)** | **145** | **396,105,616** *(+38,535)* | **377.76 MiB** | **1.00×** |
| Core + NN + R50 + Fathom-shim ELF | 7 `.o` | 513,734 | 0.49 MiB | 0.8% |
| Compiled symbolic decoders ELF | 128 `.o` | 1,982,287 | 1.89 MiB | 3.3% |
| External unbounded tables (`21 .syzbin` + `17 .nndec`) | 38 files | 57,923,735 | 55.24 MiB | 95.9% |
| **Full Unbounded Total (`TB_LARGEST = 5`)** | **145 / 145** | **60,419,756** | **57.62 MiB** | **6.56× smaller** |
| Additive 50-Move Rule overlays (`16` Tier-2 + `4` Tier-3) | 20 `.r50` | 2,655,546 | 2.53 MiB | +4.4% |
| **Full Exact 50-Move Rule Total (5-valued WDL)** | **145 / 145** | **63,075,302** | **60.15 MiB** | **6.28× smaller** |
| Built-in only (`tables=""`: 5 3p + 30 4p + 72 5p) | 107 / 145 | 1,768,494 | 1.69 MiB | 28.39× vs 47.9 MiB `.rtbw` |

### How Shared Dependencies Are Accounted Fairly (in `benchmarks_all_endgames.csv`)

Both Syzygy and `nadir` recursively probe smaller sub-endgames on captures and pawn promotions (e.g., `KBPvKR` can capture/promote into `KQBvKR`, `KRBvKR`, `KBPvK`, `KBvKR`, etc.). The CSV therefore reports **two complementary compression numbers** for every single class:
1. **Direct (Marginal) Compression:** Each class's own compiled `.o` + external table (`.syzbin`/`.nndec` + `.r50`) divided into its own `.rtbw` file — exact marginal cost when deployed inside the full 3–5p pack.
2. **Self-Contained Closure Compression:** The sum of this class **plus every sub-endgame legally reachable by captures or promotions down to 3p**, reported both as raw tables and as full standalone binaries (`+ 513,734 B` full `nadir` shared runtime vs `+ 38,535 B` Fathom `tbprobe.o`).

### GitHub Release Download Sizes (`.tar.xz`, `xz -6`)

| Release Asset | Contents | Unpacked Size | Compressed Download |
|---|---|---:|---:|
| `tables-345p-unbounded.tar.xz` | 21 `.syzbin` + 17 `.nndec` (completes 145/145 unbounded) | 55.24 MiB | **46.05 MiB** |
| `tables-5p-rule50-overlay.tar.xz` | 20 `.r50` overlays (completes 145/145 exact 5-valued WDL) | 2.53 MiB | **1.99 MiB** |
| `krrvkrr-6p-demo.tar.xz` | Optional 6-piece `KRRvKRR.nndec` (`955.2M` canonical, 0 R50) | 5.55 MiB | **5.29 MiB** |

---

## 2. Multi-Cache Probe Latency Methodology & Summary vs Fathom

**Test System & Harness:** Intel Core i7-14650HX (`48 KiB` L1d, `2 MiB` L2/P-core, `30 MiB` shared L3), Linux x86_64 (WSL2), `g++ -O3`, single-thread passes pinned to P-core 0 (`sched_setaffinity`). Both engines receive the **exact same direct bitboard interface** (`Tablebase::probe_bitboards` vs Fathom's `tb_probe_wdl`) over the **exact same `100,000` random legal positions per class** (`14,600,000` positions across all 145 3–5p classes + 6p `KRRvKRR`), with 100% WDL checksum parity verified (`0` errors).

Because tablebase speed depends heavily on CPU cache residency, every class is benchmarked across **three RAM-resident cache regimes** (plus multi-thread scaling):
- **Mode 1 — Hot Single-Class (L1/L2/L3 Warm):** `100,000` probes/class run consecutively per class (outer `steady_clock`, zero timer overhead). Models searching deep inside a single endgame subtree; every individual `.rtbw` (`≤ 19.5 MiB`, except `KRRvKRR` at `49.8 MiB`) fits inside the `30 MiB` L3.
- **Mode 2 — Interleaved Multi-Class (Full-Tablebase L3 Contention):** All `14,600,000` probes randomly shuffled across all 146 classes simultaneously. `nadir`'s `65.7 MiB` total working set competes against Fathom's `427.5 MiB` inside the `30 MiB` L3 cache. Calibrated per-class `rdtscp` (`-15.2 ns` empty pair) audited within **0.3%–1.2%** of a separate zero-timer outer-clock pass (`1.006×` unb, `1.012×` r50, `1.003×` Fathom).
- **Mode 3 — Cold-L3 Flushed (Worst-Case TT Pollution):** An explicit `64 MiB` (`> 2.1×` L3) cache-eviction sweep runs before every round of 1 probe per class across all `100,000` rounds (`14,600,000` cold-L3 probes per engine), simulating a giant engine transposition table evicting tablebase cache lines out of L3.
- *(Note on cold disk / OS page cache: `nadir` loads all external tables into RAM upfront at `init()`, so it never suffers disk page faults during search; Fathom lazily `mmap()`s `.rtbw` files and matches these RAM-resident numbers once cached by the OS.)*

### Aggregate Latency Across All 145 3–5p Classes (and All 146 incl. 6p `KRRvKRR`)

| Cache Mode (100k probes/class) | Engine / Backend | Mean (145 3–5p) | Ratio vs Fathom | Mean (146 incl. 6p) | Ratio vs Fathom |
|---|---|---:|---:|---:|---:|
| **Mode 1: Hot Single-Class (L2/L3 Warm)** | **`nadir` AVX2 Unbounded** | **390.3 ns** | **0.64× (1.55× faster)** | **400.0 ns** | **0.65×** |
| **Mode 1: Hot Single-Class (L2/L3 Warm)** | **`nadir` AVX2 Rule-50** | **451.9 ns** | **0.74× (1.35× faster)** | **460.7 ns** | **0.75×** |
| Mode 1: Hot Single-Class (L2/L3 Warm) | `nadir` Scalar Rule-50 | 1006.3 ns | 1.64× | 1035.9 ns | 1.68× |
| Mode 1: Hot Single-Class (L2/L3 Warm) | Fathom `.rtbw` (Rule-50) | 613.4 ns | 1.00× | 617.4 ns | 1.00× |
| **Mode 2: Interleaved Multi-Class (L3 Contention)** | **`nadir` AVX2 Unbounded** | **733.3 ns** | **0.75× (1.31× faster)** | **751.8 ns** | **0.77×** |
| **Mode 2: Interleaved Multi-Class (L3 Contention)** | **`nadir` AVX2 Rule-50** | **833.2 ns** | **0.85× (1.15× faster)** | **852.1 ns** | **0.87×** |
| Mode 2: Interleaved Multi-Class (L3 Contention) | `nadir` Scalar Rule-50 | 1459.8 ns | 1.49× | 1507.0 ns | 1.53× |
| Mode 2: Interleaved Multi-Class (L3 Contention) | Fathom `.rtbw` (Rule-50) | 976.5 ns | 1.00× | 982.5 ns | 1.00× |
| **Mode 3: Cold-L3 Flushed (`64 MiB` Evict)** | **`nadir` AVX2 Unbounded** | **1865.0 ns** | **0.81× (1.22× faster)** | **1915.3 ns** | **0.82×** |
| **Mode 3: Cold-L3 Flushed (`64 MiB` Evict)** | **`nadir` AVX2 Rule-50** | **2072.8 ns** | **0.90× (1.10× faster)** | **2121.5 ns** | **0.91×** |
| Mode 3: Cold-L3 Flushed (`64 MiB` Evict) | Fathom `.rtbw` (Rule-50) | 2314.1 ns | 1.00× | 2326.0 ns | 1.00× |

### Mode 4: Multi-Thread Interleaved Throughput Scaling (`14.6M` Probes Across 146 Classes)

| Threads | `nadir` AVX2 Unb | `nadir` AVX2 Rule-50 | `nadir` Scalar Rule-50 | Fathom `.rtbw` |
|---:|---:|---:|---:|---:|
| 1T | **1.34 M/s** | **1.19 M/s** | 0.66 M/s | 1.03 M/s |
| 2T | **2.74 M/s** | **2.44 M/s** | 1.35 M/s | 2.14 M/s |
| 4T | **5.47 M/s** | **4.87 M/s** | 2.79 M/s | 4.32 M/s |
| 8T | **9.36 M/s** | **7.68 M/s** | 5.02 M/s | 7.47 M/s |
| 12T | **11.06 M/s** | **10.06 M/s** | 6.30 M/s | 10.35 M/s |

### Practical 5-Piece Subset, Tail Latencies (`p99`), and Runtime Memory

- **Practical real-game 5-piece subset (21 common classes:** `KRPvKR`, `KQPvKQ`, `KBPvKR`, `KNPvKR`, `KPPvKR`, `KBPvKP`, `KNPvKP`, `KPPvKP`, `KRPvKP`, `KRPvKQ`, `KNPvKB`, `KBPvKB`, `KBPvKN`, `KNPvKN`, `KRBvKR`, `KRNvKR`, `KQPvKR`, `KPPvKB`, `KPPvKN`, `KRPvKN`, `KRPvKB`):
  - Size: `233.5 MiB → 42.8 MiB` (**`5.46×` smaller**)
  - AVX2 Rule-50 latency vs Fathom: `1,348` vs `802 ns` Hot (**`1.68×`**), `2,265` vs `1,380 ns` Interleaved (**`1.64×`**), `5,528` vs `3,237 ns` Cold-L3 (**`1.71×`**)
  - Portable scalar latency vs Fathom: `3,752 ns` Hot (`4.68×`), `4,960 ns` Interleaved (`3.59×`)
- **Mode-A tail latencies (`50,000` hot probes/class, AVX2 Rule-50 vs Fathom):**
  - `KPPvKR`: `p50 = 784 ns`, `p95 = 14.5 µs`, `p99 = 34.1 µs` (Fathom `p99 = 2.2 µs`)
  - `KBBvKP`: `p50 = 482 ns`, `p95 = 9.8 µs`, `p99 = 84.3 µs` (Fathom `p99 = 1.9 µs`)
  - `KQPvKQ`: `p50 = 1,005 ns`, `p95 = 8.4 µs`, `p99 = 26.5 µs` (Fathom `p99 = 2.6 µs`)
  - `KRPvKR`: `p50 = 859 ns`, `p95 = 10.9 µs`, `p99 = 18.9 µs` (Fathom `p99 = 2.5 µs`)
  - `KBBvKQ`: `p50 = 844 ns`, `p95 = 13.8 µs`, `p99 = 17.0 µs` (Fathom `p99 = 2.2 µs`)
- **Runtime RAM (`VmRSS` / peak `VmHWM`) and startup `init()`:**
  - Built-in only (`tables=""`): `4.97 MiB` RSS, `2.9 ms` init
  - Full Unbounded (145/145): `83.6 MiB` RSS (`122.6 MiB` peak during parallel init), `~160 ms` multi-threaded (`~462 ms` single-threaded)
  - Full Rule-50 (145/145): `89.3 MiB` RSS (`122.2 MiB` peak during parallel init), `~169 ms` multi-threaded (Fathom `tb_init` on 145 `.rtbw` files: `~168 ms` lazy mmap, growing up to `378 MiB` RSS as tables are touched)
  - Note: `ctb_*` column prefixes in `benchmarks_all_endgames.csv` refer to `nadir` (compact tablebase).

---

## 3. Breakdown by Compression Tier (Size & All 3 Cache Modes)

| Tier | Classes | Syzygy `.rtbw` | `nadir` R50 | Ratio | Hot AVX2 R50 (vs Fat) | Interleaved AVX2 R50 (vs Fat) | Cold-L3 AVX2 R50 (vs Fat) |
|---|---:|---:|---:|---:|---:|---:|---:|
| 3-piece built-in symbolic | 5 | 8.3 KiB | 3.7 KiB | **2.26×** | 49 ns (0.26×) | 151 ns (0.44×) | 396 ns (0.56×) |
| 4-piece built-in symbolic | 30 | 1.20 MiB | 293.2 KiB | **4.18×** | 102 ns (0.22×) | 250 ns (0.37×) | 669 ns (0.46×) |
| 5-piece built-in symbolic | 72 | 46.67 MiB | 1.52 MiB | **30.71×** | 261 ns (0.41×) | 503 ns (0.51×) | 1244 ns (0.51×) |
| 5-piece symbolic (`.syzbin`) | 21 | 161.79 MiB | 27.79 MiB | **5.82×** | 745 ns (0.99×) | 1496 ns (1.18×) | 3716 ns (1.25×) |
| 5-piece neural (`.nndec`) | 17 | 168.09 MiB | 30.06 MiB | **5.59×** | 1636 ns (2.24×) | 2643 ns (2.06×) | 6523 ns (2.17×) |
| 6-piece neural (`KRRvKRR`) | 1 | 49.77 MiB | 5.55 MiB | **8.97×** | 1749 ns (1.46×) | 3586 ns (1.94×) | 9184 ns (2.27×) |

---

## 4. Exact 50-Move Rule Overlay Ledger (All 20 Divergent 5-Piece Classes)

Across all 145 3–5 piece classes, **125 classes have zero 50-move-rule divergence** (0 B overhead). The remaining **20 five-piece classes** are covered exactly by additive `.r50` overlays totaling **2,655,546 B (2.53 MiB)**:
- **Tier 2 (16 classes, zero training, `R50OVL01 kind=1`):** 1,035,239 B (0.99 MiB)
- **Tier 3 (4 classes, 1-bit neural overlay + Mode-A, `R50OVL01 kind=2`):** 1,620,307 B (1.55 MiB)

| Material | R50 Overlay Method | `.r50` Size | Unbounded Backend | Hot R50 / Fat | Interleaved R50 / Fat | Cold-L3 R50 / Fat |
|---|---|---:|---|---:|---:|---:|
| `KNNvKP` | Tier-3 1-bit NN + Mode-A (.r50 kind=2) | 782.9 KiB | 5p Neural (.nndec) | 2190 / 738 ns | 3860 / 1404 ns | 10062 / 3144 ns |
| `KBNvKN` | Tier-2 sparse exact (.r50 kind=1) | 443.5 KiB | 5p Symbolic (.syzbin) | 571 / 769 ns | 1348 / 1229 ns | 3439 / 2950 ns |
| `KBBvKN` | Tier-3 1-bit NN + Mode-A (.r50 ext-base) | 422.8 KiB | 5p Built-in symbolic | 1489 / 681 ns | 2500 / 1248 ns | 5553 / 2888 ns |
| `KRPvKQ` | Tier-2 sparse exact (.r50 kind=1) | 295.7 KiB | 5p Symbolic (.syzbin) | 896 / 747 ns | 1997 / 1226 ns | 4919 / 2841 ns |
| `KBBvKQ` | Tier-3 1-bit NN + Mode-A (.r50 kind=2) | 196.3 KiB | 5p Built-in symbolic | 3866 / 767 ns | 4963 / 1213 ns | 10342 / 2807 ns |
| `KBBvKP` | Tier-3 1-bit NN + Mode-A (.r50 kind=2) | 180.2 KiB | 5p Symbolic (.syzbin) | 3132 / 683 ns | 4190 / 1373 ns | 8534 / 3184 ns |
| `KQPvKQ` | Tier-2 sparse exact (.r50 kind=1) | 144.7 KiB | 5p Neural (.nndec) | 2160 / 907 ns | 3410 / 1453 ns | 7868 / 3224 ns |
| `KRPvKP` | Tier-2 sparse exact (.r50 kind=1) | 40.3 KiB | 5p Neural (.nndec) | 858 / 619 ns | 1659 / 1124 ns | 4582 / 2872 ns |
| `KNNvKQ` | Tier-2 sparse exact (.r50 kind=1) | 39.7 KiB | 5p Symbolic (.syzbin) | 398 / 725 ns | 1076 / 1177 ns | 3300 / 2821 ns |
| `KPPvKP` | Tier-2 sparse exact (.r50 kind=1) | 12.9 KiB | 5p Neural (.nndec) | 1886 / 699 ns | 2888 / 1320 ns | 7269 / 3129 ns |
| `KQPvKP` | Tier-2 sparse exact (.r50 kind=1) | 11.0 KiB | 5p Symbolic (.syzbin) | 288 / 659 ns | 651 / 1102 ns | 1998 / 2795 ns |
| `KRBvKR` | Tier-2 sparse exact (.r50 kind=1) | 8.2 KiB | 5p Built-in symbolic | 869 / 894 ns | 1580 / 1316 ns | 3929 / 3046 ns |
| `KPPvKQ` | Tier-2 sparse exact (.r50 kind=1) | 5.7 KiB | 5p Symbolic (.syzbin) | 1726 / 595 ns | 2427 / 1087 ns | 5390 / 2725 ns |
| `KQRvKQ` | Tier-2 sparse exact (.r50 kind=1) | 4.1 KiB | 5p Symbolic (.syzbin) | 709 / 886 ns | 1460 / 1289 ns | 3770 / 2872 ns |
| `KBPvKN` | Tier-2 sparse exact (.r50 kind=1) | 2.0 KiB | 5p Symbolic (.syzbin) | 583 / 794 ns | 1572 / 1467 ns | 3736 / 3475 ns |
| `KBNvKP` | Tier-2 sparse exact (.r50 kind=1) | 1.7 KiB | 5p Symbolic (.syzbin) | 759 / 766 ns | 1533 / 1333 ns | 3993 / 3140 ns |
| `KNPvKN` | Tier-2 sparse exact (.r50 kind=1) | 639 B | 5p Symbolic (.syzbin) | 326 / 783 ns | 1116 / 1475 ns | 2878 / 3366 ns |
| `KRPvKB` | Tier-2 sparse exact (.r50 kind=1) | 529 B | 5p Symbolic (.syzbin) | 891 / 858 ns | 1790 / 1428 ns | 4534 / 3416 ns |
| `KQRvKP` | Tier-2 sparse exact (.r50 kind=1) | 378 B | 5p Built-in symbolic | 225 / 638 ns | 584 / 1077 ns | 1711 / 2750 ns |
| `KNPvKQ` | Tier-2 sparse exact (.r50 kind=1) | 62 B | 5p Symbolic (.syzbin) | 549 / 781 ns | 1061 / 1252 ns | 2945 / 2903 ns |

---

## 5. Optional 6-Piece Proof-of-Concept: `KRRvKRR`

| Metric | Value |
|---|---|
| Canonical WTM legal states | `955,246,782` (color-symmetric: covers both WTM and BTM via color-dual) |
| 50-move rule divergence | `0 / 955,246,782` (unbounded `.nndec` is already 100% exact under 50-move rule) |
| Syzygy `KRRvKRR.rtbw` | `52,189,648 B` (49.77 MiB) |
| `nadir` `KRRvKRR.nndec` | **`5,818,522 B` (5.55 MiB)** — **8.97× direct compression** |
| Self-contained closure (5 classes incl. `KRRvKR`..`KRvK` + runtime) | `6.05 MiB` vs `50.14 MiB` (**8.28× full closure**) |
| Compressed archive (`krrvkrr-6p-demo.tar.xz`) | `5,547,676 B` (5.29 MiB) |
| Breakdown | Gate `133.7 KiB` + Gate-out `475.7 KiB` + Spec `1.14 MiB` + 56-bit Ribbon `2.40 MiB` + Top-3 `18.0 KiB` + Spec-out `1.40 MiB` |
| Latency (Hot / Interleaved / Cold-L3, AVX2 vs Fathom) | `1749` vs `1198 ns` (`1.46×`) / `3586` vs `1847 ns` (`1.94×`) / `9184` vs `4050 ns` (`2.27×`) |
| Exhaustive verification | **0 errors** across `955,246,782` canonical + `59,702,924` sym/dual probes (Fathom-free via built-in 5p `KRRvKR`) |

---

## 6. Complete 146-Class Ledger (All 3p, 4p, 5p + 6p `KRRvKRR`)

Sorted by piece count, then descending full direct Rule-50 size. All speeds are AVX2 Rule-50 vs Fathom (ns/probe, 100k probes/class). See [benchmarks_all_endgames.csv](benchmarks_all_endgames.csv) for Scalar, Unbounded, and full dependency-closure columns.

| Pcs | Material | Compression Method | `.rtbw` | Direct R50 | Direct Ratio | Closure Full Ratio | Hot R50 / Fat | Interleaved R50 / Fat | Cold-L3 R50 / Fat |
|---:|---|---|---:|---:|---:|---:|---:|---:|---:|
| 3p | `KPvK` | Built-in symbolic (compiled) | 7.6 KiB | 2.3 KiB | 3.3× | 0.09× | 117 / 298 | 259 / 697 | 652 / 1403 |
| 3p | `KQvK` | Built-in symbolic (compiled) | 272 B | 619 B | 0.4× | 0.08× | 39 / 263 | 144 / 393 | 404 / 764 |
| 3p | `KRvK` | Built-in symbolic (compiled) | 208 B | 435 B | 0.5× | 0.08× | 32 / 204 | 127 / 313 | 337 / 641 |
| 3p | `KBvK` | Built-in symbolic (compiled) | 80 B | 168 B | 0.5× | 0.08× | 29 / 91 | 111 / 162 | 309 / 386 |
| 3p | `KNvK` | Built-in symbolic (compiled) | 80 B | 168 B | 0.5× | 0.08× | 29 / 89 | 112 / 158 | 276 / 353 |
| 4p | `KPvKP` | Built-in symbolic (compiled) | 239.6 KiB | 73.5 KiB | 3.3× | 1.26× | 231 / 536 | 650 / 932 | 2337 / 2288 |
| 4p | `KRvKN` | Built-in symbolic (compiled) | 97.7 KiB | 51.7 KiB | 1.9× | 0.24× | 310 / 534 | 589 / 776 | 1562 / 1691 |
| 4p | `KNvKP` | Built-in symbolic (compiled) | 144.6 KiB | 43.4 KiB | 3.3× | 0.50× | 68 / 551 | 259 / 825 | 856 / 1959 |
| 4p | `KRvKP` | Built-in symbolic (compiled) | 175.2 KiB | 36.9 KiB | 4.8× | 0.62× | 184 / 538 | 424 / 828 | 1314 / 1934 |
| 4p | `KBvKP` | Built-in symbolic (compiled) | 105.0 KiB | 18.3 KiB | 5.7× | 0.36× | 83 / 540 | 255 / 736 | 799 / 1878 |
| 4p | `KRvKB` | Built-in symbolic (compiled) | 32.1 KiB | 11.1 KiB | 2.9× | 0.14× | 138 / 550 | 313 / 802 | 828 / 1659 |
| 4p | `KNPvK` | Built-in symbolic (compiled) | 91.0 KiB | 7.6 KiB | 12.0× | 0.29× | 220 / 627 | 409 / 863 | 1001 / 2010 |
| 4p | `KQvKR` | Built-in symbolic (compiled) | 20.0 KiB | 7.0 KiB | 2.9× | 0.11× | 243 / 546 | 451 / 751 | 925 / 1480 |
| 4p | `KQvKP` | Built-in symbolic (compiled) | 56.7 KiB | 6.7 KiB | 8.5× | 0.29× | 95 / 476 | 258 / 708 | 704 / 1696 |
| 4p | `KBPvK` | Built-in symbolic (compiled) | 79.5 KiB | 6.5 KiB | 12.3× | 0.38× | 140 / 607 | 276 / 839 | 755 / 1925 |
| 4p | `KQvKQ` | Built-in symbolic (compiled) | 16.1 KiB | 5.6 KiB | 2.9× | 0.11× | 98 / 544 | 248 / 770 | 728 / 1632 |
| 4p | `KRvKR` | Built-in symbolic (compiled) | 12.6 KiB | 4.5 KiB | 2.8× | 0.10× | 123 / 523 | 332 / 770 | 842 / 1493 |
| 4p | `KPPvK` | Built-in symbolic (compiled) | 24.5 KiB | 3.8 KiB | 6.5× | 0.66× | 256 / 655 | 460 / 931 | 1073 / 1943 |
| 4p | `KQvKB` | Built-in symbolic (compiled) | 6.5 KiB | 2.6 KiB | 2.5× | 0.09× | 66 / 523 | 190 / 815 | 463 / 1570 |
| 4p | `KBNvK` | Built-in symbolic (compiled) | 7.5 KiB | 2.6 KiB | 2.9× | 0.09× | 177 / 482 | 326 / 709 | 693 / 1434 |
| 4p | `KQvKN` | Built-in symbolic (compiled) | 9.8 KiB | 2.2 KiB | 4.4× | 0.09× | 43 / 484 | 153 / 710 | 373 / 1474 |
| 4p | `KBBvK` | Built-in symbolic (compiled) | 56.6 KiB | 1.1 KiB | 50.9× | 0.19× | 50 / 508 | 129 / 782 | 327 / 1680 |
| 4p | `KQPvK` | Built-in symbolic (compiled) | 12.2 KiB | 1.0 KiB | 12.1× | 0.15× | 51 / 385 | 147 / 566 | 365 / 1365 |
| 4p | `KRPvK` | Built-in symbolic (compiled) | 5.0 KiB | 928 B | 5.5× | 0.12× | 50 / 282 | 139 / 436 | 392 / 1058 |
| 4p | `KNNvK` | Built-in symbolic (compiled) | 1.3 KiB | 899 B | 1.5× | 0.08× | 40 / 412 | 138 / 534 | 374 / 1090 |
| 4p | `KQBvK` | Built-in symbolic (compiled) | 4.8 KiB | 717 B | 6.9× | 0.09× | 44 / 278 | 143 / 470 | 351 / 984 |
| 4p | `KQRvK` | Built-in symbolic (compiled) | 4.5 KiB | 689 B | 6.6× | 0.08× | 41 / 358 | 149 / 615 | 366 / 1162 |
| 4p | `KQQvK` | Built-in symbolic (compiled) | 6.9 KiB | 680 B | 10.4× | 0.09× | 46 / 399 | 151 / 670 | 383 / 1291 |
| 4p | `KQNvK` | Built-in symbolic (compiled) | 3.5 KiB | 648 B | 5.6× | 0.08× | 41 / 277 | 142 / 447 | 355 / 970 |
| 4p | `KRBvK` | Built-in symbolic (compiled) | 2.8 KiB | 616 B | 4.6× | 0.08× | 46 / 289 | 136 / 421 | 332 / 916 |
| 4p | `KRRvK` | Built-in symbolic (compiled) | 1.9 KiB | 534 B | 3.6× | 0.08× | 42 / 269 | 143 / 442 | 352 / 894 |
| 4p | `KRNvK` | Built-in symbolic (compiled) | 2.3 KiB | 488 B | 4.8× | 0.08× | 43 / 268 | 138 / 402 | 341 / 885 |
| 4p | `KBvKN` | Built-in symbolic (compiled) | 2.2 KiB | 438 B | 5.2× | 0.08× | 34 / 432 | 109 / 561 | 305 / 1191 |
| 4p | `KBvKB` | Built-in symbolic (compiled) | 1.2 KiB | 420 B | 2.9× | 0.08× | 34 / 417 | 127 / 569 | 281 / 1333 |
| 4p | `KNvKN` | Built-in symbolic (compiled) | 1.1 KiB | 350 B | 3.3× | 0.08× | 33 / 415 | 113 / 559 | 291 / 1168 |
| 5p | `KQPvKQ` | Neural .nndec (2-stage 3-val Mode-A (1-ply BTM)) + R50 | 19.46 MiB | 5.45 MiB | 3.6× | 3.62× | 2160 / 907 | 3410 / 1453 | 7868 / 3224 |
| 5p | `KNPvKN` | Symbolic + external .syzbin + R50 | 13.54 MiB | 4.72 MiB | 2.9× | 2.90× | 326 / 783 | 1116 / 1475 | 2878 / 3366 |
| 5p | `KBPvKN` | Symbolic + external .syzbin + R50 | 19.44 MiB | 4.01 MiB | 4.8× | 4.87× | 583 / 794 | 1572 / 1467 | 3736 / 3475 |
| 5p | `KRPvKR` | Neural .nndec (2-stage 3-val Mode-A (1-ply BTM)) | 15.62 MiB | 3.94 MiB | 4.0× | 4.15× | 2119 / 784 | 3368 / 1387 | 7782 / 3135 |
| 5p | `KRPvKQ` | Symbolic + external .syzbin + R50 | 16.79 MiB | 3.42 MiB | 4.9× | 4.57× | 896 / 747 | 1997 / 1226 | 4919 / 2841 |
| 5p | `KNPvKR` | Neural .nndec (2-stage 3-val Mode-A (1-ply BTM)) | 18.89 MiB | 3.40 MiB | 5.6× | 5.50× | 2427 / 804 | 3660 / 1441 | 8184 / 3320 |
| 5p | `KNPvKB` | Neural .nndec (2-stage 3-val Mode-A (1-ply BTM)) | 12.54 MiB | 3.09 MiB | 4.1× | 4.10× | 1273 / 809 | 2309 / 1475 | 6049 / 3468 |
| 5p | `KNNvKP` | Neural .nndec (2-stage split-1b Mode-A (1-ply BTM)) + R50 | 13.09 MiB | 2.51 MiB | 5.2× | 4.94× | 2190 / 738 | 3860 / 1404 | 10062 / 3144 |
| 5p | `KNPvKP` | Neural .nndec (2-stage 3-val Mode-A (1-ply BTM)) | 17.75 MiB | 2.45 MiB | 7.2× | 5.58× | 1748 / 729 | 2775 / 1369 | 6911 / 3116 |
| 5p | `KBNvKP` | Symbolic + external .syzbin + R50 | 9.68 MiB | 1.91 MiB | 5.1× | 4.50× | 759 / 766 | 1533 / 1333 | 3993 / 3140 |
| 5p | `KRBvKQ` | Neural .nndec (2-stage 3-val Mode-A (1-ply BTM)) | 9.14 MiB | 1.81 MiB | 5.1× | 3.99× | 1793 / 696 | 3144 / 1171 | 7625 / 2576 |
| 5p | `KBPvKB` | Symbolic + external .syzbin | 14.58 MiB | 1.73 MiB | 8.4× | 7.33× | 275 / 857 | 1003 / 1478 | 2802 / 3528 |
| 5p | `KRPvKN` | Symbolic + external .syzbin | 9.01 MiB | 1.67 MiB | 5.4× | 4.99× | 583 / 807 | 1223 / 1408 | 3155 / 3355 |
| 5p | `KRNvKQ` | Symbolic + external .syzbin | 8.45 MiB | 1.45 MiB | 5.8× | 4.38× | 932 / 691 | 1998 / 1134 | 4727 / 2522 |
| 5p | `KPPvKR` | Neural .nndec (2-stage 3-val Mode-A (1-ply BTM)) | 8.65 MiB | 1.41 MiB | 6.1× | 5.99× | 3253 / 767 | 4158 / 1285 | 9220 / 3028 |
| 5p | `KRPvKB` | Symbolic + external .syzbin + R50 | 9.48 MiB | 1.37 MiB | 6.9× | 6.29× | 891 / 858 | 1790 / 1428 | 4534 / 3416 |
| 5p | `KBPvKR` | Neural .nndec (2-stage 3-val Mode-A (1-ply BTM)) | 13.59 MiB | 1.35 MiB | 10.1× | 8.19× | 1849 / 838 | 2916 / 1547 | 6856 / 3518 |
| 5p | `KPPvKN` | Neural .nndec (2-stage 3-val Mode-A (1-ply BTM)) | 7.35 MiB | 1.27 MiB | 5.8× | 4.56× | 1477 / 805 | 2361 / 1411 | 6155 / 3337 |
| 5p | `KBPvKP` | Neural .nndec (2-stage 3-val Mode-A (1-ply BTM)) | 13.18 MiB | 1.09 MiB | 12.1× | 7.51× | 1675 / 762 | 2573 / 1377 | 6498 / 3198 |
| 5p | `KBNvKN` | Symbolic + external .syzbin + R50 | 3.41 MiB | 1019.6 KiB | 3.4× | 2.32× | 571 / 769 | 1348 / 1229 | 3439 / 2950 |
| 5p | `KPPvKB` | Neural .nndec (2-stage 3-val Mode-A (1-ply BTM)) | 6.93 MiB | 990.7 KiB | 7.2× | 6.26× | 1504 / 841 | 2482 / 1423 | 6177 / 3472 |
| 5p | `KQBvKQ` | Symbolic + external .syzbin | 3.90 MiB | 983.4 KiB | 4.1× | 2.72× | 356 / 821 | 1028 / 1282 | 2698 / 2814 |
| 5p | `KQRvKQ` | Symbolic + external .syzbin + R50 | 2.95 MiB | 957.5 KiB | 3.2× | 2.11× | 709 / 886 | 1460 / 1289 | 3770 / 2872 |
| 5p | `KRRvKQ` | Symbolic + external .syzbin | 3.88 MiB | 943.4 KiB | 4.2× | 2.77× | 1064 / 702 | 2014 / 1126 | 4326 / 2545 |
| 5p | `KPPvKP` | Neural .nndec (2-stage 3-val Mode-A (1-ply BTM)) + R50 | 7.15 MiB | 932.3 KiB | 7.9× | 6.11× | 1886 / 699 | 2888 / 1320 | 7269 / 3129 |
| 5p | `KQPvKP` | Symbolic + external .syzbin + R50 | 2.35 MiB | 586.8 KiB | 4.1× | 5.13× | 288 / 659 | 651 / 1102 | 1998 / 2795 |
| 5p | `KRNvKP` | Symbolic + external .syzbin | 6.07 MiB | 567.7 KiB | 11.0× | 6.65× | 302 / 604 | 813 / 1149 | 2182 / 2823 |
| 5p | `KNPvKQ` | Symbolic + external .syzbin + R50 | 9.59 MiB | 557.3 KiB | 17.6× | 7.81× | 549 / 781 | 1061 / 1252 | 2945 / 2903 |
| 5p | `KBPvKQ` | Symbolic + external .syzbin | 7.15 MiB | 438.7 KiB | 16.7× | 5.90× | 466 / 860 | 1031 / 1295 | 2627 / 2933 |
| 5p | `KBBvKN` | Built-in symbolic (compiled) + R50 | 4.83 MiB | 437.7 KiB | 11.3× | 5.36× | 1489 / 681 | 2500 / 1248 | 5553 / 2888 |
| 5p | `KQNvKQ` | Symbolic + external .syzbin | 2.99 MiB | 417.1 KiB | 7.3× | 3.38× | 550 / 831 | 1260 / 1225 | 3424 / 2759 |
| 5p | `KBBvKP` | Symbolic + external .syzbin + R50 | 7.42 MiB | 357.8 KiB | 21.2× | 9.80× | 3132 / 683 | 4190 / 1373 | 8534 / 3184 |
| 5p | `KRBvKP` | Symbolic + external .syzbin | 5.06 MiB | 353.1 KiB | 14.7× | 6.18× | 283 / 599 | 830 / 1134 | 2664 / 2907 |
| 5p | `KRPvKP` | Neural .nndec (2-stage 3-val Mode-A (1-ply BTM)) + R50 | 4.24 MiB | 309.5 KiB | 14.0× | 5.77× | 858 / 619 | 1659 / 1124 | 4582 / 2872 |
| 5p | `KNNvKQ` | Symbolic + external .syzbin + R50 | 3.09 MiB | 303.5 KiB | 10.4× | 3.97× | 398 / 725 | 1076 / 1177 | 3300 / 2821 |
| 5p | `KBBvKQ` | Built-in symbolic (compiled) + R50 | 2.11 MiB | 249.1 KiB | 8.7× | 3.00× | 3866 / 767 | 4963 / 1213 | 10342 / 2807 |
| 5p | `KPPvKQ` | Symbolic + external .syzbin + R50 | 2.95 MiB | 220.7 KiB | 13.7× | 5.34× | 1726 / 595 | 2427 / 1087 | 5390 / 2725 |
| 5p | `KRBvKR` | Built-in symbolic (compiled) + R50 | 1.94 MiB | 185.6 KiB | 10.7× | 2.94× | 869 / 894 | 1580 / 1316 | 3929 / 3046 |
| 5p | `KBNvKR` | Built-in symbolic (compiled) | 1.27 MiB | 84.9 KiB | 15.3× | 2.26× | 691 / 926 | 1366 / 1357 | 3354 / 3008 |
| 5p | `KRNvKB` | Built-in symbolic (compiled) | 1.53 MiB | 79.9 KiB | 19.7× | 2.77× | 271 / 785 | 716 / 1211 | 2063 / 2805 |
| 5p | `KRNvKR` | Built-in symbolic (compiled) | 1.42 MiB | 63.3 KiB | 23.0× | 2.58× | 899 / 897 | 1544 / 1302 | 3804 / 3110 |
| 5p | `KQQvKQ` | Built-in symbolic (compiled) | 651.2 KiB | 57.7 KiB | 11.3× | 1.26× | 260 / 976 | 587 / 1393 | 1429 / 3185 |
| 5p | `KBPPvK` | Neural .nndec (2-stage 3-val Mode-A (1-ply BTM)) | 267.7 KiB | 44.5 KiB | 6.0× | 9.32× | 557 / 551 | 1180 / 883 | 3332 / 2334 |
| 5p | `KNPPvK` | Neural .nndec (2-stage 3-val Mode-A (1-ply BTM)) | 182.1 KiB | 36.1 KiB | 5.0× | 7.28× | 518 / 534 | 1086 / 869 | 3194 / 2268 |
| 5p | `KPPPvK` | Neural .nndec (2-stage 3-val Mode-A (1-ply BTM)) | 54.8 KiB | 35.6 KiB | 1.5× | 16.15× | 517 / 548 | 1103 / 850 | 3132 / 2001 |
| 5p | `KBNvKQ` | Built-in symbolic (compiled) | 1.01 MiB | 30.6 KiB | 33.7× | 2.02× | 496 / 772 | 867 / 1139 | 2083 / 2527 |
| 5p | `KBNvKB` | Built-in symbolic (compiled) | 700.0 KiB | 27.2 KiB | 25.7× | 1.41× | 249 / 682 | 549 / 1082 | 1493 / 2649 |
| 5p | `KNNvKR` | Built-in symbolic (compiled) | 306.3 KiB | 26.6 KiB | 11.5× | 0.76× | 454 / 915 | 797 / 1265 | 1928 / 3009 |
| 5p | `KBBvKR` | Built-in symbolic (compiled) | 561.4 KiB | 25.8 KiB | 21.8× | 1.27× | 392 / 957 | 767 / 1378 | 1960 / 3257 |
| 5p | `KQNvKP` | Built-in symbolic (compiled) | 2.54 MiB | 24.3 KiB | 107.1× | 6.75× | 300 / 637 | 627 / 1085 | 1614 / 2570 |
| 5p | `KRNvKN` | Built-in symbolic (compiled) | 675.5 KiB | 19.7 KiB | 34.3× | 1.42× | 190 / 725 | 444 / 1121 | 1278 / 2780 |
| 5p | `KBBPvK` | Built-in symbolic (compiled) | 1.11 MiB | 19.4 KiB | 58.7× | 4.50× | 70 / 700 | 252 / 1141 | 757 / 2833 |
| 5p | `KRBvKB` | Built-in symbolic (compiled) | 895.1 KiB | 15.3 KiB | 58.7× | 1.83× | 347 / 837 | 713 / 1229 | 1745 / 2931 |
| 5p | `KRBvKN` | Built-in symbolic (compiled) | 974.8 KiB | 12.5 KiB | 77.8× | 1.96× | 574 / 775 | 898 / 1179 | 2007 / 2774 |
| 5p | `KQNvKR` | Built-in symbolic (compiled) | 742.0 KiB | 11.6 KiB | 63.9× | 1.57× | 321 / 798 | 638 / 1177 | 1600 / 2857 |
| 5p | `KQPvKR` | Built-in symbolic (compiled) | 1.94 MiB | 11.2 KiB | 177.3× | 6.25× | 753 / 851 | 1183 / 1263 | 2787 / 3017 |
| 5p | `KQRvKR` | Built-in symbolic (compiled) | 273.3 KiB | 10.9 KiB | 25.0× | 0.66× | 219 / 733 | 465 / 1083 | 1269 / 2567 |
| 5p | `KRRvKR` | Built-in symbolic (compiled) | 326.4 KiB | 10.0 KiB | 32.6× | 0.73× | 361 / 824 | 631 / 1171 | 1543 / 2617 |
| 5p | `KBBvKB` | Built-in symbolic (compiled) | 343.6 KiB | 9.2 KiB | 37.5× | 0.86× | 181 / 859 | 490 / 1231 | 1210 / 2931 |
| 5p | `KQBvKR` | Built-in symbolic (compiled) | 668.0 KiB | 9.1 KiB | 73.0× | 1.44× | 356 / 699 | 622 / 1087 | 1406 / 2610 |
| 5p | `KQBvKP` | Built-in symbolic (compiled) | 2.79 MiB | 7.9 KiB | 361.1× | 5.36× | 193 / 688 | 440 / 1102 | 1167 / 2706 |
| 5p | `KBNPvK` | Built-in symbolic (compiled) | 467.6 KiB | 6.6 KiB | 70.5× | 2.60× | 93 / 515 | 266 / 879 | 762 / 2190 |
| 5p | `KQNvKB` | Built-in symbolic (compiled) | 213.2 KiB | 6.5 KiB | 32.6× | 0.51× | 106 / 591 | 263 / 902 | 755 / 2238 |
| 5p | `KQBvKB` | Built-in symbolic (compiled) | 227.2 KiB | 6.5 KiB | 34.7× | 0.54× | 114 / 626 | 325 / 905 | 854 / 2278 |
| 5p | `KRRvKB` | Built-in symbolic (compiled) | 343.1 KiB | 6.5 KiB | 53.0× | 0.80× | 284 / 882 | 525 / 1225 | 1151 / 2892 |
| 5p | `KRBPvK` | Built-in symbolic (compiled) | 519.1 KiB | 5.8 KiB | 89.4× | 2.81× | 199 / 431 | 458 / 758 | 1207 / 2115 |
| 5p | `KRNPvK` | Built-in symbolic (compiled) | 495.1 KiB | 5.8 KiB | 85.5× | 2.39× | 189 / 472 | 472 / 864 | 1270 / 2335 |
| 5p | `KQPvKB` | Built-in symbolic (compiled) | 767.3 KiB | 5.4 KiB | 141.9× | 2.86× | 202 / 678 | 388 / 1082 | 1030 / 2783 |
| 5p | `KQPvKN` | Built-in symbolic (compiled) | 1.62 MiB | 5.1 KiB | 322.3× | 4.81× | 154 / 783 | 343 / 1177 | 974 / 2933 |
| 5p | `KNNPvK` | Built-in symbolic (compiled) | 861.9 KiB | 4.9 KiB | 177.3× | 2.62× | 203 / 536 | 403 / 993 | 1012 / 2616 |
| 5p | `KRRvKP` | Built-in symbolic (compiled) | 1.60 MiB | 4.9 KiB | 338.2× | 4.39× | 203 / 600 | 470 / 1044 | 1230 / 2583 |
| 5p | `KQRvKB` | Built-in symbolic (compiled) | 155.8 KiB | 4.3 KiB | 36.4× | 0.45× | 174 / 670 | 395 / 961 | 1036 / 2262 |
| 5p | `KQBvKN` | Built-in symbolic (compiled) | 378.6 KiB | 3.8 KiB | 98.4× | 0.85× | 99 / 590 | 259 / 910 | 706 / 2389 |
| 5p | `KNNNvK` | Built-in symbolic (compiled) | 83.7 KiB | 3.8 KiB | 21.8× | 0.24× | 175 / 649 | 360 / 966 | 924 / 2341 |
| 5p | `KQQvKP` | Built-in symbolic (compiled) | 363.5 KiB | 3.6 KiB | 100.3× | 2.26× | 82 / 640 | 279 / 979 | 806 / 2457 |
| 5p | `KQQvKR` | Built-in symbolic (compiled) | 80.3 KiB | 3.4 KiB | 23.9× | 0.28× | 172 / 748 | 414 / 1062 | 964 / 2414 |
| 5p | `KBBNvK` | Built-in symbolic (compiled) | 104.3 KiB | 3.3 KiB | 31.7× | 0.41× | 74 / 521 | 221 / 810 | 558 / 2084 |
| 5p | `KQRvKP` | Built-in symbolic (compiled) + R50 | 961.9 KiB | 3.2 KiB | 305.0× | 3.18× | 225 / 638 | 584 / 1077 | 1711 / 2750 |
| 5p | `KBNNvK` | Built-in symbolic (compiled) | 90.3 KiB | 3.0 KiB | 30.1× | 0.27× | 125 / 525 | 263 / 784 | 763 / 1905 |
| 5p | `KQRvKN` | Built-in symbolic (compiled) | 245.0 KiB | 2.8 KiB | 86.8× | 0.71× | 191 / 622 | 388 / 939 | 1001 / 2409 |
| 5p | `KQNvKN` | Built-in symbolic (compiled) | 325.6 KiB | 2.6 KiB | 125.5× | 0.74× | 49 / 558 | 174 / 884 | 527 / 2391 |
| 5p | `KRRvKN` | Built-in symbolic (compiled) | 279.6 KiB | 2.5 KiB | 113.0× | 0.75× | 232 / 766 | 486 / 1089 | 1191 / 2611 |
| 5p | `KRBBvK` | Built-in symbolic (compiled) | 131.3 KiB | 2.4 KiB | 55.7× | 0.45× | 66 / 697 | 184 / 947 | 495 / 2117 |
| 5p | `KNNvKN` | Built-in symbolic (compiled) | 79.5 KiB | 2.1 KiB | 37.7× | 0.24× | 101 / 556 | 257 / 830 | 664 / 1998 |
| 5p | `KBBBvK` | Built-in symbolic (compiled) | 722.3 KiB | 1.9 KiB | 375.2× | 1.62× | 58 / 621 | 183 / 1088 | 466 / 2746 |
| 5p | `KNNvKB` | Built-in symbolic (compiled) | 65.5 KiB | 1.8 KiB | 37.3× | 0.21× | 46 / 614 | 171 / 854 | 467 / 1894 |
| 5p | `KQQvKN` | Built-in symbolic (compiled) | 62.5 KiB | 1.6 KiB | 39.7× | 0.23× | 56 / 627 | 188 / 861 | 595 / 1947 |
| 5p | `KQQvKB` | Built-in symbolic (compiled) | 32.2 KiB | 1.6 KiB | 20.6× | 0.16× | 69 / 600 | 241 / 859 | 699 / 1870 |
| 5p | `KQBNvK` | Built-in symbolic (compiled) | 249.9 KiB | 1.5 KiB | 161.5× | 0.60× | 88 / 515 | 178 / 806 | 480 / 2149 |
| 5p | `KQPPvK` | Built-in symbolic (compiled) | 249.6 KiB | 1.5 KiB | 163.6× | 10.27× | 65 / 491 | 177 / 826 | 446 / 2084 |
| 5p | `KRBNvK` | Built-in symbolic (compiled) | 202.8 KiB | 1.5 KiB | 136.6× | 0.50× | 53 / 473 | 159 / 797 | 461 / 2050 |
| 5p | `KQNPvK` | Built-in symbolic (compiled) | 633.6 KiB | 1.4 KiB | 443.8× | 2.97× | 60 / 424 | 195 / 759 | 537 / 2170 |
| 5p | `KRNNvK` | Built-in symbolic (compiled) | 96.5 KiB | 1.4 KiB | 71.4× | 0.27× | 52 / 474 | 180 / 770 | 535 / 1882 |
| 5p | `KQBPvK` | Built-in symbolic (compiled) | 805.0 KiB | 1.2 KiB | 659.4× | 3.68× | 53 / 500 | 163 / 842 | 396 / 2155 |
| 5p | `KQBBvK` | Built-in symbolic (compiled) | 156.7 KiB | 1.2 KiB | 130.2× | 0.51× | 59 / 585 | 169 / 837 | 419 / 2131 |
| 5p | `KRPPvK` | Built-in symbolic (compiled) | 161.2 KiB | 1.2 KiB | 135.1× | 7.71× | 45 / 461 | 146 / 781 | 401 / 2067 |
| 5p | `KQNNvK` | Built-in symbolic (compiled) | 111.0 KiB | 1.1 KiB | 100.1× | 0.30× | 45 / 525 | 148 / 813 | 397 / 1915 |
| 5p | `KQRPvK` | Built-in symbolic (compiled) | 886.3 KiB | 958 B | 947.4× | 3.68× | 58 / 452 | 159 / 823 | 404 / 2175 |
| 5p | `KRRBvK` | Built-in symbolic (compiled) | 155.8 KiB | 900 B | 177.2× | 0.39× | 56 / 614 | 160 / 955 | 431 / 2398 |
| 5p | `KQQRvK` | Built-in symbolic (compiled) | 241.9 KiB | 793 B | 312.4× | 0.58× | 60 / 545 | 176 / 850 | 422 / 2201 |
| 5p | `KQQBvK` | Built-in symbolic (compiled) | 222.3 KiB | 766 B | 297.1× | 0.54× | 57 / 538 | 168 / 829 | 389 / 2022 |
| 5p | `KQRBvK` | Built-in symbolic (compiled) | 274.1 KiB | 765 B | 367.0× | 0.64× | 53 / 484 | 166 / 801 | 397 / 2024 |
| 5p | `KQRNvK` | Built-in symbolic (compiled) | 207.0 KiB | 748 B | 283.3× | 0.51× | 55 / 353 | 155 / 634 | 403 / 1772 |
| 5p | `KQQQvK` | Built-in symbolic (compiled) | 161.8 KiB | 727 B | 227.9× | 0.41× | 63 / 532 | 189 / 840 | 422 / 2070 |
| 5p | `KQRRvK` | Built-in symbolic (compiled) | 195.8 KiB | 723 B | 277.4× | 0.48× | 52 / 542 | 157 / 824 | 389 / 2053 |
| 5p | `KQQNvK` | Built-in symbolic (compiled) | 181.7 KiB | 721 B | 258.1× | 0.46× | 53 / 518 | 154 / 798 | 396 / 1923 |
| 5p | `KRRPvK` | Built-in symbolic (compiled) | 236.2 KiB | 632 B | 382.7× | 1.57× | 45 / 358 | 150 / 654 | 428 / 1836 |
| 5p | `KRRRvK` | Built-in symbolic (compiled) | 53.5 KiB | 581 B | 94.3× | 0.19× | 48 / 486 | 156 / 808 | 381 / 1972 |
| 5p | `KRRNvK` | Built-in symbolic (compiled) | 98.3 KiB | 575 B | 175.0× | 0.28× | 49 / 485 | 143 / 740 | 398 / 1782 |
| 5p | `KQQPvK` | Built-in symbolic (compiled) | 708.2 KiB | 396 B | 1831.3× | 3.11× | 49 / 563 | 165 / 889 | 498 / 2272 |
| 6p | `KRRvKRR` | Neural .nndec (Sym-6p Cascade + Ribbon) | 49.77 MiB | 5.55 MiB | 9.0× | 8.28× | 1749 / 1198 | 3586 / 1847 | 9184 / 4050 |

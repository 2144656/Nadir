// Apples-to-apples random-access probe latency benchmark: nadir vs Fathom (.rtbw).
// Generates identical random legal positions for each material class and times both engines
// back-to-back in-memory (after warmup).
//
// Usage:
//   ./bench_vs_fathom --tables tables --wdl-dir ../data/wdl [--material ALL|<MAT>] [--mode unbounded|rule50] [--probes 100000]

#include "../include/nadir/tablebase.hpp"
#include "../src/core/bitboards.hpp"
#include "../src/core/bits.hpp"
#include "../src/core/legality.hpp"
#include "oracle_fathom.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

using namespace nadir;
using namespace syz;

static std::vector<Position> sample_positions(const MaterialClass& mc, size_t count, uint64_t seed) {
    std::vector<Position> out;
    out.reserve(count);
    std::mt19937_64 rng(seed);
    Position pos{};
    pos.n_pieces = mc.n_pieces;
    for (int i = 0; i < mc.n_pieces; ++i) pos.piece[i] = mc.piece[i];
    pos.ep_sq = NO_EP;

    size_t attempts = 0;
    const size_t max_attempts = count * 128 + 10000;
    while (out.size() < count && attempts < max_attempts) {
        ++attempts;
        uint64_t occ = 0ULL;
        bool ok = true;
        for (int i = 0; i < mc.n_pieces; ++i) {
            bool is_p = (piece_type(mc.piece[i]) == PT_PAWN);
            int sq = is_p ? (8 + static_cast<int>(rng() % 48ULL)) : static_cast<int>(rng() & 63ULL);
            if (occ & bit(sq)) {
                ok = false;
                break;
            }
            pos.sq[i] = static_cast<uint8_t>(sq);
            occ |= bit(sq);
        }
        if (!ok) continue;
        pos.white_to_move = (rng() & 1ULL) != 0;
        if (!is_locally_legal(pos)) continue;
        out.push_back(pos);
    }
    return out;
}

int main(int argc, char** argv) {
    std::string tables_dir = "tables";
    std::string wdl_dir = "../data/wdl";
    std::string material = "REP";  // Representative mix by default
    std::string mode = "unbounded";
    size_t n_probes = 100000;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--tables" && i + 1 < argc) tables_dir = argv[++i];
        else if (a == "--wdl-dir" && i + 1 < argc) wdl_dir = argv[++i];
        else if (a == "--material" && i + 1 < argc) material = argv[++i];
        else if (a == "--mode" && i + 1 < argc) mode = argv[++i];
        else if (a == "--probes" && i + 1 < argc) n_probes = std::strtoull(argv[++i], nullptr, 10);
        else {
            std::fprintf(stderr, "Unknown arg: %s\n", a.c_str());
            return 1;
        }
    }

    const bool rule50_mode = (mode == "rule50" || mode == "5val");
    InitOptions opts;
    opts.load_rule50 = rule50_mode;
    opts.allow_partial_5p = true;

    Tablebase tb;
    if (!tb.init(tables_dir, opts)) {
        std::fprintf(stderr, "Failed initializing nadir from %s\n", tables_dir.c_str());
        return 1;
    }

    FathomOracle oracle;
    if (!oracle.init(wdl_dir, rule50_mode ? WdlMode::FIFTY_MOVE : WdlMode::UNBOUNDED)) {
        std::fprintf(stderr, "Failed initializing Fathom oracle from %s\n", wdl_dir.c_str());
        return 1;
    }

    std::vector<std::string> targets;
    if (material == "ALL") {
        targets = tb.loaded_materials();
    } else if (material == "REP") {
        const char* rep[] = {
            "KQvK", "KPvK", "KRvKP", "KQvKP", "KBBvKN", "KBNvKN",
            "KRNvKQ", "KPPvKQ", "KQRvKQ", "KBPvKR", "KNNvKP", "KRPvKR", "KPPvKR"
        };
        for (const char* m : rep) {
            if (tb.has_material(m)) targets.emplace_back(m);
        }
    } else {
        targets.push_back(material);
    }

#ifdef __AVX2__
    const char* backend = "AVX2";
#else
    const char* backend = "Scalar";
#endif
    std::printf("Benchmark (%s, %zu random legal probes/class, backend=%s)\n",
                rule50_mode ? "5-val rule50" : "3-val unbounded", n_probes, backend);
    std::printf("%-9s %11s %11s %9s\n", "Material", "nadir", "Fathom", "Ratio");
    std::printf("%-9s %11s %11s %9s\n", "--------", "----------", "------", "-----");

    double sum_ctb = 0.0, sum_fat = 0.0;
    size_t n_done = 0;

    for (size_t idx = 0; idx < targets.size(); ++idx) {
        const auto& mat = targets[idx];
        MaterialClass mc;
        if (!MaterialClass::parse(mat, mc)) continue;
        auto positions = sample_positions(mc, n_probes, 0xCAFE0000ULL + idx);
        if (positions.empty()) continue;

        // Warmup + parity check on first 256 positions
        uint64_t sink = 0;
        for (size_t i = 0; i < std::min<size_t>(256, positions.size()); ++i) {
            uint8_t got = rule50_mode ? static_cast<uint8_t>(tb.probe_wdl5(positions[i]))
                                      : static_cast<uint8_t>(tb.probe_wdl_unbounded(positions[i]));
            unsigned raw = oracle.probe_raw(positions[i]);
            uint8_t want = rule50_mode ? static_cast<uint8_t>(raw)
                                       : FathomOracle::convert_raw_wdl(raw, WdlMode::UNBOUNDED);
            if (got != want) {
                std::fprintf(stderr, "Mismatch on %s warmup!\n", mat.c_str());
                return 1;
            }
            sink += got;
        }

        auto t0 = std::chrono::steady_clock::now();
        if (rule50_mode) {
            for (const auto& p : positions) sink += static_cast<uint8_t>(tb.probe_wdl5(p));
        } else {
            for (const auto& p : positions) sink += static_cast<uint8_t>(tb.probe_wdl_unbounded(p));
        }
        auto t1 = std::chrono::steady_clock::now();
        for (const auto& p : positions) sink += oracle.probe_raw(p);
        auto t2 = std::chrono::steady_clock::now();

        double ctb_ns = std::chrono::duration<double, std::nano>(t1 - t0).count() / positions.size();
        double fat_ns = std::chrono::duration<double, std::nano>(t2 - t1).count() / positions.size();
        sum_ctb += ctb_ns;
        sum_fat += fat_ns;
        ++n_done;
        std::printf("%-9s %8.1f ns %8.1f ns %8.2fx\n",
                    mat.c_str(), ctb_ns, fat_ns, (fat_ns > 0.0) ? (ctb_ns / fat_ns) : 0.0);
        if (sink == 0xFFFFFFFFFFFFFFFFULL) std::printf(" ");
    }

    if (n_done > 1) {
        std::printf("%-9s %8.1f ns %8.1f ns %8.2fx\n",
                    "MEAN", sum_ctb / n_done, sum_fat / n_done,
                    (sum_fat > 0.0) ? (sum_ctb / sum_fat) : 0.0);
    }
    return 0;
}

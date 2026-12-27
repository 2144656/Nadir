// nadir CLI: inspect loaded tables, evaluate FEN positions, or benchmark lookup speed.
// Zero Fathom or .rtbw dependency.
//
// Examples:
//   ./nadir_cli info --tables tables
//   ./nadir_cli eval --tables tables --fen "8/8/8/3k4/8/2K1P3/2B5/r7 w - - 0 1"
//   ./nadir_cli bench --tables tables --samples 100000

#include "../include/nadir/tablebase.hpp"
#include "../src/core/canonical.hpp"
#include "../src/core/legality.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>

using namespace nadir;

static void print_usage(const char* prog) {
    std::printf(
        "Usage: %s <command> [options]\n\n"
        "Commands:\n"
        "  info                         Show loaded endgame classes, rule-50 status, and byte totals\n"
        "  eval --fen \"<FEN>\"           Evaluate exact WDL for a legal chess position (2..6 pieces)\n"
        "  bench [--samples N]          Benchmark warm single-thread lookup latency across loaded classes\n\n"
        "Options:\n"
        "  --tables <dir>               Directory containing external .syzbin / .nndec / .r50 files\n"
        "  --unbounded                  Disable 50-move rule overlays (return 3-valued unbounded WDL)\n",
        prog);
}

static int cmd_info(const Tablebase& tb, double init_ms) {
    auto st = tb.stats();
    std::printf("nadir initialized in %.1f ms\n", init_ms);
    std::printf("  Compute backend    : %s\n",
#ifdef __AVX2__
                "AVX2 (_mm256_maddubs_epi16)"
#else
                "Portable scalar C++17"
#endif
    );
    std::printf("  TB_LARGEST         : %u\n", st.largest_pieces);
    std::printf("  Loaded classes     : 3p=%zu/5, 4p=%zu/30, 5p=%zu/110, 6p=%zu (neural=%zu)\n",
                st.classes_3p, st.classes_4p, st.classes_5p, st.classes_6p, st.nn_classes);
    std::printf("  Rule-50 overlays   : %zu/20 (%s)\n",
                st.rule50_overlays,
                st.rule50_complete_5p ? "complete 5p" : (tb.is_rule50_enabled() ? "partial/unbounded" : "disabled"));
    std::printf("  External unbounded : %zu B (%.2f MiB)\n",
                st.external_unbounded_bytes, st.external_unbounded_bytes / (1024.0 * 1024.0));
    std::printf("  External rule-50   : %zu B (%.2f MiB)\n",
                st.external_rule50_bytes, st.external_rule50_bytes / (1024.0 * 1024.0));
    return 0;
}

static int cmd_eval(const Tablebase& tb, const std::string& fen, bool use_rule50) {
    syz::Position pos{};
    if (!syz::from_fen(fen, pos)) {
        std::fprintf(stderr, "Error: invalid FEN: %s\n", fen.c_str());
        return 1;
    }
    if (!syz::is_locally_legal(pos)) {
        std::fprintf(stderr, "Error: position is not locally legal: %s\n", fen.c_str());
        return 1;
    }
    std::string mat = syz::MaterialClass::material_string_of(pos);
    auto t0 = std::chrono::steady_clock::now();
    Wdl5 w5 = Wdl5::Failed;
    if (use_rule50) {
        w5 = tb.probe_wdl5(pos);
    } else {
        Wdl w3 = tb.probe_wdl_unbounded(pos);
        w5 = (w3 == Wdl::Failed) ? Wdl5::Failed : static_cast<Wdl5>(static_cast<uint8_t>(w3) << 1);
    }
    auto t1 = std::chrono::steady_clock::now();
    double ns = std::chrono::duration<double, std::nano>(t1 - t0).count();

    if (w5 == Wdl5::Failed) {
        std::fprintf(stderr, "Error: material %s is not loaded (provide --tables <dir>)\n", mat.c_str());
        return 2;
    }
    std::printf("FEN     : %s\n", fen.c_str());
    std::printf("Material: %s (%s to move)\n", mat.c_str(), pos.white_to_move ? "White" : "Black");
    std::printf("WDL     : %s (%u) [%s]\n",
                wdl5_to_string(w5), static_cast<unsigned>(w5),
                (use_rule50 && tb.is_rule50_enabled()) ? "50-move" : "unbounded");
    std::printf("Latency : %.1f ns\n", ns);
    return 0;
}

static int cmd_bench(const Tablebase& tb, size_t samples, bool use_rule50) {
    auto mats = tb.loaded_materials();
    if (mats.empty()) {
        std::fprintf(stderr, "No materials loaded.\n");
        return 1;
    }
    std::mt19937_64 rng(0xC0FFEE123456789ULL);
    std::vector<syz::Position> pool;
    pool.reserve(samples);

    size_t per_mat = std::max<size_t>(1, samples / mats.size());
    for (const auto& mat : mats) {
        syz::MaterialClass mc;
        if (!syz::MaterialClass::parse(mat, mc)) continue;
        size_t got = 0;
        for (size_t tries = 0; tries < per_mat * 40 && got < per_mat; ++tries) {
            syz::Position p{};
            p.n_pieces = mc.n_pieces;
            p.white_to_move = (rng() & 1ULL) != 0;
            p.ep_sq = syz::NO_EP;
            uint64_t used = 0;
            bool ok = true;
            for (int i = 0; i < mc.n_pieces; ++i) {
                p.piece[i] = mc.piece[i];
                int sq = 0;
                if (syz::piece_type(mc.piece[i]) == syz::PT_PAWN) {
                    sq = 8 + static_cast<int>(rng() % 48);
                } else {
                    sq = static_cast<int>(rng() % 64);
                }
                if (used & syz::bit(sq)) { ok = false; break; }
                used |= syz::bit(sq);
                p.sq[i] = static_cast<uint8_t>(sq);
            }
            if (!ok || !syz::is_locally_legal(p)) continue;
            pool.push_back(p);
            ++got;
        }
    }
    std::shuffle(pool.begin(), pool.end(), rng);
    if (pool.empty()) return 1;

    // Warmup
    volatile uint64_t sink = 0;
    for (size_t i = 0; i < std::min<size_t>(10000, pool.size()); ++i) {
        sink += static_cast<uint8_t>(use_rule50 ? tb.probe_wdl5(pool[i]) : static_cast<Wdl5>(tb.probe_wdl_unbounded(pool[i])));
    }

    auto t0 = std::chrono::steady_clock::now();
    for (const auto& p : pool) {
        sink += static_cast<uint8_t>(use_rule50 ? tb.probe_wdl5(p) : static_cast<Wdl5>(tb.probe_wdl_unbounded(p)));
    }
    auto t1 = std::chrono::steady_clock::now();
    double mean_ns = std::chrono::duration<double, std::nano>(t1 - t0).count() / static_cast<double>(pool.size());

    std::printf("Benchmarked %zu random legal probes across %zu classes (%s): mean = %.1f ns/probe (sink=%llu)\n",
                pool.size(), mats.size(),
                (use_rule50 && tb.is_rule50_enabled()) ? "50-move" : "unbounded",
                mean_ns, static_cast<unsigned long long>(sink));
    return 0;
}

int main(int argc, char** argv) {
    if (argc < 2) {
        print_usage(argv[0]);
        return 1;
    }
    std::string cmd = argv[1];
    std::string tables_dir;
    std::string fen;
    size_t samples = 100000;
    InitOptions opts;

    for (int i = 2; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--tables" && i + 1 < argc) tables_dir = argv[++i];
        else if (a == "--fen" && i + 1 < argc) fen = argv[++i];
        else if (a == "--samples" && i + 1 < argc) samples = std::strtoull(argv[++i], nullptr, 10);
        else if (a == "--unbounded") opts.load_rule50 = false;
        else if (a == "-h" || a == "--help") { print_usage(argv[0]); return 0; }
        else {
            std::fprintf(stderr, "Unknown argument: %s\n", a.c_str());
            return 1;
        }
    }

    auto t0 = std::chrono::steady_clock::now();
    Tablebase tb;
    if (!tb.init(tables_dir, opts)) {
        std::fprintf(stderr, "Failed to initialize nadir from '%s'\n", tables_dir.c_str());
        return 1;
    }
    double init_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();

    if (cmd == "info") return cmd_info(tb, init_ms);
    if (cmd == "eval") {
        if (fen.empty()) {
            std::fprintf(stderr, "Error: `eval` requires --fen \"<FEN>\"\n");
            return 1;
        }
        return cmd_eval(tb, fen, opts.load_rule50);
    }
    if (cmd == "bench") return cmd_bench(tb, samples, opts.load_rule50);

    print_usage(argv[0]);
    return 1;
}

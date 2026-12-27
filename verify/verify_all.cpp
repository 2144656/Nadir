// Optional exhaustive & sampled verifier comparing nadir against Syzygy .rtbw files via Fathom.
// Supports both UNBOUNDED (3-valued) and RULE50 (5-valued) verification, plus random symmetry/color-dual/EP tests.
//
// Usage:
//   ./verify_all --tables tables --wdl-dir ../data/wdl --material ALL --mode unbounded --sample 10000
//   ./verify_all --tables tables --wdl-dir ../data/wdl --material KBPvKR --mode unbounded --exhaustive

#include "../include/nadir/tablebase.hpp"
#include "../src/core/bitboards.hpp"
#include "../src/core/bits.hpp"
#include "../src/core/canonical.hpp"
#include "../src/core/legality.hpp"
#include "oracle_fathom.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <vector>

using namespace nadir;
using namespace syz;

struct VerifyResult {
    uint64_t checked = 0;
    uint64_t sym_checked = 0;
    uint64_t ep_checked = 0;
    uint64_t errors = 0;
    double elapsed_s = 0.0;
};

static uint8_t oracle_value(const FathomOracle& oracle, const Position& pos, bool rule50_mode) {
    unsigned raw = oracle.probe_raw(pos);
    if (rule50_mode) return static_cast<uint8_t>(raw);
    return FathomOracle::convert_raw_wdl(raw, WdlMode::UNBOUNDED);
}

static uint8_t tb_value(const Tablebase& tb, const Position& pos, bool rule50_mode) {
    if (rule50_mode) {
        auto r = tb.probe_wdl5(pos);
        return (r == Wdl5::Failed) ? 255u : static_cast<uint8_t>(r);
    }
    auto r = tb.probe_wdl_unbounded(pos);
    return (r == Wdl::Failed) ? 255u : static_cast<uint8_t>(r);
}

static VerifyResult verify_sampled(const Tablebase& tb, const FathomOracle& oracle,
                                   const std::string& mat_name, uint64_t n_samples,
                                   bool rule50_mode, uint64_t seed) {
    VerifyResult res;
    auto t0 = std::chrono::steady_clock::now();
    MaterialClass mc;
    if (!MaterialClass::parse(mat_name, mc)) {
        res.errors = 1;
        return res;
    }

    std::mt19937_64 rng(seed);
    uint64_t tries = 0;
    const uint64_t max_tries = n_samples * 50 + 10000;

    while (res.checked < n_samples && tries < max_tries) {
        ++tries;
        Position p{};
        p.n_pieces = mc.n_pieces;
        p.white_to_move = (rng() & 1ULL) != 0;
        p.ep_sq = NO_EP;
        uint64_t occ = 0;
        bool ok = true;
        for (int i = 0; i < mc.n_pieces; ++i) {
            p.piece[i] = mc.piece[i];
            int sq = (piece_type(mc.piece[i]) == PT_PAWN)
                         ? (8 + static_cast<int>(rng() % 48))
                         : static_cast<int>(rng() % 64);
            if (occ & bit(sq)) { ok = false; break; }
            occ |= bit(sq);
            p.sq[i] = static_cast<uint8_t>(sq);
        }
        if (!ok || !is_locally_legal(p)) continue;

        uint8_t want = oracle_value(oracle, p, rule50_mode);
        uint8_t got = tb_value(tb, p, rule50_mode);
        ++res.checked;
        if (got != want) {
            if (res.errors < 5) {
                std::fprintf(stderr, "  MISMATCH [%s] FEN=\"%s\": got=%u want=%u\n",
                             mat_name.c_str(), to_fen(p).c_str(), got, want);
            }
            ++res.errors;
        }

        // Also test color-dual on every 4th sample
        if ((res.checked & 3ULL) == 0) {
            Position d = flip_color_dual(p);
            uint8_t dwant = oracle_value(oracle, d, rule50_mode);
            uint8_t dgot = tb_value(tb, d, rule50_mode);
            ++res.sym_checked;
            if (dgot != dwant) {
                if (res.errors < 5) {
                    std::fprintf(stderr, "  DUAL MISMATCH [%s] FEN=\"%s\": got=%u want=%u\n",
                                 mat_name.c_str(), to_fen(d).c_str(), dgot, dwant);
                }
                ++res.errors;
            }
        }
    }

    // Test legal en-passant positions if both sides have pawns
    bool has_wp = false, has_bp = false;
    for (int i = 2; i < mc.n_pieces; ++i) {
        if (mc.piece[i] == make_piece(WHITE, PT_PAWN)) has_wp = true;
        if (mc.piece[i] == make_piece(BLACK, PT_PAWN)) has_bp = true;
    }
    if (has_wp && has_bp) {
        uint64_t ep_target = std::min<uint64_t>(2000, n_samples / 5 + 200);
        for (uint64_t t = 0; t < ep_target * 200 && res.ep_checked < ep_target; ++t) {
            Position p{};
            p.n_pieces = mc.n_pieces;
            p.white_to_move = (rng() & 1ULL) != 0;
            int ep_file = static_cast<int>(rng() % 8);
            int pushed_sq = p.white_to_move ? make_sq(ep_file, 4) : make_sq(ep_file, 3);
            int ep_sq = p.white_to_move ? make_sq(ep_file, 5) : make_sq(ep_file, 2);
            int adj_file = (ep_file == 0) ? 1 : (ep_file == 7 ? 6 : (ep_file + ((rng() & 1ULL) ? 1 : -1)));
            int cap_sq = p.white_to_move ? make_sq(adj_file, 4) : make_sq(adj_file, 3);
            int orig_sq = p.white_to_move ? make_sq(ep_file, 6) : make_sq(ep_file, 1);

            uint64_t occ = bit(pushed_sq) | bit(cap_sq);
            uint64_t forb = bit(ep_sq) | bit(orig_sq);
            bool placed_pushed = false, placed_cap = false, ok = true;
            uint8_t pushed_pc = make_piece(p.white_to_move ? BLACK : WHITE, PT_PAWN);
            uint8_t cap_pc = make_piece(p.white_to_move ? WHITE : BLACK, PT_PAWN);

            for (int i = 0; i < mc.n_pieces; ++i) {
                p.piece[i] = mc.piece[i];
                if (!placed_pushed && mc.piece[i] == pushed_pc) {
                    p.sq[i] = static_cast<uint8_t>(pushed_sq);
                    placed_pushed = true;
                } else if (!placed_cap && mc.piece[i] == cap_pc) {
                    p.sq[i] = static_cast<uint8_t>(cap_sq);
                    placed_cap = true;
                } else {
                    int sq = (piece_type(mc.piece[i]) == PT_PAWN)
                                 ? (8 + static_cast<int>(rng() % 48))
                                 : static_cast<int>(rng() % 64);
                    if ((occ | forb) & bit(sq)) { ok = false; break; }
                    occ |= bit(sq);
                    p.sq[i] = static_cast<uint8_t>(sq);
                }
            }
            if (!ok || !placed_pushed || !placed_cap) continue;
            p.ep_sq = static_cast<int8_t>(ep_sq);
            if (!is_locally_legal(p)) continue;

            uint8_t want = oracle_value(oracle, p, rule50_mode);
            uint8_t got = tb_value(tb, p, rule50_mode);
            ++res.ep_checked;
            if (got != want) {
                if (res.errors < 5) {
                    std::fprintf(stderr, "  EP MISMATCH [%s] FEN=\"%s\": got=%u want=%u\n",
                                 mat_name.c_str(), to_fen(p).c_str(), got, want);
                }
                ++res.errors;
            }
        }
    }

    res.elapsed_s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    return res;
}

static VerifyResult verify_exhaustive(const Tablebase& tb, const FathomOracle& oracle,
                                      const std::string& mat_name, bool rule50_mode,
                                      int sym_trials, uint64_t seed, int n_threads) {
    VerifyResult res;
    auto t0 = std::chrono::steady_clock::now();
    MaterialClass mc;
    if (!MaterialClass::parse(mat_name, mc)) {
        res.errors = 1;
        return res;
    }

    // Single-threaded warm-up probe so Fathom maps the .rtbw file before worker threads start.
    {
        auto warm = verify_sampled(tb, oracle, mat_name, 64, rule50_mode, seed ^ 0xABCDEFULL);
        res.ep_checked += warm.ep_checked;
        if (warm.errors > 0) {
            res.errors += warm.errors;
            res.elapsed_s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            return res;
        }
    }

    const int n = mc.n_pieces;
    const auto& sym = SYM();
    const int n_work = !mc.has_pawns ? 462 : 24;
    const int T = std::max(1, std::min(n_threads, n_work));

    std::atomic<int> next_work{0};
    std::atomic<uint64_t> tot_checked{0}, tot_sym{0}, tot_err{0};
    std::mutex print_mu;

    auto worker = [&](int tid) {
        std::mt19937_64 rng(seed + static_cast<uint64_t>(tid) * 0x9E3779B97F4A7C15ULL);
        Position pos{};
        pos.n_pieces = mc.n_pieces;
        for (int i = 0; i < mc.n_pieces; ++i) pos.piece[i] = mc.piece[i];
        pos.ep_sq = NO_EP;
        uint64_t l_checked = 0, l_sym = 0, l_err = 0;

        auto check_pos = [&](const Position& p) {
            if (!is_locally_legal(p)) return;
            uint8_t want = oracle_value(oracle, p, rule50_mode);
            uint8_t got = tb_value(tb, p, rule50_mode);
            ++l_checked;
            if (got != want) {
                ++l_err;
                uint64_t prev = tot_err.fetch_add(1, std::memory_order_relaxed);
                if (prev < 5) {
                    std::lock_guard<std::mutex> lk(print_mu);
                    std::fprintf(stderr, "  MISMATCH [%s] FEN=\"%s\": got=%u want=%u\n",
                                 mat_name.c_str(), to_fen(p).c_str(), got, want);
                }
            }
            if (sym_trials > 0 && (l_checked & 255ULL) == 0) {
                for (int t = 0; t < sym_trials; ++t) {
                    Position q = p;
                    if (!mc.has_pawns) {
                        int s = static_cast<int>(rng() & 7ULL);
                        for (int k = 0; k < q.n_pieces; ++k) q.sq[k] = SYM().d8[s][q.sq[k]];
                    } else if (rng() & 1ULL) {
                        for (int k = 0; k < q.n_pieces; ++k) q.sq[k] ^= 7u;
                    }
                    if (rng() & 1ULL) q = flip_color_dual(q);
                    uint8_t qwant = oracle_value(oracle, q, rule50_mode);
                    uint8_t qgot = tb_value(tb, q, rule50_mode);
                    ++l_sym;
                    if (qgot != qwant) {
                        ++l_err;
                        uint64_t prev = tot_err.fetch_add(1, std::memory_order_relaxed);
                        if (prev < 5) {
                            std::lock_guard<std::mutex> lk(print_mu);
                            std::fprintf(stderr, "  SYM MISMATCH [%s] FEN=\"%s\": got=%u want=%u\n",
                                         mat_name.c_str(), to_fen(q).c_str(), qgot, qwant);
                        }
                    }
                }
            }
        };

        if (!mc.has_pawns) {
            auto recurse = [&](auto&& self, int slot, uint64_t occ) -> void {
                if (slot >= n || slot >= MAX_PIECES) {
                    pos.white_to_move = true;
                    check_pos(pos);
                    pos.white_to_move = false;
                    check_pos(pos);
                    return;
                }
                int lo = 0;
                if (slot > 2 && mc.piece[slot] == mc.piece[slot - 1]) {
                    lo = pos.sq[slot - 1] + 1;
                }
                for (int sq = lo; sq < 64; ++sq) {
                    if (occ & bit(sq)) continue;
                    pos.sq[slot] = static_cast<uint8_t>(sq);
                    self(self, slot + 1, occ | bit(sq));
                }
            };
            while (true) {
                int kp = next_work.fetch_add(1, std::memory_order_relaxed);
                if (kp >= 462) break;
                pos.sq[0] = sym.kp_wk[kp];
                pos.sq[1] = sym.kp_bk[kp];
                recurse(recurse, 2, bit(pos.sq[0]) | bit(pos.sq[1]));
            }
        } else {
            int pslot = 2;
            while (pslot < n && piece_type(mc.piece[pslot]) != PT_PAWN) ++pslot;
            while (true) {
                int wi = next_work.fetch_add(1, std::memory_order_relaxed);
                if (wi >= 24) break;
                int r = 1 + (wi / 4);
                int f = wi % 4;
                int psq = make_sq(f, r);
                pos.sq[pslot] = static_cast<uint8_t>(psq);
                auto rec_p = [&](auto&& self, int slot, uint64_t occ) -> void {
                    if (slot >= n || slot >= MAX_PIECES) {
                        pos.white_to_move = true;
                        check_pos(pos);
                        pos.white_to_move = false;
                        check_pos(pos);
                        return;
                    }
                    if (slot == pslot) {
                        self(self, slot + 1, occ);
                        return;
                    }
                    int lo = (piece_type(mc.piece[slot]) == PT_PAWN) ? 8 : 0;
                    int hi = (piece_type(mc.piece[slot]) == PT_PAWN) ? 56 : 64;
                    if (slot > 2 && mc.piece[slot] == mc.piece[slot - 1] && slot - 1 != pslot) {
                        lo = pos.sq[slot - 1] + 1;
                    } else if (slot == pslot + 1 && mc.piece[slot] == mc.piece[pslot]) {
                        lo = psq + 1;
                    }
                    for (int sq = lo; sq < hi; ++sq) {
                        if (occ & bit(sq)) continue;
                        pos.sq[slot] = static_cast<uint8_t>(sq);
                        self(self, slot + 1, occ | bit(sq));
                    }
                };
                for (int wk = 0; wk < 64; ++wk) {
                    if (wk == psq) continue;
                    pos.sq[0] = static_cast<uint8_t>(wk);
                    uint64_t occ1 = bit(psq) | bit(wk);
                    for (int bk = 0; bk < 64; ++bk) {
                        if ((occ1 | BB().king[wk]) & bit(bk)) continue;
                        pos.sq[1] = static_cast<uint8_t>(bk);
                        rec_p(rec_p, 2, occ1 | bit(bk));
                    }
                }
            }
        }
        tot_checked.fetch_add(l_checked, std::memory_order_relaxed);
        tot_sym.fetch_add(l_sym, std::memory_order_relaxed);
    };

    if (T == 1) {
        worker(0);
    } else {
        std::vector<std::thread> threads;
        threads.reserve(T);
        for (int t = 0; t < T; ++t) threads.emplace_back(worker, t);
        for (auto& th : threads) th.join();
    }

    res.checked = tot_checked.load();
    res.sym_checked = tot_sym.load();
    res.errors = tot_err.load();
    res.elapsed_s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    return res;
}

int main(int argc, char** argv) {
    std::string tables_dir = "tables";
    std::string wdl_dir = "../data/wdl";
    std::string material = "ALL";
    std::string mode = "unbounded";
    uint64_t n_samples = 50000;
    bool exhaustive = false;
    int sym_trials = 1;
    int n_threads = static_cast<int>(std::min<unsigned>(16u, std::max<unsigned>(1u, std::thread::hardware_concurrency())));

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--tables" && i + 1 < argc) tables_dir = argv[++i];
        else if (a == "--wdl-dir" && i + 1 < argc) wdl_dir = argv[++i];
        else if (a == "--material" && i + 1 < argc) material = argv[++i];
        else if (a == "--mode" && i + 1 < argc) mode = argv[++i];
        else if (a == "--sample" && i + 1 < argc) n_samples = std::strtoull(argv[++i], nullptr, 10);
        else if (a == "--exhaustive") exhaustive = true;
        else if (a == "--sym-trials" && i + 1 < argc) sym_trials = std::atoi(argv[++i]);
        else if (a == "--threads" && i + 1 < argc) n_threads = std::atoi(argv[++i]);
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
    auto loaded = tb.loaded_materials();
    if (material == "ALL") {
        targets = loaded;
    } else if (material == "3P" || material == "4P" || material == "5P") {
        int want_n = material[0] - '0';
        for (const auto& m : loaded) {
            MaterialClass mc;
            if (MaterialClass::parse(m, mc) && mc.n_pieces == want_n) targets.push_back(m);
        }
    } else {
        targets.push_back(material);
    }

    std::printf("Verifying %zu classes (%s, mode=%s) against Fathom (%s)...\n",
                targets.size(), exhaustive ? "EXHAUSTIVE" : "SAMPLED",
                rule50_mode ? "5-val rule50" : "3-val unbounded", wdl_dir.c_str());

    uint64_t tot_checked = 0, tot_sym = 0, tot_ep = 0, tot_err = 0;
    size_t idx = 0;
    for (const auto& mat : targets) {
        ++idx;
        VerifyResult r = exhaustive
                             ? verify_exhaustive(tb, oracle, mat, rule50_mode, sym_trials, 0x1000 + idx, n_threads)
                             : verify_sampled(tb, oracle, mat, n_samples, rule50_mode, 0x1000 + idx);
        tot_checked += r.checked;
        tot_sym += r.sym_checked;
        tot_ep += r.ep_checked;
        tot_err += r.errors;
        if (r.errors > 0 || targets.size() <= 40 || (idx % 15 == 0) || idx == targets.size()) {
            std::printf("  [%3zu/%3zu] %-8s: checked=%10llu sym=%7llu ep=%5llu err=%llu (%.2fs)\n",
                        idx, targets.size(), mat.c_str(),
                        static_cast<unsigned long long>(r.checked),
                        static_cast<unsigned long long>(r.sym_checked),
                        static_cast<unsigned long long>(r.ep_checked),
                        static_cast<unsigned long long>(r.errors),
                        r.elapsed_s);
            std::fflush(stdout);
        }
    }

    std::printf("\nSUMMARY: classes=%zu checked=%llu sym=%llu ep=%llu TOTAL_ERRORS=%llu\n",
                targets.size(),
                static_cast<unsigned long long>(tot_checked),
                static_cast<unsigned long long>(tot_sym),
                static_cast<unsigned long long>(tot_ep),
                static_cast<unsigned long long>(tot_err));
    return (tot_err == 0) ? 0 : 1;
}

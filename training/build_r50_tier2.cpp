// Build exact Tier-2 sparse 50-move-rule overlays (R50OVL01 kind=1) for classes with
// few BL/CW positions (e.g. the 16 Tier-2 5-piece classes totaling ~396K R50 states).
//
// Zero neural training required: enumerates all canonical legal positions against Fathom
// (.rtbw), records canonical keys where raw 5-valued WDL is BL (1) or CW (3), and packs
// them into a compact bucketed sorted OutlierTable (.r50).
//
// Usage:
//   ./build_r50_tier2 --wdl-dir ../data/wdl --out-dir tables/rule50 --material ALL_TIER2 [--threads 16]

#include "../src/core/bitboards.hpp"
#include "../src/core/bits.hpp"
#include "../src/core/canonical.hpp"
#include "../src/core/legality.hpp"
#include "../src/nn/generic_feat.hpp"
#include "../src/nn/r50_overlay.hpp"
#include "../verify/oracle_fathom.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using namespace syz;
using namespace gnn;

static const std::vector<std::string> kTier2Classes = {
    "KBNvKN", "KRPvKQ", "KQPvKQ", "KNNvKQ",
    "KRPvKP", "KPPvKP", "KQPvKP", "KRBvKR",
    "KPPvKQ", "KQRvKQ", "KBPvKN", "KBNvKP",
    "KNPvKN", "KRPvKB", "KQRvKP", "KNPvKQ",
};

static bool build_one(const FathomOracle& oracle, const std::string& mat_name,
                      const std::string& out_dir, int n_threads) {
    auto t0 = std::chrono::steady_clock::now();
    MaterialClass mc;
    if (!MaterialClass::parse(mat_name, mc)) {
        std::fprintf(stderr, "Bad material: %s\n", mat_name.c_str());
        return false;
    }

    FeatureSchema sc_turn = FeatureSchema::build(mc, /*inc_turn=*/true, /*use_v2=*/false, /*use_fast=*/true);
    const int key_bits = 5 + 6 * (mc.n_pieces - 1) + 1 + (mc.has_pawns ? 4 : 0);

    // Single-threaded warmup so Fathom lazily maps this .rtbw before worker threads run.
    {
        Position wp{};
        wp.n_pieces = mc.n_pieces;
        for (int i = 0; i < mc.n_pieces; ++i) wp.piece[i] = mc.piece[i];
        wp.ep_sq = NO_EP;
        wp.white_to_move = true;
        // Find one legal position quickly
        for (int s0 = 0; s0 < 64; ++s0) {
            wp.sq[0] = static_cast<uint8_t>(s0);
            wp.sq[1] = static_cast<uint8_t>(s0 ^ 56);
            uint64_t occ = bit(wp.sq[0]) | bit(wp.sq[1]);
            bool ok = true;
            for (int k = 2; k < mc.n_pieces; ++k) {
                int sq = (piece_type(mc.piece[k]) == PT_PAWN) ? 8 : 0;
                while (sq < 56 && (occ & bit(sq))) ++sq;
                if (sq >= 56) { ok = false; break; }
                wp.sq[k] = static_cast<uint8_t>(sq);
                occ |= bit(sq);
            }
            if (ok && is_locally_legal(wp)) {
                (void)oracle.probe_raw(wp);
                break;
            }
        }
    }

    const int n = mc.n_pieces;
    const auto& sym = SYM();
    const int n_work = !mc.has_pawns ? 462 : 24;
    const int T = std::max(1, std::min(n_threads, n_work));

    std::atomic<int> next_work{0};
    std::vector<std::vector<uint64_t>> thread_keys(T);
    std::atomic<uint64_t> tot_checked{0}, tot_cw{0}, tot_bl{0};

    auto worker = [&](int tid) {
        auto& local_keys = thread_keys[tid];
        Position pos{};
        pos.n_pieces = mc.n_pieces;
        for (int i = 0; i < mc.n_pieces; ++i) pos.piece[i] = mc.piece[i];
        pos.ep_sq = NO_EP;
        uint64_t l_checked = 0, l_cw = 0, l_bl = 0;

        auto inspect = [&](const Position& p) {
            if (!is_locally_legal(p)) return;
            ++l_checked;
            unsigned raw = oracle.probe_raw(p);
            if (raw == 1u || raw == 3u) {
                if (raw == 3u) ++l_cw;
                else ++l_bl;
                Position cp;
                int ai = 0;
                uint64_t k64 = 0;
                canonicalize_for_nn(sc_turn, p, cp, ai, k64);
                local_keys.push_back(k64);
            }
        };

        if (!mc.has_pawns) {
            auto recurse = [&](auto&& self, int slot, uint64_t occ) -> void {
                if (slot >= n || slot >= MAX_PIECES) {
                    pos.white_to_move = true;
                    inspect(pos);
                    pos.white_to_move = false;
                    inspect(pos);
                    return;
                }
                int lo = 0;
                if (slot > 2 && mc.piece[slot] == mc.piece[slot - 1]) lo = pos.sq[slot - 1] + 1;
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
                        inspect(pos);
                        pos.white_to_move = false;
                        inspect(pos);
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
        tot_cw.fetch_add(l_cw, std::memory_order_relaxed);
        tot_bl.fetch_add(l_bl, std::memory_order_relaxed);
    };

    std::vector<std::thread> threads;
    for (int t = 0; t < T; ++t) threads.emplace_back(worker, t);
    for (auto& th : threads) th.join();

    std::vector<uint64_t> all_keys;
    size_t total_sz = 0;
    for (const auto& v : thread_keys) total_sz += v.size();
    all_keys.reserve(total_sz);
    for (const auto& v : thread_keys) all_keys.insert(all_keys.end(), v.begin(), v.end());
    std::sort(all_keys.begin(), all_keys.end());
    all_keys.erase(std::unique(all_keys.begin(), all_keys.end()), all_keys.end());

    std::vector<OutlierEntry> entries;
    entries.reserve(all_keys.size());
    for (uint64_t k : all_keys) {
        if ((k >> key_bits) != 0ULL) {
            std::fprintf(stderr, "FATAL: key overflow on %s (k=0x%llx key_bits=%d)\n",
                         mat_name.c_str(), static_cast<unsigned long long>(k), key_bits);
            return false;
        }
        entries.push_back(OutlierEntry{k, 0u});
    }

    OutlierTable tbl = OutlierTable::build(std::move(entries), key_bits, /*extra_bits=*/0);
    fs::create_directories(out_dir);
    std::string out_path = (fs::path(out_dir) / (mat_name + ".r50")).string();
    if (!R50Overlay::write_sparse_exact(out_path, tbl)) {
        std::fprintf(stderr, "Failed writing %s\n", out_path.c_str());
        return false;
    }

    size_t fbytes = fs::file_size(out_path);
    double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("  %-8s: checked=%10llu unique_r50=%7zu (CW=%6llu BL=%6llu) -> %7zu B (%.1f KB) [%.2fs]\n",
                mat_name.c_str(),
                static_cast<unsigned long long>(tot_checked.load()),
                tbl.count,
                static_cast<unsigned long long>(tot_cw.load()),
                static_cast<unsigned long long>(tot_bl.load()),
                fbytes, fbytes / 1024.0, secs);
    std::fflush(stdout);
    return true;
}

int main(int argc, char** argv) {
    std::string wdl_dir = "../data/wdl";
    std::string out_dir = "tables/rule50";
    std::string material = "ALL_TIER2";
    int n_threads = static_cast<int>(std::min<unsigned>(16u, std::max<unsigned>(1u, std::thread::hardware_concurrency())));

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--wdl-dir" && i + 1 < argc) wdl_dir = argv[++i];
        else if (a == "--out-dir" && i + 1 < argc) out_dir = argv[++i];
        else if (a == "--material" && i + 1 < argc) material = argv[++i];
        else if (a == "--threads" && i + 1 < argc) n_threads = std::atoi(argv[++i]);
        else {
            std::fprintf(stderr, "Unknown arg: %s\n", a.c_str());
            return 1;
        }
    }

    FathomOracle oracle;
    if (!oracle.init(wdl_dir, WdlMode::FIFTY_MOVE)) {
        std::fprintf(stderr, "Failed initializing Fathom from %s\n", wdl_dir.c_str());
        return 1;
    }

    std::vector<std::string> targets;
    if (material == "ALL_TIER2") targets = kTier2Classes;
    else targets.push_back(material);

    std::printf("Building Tier-2 exact sparse .r50 overlays for %zu classes (threads=%d)...\n",
                targets.size(), n_threads);
    size_t tot_bytes = 0;
    for (const auto& m : targets) {
        if (!build_one(oracle, m, out_dir, n_threads)) return 1;
        tot_bytes += fs::file_size(fs::path(out_dir) / (m + ".r50"));
    }
    std::printf("\nDONE: %zu Tier-2 overlays = %zu B (%.2f MiB)\n",
                targets.size(), tot_bytes, tot_bytes / (1024.0 * 1024.0));
    return 0;
}

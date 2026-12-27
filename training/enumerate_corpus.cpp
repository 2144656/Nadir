// Multi-threaded canonical position enumerator & Fathom WDL prober for 3p-6p endgames.
// Writes compact binary corpus caches (<out>.pos64 + <out>.wdl8, and optionally <out>.wdl5)
// for feature extraction and neural cascade training.
//
// Usage:
//   ./enumerate_corpus --material KBBvKQ --wdl-dir ../data/wdl --out cache/KBBvKQ --mode 5val
//   ./enumerate_corpus --material KRRvKRR --wdl-dir ../data/wdl --out cache/KRRvKRR --mode unbounded --wtm-only

#include "../src/core/bitboards.hpp"
#include "../src/core/bits.hpp"
#include "../src/core/canonical.hpp"
#include "../src/core/legality.hpp"
#include "../src/core/types.hpp"
#include "../verify/oracle_fathom.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using namespace syz;

static constexpr size_t POS_HDR_BYTES = 32;
static constexpr size_t WDL_HDR_BYTES = 24;
static constexpr size_t THR_BUF = 1u << 17;  // 131,072 positions per flush

static inline uint8_t raw5_to_unb(uint8_t raw) noexcept {
    if (raw <= 1u) return WDL_LOSS;
    if (raw == 2u) return WDL_DRAW;
    return WDL_WIN;
}

static bool find_legal_sample(Position& pos, int idx, uint64_t occ, bool wtm) {
    if (idx >= pos.n_pieces || idx >= MAX_PIECES) {
        pos.white_to_move = wtm;
        pos.ep_sq = NO_EP;
        return is_locally_legal(pos);
    }
    int lo = (piece_type(pos.piece[idx]) == PT_PAWN) ? 8 : 0;
    int hi = (piece_type(pos.piece[idx]) == PT_PAWN) ? 56 : 64;
    for (int s = lo; s < hi; ++s) {
        if (occ & bit(s)) continue;
        pos.sq[idx] = static_cast<uint8_t>(s);
        if (find_legal_sample(pos, idx + 1, occ | bit(s), wtm)) return true;
    }
    return false;
}

int main(int argc, char** argv) {
    std::string mat_name;
    std::string wdl_dir = "../data/wdl";
    std::string out_prefix;
    std::string mode = "unbounded";
    bool wtm_only = false;
    int n_threads = static_cast<int>(std::min<unsigned>(16u, std::max<unsigned>(1u, std::thread::hardware_concurrency())));

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--material" && i + 1 < argc) mat_name = argv[++i];
        else if (a == "--wdl-dir" && i + 1 < argc) wdl_dir = argv[++i];
        else if (a == "--out" && i + 1 < argc) out_prefix = argv[++i];
        else if (a == "--mode" && i + 1 < argc) mode = argv[++i];
        else if (a == "--wtm-only") wtm_only = true;
        else if (a == "--threads" && i + 1 < argc) n_threads = std::atoi(argv[++i]);
        else {
            std::fprintf(stderr, "Unknown arg: %s\n", a.c_str());
            return 1;
        }
    }

    if (mat_name.empty()) {
        std::fprintf(stderr, "Usage: enumerate_corpus --material MAT --wdl-dir DIR --out PREFIX [--mode unbounded|5val] [--wtm-only] [--threads N]\n");
        return 1;
    }
    if (out_prefix.empty()) out_prefix = "cache/" + mat_name;

    MaterialClass mc;
    if (!MaterialClass::parse(mat_name, mc)) {
        std::fprintf(stderr, "Invalid material: %s\n", mat_name.c_str());
        return 1;
    }
    const bool write_5val = (mode == "5val" || mode == "rule50");

    FathomOracle oracle;
    if (!oracle.init(wdl_dir, write_5val ? WdlMode::FIFTY_MOVE : WdlMode::UNBOUNDED)) {
        std::fprintf(stderr, "Failed initializing Fathom oracle from %s\n", wdl_dir.c_str());
        return 1;
    }
    if (oracle.largest_pieces() < mc.n_pieces) {
        std::fprintf(stderr, "Fathom TB_LARGEST=%u < %u (ensure %s.rtbw is in %s)\n",
                     oracle.largest_pieces(), static_cast<unsigned>(mc.n_pieces),
                     mat_name.c_str(), wdl_dir.c_str());
        return 1;
    }

    // Single-threaded warmup so Fathom decompresses table headers before worker threads start.
    {
        Position warm{};
        warm.n_pieces = mc.n_pieces;
        for (int i = 0; i < mc.n_pieces; ++i) warm.piece[i] = mc.piece[i];
        if (find_legal_sample(warm, 0, 0ULL, true)) {
            (void)oracle.probe_raw(warm);
        }
    }

    fs::path out_p(out_prefix);
    if (out_p.has_parent_path()) fs::create_directories(out_p.parent_path());

    FILE* pos_fp = std::fopen((out_prefix + ".pos64").c_str(), "wb");
    FILE* wdl8_fp = std::fopen((out_prefix + ".wdl8").c_str(), "wb");
    FILE* wdl5_fp = write_5val ? std::fopen((out_prefix + ".wdl5").c_str(), "wb") : nullptr;
    if (!pos_fp || !wdl8_fp || (write_5val && !wdl5_fp)) {
        std::perror("open output cache");
        return 1;
    }
    uint8_t phdr[POS_HDR_BYTES] = {};
    uint8_t whdr[WDL_HDR_BYTES] = {};
    std::fwrite(phdr, 1, POS_HDR_BYTES, pos_fp);
    std::fwrite(whdr, 1, WDL_HDR_BYTES, wdl8_fp);
    if (wdl5_fp) std::fwrite(whdr, 1, WDL_HDR_BYTES, wdl5_fp);

    const int n = mc.n_pieces;
    const auto& sym = SYM();
    const int n_work = !mc.has_pawns ? 462 : 24;
    const int T = std::max(1, std::min(n_threads, n_work));

    std::atomic<int> next_work{0};
    std::atomic<int> work_done{0};
    std::atomic<uint64_t> total{0};
    std::atomic<uint64_t> hist5[5] = {};
    std::mutex io_mu;
    auto t0 = std::chrono::steady_clock::now();

    std::printf("Enumerating %s (n=%d, mode=%s, wtm_only=%d, threads=%d)...\n",
                mat_name.c_str(), n, write_5val ? "5val" : "unbounded",
                static_cast<int>(wtm_only), T);
    std::fflush(stdout);

    auto worker = [&]() {
        std::vector<uint64_t> pbuf;
        std::vector<uint8_t> w8buf, w5buf;
        pbuf.reserve(THR_BUF);
        w8buf.reserve(THR_BUF);
        if (write_5val) w5buf.reserve(THR_BUF);

        auto flush = [&]() {
            if (pbuf.empty()) return;
            std::lock_guard<std::mutex> lk(io_mu);
            std::fwrite(pbuf.data(), 8, pbuf.size(), pos_fp);
            std::fwrite(w8buf.data(), 1, w8buf.size(), wdl8_fp);
            if (wdl5_fp) std::fwrite(w5buf.data(), 1, w5buf.size(), wdl5_fp);
            pbuf.clear();
            w8buf.clear();
            w5buf.clear();
        };

        Position pos{};
        pos.n_pieces = mc.n_pieces;
        for (int i = 0; i < n; ++i) pos.piece[i] = mc.piece[i];
        pos.ep_sq = NO_EP;
        uint64_t l_tot = 0;
        uint64_t l_h[5] = {};

        auto emit = [&](const Position& p, bool need_canon) {
            if (!is_locally_legal(p)) return;
            if (need_canon && !is_canonical_position(p)) return;
            unsigned raw = oracle.probe_raw(p);
            uint8_t r5 = static_cast<uint8_t>(raw <= 4u ? raw : 2u);
            ++l_tot;
            ++l_h[r5];
            pbuf.push_back(pack_position_key(p));
            w8buf.push_back(raw5_to_unb(r5));
            if (write_5val) w5buf.push_back(r5);
            if (pbuf.size() >= THR_BUF) flush();
        };

        if (!mc.has_pawns) {
            while (true) {
                int kp = next_work.fetch_add(1, std::memory_order_relaxed);
                if (kp >= 462) break;
                const bool need_canon = (sym.kp_stab_cnt[kp] > 1);
                pos.sq[0] = sym.kp_wk[kp];
                pos.sq[1] = sym.kp_bk[kp];
                auto rec = [&](auto&& self, int slot, uint64_t occ) -> void {
                    if (slot >= n || slot >= MAX_PIECES) {
                        pos.white_to_move = true;
                        emit(pos, need_canon);
                        if (!wtm_only) {
                            pos.white_to_move = false;
                            emit(pos, need_canon);
                        }
                        return;
                    }
                    int lo = (slot > 2 && mc.piece[slot] == mc.piece[slot - 1]) ? (pos.sq[slot - 1] + 1) : 0;
                    for (int sq = lo; sq < 64; ++sq) {
                        if (occ & bit(sq)) continue;
                        pos.sq[slot] = static_cast<uint8_t>(sq);
                        self(self, slot + 1, occ | bit(sq));
                    }
                };
                rec(rec, 2, bit(pos.sq[0]) | bit(pos.sq[1]));
                int d = work_done.fetch_add(1) + 1;
                if (d % 50 == 0 || d == 462) {
                    double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                    std::lock_guard<std::mutex> lk(io_mu);
                    std::printf("  kp %3d/462 (%.1fs)\n", d, dt);
                    std::fflush(stdout);
                }
            }
        } else {
            int pslot = 2;
            while (pslot < n && piece_type(mc.piece[pslot]) != PT_PAWN) ++pslot;
            bool dup_anchor = false;
            for (int i = pslot + 1; i < n; ++i)
                if (mc.piece[i] == mc.piece[pslot]) dup_anchor = true;
            while (true) {
                int wi = next_work.fetch_add(1, std::memory_order_relaxed);
                if (wi >= 24) break;
                int r = 1 + (wi / 4), f = wi % 4;
                int psq = make_sq(f, r);
                pos.sq[pslot] = static_cast<uint8_t>(psq);
                auto rec_p = [&](auto&& self, int slot, uint64_t occ) -> void {
                    if (slot >= n || slot >= MAX_PIECES) {
                        pos.white_to_move = true;
                        emit(pos, dup_anchor);
                        if (!wtm_only) {
                            pos.white_to_move = false;
                            emit(pos, dup_anchor);
                        }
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
                int d = work_done.fetch_add(1) + 1;
                if (d % 4 == 0 || d == 24) {
                    double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                    std::lock_guard<std::mutex> lk(io_mu);
                    std::printf("  pawn-slice %2d/24 (%.1fs)\n", d, dt);
                    std::fflush(stdout);
                }
            }
        }
        flush();
        total.fetch_add(l_tot, std::memory_order_relaxed);
        for (int k = 0; k < 5; ++k) hist5[k].fetch_add(l_h[k], std::memory_order_relaxed);
    };

    std::vector<std::thread> threads;
    for (int t = 0; t < T; ++t) threads.emplace_back(worker);
    for (auto& th : threads) th.join();

    uint64_t tot = total.load();
    std::memcpy(phdr, "SYZPOS64", 8);
    store_u32_le(phdr + 8, 1u);
    phdr[12] = mc.n_pieces;
    phdr[13] = static_cast<uint8_t>(write_5val ? 2u : 0u);
    phdr[14] = 0u;
    store_u64_le(phdr + 16, tot);
    for (int i = 0; i < MAX_PIECES; ++i) phdr[24 + i] = mc.piece[i];
    std::fseek(pos_fp, 0, SEEK_SET);
    std::fwrite(phdr, 1, POS_HDR_BYTES, pos_fp);
    std::fclose(pos_fp);

    std::memcpy(whdr, "SYZWDL08", 8);
    store_u32_le(whdr + 8, 1u);
    whdr[12] = 0u;
    store_u64_le(whdr + 16, tot);
    std::fseek(wdl8_fp, 0, SEEK_SET);
    std::fwrite(whdr, 1, WDL_HDR_BYTES, wdl8_fp);
    std::fclose(wdl8_fp);

    if (wdl5_fp) {
        std::memcpy(whdr, "SYZWDL08", 8);
        store_u32_le(whdr + 8, 1u);
        whdr[12] = 2u;
        store_u64_le(whdr + 16, tot);
        std::fseek(wdl5_fp, 0, SEEK_SET);
        std::fwrite(whdr, 1, WDL_HDR_BYTES, wdl5_fp);
        std::fclose(wdl5_fp);
    }

    double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("DONE %s in %.1fs: canonical=%llu (L=%llu BL=%llu D=%llu CW=%llu W=%llu)\n",
                mat_name.c_str(), dt, static_cast<unsigned long long>(tot),
                static_cast<unsigned long long>(hist5[0].load()),
                static_cast<unsigned long long>(hist5[1].load()),
                static_cast<unsigned long long>(hist5[2].load()),
                static_cast<unsigned long long>(hist5[3].load()),
                static_cast<unsigned long long>(hist5[4].load()));
    return 0;
}

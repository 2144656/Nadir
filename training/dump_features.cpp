// Streaming feature dumper for 3p-6p neural endgame training (unbounded 3-val, 5-val, and 1-bit R50 overlays).
// Reads <cache>.pos64 + <cache>.wdl8 (or .wdl5), resolves captures/promotions/EP via nadir
// (with optional Fathom fallback for 6p subtables), and writes [int32 N, K, V, OUT] + uint16 X[N,K] + uint8 y[N]
// compatible with training/train_cascade.py.
//
// Usage:
//   ./dump_features --material KRRvKRR --cache cache/KRRvKRR --tables tables --wdl-dir ../data/wdl --task wtm3 --out data/KRRvKRR_wtm3.bin
//   ./dump_features --material KBBvKQ --cache cache/KBBvKQ --tables tables --wdl-dir ../data/wdl --task wtm_r50_win --out data/KBBvKQ_wtm_r50.bin

#include "../include/nadir/tablebase.hpp"
#include "../src/core/bitboards.hpp"
#include "../src/core/bits.hpp"
#include "../src/core/canonical.hpp"
#include "../src/core/legality.hpp"
#include "../src/core/registry.hpp"
#include "../src/nn/generic_feat.hpp"
#include "../verify/oracle_fathom.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using namespace syz;
using namespace gnn;
using namespace nadir;

static constexpr size_t POS_HDR_BYTES = 32;
static constexpr size_t WDL_HDR_BYTES = 24;
static constexpr size_t CHUNK = 1u << 21;  // 2,097,152 positions per chunk

enum class DumpTask {
    WTM3,
    BTM3,
    WTM5,
    BTM5,
    WTM_R50_WIN,
    WTM_R50_LOSS,
    BTM_R50_WIN,
    BTM_R50_LOSS,
};

static bool parse_task(const std::string& s, DumpTask& out) {
    if (s == "wtm3") { out = DumpTask::WTM3; return true; }
    if (s == "btm3") { out = DumpTask::BTM3; return true; }
    if (s == "wtm5") { out = DumpTask::WTM5; return true; }
    if (s == "btm5") { out = DumpTask::BTM5; return true; }
    if (s == "wtm_r50_win") { out = DumpTask::WTM_R50_WIN; return true; }
    if (s == "wtm_r50_loss") { out = DumpTask::WTM_R50_LOSS; return true; }
    if (s == "btm_r50_win") { out = DumpTask::BTM_R50_WIN; return true; }
    if (s == "btm_r50_loss") { out = DumpTask::BTM_R50_LOSS; return true; }
    return false;
}

static uint8_t fathom_fallback_3val(const void* ctx, const Position& pos) {
    const auto* o = static_cast<const FathomOracle*>(ctx);
    return o ? o->probe_wdl(pos) : WDL_DRAW;
}

template <bool Pawnless>
static inline void eval_caps5_dump(const Position& pos, const Tablebase& tb,
                                   const FathomOracle* fathom,
                                   int& best_cap_out, bool& cap_resolved_out) noexcept {
    const auto& bb = BB();
    const Color stm = pos.white_to_move ? WHITE : BLACK;
    uint64_t occ = 0ULL, enemy_occ = 0ULL;
    for (int i = 0; i < pos.n_pieces; ++i) {
        uint64_t b = bit(pos.sq[i]);
        occ |= b;
        if (piece_color(pos.piece[i]) != stm) enemy_occ |= b;
    }

    int best_cap = -1;
    auto eval_ch = [&](Position& ch) noexcept -> int {
        normalize_piece_order(ch);
        if (ch.n_pieces <= 2) return 2;
        Wdl5 r = tb.probe_wdl5(ch);
        if (r != Wdl5::Failed) return 4 - static_cast<int>(r);
        if (fathom) return 4 - static_cast<int>(fathom->probe_raw(ch));
        return 2;
    };

    for (int idx = 0; idx < pos.n_pieces; ++idx) {
        if (piece_color(pos.piece[idx]) != stm) continue;
        const int from_sq = pos.sq[idx];
        const PieceType pt = piece_type(pos.piece[idx]);
        if constexpr (!Pawnless) {
            if (pt == PT_PAWN) {
                const int dir = (stm == WHITE) ? 8 : -8;
                const int promo_rank = (stm == WHITE) ? 7 : 0;
                const int to_one = from_sq + dir;
                if (to_one >= 0 && to_one < 64 && !(occ & bit(to_one)) && sq_rank(to_one) == promo_rank) {
                    uint64_t cocc = (occ ^ bit(from_sq)) | bit(to_one);
                    static constexpr PieceType kP[4] = {PT_QUEEN, PT_ROOK, PT_BISHOP, PT_KNIGHT};
                    for (PieceType ppt : kP) {
                        Position ch = pos;
                        ch.sq[idx] = static_cast<uint8_t>(to_one);
                        ch.piece[idx] = make_piece(stm, ppt);
                        ch.white_to_move = !pos.white_to_move;
                        ch.ep_sq = NO_EP;
                        if (detail::king_safe_after_move(ch, stm, cocc)) {
                            int w = eval_ch(ch);
                            if (w == 4) { best_cap_out = 4; cap_resolved_out = true; return; }
                            if (w > best_cap) best_cap = w;
                        }
                    }
                }
                uint64_t caps = bb.pawn_att[stm][from_sq] & enemy_occ;
                while (caps) {
                    int to_sq = pop_lsb(caps);
                    int cap_idx = -1;
                    for (int k = 2; k < pos.n_pieces; ++k) if (pos.sq[k] == to_sq) { cap_idx = k; break; }
                    if (cap_idx < 0) continue;
                    uint64_t cocc = occ ^ bit(from_sq);
                    if (sq_rank(to_sq) == promo_rank) {
                        static constexpr PieceType kP[4] = {PT_QUEEN, PT_ROOK, PT_BISHOP, PT_KNIGHT};
                        for (PieceType ppt : kP) {
                            Position ch = pos;
                            ch.sq[idx] = static_cast<uint8_t>(to_sq);
                            ch.piece[idx] = make_piece(stm, ppt);
                            for (int k = cap_idx + 1; k < ch.n_pieces; ++k) { ch.sq[k-1] = ch.sq[k]; ch.piece[k-1] = ch.piece[k]; }
                            --ch.n_pieces; ch.white_to_move = !pos.white_to_move; ch.ep_sq = NO_EP;
                            if (detail::king_safe_after_move(ch, stm, cocc)) {
                                int w = eval_ch(ch);
                                if (w == 4) { best_cap_out = 4; cap_resolved_out = true; return; }
                                if (w > best_cap) best_cap = w;
                            }
                        }
                    } else {
                        Position ch = pos;
                        ch.sq[idx] = static_cast<uint8_t>(to_sq);
                        for (int k = cap_idx + 1; k < ch.n_pieces; ++k) { ch.sq[k-1] = ch.sq[k]; ch.piece[k-1] = ch.piece[k]; }
                        --ch.n_pieces; ch.white_to_move = !pos.white_to_move; ch.ep_sq = NO_EP;
                        if (detail::king_safe_after_move(ch, stm, cocc)) {
                            int w = eval_ch(ch);
                            if (w == 4) { best_cap_out = 4; cap_resolved_out = true; return; }
                            if (w > best_cap) best_cap = w;
                        }
                    }
                }
                continue;
            }
        }
        uint64_t caps = bb.piece_attacks(pos.piece[idx], from_sq, occ) & enemy_occ;
        while (caps) {
            int to_sq = pop_lsb(caps);
            int cap_idx = -1;
            for (int k = 2; k < pos.n_pieces; ++k) if (pos.sq[k] == to_sq) { cap_idx = k; break; }
            if (cap_idx < 0) continue;
            uint64_t cocc = occ ^ bit(from_sq);
            Position ch = pos;
            ch.sq[idx] = static_cast<uint8_t>(to_sq);
            for (int k = cap_idx + 1; k < ch.n_pieces; ++k) { ch.sq[k-1] = ch.sq[k]; ch.piece[k-1] = ch.piece[k]; }
            --ch.n_pieces; ch.white_to_move = !pos.white_to_move; ch.ep_sq = NO_EP;
            if (detail::king_safe_after_move(ch, stm, cocc)) {
                int w = eval_ch(ch);
                if (w == 4) { best_cap_out = 4; cap_resolved_out = true; return; }
                if (w > best_cap) best_cap = w;
            }
        }
    }

    bool has_quiet = false;
    for (int idx = 0; idx < pos.n_pieces && !has_quiet; ++idx) {
        if (piece_color(pos.piece[idx]) != stm) continue;
        const int from_sq = pos.sq[idx];
        const PieceType pt = piece_type(pos.piece[idx]);
        if constexpr (!Pawnless) {
            if (pt == PT_PAWN) {
                const int dir = (stm == WHITE) ? 8 : -8;
                const int promo_rank = (stm == WHITE) ? 7 : 0;
                const int start_rank = (stm == WHITE) ? 1 : 6;
                const int to1 = from_sq + dir;
                if (to1 >= 0 && to1 < 64 && sq_rank(to1) != promo_rank && !(occ & bit(to1))) {
                    Position ch = pos; ch.sq[idx] = static_cast<uint8_t>(to1);
                    if (detail::king_safe_after_move(ch, stm, (occ ^ bit(from_sq)) | bit(to1))) { has_quiet = true; break; }
                    if (sq_rank(from_sq) == start_rank) {
                        const int to2 = from_sq + 2 * dir;
                        if (!(occ & bit(to2))) {
                            ch.sq[idx] = static_cast<uint8_t>(to2);
                            if (detail::king_safe_after_move(ch, stm, (occ ^ bit(from_sq)) | bit(to2))) { has_quiet = true; break; }
                        }
                    }
                }
                continue;
            }
        }
        uint64_t qm = bb.piece_attacks(pos.piece[idx], from_sq, occ) & ~occ;
        while (qm) {
            int to_sq = pop_lsb(qm);
            Position ch = pos; ch.sq[idx] = static_cast<uint8_t>(to_sq);
            if (detail::king_safe_after_move(ch, stm, (occ ^ bit(from_sq)) | bit(to_sq))) { has_quiet = true; break; }
        }
    }

    best_cap_out = best_cap;
    cap_resolved_out = !has_quiet;
}

template <bool Pawnless>
static int run_dump(const MaterialClass& mc, const FeatureSchema& sc,
                    const Tablebase& tb, const FathomOracle* fathom_ptr,
                    const std::string& cache_prefix, DumpTask task,
                    const std::string& out_path, int n_threads) {
    const bool needs_5val = (task == DumpTask::WTM5 || task == DumpTask::BTM5 ||
                             task == DumpTask::WTM_R50_WIN || task == DumpTask::WTM_R50_LOSS ||
                             task == DumpTask::BTM_R50_WIN || task == DumpTask::BTM_R50_LOSS);
    const bool want_wtm = (task == DumpTask::WTM3 || task == DumpTask::WTM5 ||
                           task == DumpTask::WTM_R50_WIN || task == DumpTask::WTM_R50_LOSS);
    const int OUT = (task == DumpTask::WTM3 || task == DumpTask::BTM3)
                        ? 3
                        : ((task == DumpTask::WTM5 || task == DumpTask::BTM5) ? 5 : 1);

    FILE* fp_pos = std::fopen((cache_prefix + ".pos64").c_str(), "rb");
    FILE* fp_wdl = std::fopen((cache_prefix + (needs_5val ? ".wdl5" : ".wdl8")).c_str(), "rb");
    if (!fp_pos || !fp_wdl) {
        std::fprintf(stderr, "Failed opening cache files at %s.{pos64,%s}\n",
                     cache_prefix.c_str(), needs_5val ? "wdl5" : "wdl8");
        if (fp_pos) std::fclose(fp_pos);
        if (fp_wdl) std::fclose(fp_wdl);
        return 1;
    }

    uint8_t phdr[POS_HDR_BYTES] = {}, whdr[WDL_HDR_BYTES] = {};
    if (std::fread(phdr, 1, POS_HDR_BYTES, fp_pos) != POS_HDR_BYTES ||
        std::fread(whdr, 1, WDL_HDR_BYTES, fp_wdl) != WDL_HDR_BYTES ||
        std::memcmp(phdr, "SYZPOS64", 8) != 0 || std::memcmp(whdr, "SYZWDL08", 8) != 0) {
        std::fprintf(stderr, "Invalid cache headers in %s\n", cache_prefix.c_str());
        std::fclose(fp_pos);
        std::fclose(fp_wdl);
        return 1;
    }
    const uint64_t total_can = load_u64_le(phdr + 16);

    const EndgameRegistry& reg = tb.registry();
    SubDecoderCache sub_cache = SubDecoderCache::build(mc, reg);

    fs::path out_p(out_path);
    if (out_p.has_parent_path()) fs::create_directories(out_p.parent_path());
    FILE* fo = std::fopen(out_path.c_str(), "wb");
    if (!fo) {
        std::perror(("open " + out_path).c_str());
        std::fclose(fp_pos);
        std::fclose(fp_wdl);
        return 1;
    }
    int32_t hd[4] = {0, sc.n_feat, sc.total_V, OUT};
    std::fwrite(hd, 4, 4, fo);

    std::vector<uint64_t> pos_buf(CHUNK);
    std::vector<uint8_t> wdl_buf(CHUNK);
    std::vector<uint8_t> all_y;

    const int T = std::max(1, n_threads);
    uint64_t offset = 0;
    uint64_t n_kept = 0;
    uint64_t hist[5] = {};
    auto t0 = std::chrono::steady_clock::now();

    std::printf("[%s] Dumping %llu canonical rows (K=%d, V=%d, OUT=%d, threads=%d) -> %s\n",
                mc.name.c_str(), static_cast<unsigned long long>(total_can),
                sc.n_feat, sc.total_V, OUT, T, out_path.c_str());
    std::fflush(stdout);

    while (offset < total_can) {
        size_t cnt = static_cast<size_t>(std::min<uint64_t>(CHUNK, total_can - offset));
        if (std::fread(pos_buf.data(), 8, cnt, fp_pos) != cnt ||
            std::fread(wdl_buf.data(), 1, cnt, fp_wdl) != cnt) {
            std::fprintf(stderr, "Read error at offset %llu\n", static_cast<unsigned long long>(offset));
            std::fclose(fp_pos);
            std::fclose(fp_wdl);
            std::fclose(fo);
            return 1;
        }

        std::vector<std::vector<uint16_t>> thr_X(T);
        std::vector<std::vector<uint8_t>> thr_y(T);
        std::vector<std::array<uint64_t, 5>> thr_h(T);

        auto worker = [&](int tid) {
            size_t lo = (cnt * static_cast<size_t>(tid)) / static_cast<size_t>(T);
            size_t hi = (cnt * static_cast<size_t>(tid + 1)) / static_cast<size_t>(T);
            auto& lx = thr_X[tid];
            auto& ly = thr_y[tid];
            auto& lh = thr_h[tid];
            lh.fill(0);
            uint16_t fb[MAX_FEAT];

            for (size_t i = lo; i < hi; ++i) {
                Position pos = unpack_position_key(pos_buf[i], mc.piece, mc.n_pieces);
                if (pos.white_to_move != want_wtm) continue;
                const uint8_t label_raw = wdl_buf[i];

                // Filter to unresolved quiet positions (captures/promotions/EP/terminals resolved directly)
                bool clb = false;
                if (needs_5val) {
                    int bc = -1;
                    bool cr = false;
                    eval_caps5_dump<Pawnless>(pos, tb, fathom_ptr, bc, cr);
                    if (cr) continue;
                    clb = (bc >= 2);
                } else {
                    uint8_t bnd = eval_boundaries_and_caps<Pawnless>(
                        pos, reg, clb, &sub_cache,
                        fathom_ptr ? &fathom_fallback_3val : nullptr, fathom_ptr);
                    if (bnd != WDL_ABSTAIN) continue;
                }

                uint8_t y = 255u;
                if (task == DumpTask::WTM3 || task == DumpTask::BTM3) {
                    y = label_raw;
                } else if (task == DumpTask::WTM5 || task == DumpTask::BTM5) {
                    y = label_raw;
                } else if (task == DumpTask::WTM_R50_WIN || task == DumpTask::BTM_R50_WIN) {
                    if (label_raw != 3u && label_raw != 4u) continue;
                    y = (label_raw == 3u) ? 1u : 0u;
                } else if (task == DumpTask::WTM_R50_LOSS || task == DumpTask::BTM_R50_LOSS) {
                    if (label_raw != 0u && label_raw != 1u) continue;
                    y = (label_raw == 1u) ? 1u : 0u;
                }
                const uint8_t max_y = (OUT == 1) ? 1u : static_cast<uint8_t>(OUT - 1);
                if (y > max_y) continue;

                Position cp;
                int ai = 0;
                uint64_t k64 = 0;
                canonicalize_for_nn(sc, pos, cp, ai, k64);
                extract_features(sc, cp, ai, clb, fb);
                lx.insert(lx.end(), fb, fb + sc.n_feat);
                ly.push_back(y);
                ++lh[y];
            }
        };

        std::vector<std::thread> threads;
        for (int t = 0; t < T; ++t) threads.emplace_back(worker, t);
        for (auto& th : threads) th.join();

        for (int t = 0; t < T; ++t) {
            if (!thr_X[t].empty()) {
                std::fwrite(thr_X[t].data(), 2, thr_X[t].size(), fo);
                all_y.insert(all_y.end(), thr_y[t].begin(), thr_y[t].end());
                n_kept += thr_y[t].size();
                for (int k = 0; k < 5; ++k) hist[k] += thr_h[t][k];
            }
        }
        offset += cnt;
    }

    if (!all_y.empty()) std::fwrite(all_y.data(), 1, all_y.size(), fo);
    hd[0] = static_cast<int32_t>(n_kept);
    std::fseek(fo, 0, SEEK_SET);
    std::fwrite(hd, 4, 4, fo);
    std::fclose(fo);
    std::fclose(fp_pos);
    std::fclose(fp_wdl);

    double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("DONE %s in %.1fs: dumped N=%llu rows (%.2f GiB), hist=[%llu,%llu,%llu,%llu,%llu]\n",
                mc.name.c_str(), dt, static_cast<unsigned long long>(n_kept),
                (n_kept * (static_cast<double>(sc.n_feat) * 2.0 + 1.0)) / (1024.0 * 1024.0 * 1024.0),
                static_cast<unsigned long long>(hist[0]),
                static_cast<unsigned long long>(hist[1]),
                static_cast<unsigned long long>(hist[2]),
                static_cast<unsigned long long>(hist[3]),
                static_cast<unsigned long long>(hist[4]));
    return 0;
}

int main(int argc, char** argv) {
    std::string mat_name, cache_prefix, tables_dir = "tables", wdl_dir, task_str = "wtm3", out_path;
    int n_threads = static_cast<int>(std::min<unsigned>(16u, std::max<unsigned>(1u, std::thread::hardware_concurrency())));

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--material" && i + 1 < argc) mat_name = argv[++i];
        else if (a == "--cache" && i + 1 < argc) cache_prefix = argv[++i];
        else if (a == "--tables" && i + 1 < argc) tables_dir = argv[++i];
        else if (a == "--wdl-dir" && i + 1 < argc) wdl_dir = argv[++i];
        else if (a == "--task" && i + 1 < argc) task_str = argv[++i];
        else if (a == "--out" && i + 1 < argc) out_path = argv[++i];
        else if (a == "--threads" && i + 1 < argc) n_threads = std::atoi(argv[++i]);
        else {
            std::fprintf(stderr, "Unknown arg: %s\n", a.c_str());
            return 1;
        }
    }

    DumpTask task{};
    if (mat_name.empty() || out_path.empty() || !parse_task(task_str, task)) {
        std::fprintf(stderr, "Usage: dump_features --material MAT --cache PREFIX --out FILE.bin "
                             "[--tables DIR] [--wdl-dir DIR] [--task wtm3|btm3|wtm5|btm5|wtm_r50_win|btm_r50_loss] [--threads N]\n");
        return 1;
    }
    if (cache_prefix.empty()) cache_prefix = "cache/" + mat_name;

    MaterialClass mc;
    if (!MaterialClass::parse(mat_name, mc)) {
        std::fprintf(stderr, "Invalid material: %s\n", mat_name.c_str());
        return 1;
    }
    FeatureSchema sc = FeatureSchema::build(mc, /*inc_turn=*/false, /*use_v2=*/true, /*use_fast=*/true);

    InitOptions opts;
    opts.load_rule50 = (task != DumpTask::WTM3 && task != DumpTask::BTM3);
    opts.allow_partial_5p = true;
    Tablebase tb;
    if (!tb.init(tables_dir, opts)) {
        std::fprintf(stderr, "Tablebase init failed (%s)\n", tables_dir.c_str());
        return 1;
    }

    FathomOracle oracle;
    const FathomOracle* fathom_ptr = nullptr;
    if (!wdl_dir.empty()) {
        if (!oracle.init(wdl_dir, opts.load_rule50 ? WdlMode::FIFTY_MOVE : WdlMode::UNBOUNDED)) {
            std::fprintf(stderr, "Fathom init failed (%s)\n", wdl_dir.c_str());
            return 1;
        }
        fathom_ptr = &oracle;
    }

    return mc.has_pawns
               ? run_dump<false>(mc, sc, tb, fathom_ptr, cache_prefix, task, out_path, n_threads)
               : run_dump<true>(mc, sc, tb, fathom_ptr, cache_prefix, task, out_path, n_threads);
}

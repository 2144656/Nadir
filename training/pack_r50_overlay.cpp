// Pack and exhaustively verify a Tier-3 1-bit neural Rule-50 overlay (R50OVL01 kind=2,
// external unbounded base + Mode-A 1-ply BTM minimax + exact DTZ=100 boundary OutlierTable).
//
// Works for any 5-piece or 6-piece class using nadir's existing unbounded decoder as the
// external base (zero duplicated base weights!).
//
// Usage:
//   ./pack_r50_overlay --material KBBvKQ --tables tables --wdl-dir ../data/wdl
//                      --cache cache/KBBvKQ --wtm-ov-prefix models/KBBvKQ_wtm_r50
//                      --out tables/rule50/KBBvKQ.r50

#include "../include/nadir/tablebase.hpp"
#include "../src/core/bitboards.hpp"
#include "../src/core/bits.hpp"
#include "../src/core/canonical.hpp"
#include "../src/core/legality.hpp"
#include "../src/core/lookahead.hpp"
#include "../src/core/registry.hpp"
#include "../src/nn/funnel_net.hpp"
#include "../src/nn/generic_feat.hpp"
#include "../src/nn/outlier.hpp"
#include "../src/nn/r50_overlay.hpp"
#include "../src/nn/ribbon.hpp"
#include "../verify/oracle_fathom.hpp"

#include <omp.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace syz;
using namespace gnn;
using namespace nadir;

static constexpr size_t POS_HDR_BYTES = 32;
static constexpr size_t WDL_HDR_BYTES = 24;
static constexpr size_t CHUNK = 1u << 21;  // 2,097,152 positions per chunk
static constexpr int NB = 80;              // margin bins [0.0, 4.0) step 0.05

static inline uint8_t encode_alt5(uint8_t pred, uint8_t truth) noexcept {
    return static_cast<uint8_t>((truth + 5u - pred - 1u) % 5u);
}

static double read_gate_th(const std::string& prefix, double fallback) {
    std::ifstream f(prefix + "_cascade.info");
    if (!f) return fallback;
    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind("gate_th=", 0) == 0) return std::stod(line.substr(8));
    }
    return fallback;
}

static size_t est_bucket_b(size_t n, int key_bits, int extra_bits) {
    if (n == 0) return 0;
    size_t best = ~0ULL;
    int minL = std::max(8, key_bits - 20);
    for (int L = minL; L <= key_bits; ++L) {
        size_t nb = (1ULL << (key_bits - L)) + 1;
        if (nb > (1ULL << 20)) continue;
        size_t sz = nb * ((n < 65535) ? 2 : 4) + (n * (L + extra_bits) + 7) / 8 + 8;
        if (sz < best) best = sz;
    }
    return best;
}

struct SubCtx {
    const Tablebase* tb = nullptr;
    const FathomOracle* fathom = nullptr;
};

static uint8_t sub5_eval(const void* raw, const Position& pos) {
    const auto* c = static_cast<const SubCtx*>(raw);
    if (c->tb) {
        Wdl5 r = c->tb->probe_wdl5(pos);
        if (r != Wdl5::Failed) return static_cast<uint8_t>(r);
    }
    if (c->fathom) return static_cast<uint8_t>(c->fathom->probe_raw(pos));
    return 2u;
}

static uint8_t unb_eval(const void* raw, const Position& pos) {
    const auto* c = static_cast<const SubCtx*>(raw);
    Wdl r = c->tb->probe_wdl_unbounded(pos);
    return (r == Wdl::Failed) ? WDL_DRAW : static_cast<uint8_t>(r);
}

template <bool Pawnless>
static inline void eval_caps5_pack(const Position& pos, const SubCtx& sctx,
                                   int& best_cap_out, bool& cap_resolved_out,
                                   uint8_t& resolved_wdl_out) noexcept {
    const auto& bb = BB();
    const Color stm = pos.white_to_move ? WHITE : BLACK;
    const Color opp = pos.white_to_move ? BLACK : WHITE;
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
        return 4 - static_cast<int>(sub5_eval(&sctx, ch));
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
                            if (w == 4) { best_cap_out = 4; cap_resolved_out = true; resolved_wdl_out = 4u; return; }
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
                                if (w == 4) { best_cap_out = 4; cap_resolved_out = true; resolved_wdl_out = 4u; return; }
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
                            if (w == 4) { best_cap_out = 4; cap_resolved_out = true; resolved_wdl_out = 4u; return; }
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
                if (w == 4) { best_cap_out = 4; cap_resolved_out = true; resolved_wdl_out = 4u; return; }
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

    if (!has_quiet) {
        best_cap_out = best_cap;
        cap_resolved_out = true;
        if (best_cap >= 0) resolved_wdl_out = static_cast<uint8_t>(best_cap);
        else {
            const int my_k = pos.sq[stm == WHITE ? 0 : 1];
            resolved_wdl_out = bb.is_attacked_by(pos, my_k, opp, occ) ? 0u : 2u;
        }
        return;
    }
    best_cap_out = best_cap;
    cap_resolved_out = false;
    resolved_wdl_out = WDL_ABSTAIN;
}

static bool write_r50_kind2(const std::string& out_path, uint8_t ov_flags, uint8_t exc_m1_mask,
                            const Cascade1Bit& wtm_ov, const Cascade1Bit& btm_ov,
                            const OutlierTable& wtm_cw_fb, const OutlierTable& wtm_bl_out,
                            const OutlierTable& btm_bl_fb, const OutlierTable& btm_cw_out,
                            const OutlierTable& mode_a_exc) {
    fs::path p(out_path);
    if (p.has_parent_path()) fs::create_directories(p.parent_path());
    FILE* f = std::fopen(out_path.c_str(), "wb");
    if (!f) return false;
    uint8_t tag = 2u;
    bool ok = (std::fwrite("R50OVL01", 1, 8, f) == 8) &&
              (std::fwrite(&tag, 1, 1, f) == 1) &&
              (std::fwrite(&ov_flags, 1, 1, f) == 1) &&
              (std::fwrite(&exc_m1_mask, 1, 1, f) == 1) &&
              wtm_ov.write_bin(f) &&
              btm_ov.write_bin(f) &&
              wtm_cw_fb.write_bin(f) &&
              wtm_bl_out.write_bin(f) &&
              btm_bl_fb.write_bin(f) &&
              btm_cw_out.write_bin(f) &&
              mode_a_exc.write_bin(f);
    std::fclose(f);
    return ok;
}

template <bool Pawnless>
static int run_pack(const MaterialClass& mc, const FeatureSchema& sc,
                    const Tablebase& tb, const FathomOracle* fathom_ptr,
                    const std::string& cache_prefix, const std::string& ov_prefix,
                    double gth_arg, bool primary_btm, bool target_loss,
                    const std::string& out_path) {
    const int key_bits = 5 + 6 * (mc.n_pieces - 1) + (mc.has_pawns ? 4 : 0);
    const double gth = (gth_arg > 0.0) ? gth_arg : read_gate_th(ov_prefix, 3.5);

    // ov_flags: bit0=external_base, bit1=mode_a, bit2=wtm_targets_loss, bit3=mode_a_primary_btm
    // Note: in r50_overlay.cpp, nn_on_win = is_wtm ? !wtm_targets_loss : wtm_targets_loss.
    // So: primary_wtm & target_win -> wtm_targets_loss=0
    //     primary_wtm & target_loss -> wtm_targets_loss=1
    //     primary_btm & target_win -> wtm_targets_loss=1
    //     primary_btm & target_loss -> wtm_targets_loss=0
    const bool wtm_targets_loss = (primary_btm != target_loss);
    const uint8_t ov_flags = static_cast<uint8_t>(1u | 2u | (wtm_targets_loss ? 4u : 0u) | (primary_btm ? 8u : 0u));

    Cascade1Bit prim_ov;
    prim_ov.has_gate = true;
    if (!prim_ov.gate.load(ov_prefix + "_gate")) {
        std::fprintf(stderr, "Failed loading %s_gate\n", ov_prefix.c_str());
        return 1;
    }
    if (fs::exists(ov_prefix + "_spec.fmeta")) {
        prim_ov.has_spec = true;
        if (!prim_ov.spec.load(ov_prefix + "_spec")) {
            std::fprintf(stderr, "Failed loading %s_spec\n", ov_prefix.c_str());
            return 1;
        }
    }
    prim_ov.gth_i = static_cast<int32_t>(std::llround(gth * 4096.0));

    FILE* fp_pos = std::fopen((cache_prefix + ".pos64").c_str(), "rb");
    FILE* fp_wdl = std::fopen((cache_prefix + ".wdl5").c_str(), "rb");
    if (!fp_pos || !fp_wdl) {
        std::fprintf(stderr, "Failed opening %s.{pos64,wdl5}\n", cache_prefix.c_str());
        return 1;
    }
    uint8_t phdr[POS_HDR_BYTES] = {}, whdr[WDL_HDR_BYTES] = {};
    if (std::fread(phdr, 1, POS_HDR_BYTES, fp_pos) != POS_HDR_BYTES ||
        std::fread(whdr, 1, WDL_HDR_BYTES, fp_wdl) != WDL_HDR_BYTES) {
        std::fprintf(stderr, "Failed reading headers\n");
        return 1;
    }
    const uint64_t total_can = load_u64_le(phdr + 16);
    const SubCtx sctx{&tb, fathom_ptr};
    const SubDecoderCache sub3 = SubDecoderCache::build(mc, tb.registry());

    std::printf("[%s] Packing R50OVL01 kind=2 (ext_base + Mode A, primary=%s, target=%s): canonical=%llu gth=%.2f has_spec=%d\n",
                mc.name.c_str(), primary_btm ? "BTM" : "WTM", target_loss ? "BL_vs_L" : "CW_vs_W",
                static_cast<unsigned long long>(total_can), gth, static_cast<int>(prim_ov.has_spec));
    std::fflush(stdout);

    auto t0 = std::chrono::steady_clock::now();
    std::vector<uint64_t> pos_buf(CHUNK);
    std::vector<uint8_t> wdl_buf(CHUNK);

    struct Rec1 { uint64_t key; uint8_t truth; uint8_t wrong; int32_t margin; };
    std::vector<OutlierEntry> gout_v, other_r50_v;
    std::vector<Rec1> spec_recs;
    uint64_t bin_cnt[NB + 1] = {};
    uint64_t bin_err[NB + 1] = {};
    uint64_t prim_target_quiet = 0, prim_serr = 0;

    // Pass 1: primary side quiet states -> build prim_ov + other_r50_out
    uint64_t off = 0;
    while (off < total_can) {
        size_t cnt = static_cast<size_t>(std::min<uint64_t>(CHUNK, total_can - off));
        if (std::fread(pos_buf.data(), 8, cnt, fp_pos) != cnt ||
            std::fread(wdl_buf.data(), 1, cnt, fp_wdl) != cnt) return 1;

        const int nt = omp_get_max_threads();
        std::vector<std::vector<OutlierEntry>> tg(nt), toth(nt);
        std::vector<std::vector<Rec1>> ts(nt);
        uint64_t l_bc[NB + 1] = {}, l_be[NB + 1] = {};
        uint64_t l_wq = 0, l_se = 0;

        #pragma omp parallel reduction(+:l_wq,l_se,l_bc[:NB+1],l_be[:NB+1])
        {
            int tid = omp_get_thread_num();
            uint16_t fb[MAX_FEAT];
            int32_t il[8];
            #pragma omp for schedule(dynamic, 4096)
            for (size_t i = 0; i < cnt; ++i) {
                Position pos = unpack_position_key(pos_buf[i], mc.piece, mc.n_pieces);
                if (pos.white_to_move == primary_btm) continue;
                const uint8_t w5 = wdl_buf[i];
                if (w5 == 2u) continue;
                int bc = -1; bool cr = false; uint8_t rw = 0;
                eval_caps5_pack<Pawnless>(pos, sctx, bc, cr, rw);
                if (cr) continue;

                Position cp; int ai = 0; uint64_t k64 = 0;
                canonicalize_for_nn(sc, pos, cp, ai, k64);
                const bool is_target = target_loss ? (w5 == 0u || w5 == 1u) : (w5 == 3u || w5 == 4u);
                if (!is_target) {
                    if ((!target_loss && w5 == 1u) || (target_loss && w5 == 3u)) {
                        toth[tid].push_back({k64, 0u});
                    }
                    continue;
                }
                ++l_wq;
                const uint8_t truth = target_loss ? ((w5 == 1u) ? 1u : 0u) : ((w5 == 3u) ? 1u : 0u);
                extract_features(sc, cp, ai, bc >= 2, fb);

                prim_ov.gate.forward_int(fb, il);
                uint8_t gp = 0; int32_t gm = 0;
                decode_int1(il, gp, gm);

                if (prim_ov.has_spec && gm > prim_ov.gth_i) {
                    if (gp != truth) tg[tid].push_back({k64, 0u});
                    continue;
                }
                uint8_t sp = gp; int32_t sm = gm;
                if (prim_ov.has_spec) {
                    prim_ov.spec.forward_int(fb, il);
                    decode_int1(il, sp, sm);
                }
                int b = static_cast<int>(sm * 20.0 / 4096.0);
                if (b < 0) b = 0;
                if (b > NB) b = NB;
                ++l_bc[b];
                const uint8_t wrong = (sp != truth) ? 1u : 0u;
                if (wrong) { ++l_be[b]; ++l_se; }
                if (wrong || b < NB) ts[tid].push_back({k64, truth, wrong, sm});
            }
        }
        prim_target_quiet += l_wq;
        prim_serr += l_se;
        for (int b = 0; b <= NB; ++b) { bin_cnt[b] += l_bc[b]; bin_err[b] += l_be[b]; }
        for (int t = 0; t < nt; ++t) {
            gout_v.insert(gout_v.end(), tg[t].begin(), tg[t].end());
            other_r50_v.insert(other_r50_v.end(), toth[t].begin(), toth[t].end());
            spec_recs.insert(spec_recs.end(), ts[t].begin(), ts[t].end());
        }
        off += cnt;
    }

    size_t best_sz = ~0ULL;
    double best_sth = 0.0;
    uint64_t cum_cnt = 0, cum_err = 0;
    for (int b = 0; b <= NB; ++b) {
        uint64_t out_err = prim_serr - cum_err;
        size_t rib_b = (cum_cnt > 0) ? static_cast<size_t>(cum_cnt * 1.045 / 8.0) + 128 : 0;
        size_t sz = rib_b + est_bucket_b(out_err, key_bits, 0);
        if (sz < best_sz) { best_sz = sz; best_sth = b * 0.05; }
        cum_cnt += bin_cnt[b];
        cum_err += bin_err[b];
    }
    prim_ov.sth_i = static_cast<int32_t>(std::llround(best_sth * 4096.0));
    prim_ov.gout = OutlierTable::build(std::move(gout_v), key_bits, 0);

    std::vector<uint64_t> rib_keys;
    std::vector<uint8_t> rib_vals;
    std::vector<OutlierEntry> sout_v;
    for (const auto& r : spec_recs) {
        if (prim_ov.sth_i > 0 && r.margin <= prim_ov.sth_i) {
            rib_keys.push_back(r.key);
            rib_vals.push_back(r.truth);
        } else if (r.wrong) {
            sout_v.push_back({r.key, 0u});
        }
    }
    if (!rib_keys.empty()) {
        prim_ov.rib1b = rib::build_sharded(rib_keys, rib_vals, 1);
        if (!prim_ov.rib1b.ok) {
            std::fprintf(stderr, "Ribbon build failed!\n");
            return 1;
        }
    }
    prim_ov.sout = OutlierTable::build(std::move(sout_v), key_bits, 0);
    OutlierTable other_r50_out = OutlierTable::build(std::move(other_r50_v), key_bits, 0);
    spec_recs.clear();
    spec_recs.shrink_to_fit();

    std::printf("  Pass 1 (%s): target_quiet=%llu serr=%llu sth=%.2f | gate=%zuB gout=%zu(%zuB) spec=%zuB rib=%zu(%zuB) sout=%zu(%zuB) other_r50=%zu(%zuB)\n",
                primary_btm ? "BTM" : "WTM",
                static_cast<unsigned long long>(prim_target_quiet), static_cast<unsigned long long>(prim_serr),
                best_sth, prim_ov.gate.packed_bytes(), prim_ov.gout.count, prim_ov.gout.total_bytes(),
                prim_ov.has_spec ? prim_ov.spec.packed_bytes() : size_t(0),
                rib_keys.size(), prim_ov.rib1b.total_bytes(),
                prim_ov.sout.count, prim_ov.sout.total_bytes(),
                other_r50_out.count, other_r50_out.total_bytes());
    std::fflush(stdout);

    Cascade1Bit empty_ov;
    OutlierTable empty_tbl;
    auto write_all = [&](uint8_t mask, const OutlierTable& exc_tbl) {
        const Cascade1Bit& w_ov = primary_btm ? empty_ov : prim_ov;
        const Cascade1Bit& b_ov = primary_btm ? prim_ov : empty_ov;
        const OutlierTable& w_cw = (!primary_btm && target_loss) ? other_r50_out : empty_tbl;
        const OutlierTable& w_bl = (!primary_btm && !target_loss) ? other_r50_out : empty_tbl;
        const OutlierTable& b_bl = (primary_btm && !target_loss) ? other_r50_out : empty_tbl;
        const OutlierTable& b_cw = (primary_btm && target_loss) ? other_r50_out : empty_tbl;
        return write_r50_kind2(out_path, ov_flags, mask, w_ov, b_ov, w_cw, w_bl, b_bl, b_cw, exc_tbl);
    };

    if (!write_all(0u, empty_tbl)) {
        std::fprintf(stderr, "Failed writing temporary %s\n", out_path.c_str());
        return 1;
    }
    R50Overlay ov_pass2;
    if (!ov_pass2.load_file(mc.name, out_path)) {
        std::fprintf(stderr, "Failed reloading %s for Pass 2\n", out_path.c_str());
        return 1;
    }

    // Pass 2: secondary side -> collect any DTZ=100 boundary exceptions where 1-ply minimax != w5
    std::fseek(fp_pos, POS_HDR_BYTES, SEEK_SET);
    std::fseek(fp_wdl, WDL_HDR_BYTES, SEEK_SET);
    std::vector<OutlierEntry> exc_v;
    uint8_t exc_m1_mask = 0;
    uint64_t prim_errs_p2 = 0;

    off = 0;
    while (off < total_can) {
        size_t cnt = static_cast<size_t>(std::min<uint64_t>(CHUNK, total_can - off));
        if (std::fread(pos_buf.data(), 8, cnt, fp_pos) != cnt ||
            std::fread(wdl_buf.data(), 1, cnt, fp_wdl) != cnt) return 1;

        const int nt = omp_get_max_threads();
        std::vector<std::vector<OutlierEntry>> te(nt);
        std::vector<uint8_t> tm(nt, 0);
        uint64_t l_perr = 0;

        #pragma omp parallel reduction(+:l_perr)
        {
            int tid = omp_get_thread_num();
            #pragma omp for schedule(dynamic, 4096)
            for (size_t i = 0; i < cnt; ++i) {
                Position pos = unpack_position_key(pos_buf[i], mc.piece, mc.n_pieces);
                const uint8_t want = wdl_buf[i];
                uint8_t got = ov_pass2.eval(pos, &sub5_eval, &sctx, &unb_eval, &sctx, &tb.registry(), &sub3);
                const bool is_prim = (pos.white_to_move != primary_btm);
                if (is_prim) {
                    if (got != want) ++l_perr;
                } else if (got != want) {
                    Position cp; int ai = 0; uint64_t k64 = 0;
                    canonicalize_for_nn(sc, pos, cp, ai, k64);
                    te[tid].push_back({k64, encode_alt5(got, want)});
                    tm[tid] |= static_cast<uint8_t>(1u << got);
                }
            }
        }
        prim_errs_p2 += l_perr;
        for (int t = 0; t < nt; ++t) {
            exc_v.insert(exc_v.end(), te[t].begin(), te[t].end());
            exc_m1_mask |= tm[t];
        }
        off += cnt;
    }

    if (prim_errs_p2 > 0) {
        std::fprintf(stderr, "FATAL: Pass 2 primary-side verification had %llu errors!\n",
                     static_cast<unsigned long long>(prim_errs_p2));
        return 1;
    }

    OutlierTable mode_a_exc = OutlierTable::build(std::move(exc_v), key_bits, /*extra_bits=*/2);
    if (!write_all(exc_m1_mask, mode_a_exc)) {
        std::fprintf(stderr, "Failed writing final %s\n", out_path.c_str());
        return 1;
    }

    // Pass 3: Reload final .r50 from disk and exhaustively verify 100% of canonical states!
    R50Overlay ov_final;
    if (!ov_final.load_file(mc.name, out_path)) {
        std::fprintf(stderr, "Failed reloading final %s\n", out_path.c_str());
        return 1;
    }

    std::fseek(fp_pos, POS_HDR_BYTES, SEEK_SET);
    std::fseek(fp_wdl, WDL_HDR_BYTES, SEEK_SET);
    uint64_t final_errs = 0;
    off = 0;
    while (off < total_can) {
        size_t cnt = static_cast<size_t>(std::min<uint64_t>(CHUNK, total_can - off));
        if (std::fread(pos_buf.data(), 8, cnt, fp_pos) != cnt ||
            std::fread(wdl_buf.data(), 1, cnt, fp_wdl) != cnt) return 1;

        uint64_t l_err = 0;
        #pragma omp parallel for schedule(dynamic, 4096) reduction(+:l_err)
        for (size_t i = 0; i < cnt; ++i) {
            Position pos = unpack_position_key(pos_buf[i], mc.piece, mc.n_pieces);
            uint8_t got = ov_final.eval(pos, &sub5_eval, &sctx, &unb_eval, &sctx, &tb.registry(), &sub3);
            if (got != wdl_buf[i]) ++l_err;
        }
        final_errs += l_err;
        off += cnt;
    }

    std::fclose(fp_pos);
    std::fclose(fp_wdl);

    size_t fbytes = fs::file_size(out_path);
    double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("  Pass 2+3 (Mode-A exc=%zu, %zuB, mask=0x%x): FINAL EXHAUSTIVE ERRORS = %llu / %llu\n",
                mode_a_exc.count, mode_a_exc.total_bytes(), static_cast<unsigned>(exc_m1_mask),
                static_cast<unsigned long long>(final_errs), static_cast<unsigned long long>(total_can));
    std::printf("  SAVED %s: %zu B (%.1f KB) [%.1fs]\n",
                out_path.c_str(), fbytes, fbytes / 1024.0, secs);
    return (final_errs == 0) ? 0 : 1;
}

int main(int argc, char** argv) {
    std::string mat_name, tables_dir = "tables", wdl_dir, cache_prefix, ov_prefix, out_path;
    double gth = 0.0;
    bool primary_btm = false;
    bool target_loss = false;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--material" && i + 1 < argc) mat_name = argv[++i];
        else if (a == "--tables" && i + 1 < argc) tables_dir = argv[++i];
        else if (a == "--wdl-dir" && i + 1 < argc) wdl_dir = argv[++i];
        else if (a == "--cache" && i + 1 < argc) cache_prefix = argv[++i];
        else if ((a == "--wtm-ov-prefix" || a == "--ov-prefix") && i + 1 < argc) ov_prefix = argv[++i];
        else if (a == "--gth" && i + 1 < argc) gth = std::stod(argv[++i]);
        else if (a == "--primary-btm") primary_btm = true;
        else if (a == "--target-loss") target_loss = true;
        else if (a == "--out" && i + 1 < argc) out_path = argv[++i];
        else {
            std::fprintf(stderr, "Unknown arg: %s\n", a.c_str());
            return 1;
        }
    }

    if (mat_name.empty() || ov_prefix.empty() || out_path.empty()) {
        std::fprintf(stderr, "Usage: pack_r50_overlay --material MAT --cache PREFIX --ov-prefix PREFIX --out FILE.r50 [--tables DIR] [--wdl-dir DIR] [--gth F] [--primary-btm] [--target-loss]\n");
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
    opts.load_rule50 = true;
    opts.allow_partial_5p = true;
    Tablebase tb;
    if (!tb.init(tables_dir, opts)) {
        std::fprintf(stderr, "Tablebase init failed (%s)\n", tables_dir.c_str());
        return 1;
    }

    FathomOracle oracle;
    const FathomOracle* fathom_ptr = nullptr;
    if (!wdl_dir.empty()) {
        if (!oracle.init(wdl_dir, WdlMode::FIFTY_MOVE)) {
            std::fprintf(stderr, "Fathom init failed (%s)\n", wdl_dir.c_str());
            return 1;
        }
        fathom_ptr = &oracle;
    }

    return mc.has_pawns
               ? run_pack<false>(mc, sc, tb, fathom_ptr, cache_prefix, ov_prefix, gth, primary_btm, target_loss, out_path)
               : run_pack<true>(mc, sc, tb, fathom_ptr, cache_prefix, ov_prefix, gth, primary_btm, target_loss, out_path);
}

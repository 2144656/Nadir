// Generic Ultra-Fast End-to-End Two-Turn 3-Valued Verifier & Percentile Latency Benchmark!
// Works for ANY 3p/4p/5p/6p endgame (pawnless, pawnful + promotions + en passant, and color-symmetric 6p!):
//   - O(1) Static Feature Extractor (`FeatureSchema::build(..., feat_fast=true)` in `generic_feat.hpp`)
//   - Stockfish-NNUE `_mm256_maddubs_epi16` `FastFunnelIntNet` (60ns Gate, 269ns Spec)
//   - Modes:
//       --mode 3val    : WTM 3-valued Cascade + BTM 3-Way Gate (Mode A) [+ optional BTM 3-val Spec (Mode B)]
//       --mode split1b : WTM 1-bit Split (`wtm_bin` + `loss_only`) + BTM 3-Way Gate (Mode A) [+ optional Mode B]
//       --mode sym6p   : Color-symmetric (e.g. KRRvKRR): WTM 3-val Cascade handles BOTH WTM & BTM via flip_color_dual!
//   - Exhaustively verifies 100% of canonical states + symmetry/color-dual checks with 0 errors + true single-thread AVX2 latency!

#include "../include/nadir/tablebase.hpp"
#include "../src/core/registry.hpp"
#include "../src/nn/funnel_net.hpp"
#include "../src/nn/generic_feat.hpp"
#include "../src/nn/outlier.hpp"
#include "../src/nn/ribbon.hpp"
#include "../verify/oracle_fathom.hpp"

static uint8_t fathom_fallback_3val(const void* ctx, const syz::Position& pos) {
    const auto* o = static_cast<const syz::FathomOracle*>(ctx);
    return o ? o->probe_wdl(pos) : syz::WDL_DRAW;
}

#include <omp.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

using namespace syz;
using namespace gnn;

static inline void decode_int3(const int32_t* l, uint8_t& pred, uint8_t& second,
                               int32_t& margin, int32_t& m23, int32_t& win_gap) noexcept {
    int b1 = 0, b2 = 1;
    if (l[1] > l[0]) { b1 = 1; b2 = 0; }
    if (l[2] > l[b1]) { b2 = b1; b1 = 2; }
    else if (l[2] > l[b2]) { b2 = 2; }
    int b3 = 3 - b1 - b2;
    pred = static_cast<uint8_t>(b1);
    second = static_cast<uint8_t>(b2);
    margin = l[b1] - l[b2];
    m23 = l[b2] - l[b3];
    win_gap = l[2] - ((l[0] > l[1]) ? l[0] : l[1]);
}

static inline void decode_int1(const int32_t* l, uint8_t& pred, int32_t& margin) noexcept {
    pred = (l[0] > 0) ? 1u : 0u;
    margin = (l[0] >= 0) ? l[0] : -l[0];
}

static double read_cascade_gate_th(const std::string& prefix, double fallback) {
    std::ifstream f(prefix + "_cascade.info");
    if (!f) return fallback;
    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind("gate_th=", 0) == 0) {
            return std::stod(line.substr(8));
        }
    }
    return fallback;
}

static bool file_exists(const std::string& p) {
    FILE* f = fopen(p.c_str(), "rb");
    if (!f) return false;
    fclose(f);
    return true;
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

struct TurnCascade {
    FastFunnelIntNet gate, spec;
    bool has_spec = false;
    int out_dim = 3; // 1 or 3
    int32_t gth_i = 0, sth_i = 0, nw_th_i = 0, top3_m23_max = -1;
    OutlierTable gout, sout, top3_out, nw_fn;
    rib::ShardedRibbon rib;
    uint64_t stat_gate_exit = 0, stat_spec = 0, stat_spec_err = 0, stat_gout = 0, stat_nw_fn = 0;

    size_t total_bytes() const {
        return gate.packed_bytes() + gout.total_bytes() +
               (has_spec ? spec.packed_bytes() : 0) +
               rib.total_bytes() + top3_out.total_bytes() + sout.total_bytes();
    }
    size_t gate_only_bytes() const {
        return gate.packed_bytes() + gout.total_bytes() + nw_fn.total_bytes();
    }

    bool write_bin(FILE* f, bool gate_only_flag = false) const {
        uint8_t flags = (has_spec && !gate_only_flag ? 1u : 0u) | (gate_only_flag ? 2u : 0u);
        int32_t meta[5] = {out_dim, gth_i, sth_i, nw_th_i, top3_m23_max};
        if (fwrite(&flags, 1, 1, f) != 1 || fwrite(meta, 4, 5, f) != 5) return false;
        if (!gate.write_bin(f) || !gout.write_bin(f)) return false;
        if (gate_only_flag) {
            return nw_fn.write_bin(f);
        }
        if (has_spec && !spec.write_bin(f)) return false;
        return rib.write_bin(f) && top3_out.write_bin(f) && sout.write_bin(f) && nw_fn.write_bin(f);
    }

    bool read_bin(FILE* f) {
        uint8_t flags = 0; int32_t meta[5];
        if (fread(&flags, 1, 1, f) != 1 || fread(meta, 4, 5, f) != 5) return false;
        has_spec = (flags & 1u) != 0;
        bool gate_only_flag = (flags & 2u) != 0;
        out_dim = meta[0]; gth_i = meta[1]; sth_i = meta[2]; nw_th_i = meta[3]; top3_m23_max = meta[4];
        if (!gate.read_bin(f) || !gout.read_bin(f)) return false;
        if (gate_only_flag) {
            return nw_fn.read_bin(f);
        }
        if (has_spec && !spec.read_bin(f)) return false;
        return rib.read_bin(f) && top3_out.read_bin(f) && sout.read_bin(f) && nw_fn.read_bin(f);
    }
};

struct SpecRec {
    uint64_t key;
    int32_t m_i;
    int32_t m23;
    uint8_t pred;
    uint8_t second;
    uint8_t truth;
};

static constexpr int NB = 80;

static void finish_cascade(TurnCascade& T, int key_bits, const uint64_t* bh, const uint64_t* eh,
                           const uint64_t* t3h, uint64_t serr, std::vector<SpecRec>& recs, std::vector<OutlierEntry>& go) {
    const int extra_bits = (T.out_dim == 3) ? 1 : 0;
    // ALWAYS 1-bit Ribbon! For OUT=3, Top-2 1-bit Ribbon stores (truth==second) + tiny binary top3_out for truth==third!
    T.stat_spec_err = serr;
    T.stat_gout = go.size();
    T.gout = OutlierTable::build(std::move(go), key_bits, extra_bits);
    if (!T.has_spec && recs.empty() && serr == 0) {
        recs.clear(); recs.shrink_to_fit();
        return;
    }
    double best_th = 0.0;
    size_t best_c = est_bucket_b(serr, key_bits, extra_bits);
    uint64_t cb = 0, ce = 0, ct3 = 0;
    for (int b = 0; b < 26; ++b) {
        cb += bh[b]; ce += eh[b]; ct3 += (t3h ? t3h[b] : 0ULL);
        size_t rib_n = (cb > ct3) ? (cb - ct3) : 0ULL;
        size_t tot = (size_t)(rib_n * 1.05 / 8.0) + 16 +
                     est_bucket_b(ct3, key_bits, 0) +
                     est_bucket_b(serr - ce, key_bits, extra_bits);
        if (tot < best_c) { best_c = tot; best_th = (b + 1) * 0.1; }
    }
    T.sth_i = static_cast<int32_t>(std::llround(best_th * 4096.0));
    std::vector<uint64_t> rk;
    std::vector<uint8_t> rv;
    std::vector<OutlierEntry> so, t3o;
    int32_t max_m23 = -1;
    for (const auto& r : recs) {
        if (T.sth_i > 0 && r.m_i <= T.sth_i) {
            if (T.out_dim == 3) {
                if (r.truth != r.pred && r.truth != r.second) {
                    t3o.push_back({r.key, 0u});
                    if (r.m23 > max_m23) max_m23 = r.m23;
                } else {
                    rk.push_back(r.key);
                    rv.push_back((r.truth == r.second) ? 1u : 0u);
                }
            } else {
                rk.push_back(r.key);
                rv.push_back(r.truth);
            }
        } else if (r.pred != r.truth) {
            uint8_t alt = (T.out_dim == 3) ? static_cast<uint8_t>((r.truth == (r.pred + 1u) % 3u) ? 0u : 1u) : 0u;
            so.push_back({r.key, alt});
        }
    }
    recs.clear(); recs.shrink_to_fit();
    T.rib = rib::build_sharded(rk, rv, 1);
    T.top3_out = OutlierTable::build(std::move(t3o), key_bits, 0);
    T.top3_m23_max = max_m23;
    T.sout = OutlierTable::build(std::move(so), key_bits, extra_bits);
    printf("    [Cascade OUT=%d 1b-Top2Rib%s] gate=%zuB gout=%zu(%zuB) | spec=%zuB serr=%llu sth=%.1f rib1b=%zu(%zuB) t3=%zu(%zuB) sout=%zu(%zuB) => %zu B (%.1f KB)\n",
           T.out_dim, T.has_spec ? "" : " GATE-ONLY", T.gate.packed_bytes(), T.gout.count, T.gout.total_bytes(),
           T.has_spec ? T.spec.packed_bytes() : size_t(0), (unsigned long long)serr, best_th,
           rk.size(), T.rib.total_bytes(), T.top3_out.count, T.top3_out.total_bytes(),
           T.sout.count, T.sout.total_bytes(), T.total_bytes(), T.total_bytes() / 1024.0);
}

struct Config {
    std::string material;
    std::string cache_prefix;
    std::string tables_dir = "tables";
    std::string wdl_dir = "../data/wdl";
    std::string mode = "3val"; // 3val, split1b, sym6p
    std::string wtm_prefix;
    std::string loss_prefix;
    std::string btm_prefix;
    double wtm_gate_th = -1.0;
    double loss_gate_th = -1.0;
    double btm_gate_th = -1.0;
    double btm_nowin_th = 2.5;
    bool no_mode_b = false;
    bool skip_bench = false;
    bool bench_only = false;
    std::string save_bin;
    std::string load_bin;
};

template <bool Pawnless>
static int run_verifier(const Config& cfg, const MaterialClass& mc, const FeatureSchema& sc,
                        const EndgameRegistry& reg, const FathomOracle* fathom_ptr) {
    const bool is_split1b = (cfg.mode == "split1b");
    const bool is_sym6p = (cfg.mode == "sym6p");
    const bool is_gateonly = (cfg.mode == "gateonly");
    const int key_bits = 5 + 6 * (mc.n_pieces - 1) + (mc.has_pawns ? 4 : 0);
    const SubDecoderCache sub_cache = SubDecoderCache::build(mc, reg);

    TurnCascade W, L, B;
    bool do_mode_b = false;
    bool loaded_from_bin = !cfg.load_bin.empty();

    FILE* fp_pos = fopen((cfg.cache_prefix + ".pos64").c_str(), "rb");
    FILE* fp_wdl = fopen((cfg.cache_prefix + ".wdl8").c_str(), "rb");
    if (!fp_pos || !fp_wdl) { perror("open cache"); return 1; }
    uint8_t phdr[32], whdr[24];
    if (fread(phdr, 1, 32, fp_pos) != 32 || fread(whdr, 1, 24, fp_wdl) != 24) return 1;
    uint64_t total_can = load_u64_le(phdr + 16);

    const size_t CHUNK = 1 << 20;
    std::vector<uint64_t> pos_buf(CHUNK);
    std::vector<uint8_t> wdl_buf(CHUNK);

    if (loaded_from_bin) {
        FILE* fb = fopen(cfg.load_bin.c_str(), "rb");
        if (!fb) { perror("open load-bin"); return 1; }
        char magic[8]; uint8_t bflags = 0;
        if (fread(magic, 1, 8, fb) != 8 || memcmp(magic, "NNDEC001", 8) != 0 || fread(&bflags, 1, 1, fb) != 1) {
            fprintf(stderr, "Bad .nndec header in %s\n", cfg.load_bin.c_str()); fclose(fb); return 1;
        }
        bool has_L = (bflags & 1u) != 0;
        bool has_B = (bflags & 2u) != 0;
        do_mode_b = (bflags & 4u) != 0 && !cfg.no_mode_b;
        if (!W.read_bin(fb) || (has_L && !L.read_bin(fb)) || (has_B && !B.read_bin(fb))) {
            fprintf(stderr, "Failed reading cascades from %s\n", cfg.load_bin.c_str()); fclose(fb); return 1;
        }
        long fsz = ftell(fb);
        fclose(fb);
        printf("[%s] Loaded standalone %s (%ld B / %.1f KB, modeB=%d)\n",
               mc.name.c_str(), cfg.load_bin.c_str(), fsz, fsz / 1024.0, (int)do_mode_b);
        fflush(stdout);
    } else {
        W.out_dim = is_split1b ? 1 : 3;
        W.has_spec = !is_gateonly && file_exists(cfg.wtm_prefix + "_spec.fmeta");
        if (!W.gate.load(cfg.wtm_prefix + "_gate") || (W.has_spec && !W.spec.load(cfg.wtm_prefix + "_spec"))) {
            fprintf(stderr, "Failed loading WTM models from %s\n", cfg.wtm_prefix.c_str());
            return 1;
        }
        if (W.gate.K != sc.n_feat || W.gate.V != sc.total_V || W.gate.OUT != W.out_dim ||
            (W.has_spec && (W.spec.K != sc.n_feat || W.spec.V != sc.total_V || W.spec.OUT != W.out_dim))) {
            fprintf(stderr, "WTM schema mismatch: model(K=%d,V=%d,OUT=%d) vs schema(K=%d,V=%d,OUT=%d)\n",
                    W.gate.K, W.gate.V, W.gate.OUT, sc.n_feat, sc.total_V, W.out_dim);
            return 1;
        }
        double w_gth = (cfg.wtm_gate_th > 0.0) ? cfg.wtm_gate_th : read_cascade_gate_th(cfg.wtm_prefix, 2.2);
        W.gth_i = static_cast<int32_t>(std::llround(w_gth * 4096.0));

        if (is_split1b) {
            L.out_dim = 1;
            L.has_spec = true;
            if (!L.gate.load(cfg.loss_prefix + "_gate") || !L.spec.load(cfg.loss_prefix + "_spec")) {
                fprintf(stderr, "Failed loading loss_only models from %s_{gate,spec}\n", cfg.loss_prefix.c_str());
                return 1;
            }
            double l_gth = (cfg.loss_gate_th > 0.0) ? cfg.loss_gate_th : read_cascade_gate_th(cfg.loss_prefix, 2.5);
            L.gth_i = static_cast<int32_t>(std::llround(l_gth * 4096.0));
        }

        if (!is_sym6p) {
            B.out_dim = 3;
            if (!B.gate.load(cfg.btm_prefix + "_gate")) {
                fprintf(stderr, "Failed loading BTM gate model from %s_gate\n", cfg.btm_prefix.c_str());
                return 1;
            }
            if (!cfg.no_mode_b && is_gateonly) {
                B.has_spec = false;
                do_mode_b = true;
            } else if (!cfg.no_mode_b && file_exists(cfg.btm_prefix + "_spec.fmeta")) {
                if (!B.spec.load(cfg.btm_prefix + "_spec")) {
                    fprintf(stderr, "Failed loading BTM spec model from %s_spec\n", cfg.btm_prefix.c_str());
                    return 1;
                }
                B.has_spec = true;
                do_mode_b = true;
            }
            double b_gth = (cfg.btm_gate_th > 0.0) ? cfg.btm_gate_th : read_cascade_gate_th(cfg.btm_prefix, 2.2);
            B.gth_i = static_cast<int32_t>(std::llround(b_gth * 4096.0));
            B.nw_th_i = static_cast<int32_t>(std::llround(cfg.btm_nowin_th * 4096.0));
        }

        printf("[%s] mode=%s pawnless=%d NF=%d V=%d key_bits=%d canonical=%llu modeB=%d\n",
               mc.name.c_str(), cfg.mode.c_str(), (int)Pawnless, sc.n_feat, sc.total_V, key_bits,
               (unsigned long long)total_can, (int)do_mode_b);
        fflush(stdout);

    uint64_t bhW[NB+1]={}, ehW[NB+1]={}, t3hW[NB+1]={}, bhL[NB+1]={}, ehL[NB+1]={}, bhB[NB+1]={}, ehB[NB+1]={}, t3hB[NB+1]={};
    uint64_t w_serr=0, l_serr=0, b_serr=0;
    uint64_t w_qcnt=0, b_qcnt=0, b_gexit=0, b_nw_cert=0;
    std::vector<SpecRec> wk_recs, lk_recs, bk_recs;
    std::vector<OutlierEntry> w_go, l_go, b_go, b_nw;

    const bool two_pass_low_ram = (total_can > 350000000ULL && is_sym6p);
    auto t0 = std::chrono::steady_clock::now();
    for (uint64_t off = 0; off < total_can; ) {
        size_t cnt = static_cast<size_t>(std::min<uint64_t>(CHUNK, total_can - off));
        if (fread(pos_buf.data(), 8, cnt, fp_pos) != cnt || fread(wdl_buf.data(), 1, cnt, fp_wdl) != cnt) return 1;
        int nthr = omp_get_max_threads();
        std::vector<std::vector<SpecRec>> twk(nthr), tlk(nthr), tbk(nthr);
        std::vector<std::vector<OutlierEntry>> twgo(nthr), tlgo(nthr), tbgo(nthr), tbnw(nthr);
        std::vector<uint64_t> tbhW(nthr*(NB+1),0), tehW(nthr*(NB+1),0), tt3W(nthr*(NB+1),0);
        std::vector<uint64_t> tbhL(nthr*(NB+1),0), tehL(nthr*(NB+1),0);
        std::vector<uint64_t> tbhB(nthr*(NB+1),0), tehB(nthr*(NB+1),0), tt3B(nthr*(NB+1),0);
        uint64_t lws = 0, lls = 0, lbs = 0, lwq = 0, lbq = 0, lbge = 0, lbnw = 0;

        #pragma omp parallel reduction(+:lws,lls,lbs,lwq,lbq,lbge,lbnw)
        {
            int tid = omp_get_thread_num();
            uint16_t fb[MAX_FEAT]; int32_t il[4];
            #pragma omp for schedule(dynamic, 4096)
            for (size_t i = 0; i < cnt; ++i) {
                Position pos = unpack_position_key(pos_buf[i], mc.piece, mc.n_pieces);
                if (is_sym6p && !pos.white_to_move) continue;
                uint8_t wdl = wdl_buf[i]; bool clb = false;
                if (eval_boundaries_and_caps<Pawnless>(pos, reg, clb, &sub_cache, fathom_ptr ? &fathom_fallback_3val : nullptr, fathom_ptr) != WDL_ABSTAIN) continue;
                Position cp; int ai; uint64_t k64;
                canonicalize_for_nn(sc, pos, cp, ai, k64);
                extract_features(sc, cp, ai, clb, fb);

                if (pos.white_to_move) {
                    lwq++;
                    if (!is_split1b) {
                        W.gate.forward_int(fb, il); uint8_t gp, g2; int32_t gm, gm23, gwg; decode_int3(il, gp, g2, gm, gm23, gwg);
                        if (!W.has_spec) {
                            bool wr = (gp != wdl); if (wr) lws++;
                            int bin = std::min(NB, (int)((gm * 10LL) / 4096LL));
                            tbhW[tid*(NB+1)+bin]++; if (wr) tehW[tid*(NB+1)+bin]++;
                            if (wdl != gp && wdl != g2) tt3W[tid*(NB+1)+bin]++;
                            if (wr || gm <= 26 * 4096 / 10) twk[tid].push_back({k64, gm, gm23, gp, g2, wdl});
                        } else if (gm > W.gth_i) {
                            if (gp != wdl) twgo[tid].push_back({k64, static_cast<uint8_t>((wdl == (gp + 1u) % 3u) ? 0u : 1u)});
                        } else {
                            W.spec.forward_int(fb, il); uint8_t sp, s2; int32_t sm, sm23, swg; decode_int3(il, sp, s2, sm, sm23, swg);
                            bool wr = (sp != wdl); if (wr) lws++;
                            int bin = std::min(NB, (int)((sm * 10LL) / 4096LL));
                            tbhW[tid*(NB+1)+bin]++; if (wr) tehW[tid*(NB+1)+bin]++;
                            if (wdl != sp && wdl != s2) tt3W[tid*(NB+1)+bin]++;
                            if (!two_pass_low_ram && (wr || sm <= 26 * 4096 / 10)) twk[tid].push_back({k64, sm, sm23, sp, s2, wdl});
                        }
                    } else {
                        // Stage A: wtm_bin (Win=1 vs NonWin=0)
                        uint8_t tw = (wdl == WDL_WIN) ? 1u : 0u;
                        W.gate.forward_int(fb, il); uint8_t gp; int32_t gm; decode_int1(il, gp, gm);
                        if (gm > W.gth_i) {
                            if (gp != tw) twgo[tid].push_back({k64, 0u});
                        } else {
                            W.spec.forward_int(fb, il); uint8_t sp; int32_t sm; decode_int1(il, sp, sm);
                            bool wr = (sp != tw); if (wr) lws++;
                            int bin = std::min(NB, (int)((sm * 10LL) / 4096LL));
                            tbhW[tid*(NB+1)+bin]++; if (wr) tehW[tid*(NB+1)+bin]++;
                            if (wr || sm <= 26 * 4096 / 10) twk[tid].push_back({k64, sm, 0, sp, 0, tw});
                        }
                        // Stage B: loss_only (ONLY reached when wdl != WDL_WIN && !clb!)
                        if (wdl != WDL_WIN && !clb) {
                            uint8_t tl = (wdl == WDL_LOSS) ? 1u : 0u;
                            L.gate.forward_int(fb, il); uint8_t lgp; int32_t lgm; decode_int1(il, lgp, lgm);
                            if (lgm > L.gth_i) {
                                if (lgp != tl) tlgo[tid].push_back({k64, 0u});
                            } else {
                                L.spec.forward_int(fb, il); uint8_t lsp; int32_t lsm; decode_int1(il, lsp, lsm);
                                bool wr = (lsp != tl); if (wr) lls++;
                                int bin = std::min(NB, (int)((lsm * 10LL) / 4096LL));
                                tbhL[tid*(NB+1)+bin]++; if (wr) tehL[tid*(NB+1)+bin]++;
                                if (wr || lsm <= 26 * 4096 / 10) tlk[tid].push_back({k64, lsm, 0, lsp, 0, tl});
                            }
                        }
                    }
                } else if (!is_sym6p) {
                    lbq++;
                    B.gate.forward_int(fb, il); uint8_t gp, g2; int32_t gm, gm23, gwg; decode_int3(il, gp, g2, gm, gm23, gwg);
                    if (is_gateonly) {
                        if (gm > B.gth_i) {
                            lbge++;
                            if (gp != wdl) tbgo[tid].push_back({k64, static_cast<uint8_t>((wdl == (gp + 1u) % 3u) ? 0u : 1u)});
                        } else if (gwg < -B.nw_th_i) {
                            lbnw++;
                            if (wdl == WDL_WIN) tbnw[tid].push_back({k64, 0u});
                        }
                        if (do_mode_b) {
                            bool wr = (gp != wdl); if (wr) lbs++;
                            int bin = std::min(NB, (int)((gm * 10LL) / 4096LL));
                            tbhB[tid*(NB+1)+bin]++; if (wr) tehB[tid*(NB+1)+bin]++;
                            if (wdl != gp && wdl != g2) tt3B[tid*(NB+1)+bin]++;
                            if (wr || gm <= 26 * 4096 / 10) tbk[tid].push_back({k64, gm, gm23, gp, g2, wdl});
                        }
                    } else if (gm > B.gth_i) {
                        lbge++;
                        if (gp != wdl) tbgo[tid].push_back({k64, static_cast<uint8_t>((wdl == (gp + 1u) % 3u) ? 0u : 1u)});
                    } else {
                        if (gwg < -B.nw_th_i) {
                            lbnw++;
                            if (wdl == WDL_WIN) tbnw[tid].push_back({k64, 0u});
                        }
                        if (do_mode_b) {
                            B.spec.forward_int(fb, il); uint8_t sp, s2; int32_t sm, sm23, swg; decode_int3(il, sp, s2, sm, sm23, swg);
                            bool wr = (sp != wdl); if (wr) lbs++;
                            int bin = std::min(NB, (int)((sm * 10LL) / 4096LL));
                            tbhB[tid*(NB+1)+bin]++; if (wr) tehB[tid*(NB+1)+bin]++;
                            if (wdl != sp && wdl != s2) tt3B[tid*(NB+1)+bin]++;
                            if (wr || sm <= 26 * 4096 / 10) tbk[tid].push_back({k64, sm, sm23, sp, s2, wdl});
                        }
                    }
                }
            }
        }
        w_serr += lws; l_serr += lls; b_serr += lbs;
        w_qcnt += lwq; b_qcnt += lbq; b_gexit += lbge; b_nw_cert += lbnw;
        for (int t = 0; t < nthr; ++t) {
            for (int b = 0; b <= NB; ++b) {
                bhW[b] += tbhW[t*(NB+1)+b]; ehW[b] += tehW[t*(NB+1)+b]; t3hW[b] += tt3W[t*(NB+1)+b];
                bhL[b] += tbhL[t*(NB+1)+b]; ehL[b] += tehL[t*(NB+1)+b];
                bhB[b] += tbhB[t*(NB+1)+b]; ehB[b] += tehB[t*(NB+1)+b]; t3hB[b] += tt3B[t*(NB+1)+b];
            }
            wk_recs.insert(wk_recs.end(), twk[t].begin(), twk[t].end());
            lk_recs.insert(lk_recs.end(), tlk[t].begin(), tlk[t].end());
            bk_recs.insert(bk_recs.end(), tbk[t].begin(), tbk[t].end());
            w_go.insert(w_go.end(), twgo[t].begin(), twgo[t].end());
            l_go.insert(l_go.end(), tlgo[t].begin(), tlgo[t].end());
            b_go.insert(b_go.end(), tbgo[t].begin(), tbgo[t].end());
            b_nw.insert(b_nw.end(), tbnw[t].begin(), tbnw[t].end());
        }
        off += cnt;
    }

    printf("Scanned %llu canonical states in %.2fs (WTM quiet=%llu, BTM quiet=%llu)\n",
           (unsigned long long)total_can,
           std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(),
           (unsigned long long)w_qcnt, (unsigned long long)b_qcnt);
    printf("  WTM Cascade:\n");
    if (two_pass_low_ram) {
        // Pick exact sth_i for 1-bit Top-2 Ribbon + top3_out from histogram, then stream exact keys in Pass 2 (<1 GB RAM!)
        W.stat_spec_err = w_serr;
        W.stat_gout = w_go.size();
        W.gout = OutlierTable::build(std::move(w_go), key_bits, 1);
        double best_th = 0.0;
        size_t best_c = est_bucket_b(w_serr, key_bits, 1);
        uint64_t cb = 0, ce = 0, ct3 = 0;
        for (int b = 0; b < 50; ++b) {
            cb += bhW[b]; ce += ehW[b]; ct3 += t3hW[b];
            size_t rib_n = (cb > ct3) ? (cb - ct3) : 0ULL;
            size_t tot = (size_t)(rib_n * 1.05 / 8.0) + 16 +
                         est_bucket_b(ct3, key_bits, 0) +
                         est_bucket_b(w_serr - ce, key_bits, 1);
            if (tot < best_c) { best_c = tot; best_th = (b + 1) * 0.1; }
        }
        W.sth_i = static_cast<int32_t>(std::llround(best_th * 4096.0));
        printf("    [Low-RAM Pass 2 1b-Top2Rib] Selected sth=%.1f (est total residual=%.2f MB)\n",
               best_th, best_c / (1024.0 * 1024.0));
        fflush(stdout);
        fseek(fp_pos, 32, SEEK_SET);
        fseek(fp_wdl, 24, SEEK_SET);
        std::vector<uint64_t> rk; std::vector<uint8_t> rv; std::vector<OutlierEntry> so, t3o;
        int32_t max_m23 = -1;
        for (uint64_t off = 0; off < total_can; ) {
            size_t cnt = static_cast<size_t>(std::min<uint64_t>(CHUNK, total_can - off));
            if (fread(pos_buf.data(), 8, cnt, fp_pos) != cnt || fread(wdl_buf.data(), 1, cnt, fp_wdl) != cnt) return 1;
            int nthr = omp_get_max_threads();
            std::vector<std::vector<uint64_t>> trk(nthr);
            std::vector<std::vector<uint8_t>> trv(nthr);
            std::vector<std::vector<OutlierEntry>> tso(nthr), tt3o(nthr);
            std::vector<int32_t> tmax23(nthr, -1);
            #pragma omp parallel
            {
                int tid = omp_get_thread_num();
                uint16_t fb[MAX_FEAT]; int32_t il[4];
                #pragma omp for schedule(dynamic, 4096)
                for (size_t i = 0; i < cnt; ++i) {
                    Position pos = unpack_position_key(pos_buf[i], mc.piece, mc.n_pieces);
                    if (!pos.white_to_move) continue;
                    uint8_t wdl = wdl_buf[i]; bool clb = false;
                    if (eval_boundaries_and_caps<Pawnless>(pos, reg, clb, &sub_cache, fathom_ptr ? &fathom_fallback_3val : nullptr, fathom_ptr) != WDL_ABSTAIN) continue;
                    Position cp; int ai; uint64_t k64;
                    canonicalize_for_nn(sc, pos, cp, ai, k64);
                    extract_features(sc, cp, ai, clb, fb);
                    W.gate.forward_int(fb, il); uint8_t gp, g2; int32_t gm, gm23, gwg; decode_int3(il, gp, g2, gm, gm23, gwg);
                    if (gm > W.gth_i) continue;
                    W.spec.forward_int(fb, il); uint8_t sp, s2; int32_t sm, sm23, swg; decode_int3(il, sp, s2, sm, sm23, swg);
                    if (W.sth_i > 0 && sm <= W.sth_i) {
                        if (wdl != sp && wdl != s2) {
                            tt3o[tid].push_back({k64, 0u});
                            if (sm23 > tmax23[tid]) tmax23[tid] = sm23;
                        } else {
                            trk[tid].push_back(k64);
                            trv[tid].push_back((wdl == s2) ? 1u : 0u);
                        }
                    } else if (sp != wdl) {
                        tso[tid].push_back({k64, static_cast<uint8_t>((wdl == (sp + 1u) % 3u) ? 0u : 1u)});
                    }
                }
            }
            for (int t = 0; t < nthr; ++t) {
                rk.insert(rk.end(), trk[t].begin(), trk[t].end());
                rv.insert(rv.end(), trv[t].begin(), trv[t].end());
                so.insert(so.end(), tso[t].begin(), tso[t].end());
                t3o.insert(t3o.end(), tt3o[t].begin(), tt3o[t].end());
                if (tmax23[t] > max_m23) max_m23 = tmax23[t];
            }
            off += cnt;
        }
        W.rib = rib::build_sharded(rk, rv, 1);
        W.top3_out = OutlierTable::build(std::move(t3o), key_bits, 0);
        W.top3_m23_max = max_m23;
        W.sout = OutlierTable::build(std::move(so), key_bits, 1);
        printf("    [Cascade OUT=3 1b-Top2Rib] gate=%zuB gout=%zu(%zuB) | spec=%zuB serr=%llu sth=%.1f rib1b=%zu(%zuB) t3=%zu(%zuB) sout=%zu(%zuB) => %zu B (%.1f KB / %.3f MB)\n",
               W.gate.packed_bytes(), W.gout.count, W.gout.total_bytes(),
               W.spec.packed_bytes(), (unsigned long long)w_serr, best_th,
               rk.size(), W.rib.total_bytes(), W.top3_out.count, W.top3_out.total_bytes(),
               W.sout.count, W.sout.total_bytes(),
               W.total_bytes(), W.total_bytes() / 1024.0, W.total_bytes() / (1024.0 * 1024.0));
    } else {
        finish_cascade(W, key_bits, bhW, ehW, t3hW, w_serr, wk_recs, w_go);
    }
    if (is_split1b) {
        printf("  WTM Loss-Only Cascade:\n");
        finish_cascade(L, key_bits, bhL, ehL, nullptr, l_serr, lk_recs, l_go);
    }
    if (!is_sym6p) {
        B.nw_fn = OutlierTable::build(std::move(b_nw), key_bits, 0);
        printf("  BTM Cascade (Gate exits=%.1f%%, NoWin cert=%.1f%%, nw_fn=%zu (%zuB)):\n",
               b_qcnt ? 100.0 * b_gexit / b_qcnt : 0.0,
               b_qcnt ? 100.0 * b_nw_cert / b_qcnt : 0.0,
               B.nw_fn.count, B.nw_fn.total_bytes());
        finish_cascade(B, key_bits, bhB, ehB, t3hB, b_serr, bk_recs, b_go);
    }
    } // end if (!loaded_from_bin)

    const size_t wtm_total = W.total_bytes() + (is_split1b ? L.total_bytes() : 0);
    if (is_sym6p) {
        printf("\n=== SIZE SUMMARY (%s Color-Symmetric 6p) ===\n", mc.name.c_str());
        printf("  Full Two-Turn (WTM Cascade + color-dual flip): %zu B (%.1f KB / %.3f MB)\n",
               wtm_total, wtm_total / 1024.0, wtm_total / (1024.0 * 1024.0));
    } else {
        const size_t modeA_bytes = wtm_total + B.gate_only_bytes();
        printf("\n=== SIZE SUMMARY (%s Two-Turn) ===\n", mc.name.c_str());
        printf("  Mode A (Compact: WTM %zu B + BTM 3-Way Gate %zu B) = %zu B (%.1f KB / %.3f MB)\n",
               wtm_total, B.gate_only_bytes(), modeA_bytes, modeA_bytes / 1024.0, modeA_bytes / (1024.0 * 1024.0));
        if (do_mode_b) {
            const size_t modeB_bytes = wtm_total + B.total_bytes();
            printf("  Mode B (Zero-Search: WTM %zu B + BTM Cascade %zu B) = %zu B (%.1f KB / %.3f MB)\n",
                   wtm_total, B.total_bytes(), modeB_bytes, modeB_bytes / 1024.0, modeB_bytes / (1024.0 * 1024.0));
        }
    }
    fflush(stdout);

    auto eval_cascade_1b = [&](const TurnCascade& T, const uint16_t* fb, uint64_t k64) noexcept -> uint8_t {
        int32_t il[4];
        T.gate.forward_int(fb, il); uint8_t gp; int32_t gm; decode_int1(il, gp, gm);
        if (gm > T.gth_i) {
            uint8_t dummy = 0;
            if (T.gout.lookup(k64, dummy)) gp ^= 1u;
            return gp;
        }
        T.spec.forward_int(fb, il); uint8_t sp; int32_t sm; decode_int1(il, sp, sm);
        if (T.sth_i > 0 && sm <= T.sth_i) return T.rib.query(k64);
        uint8_t dummy = 0;
        if (T.sout.lookup(k64, dummy)) sp ^= 1u;
        return sp;
    };

    auto eval_cascade_3v = [&](const TurnCascade& T, const uint16_t* fb, uint64_t k64) noexcept -> uint8_t {
        int32_t il[4];
        T.gate.forward_int(fb, il); uint8_t gp, g2; int32_t gm, gm23, gwg; decode_int3(il, gp, g2, gm, gm23, gwg);
        if (!T.has_spec) {
            if (T.sth_i > 0 && gm <= T.sth_i) {
                uint8_t dummy = 0;
                if (T.top3_out.count && gm23 <= T.top3_m23_max && T.top3_out.lookup(k64, dummy))
                    return static_cast<uint8_t>(3u - gp - g2);
                return T.rib.query(k64) ? g2 : gp;
            }
            uint8_t alt = 0;
            if (T.sout.lookup(k64, alt)) return static_cast<uint8_t>((gp + 1u + alt) % 3u);
            return gp;
        }
        if (gm > T.gth_i) {
            uint8_t alt = 0;
            if (T.gout.lookup(k64, alt)) return static_cast<uint8_t>((gp + 1u + alt) % 3u);
            return gp;
        }
        T.spec.forward_int(fb, il); uint8_t sp, s2; int32_t sm, sm23, swg; decode_int3(il, sp, s2, sm, sm23, swg);
        if (T.sth_i > 0 && sm <= T.sth_i) {
            uint8_t dummy = 0;
            if (T.top3_out.count && sm23 <= T.top3_m23_max && T.top3_out.lookup(k64, dummy))
                return static_cast<uint8_t>(3u - sp - s2);
            return T.rib.query(k64) ? s2 : sp;
        }
        uint8_t alt = 0;
        if (T.sout.lookup(k64, alt)) return static_cast<uint8_t>((sp + 1u + alt) % 3u);
        return sp;
    };

    auto eval_wtm_direct = [&](const Position& pos) noexcept -> uint8_t {
        bool clb = false;
        uint8_t r = eval_boundaries_and_caps<Pawnless>(pos, reg, clb, &sub_cache, fathom_ptr ? &fathom_fallback_3val : nullptr, fathom_ptr);
        if (r != WDL_ABSTAIN) return r;
        Position cp; int ai; uint64_t k64; uint16_t fb[MAX_FEAT];
        canonicalize_for_nn(sc, pos, cp, ai, k64);
        extract_features(sc, cp, ai, clb, fb);
        if (!is_split1b) {
            return eval_cascade_3v(W, fb, k64);
        } else {
            if (eval_cascade_1b(W, fb, k64)) return WDL_WIN;
            if (clb) return WDL_DRAW;
            return eval_cascade_1b(L, fb, k64) ? WDL_LOSS : WDL_DRAW;
        }
    };

    auto eval_btm_direct = [&](const Position& pos) noexcept -> uint8_t {
        bool clb = false;
        uint8_t r = eval_boundaries_and_caps<Pawnless>(pos, reg, clb, &sub_cache, fathom_ptr ? &fathom_fallback_3val : nullptr, fathom_ptr);
        if (r != WDL_ABSTAIN) return r;
        Position cp; int ai; uint64_t k64; uint16_t fb[MAX_FEAT];
        canonicalize_for_nn(sc, pos, cp, ai, k64);
        extract_features(sc, cp, ai, clb, fb);
        return eval_cascade_3v(B, fb, k64);
    };

    auto eval_sym6p = [&](const Position& pos) noexcept -> uint8_t {
        if (pos.white_to_move) return eval_wtm_direct(pos);
        Position d = flip_color_dual(pos);
        return eval_wtm_direct(d);
    };

    // Mode A: Compact 1-ply BTM fallback (works for BOTH pawnless and pawnful + EP!)
    auto eval_mode_A = [&](const Position& pos) noexcept -> uint8_t {
        if (is_sym6p) return eval_sym6p(pos);
        if (pos.white_to_move) return eval_wtm_direct(pos);
        bool clb = false;
        uint8_t r = eval_boundaries_and_caps<Pawnless>(pos, reg, clb, &sub_cache, fathom_ptr ? &fathom_fallback_3val : nullptr, fathom_ptr);
        if (r != WDL_ABSTAIN) return r;
        Position cp; int ai; uint64_t k64; uint16_t fb[MAX_FEAT]; int32_t il[4];
        canonicalize_for_nn(sc, pos, cp, ai, k64);
        extract_features(sc, cp, ai, clb, fb);
        B.gate.forward_int(fb, il); uint8_t bp, b2; int32_t bm, bm23, bwg; decode_int3(il, bp, b2, bm, bm23, bwg);
        if (bm > B.gth_i) {
            uint8_t alt = 0;
            if (B.gout.lookup(k64, alt)) return static_cast<uint8_t>((bp + 1u + alt) % 3u);
            return bp;
        }
        uint8_t dummy = 0;
        const bool cert_nw = (bwg < -B.nw_th_i) && !B.nw_fn.lookup(k64, dummy);
        uint8_t best = clb ? WDL_DRAW : WDL_LOSS;
        if (cert_nw && best == WDL_DRAW) return WDL_DRAW;

        const auto& bb = BB();
        uint64_t occ = 0ULL;
        for (int i = 0; i < pos.n_pieces; ++i) occ |= bit(pos.sq[i]);
        const int wksq = pos.sq[0], bksq = pos.sq[1];

        auto try_quiet_piece = [&](int idx, uint64_t m) noexcept -> bool {
            const int from = pos.sq[idx];
            while (m) {
                int to = pop_lsb(m);
                uint64_t cocc = (occ ^ bit(from)) | bit(to);
                Position ch = pos;
                ch.sq[idx] = static_cast<uint8_t>(to);
                ch.white_to_move = true;
                ch.ep_sq = NO_EP;
                if (!detail::king_safe_after_move(ch, BLACK, cocc)) continue;
                uint8_t w = static_cast<uint8_t>(2u - eval_wtm_direct(ch));
                if (w > best) {
                    best = w;
                    if (best == WDL_WIN || (cert_nw && best == WDL_DRAW)) return true;
                }
            }
            return false;
        };

        // 1. Non-king Black pieces first (ordered checks -> non-checks), plus Black pawn quiet pushes (non-promo)
        for (int i = 2; i < pos.n_pieces; ++i) {
            if (is_white_piece(pos.piece[i])) continue;
            PieceType pt = piece_type(pos.piece[i]);
            if constexpr (!Pawnless) {
                if (pt == PT_PAWN) {
                    const int from = pos.sq[i];
                    const int to1 = from - 8;
                    // Rank 0 promotions already checked in eval_boundaries_and_caps!
                    if (to1 >= 8 && !(occ & bit(to1))) {
                        uint64_t cocc1 = (occ ^ bit(from)) | bit(to1);
                        Position ch1 = pos;
                        ch1.sq[i] = static_cast<uint8_t>(to1);
                        ch1.white_to_move = true;
                        ch1.ep_sq = NO_EP;
                        if (detail::king_safe_after_move(ch1, BLACK, cocc1)) {
                            uint8_t w = static_cast<uint8_t>(2u - eval_wtm_direct(ch1));
                            if (w > best) {
                                best = w;
                                if (best == WDL_WIN || (cert_nw && best == WDL_DRAW)) return best;
                            }
                        }
                        if (sq_rank(from) == 6) {
                            const int to2 = from - 16;
                            if (!(occ & bit(to2))) {
                                uint64_t cocc2 = (occ ^ bit(from)) | bit(to2);
                                Position ch2 = pos;
                                ch2.sq[i] = static_cast<uint8_t>(to2);
                                ch2.white_to_move = true;
                                if (detail::king_safe_after_move(ch2, BLACK, cocc2)) {
                                    detail::finalize_double_push_ep(ch2, static_cast<int8_t>(to1), cocc2);
                                    uint8_t w = static_cast<uint8_t>(2u - eval_wtm_direct(ch2));
                                    if (w > best) {
                                        best = w;
                                        if (best == WDL_WIN || (cert_nw && best == WDL_DRAW)) return best;
                                    }
                                }
                            }
                        }
                    }
                    continue;
                }
            }
            uint64_t qm = bb.piece_attacks(pos.piece[i], pos.sq[i], occ) & ~occ;
            uint64_t chk_mask = bb.piece_attacks(pos.piece[i], wksq, occ ^ bit(pos.sq[i]));
            if (try_quiet_piece(i, qm & chk_mask)) return best;
            if (try_quiet_piece(i, qm & ~chk_mask)) return best;
        }
        // 2. Black king quiet moves last
        try_quiet_piece(1, bb.king[bksq] & ~occ);
        return best;
    };

    auto eval_mode_B = [&](const Position& pos) noexcept -> uint8_t {
        if (is_sym6p) return eval_sym6p(pos);
        return pos.white_to_move ? eval_wtm_direct(pos) : eval_btm_direct(pos);
    };

    // Fused Mode A + Mode B evaluator: avoids duplicating boundaries, canonicalization,
    // feature extraction, and WTM/BTM-Gate forward passes during exhaustive verification!
    auto eval_both_modes = [&](const Position& pos, uint8_t& outA, uint8_t& outB) noexcept {
        if (is_sym6p) {
            uint8_t r = eval_sym6p(pos);
            outA = r; outB = r;
            return;
        }
        if (pos.white_to_move) {
            uint8_t r = eval_wtm_direct(pos);
            outA = r; outB = r;
            return;
        }
        if (!do_mode_b) {
            outA = eval_mode_A(pos);
            outB = outA;
            return;
        }
        bool clb = false;
        uint8_t r = eval_boundaries_and_caps<Pawnless>(pos, reg, clb, &sub_cache, fathom_ptr ? &fathom_fallback_3val : nullptr, fathom_ptr);
        if (r != WDL_ABSTAIN) {
            outA = r; outB = r;
            return;
        }
        Position cp; int ai; uint64_t k64; uint16_t fb[MAX_FEAT]; int32_t il[4];
        canonicalize_for_nn(sc, pos, cp, ai, k64);
        extract_features(sc, cp, ai, clb, fb);
        B.gate.forward_int(fb, il);
        uint8_t bp, b2; int32_t bm, bm23, bwg; decode_int3(il, bp, b2, bm, bm23, bwg);
        if (bm > B.gth_i) {
            uint8_t alt = 0;
            uint8_t res = B.gout.lookup(k64, alt) ? static_cast<uint8_t>((bp + 1u + alt) % 3u) : bp;
            outA = res; outB = res;
            return;
        }
        // Hard BTM (~33%): reuse already-computed fb/k64 for Mode B; Mode A runs 1-ply fallback verbatim.
        outB = eval_cascade_3v(B, fb, k64);
        outA = eval_mode_A(pos);
    };

    // Exhaustive full-domain verification + symmetry checks (double-buffered fread overlaps I/O with OpenMP)!
    fseek(fp_pos, 32, SEEK_SET);
    fseek(fp_wdl, 24, SEEK_SET);
    uint64_t errA = 0, errB = 0, errSym = 0, checked_sym = 0;
    std::vector<Position> bw, bb_vec, bm_vec;
    bw.reserve(100000); bb_vec.reserve(100000); bm_vec.reserve(100000);

    if (cfg.bench_only && loaded_from_bin) {
        const size_t N = 100000;
        const uint64_t stride = std::max<uint64_t>(1, total_can / (N * 2));
        for (size_t i = 0; i < N * 4 && (bw.size() < N || bb_vec.size() < N || bm_vec.size() < N); ++i) {
            uint64_t idx = (i * stride) % total_can;
            fseek(fp_pos, 32 + idx * 8, SEEK_SET);
            uint64_t k64 = 0;
            if (fread(&k64, 8, 1, fp_pos) != 1) break;
            Position p = unpack_position_key(k64, mc.piece, mc.n_pieces);
            if constexpr (Pawnless) {
                int sym = static_cast<int>(i & 7);
                for (int k = 0; k < p.n_pieces; ++k) p.sq[k] = SYM().d8[sym][p.sq[k]];
            } else if (i & 1) {
                for (int k = 0; k < p.n_pieces; ++k) p.sq[k] ^= 7u;
                if (p.ep_sq >= 0 && p.ep_sq < 64) p.ep_sq ^= 7;
            }
            if (p.white_to_move && bw.size() < N) bw.push_back(p);
            if (is_sym6p && bb_vec.size() < N) bb_vec.push_back(flip_color_dual(p));
            else if (!p.white_to_move && bb_vec.size() < N) bb_vec.push_back(p);
            if (bm_vec.size() < N) bm_vec.push_back((is_sym6p && (bm_vec.size() & 1)) ? flip_color_dual(p) : p);
        }
        fclose(fp_pos); fclose(fp_wdl);
    } else {
    std::vector<uint64_t> pos_buf2(CHUNK);
    std::vector<uint8_t> wdl_buf2(CHUNK);
    std::vector<uint64_t>* pbuf[2] = {&pos_buf, &pos_buf2};
    std::vector<uint8_t>* wbuf[2] = {&wdl_buf, &wdl_buf2};
    auto read_chunk = [&](int slot, size_t cnt, bool& ok) {
        ok = (fread(pbuf[slot]->data(), 8, cnt, fp_pos) == cnt &&
              fread(wbuf[slot]->data(), 1, cnt, fp_wdl) == cnt);
    };

    auto tv0 = std::chrono::steady_clock::now();
    int cur = 0;
    size_t cur_cnt = static_cast<size_t>(std::min<uint64_t>(CHUNK, total_can));
    bool io_ok = true;
    if (cur_cnt > 0) read_chunk(cur, cur_cnt, io_ok);
    if (!io_ok) return 1;

    for (uint64_t off = 0; off < total_can; ) {
        const size_t cnt = cur_cnt;
        const uint64_t next_off = off + cnt;
        const size_t next_cnt = (next_off < total_can) ? static_cast<size_t>(std::min<uint64_t>(CHUNK, total_can - next_off)) : 0;
        const int nxt = cur ^ 1;
        bool next_ok = true;
        std::thread reader;
        if (next_cnt > 0) {
            reader = std::thread([&]() { read_chunk(nxt, next_cnt, next_ok); });
        }

        const auto& cp_buf = *pbuf[cur];
        const auto& cw_buf = *wbuf[cur];
        uint64_t la = 0, lb = 0, ls = 0, lcs = 0;
        #pragma omp parallel reduction(+:la,lb,ls,lcs)
        {
            #pragma omp for schedule(dynamic, 4096)
            for (size_t i = 0; i < cnt; ++i) {
                Position p = unpack_position_key(cp_buf[i], mc.piece, mc.n_pieces);
                uint8_t tr = cw_buf[i];
                uint8_t pA = 0, pB = 0;
                eval_both_modes(p, pA, pB);
                if (pA != tr) la++;
                if (do_mode_b && pB != tr) lb++;
                if (((off + i) & 15ULL) == 0) {
                    lcs++;
                    Position sp = p;
                    if constexpr (Pawnless) {
                        int sym = static_cast<int>(((off + i) >> 4) & 7ULL);
                        for (int k = 0; k < sp.n_pieces; ++k) sp.sq[k] = SYM().d8[sym][sp.sq[k]];
                        if (is_sym6p && (((off + i) >> 7) & 1ULL)) {
                            sp = flip_color_dual(sp); // verifies BTM color-dual!
                        }
                    } else {
                        if (((off + i) >> 4) & 1ULL) {
                            for (int k = 0; k < sp.n_pieces; ++k) sp.sq[k] ^= 7u;
                            if (sp.ep_sq >= 0 && sp.ep_sq < 64) sp.ep_sq ^= 7;
                        }
                    }
                    // Swap identical pieces to test unordered piece input invariance!
                    for (int k = 2; k + 1 < sp.n_pieces; ++k) {
                        if (sp.piece[k] == sp.piece[k + 1]) { std::swap(sp.sq[k], sp.sq[k + 1]); break; }
                    }
                    uint8_t sA = 0, sB = 0;
                    eval_both_modes(sp, sA, sB);
                    if (sA != tr || (do_mode_b && sB != tr)) ls++;
                }
            }
        }
        errA += la; errB += lb; errSym += ls; checked_sym += lcs;
        const size_t stride = std::max<size_t>(1, total_can / 350000);
        for (size_t i = 0; i < cnt && (bw.size() < 100000 || bb_vec.size() < 100000 || bm_vec.size() < 100000); i += stride) {
            Position p = unpack_position_key(cp_buf[i], mc.piece, mc.n_pieces);
            if constexpr (Pawnless) {
                int sym = static_cast<int>((off + i) & 7ULL);
                for (int k = 0; k < p.n_pieces; ++k) p.sq[k] = SYM().d8[sym][p.sq[k]];
            } else {
                if ((off + i) & 1ULL) {
                    for (int k = 0; k < p.n_pieces; ++k) p.sq[k] ^= 7u;
                    if (p.ep_sq >= 0 && p.ep_sq < 64) p.ep_sq ^= 7;
                }
            }
            if (p.white_to_move && bw.size() < 100000) bw.push_back(p);
            if (is_sym6p && bb_vec.size() < 100000) bb_vec.push_back(flip_color_dual(p));
            else if (!p.white_to_move && bb_vec.size() < 100000) bb_vec.push_back(p);
            if (bm_vec.size() < 100000) bm_vec.push_back((is_sym6p && (bm_vec.size() & 1)) ? flip_color_dual(p) : p);
        }
        if (reader.joinable()) {
            reader.join();
            if (!next_ok) return 1;
        }
        cur = nxt;
        cur_cnt = next_cnt;
        off = next_off;
    }
    fclose(fp_pos); fclose(fp_wdl);

    printf("\n=== EXHAUSTIVE %llu CANONICAL + %llu SYM/DUAL VERIFICATION (%.2fs) ===\n",
           (unsigned long long)total_can, (unsigned long long)checked_sym,
           std::chrono::duration<double>(std::chrono::steady_clock::now() - tv0).count());
    printf("  Mode A errors: %llu | Mode B errors: %llu | Sym/Swap/Dual errors: %llu\n",
           (unsigned long long)errA, (unsigned long long)errB, (unsigned long long)errSym);
    } // end else (!bench_only)

    if (!cfg.save_bin.empty() && errA == 0 && errB == 0 && errSym == 0) {
        auto write_nndec = [&](const std::string& path, bool include_mode_b) {
            FILE* fb = fopen(path.c_str(), "wb");
            if (!fb) { perror("open save-bin"); return; }
            uint8_t bflags = (is_split1b ? 1u : 0u) | (!is_sym6p ? 2u : 0u) | (include_mode_b ? 4u : 0u);
            fwrite("NNDEC001", 1, 8, fb);
            fwrite(&bflags, 1, 1, fb);
            W.write_bin(fb, false);
            if (is_split1b) L.write_bin(fb, false);
            if (!is_sym6p) B.write_bin(fb, !include_mode_b);
            long fsz = ftell(fb);
            fclose(fb);
            printf("  Saved standalone binary: %s (%ld B / %.1f KB)\n", path.c_str(), fsz, fsz / 1024.0);
        };
        if (is_sym6p) {
            write_nndec(cfg.save_bin + ".nndec", false);
        } else {
            write_nndec(cfg.save_bin + "_modeA.nndec", false);
            if (do_mode_b) write_nndec(cfg.save_bin + "_modeB.nndec", true);
        }
    }

    if (!cfg.skip_bench) {
        auto run_b = [&](const char* nm, const std::vector<Position>& v, auto&& fn) {
            if (v.empty()) return;
            volatile uint64_t sink = 0;
            size_t warm = std::min<size_t>(5000, v.size());
            for (size_t i = 0; i < warm; ++i) sink += fn(v[i]);
            auto tb0 = std::chrono::steady_clock::now();
            for (const auto& p : v) sink += fn(p);
            double mean = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - tb0).count() / v.size();
            size_t ns = std::min<size_t>(50000, v.size());
            std::vector<double> ls(ns);
            for (size_t i = 0; i < ns; ++i) {
                auto a = std::chrono::steady_clock::now();
                sink += fn(v[i]);
                ls[i] = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - a).count();
            }
            std::sort(ls.begin(), ls.end());
            printf("  %-14s: mean=%7.1f ns | p50=%6.0f ns | p95=%6.0f ns | p99=%7.0f ns (sink=%llu)\n",
                   nm, mean, ls[ns*50/100], ls[ns*95/100], ls[ns*99/100], (unsigned long long)sink);
        };

        printf("\n=== TRUE SINGLE-THREAD INT-AVX2 LATENCY ===\n");
        if (is_sym6p) {
            run_b("Sym6p WTM",   bw,     eval_sym6p);
            run_b("Sym6p BTM",   bb_vec, eval_sym6p);
            run_b("Sym6p MIXED", bm_vec, eval_sym6p);
            // Stage breakdown on bw (WTM)
            double t_cap = 0, t_feat = 0, t_gate = 0, t_spec = 0, t_rib = 0;
            size_t n_q = 0, n_sp = 0, n_rb = 0;
            volatile uint64_t psink = 0;
            for (size_t i = 0; i < std::min<size_t>(50000, bw.size()); ++i) {
                const auto& pos = bw[i];
                bool clb = false;
                auto a0 = std::chrono::steady_clock::now();
                uint8_t r = eval_boundaries_and_caps<Pawnless>(pos, reg, clb, &sub_cache, fathom_ptr ? &fathom_fallback_3val : nullptr, fathom_ptr);
                auto a1 = std::chrono::steady_clock::now();
                t_cap += std::chrono::duration<double, std::nano>(a1 - a0).count();
                if (r != WDL_ABSTAIN) { psink += r; continue; }
                n_q++;
                Position cp; int ai; uint64_t k64; uint16_t fb[MAX_FEAT]; int32_t il[4];
                canonicalize_for_nn(sc, pos, cp, ai, k64);
                extract_features(sc, cp, ai, clb, fb);
                auto a2 = std::chrono::steady_clock::now();
                t_feat += std::chrono::duration<double, std::nano>(a2 - a1).count();
                W.gate.forward_int(fb, il); uint8_t gp, g2; int32_t gm, gm23, gwg; decode_int3(il, gp, g2, gm, gm23, gwg);
                uint8_t alt = 0;
                if (gm > W.gth_i) { psink += W.gout.lookup(k64, alt) ? ((gp + 1u + alt) % 3u) : gp; }
                auto a3 = std::chrono::steady_clock::now();
                t_gate += std::chrono::duration<double, std::nano>(a3 - a2).count();
                if (gm > W.gth_i) continue;
                n_sp++;
                W.spec.forward_int(fb, il); uint8_t sp, s2; int32_t sm, sm23, swg; decode_int3(il, sp, s2, sm, sm23, swg);
                auto a4 = std::chrono::steady_clock::now();
                t_spec += std::chrono::duration<double, std::nano>(a4 - a3).count();
                if (W.sth_i > 0 && sm <= W.sth_i) {
                    n_rb++;
                    uint8_t d = 0;
                    psink += (W.top3_out.count && sm23 <= W.top3_m23_max && W.top3_out.lookup(k64, d)) ? (3u - sp - s2) : (W.rib.query(k64) ? s2 : sp);
                } else {
                    psink += W.sout.lookup(k64, alt) ? ((sp + 1u + alt) % 3u) : sp;
                }
                auto a5 = std::chrono::steady_clock::now();
                t_rib += std::chrono::duration<double, std::nano>(a5 - a4).count();
            }
            size_t nt = std::min<size_t>(50000, bw.size());
            printf("  [Stage Breakdown / query] caps=%.0fns | feat=%.0fns (%.0fns/q) | gate=%.0fns (%.0fns/q) | spec=%.0fns (%.0fns/sp, %.1f%%) | rib/out=%.0fns (rb=%.1f%%, sink=%llu)\n",
                   t_cap/nt, t_feat/nt, n_q ? t_feat/n_q : 0.0, t_gate/nt, n_q ? t_gate/n_q : 0.0,
                   t_spec/nt, n_sp ? t_spec/n_sp : 0.0, 100.0*n_sp/nt, t_rib/nt, 100.0*n_rb/nt, (unsigned long long)psink);
        } else {
            run_b("ModeA WTM",   bw,     eval_mode_A);
            run_b("ModeA BTM",   bb_vec, eval_mode_A);
            run_b("ModeA MIXED", bm_vec, eval_mode_A);
            if (do_mode_b) {
                run_b("ModeB WTM",   bw,     eval_mode_B);
                run_b("ModeB BTM",   bb_vec, eval_mode_B);
                run_b("ModeB MIXED", bm_vec, eval_mode_B);
            }
        }
    }
    return (errA || errB || errSym) ? 1 : 0;
}

int main(int argc, char** argv) {
    Config cfg;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--material" && i + 1 < argc) cfg.material = argv[++i];
        else if (a == "--cache" && i + 1 < argc) cfg.cache_prefix = argv[++i];
        else if (a == "--tables" && i + 1 < argc) cfg.tables_dir = argv[++i];
        else if (a == "--wdl-dir" && i + 1 < argc) cfg.wdl_dir = argv[++i];
        else if (a == "--mode" && i + 1 < argc) cfg.mode = argv[++i];
        else if (a == "--wtm-prefix" && i + 1 < argc) cfg.wtm_prefix = argv[++i];
        else if (a == "--loss-prefix" && i + 1 < argc) cfg.loss_prefix = argv[++i];
        else if (a == "--btm-prefix" && i + 1 < argc) cfg.btm_prefix = argv[++i];
        else if (a == "--wtm-gate-th" && i + 1 < argc) cfg.wtm_gate_th = std::stod(argv[++i]);
        else if (a == "--loss-gate-th" && i + 1 < argc) cfg.loss_gate_th = std::stod(argv[++i]);
        else if (a == "--btm-gate-th" && i + 1 < argc) cfg.btm_gate_th = std::stod(argv[++i]);
        else if (a == "--btm-nowin-th" && i + 1 < argc) cfg.btm_nowin_th = std::stod(argv[++i]);
        else if (a == "--no-mode-b") cfg.no_mode_b = true;
        else if (a == "--skip-bench") cfg.skip_bench = true;
        else if (a == "--bench-only") cfg.bench_only = true;
        else if (a == "--save-bin" && i + 1 < argc) cfg.save_bin = argv[++i];
        else if (a == "--load-bin" && i + 1 < argc) cfg.load_bin = argv[++i];
    }
    if (cfg.material.empty() || (cfg.wtm_prefix.empty() && cfg.load_bin.empty())) {
        puts("Usage: pack_nndec --material MAT --mode {3val|split1b|sym6p|gateonly} [--wtm-prefix P] [--loss-prefix P] [--btm-prefix P] [--save-bin PREFIX] [--load-bin FILE.nndec] [--bench-only]");
        return 1;
    }
    if (cfg.cache_prefix.empty()) cfg.cache_prefix = "cache/" + cfg.material;

    MaterialClass mc;
    if (!MaterialClass::parse(cfg.material, mc)) { fprintf(stderr, "Bad material %s\n", cfg.material.c_str()); return 1; }
    FeatureSchema sc = FeatureSchema::build(mc, false, true, true); // feat_fast=true!

    nadir::InitOptions tb_opts;
    tb_opts.load_rule50 = false;
    tb_opts.allow_partial_5p = true;
    nadir::Tablebase tb;
    if (!tb.init(cfg.tables_dir, tb_opts)) {
        fprintf(stderr, "Tablebase init failed (%s)\n", cfg.tables_dir.c_str()); return 1;
    }
    const EndgameRegistry& reg = tb.registry();
    FathomOracle fathom;
    const FathomOracle* fathom_ptr = nullptr;
    if (!cfg.wdl_dir.empty()) {
        if (!fathom.init(cfg.wdl_dir, WdlMode::UNBOUNDED)) {
            fprintf(stderr, "Fathom init failed for %s\n", cfg.wdl_dir.c_str()); return 1;
        }
        fathom_ptr = &fathom;
    }

    if (mc.has_pawns) return run_verifier<false>(cfg, mc, sc, reg, fathom_ptr);
    else              return run_verifier<true>(cfg, mc, sc, reg, fathom_ptr);
}

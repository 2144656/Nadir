#include "nndec_decoder.hpp"

#include <cstdio>
#include <cstring>

namespace gnn {

using namespace syz;

bool TurnCascade::read_bin_v1(FILE* f) {
    uint8_t flags = 0;
    int32_t meta[5] = {};
    if (std::fread(&flags, 1, 1, f) != 1 || std::fread(meta, 4, 5, f) != 5) return false;
    has_mid = false;
    has_spec = (flags & 1u) != 0;
    gate_only = (flags & 2u) != 0;
    out_dim = meta[0];
    gth_i = meta[1];
    mth_i = 0;
    sth_i = meta[2];
    nw_th_i = meta[3];
    top3_m23_max = meta[4];
    if (!gate.read_bin(f) || !gout.read_bin(f)) return false;
    if (gate_only) return nw_fn.read_bin(f);
    if (has_spec && !spec.read_bin(f)) return false;
    return rib.read_bin(f) && top3_out.read_bin(f) && sout.read_bin(f) && nw_fn.read_bin(f);
}

bool TurnCascade::read_bin_v2(FILE* f) {
    uint8_t flags = 0;
    int32_t meta[6] = {};
    if (std::fread(&flags, 1, 1, f) != 1 || std::fread(meta, 4, 6, f) != 6) return false;
    has_spec = (flags & 1u) != 0;
    gate_only = (flags & 2u) != 0;
    has_mid = (flags & 4u) != 0;
    out_dim = meta[0];
    gth_i = meta[1];
    mth_i = meta[2];
    sth_i = meta[3];
    nw_th_i = meta[4];
    top3_m23_max = meta[5];
    if (!gate.read_bin(f) || !gout.read_bin(f)) return false;
    if (gate_only) return nw_fn.read_bin(f);
    if (has_mid && (!mid.read_bin(f) || !mout.read_bin(f))) return false;
    if (has_spec && !spec.read_bin(f)) return false;
    return rib.read_bin(f) && top3_out.read_bin(f) && sout.read_bin(f) && nw_fn.read_bin(f);
}

uint8_t TurnCascade::eval_3v(const uint16_t* fb, uint64_t k64) const noexcept {
    int32_t il[8] = {};
    gate.forward_int(fb, il);
    uint8_t gp = 0, g2 = 0;
    int32_t gm = 0, gm23 = 0, gwg = 0;
    decode_int3(il, gp, g2, gm, gm23, gwg);

    if (!has_mid && !has_spec) {
        if (sth_i > 0 && gm <= sth_i) {
            uint8_t dummy = 0;
            if (top3_out.count && gm23 <= top3_m23_max && top3_out.lookup(k64, dummy))
                return static_cast<uint8_t>(3u - gp - g2);
            return rib.query(k64) ? g2 : gp;
        }
        uint8_t alt = 0;
        if (sout.lookup(k64, alt)) return static_cast<uint8_t>((gp + 1u + alt) % 3u);
        return gp;
    }

    if (gm > gth_i) {
        uint8_t alt = 0;
        if (gout.lookup(k64, alt)) return static_cast<uint8_t>((gp + 1u + alt) % 3u);
        return gp;
    }

    if (has_mid) {
        mid.forward_int(fb, il);
        uint8_t mp = 0, m2 = 0;
        int32_t mm = 0, mm23 = 0, mwg = 0;
        decode_int3(il, mp, m2, mm, mm23, mwg);
        if (!has_spec) {
            if (sth_i > 0 && mm <= sth_i) {
                uint8_t dummy = 0;
                if (top3_out.count && mm23 <= top3_m23_max && top3_out.lookup(k64, dummy))
                    return static_cast<uint8_t>(3u - mp - m2);
                return rib.query(k64) ? m2 : mp;
            }
            uint8_t alt = 0;
            if (sout.lookup(k64, alt)) return static_cast<uint8_t>((mp + 1u + alt) % 3u);
            return mp;
        }
        if (mm > mth_i) {
            uint8_t alt = 0;
            if (mout.lookup(k64, alt)) return static_cast<uint8_t>((mp + 1u + alt) % 3u);
            return mp;
        }
    }

    spec.forward_int(fb, il);
    uint8_t sp = 0, s2 = 0;
    int32_t sm = 0, sm23 = 0, swg = 0;
    decode_int3(il, sp, s2, sm, sm23, swg);
    if (sth_i > 0 && sm <= sth_i) {
        uint8_t dummy = 0;
        if (top3_out.count && sm23 <= top3_m23_max && top3_out.lookup(k64, dummy))
            return static_cast<uint8_t>(3u - sp - s2);
        return rib.query(k64) ? s2 : sp;
    }
    uint8_t alt = 0;
    if (sout.lookup(k64, alt)) return static_cast<uint8_t>((sp + 1u + alt) % 3u);
    return sp;
}

uint8_t TurnCascade::eval_1b(const uint16_t* fb, uint64_t k64) const noexcept {
    int32_t il[8] = {};
    gate.forward_int(fb, il);
    uint8_t gp = 0;
    int32_t gm = 0;
    decode_int1(il, gp, gm);

    if (!has_mid && !has_spec) {
        if (sth_i > 0 && gm <= sth_i) return rib.query(k64);
        uint8_t dummy = 0;
        if (sout.lookup(k64, dummy)) gp ^= 1u;
        return gp;
    }
    if (gm > gth_i) {
        uint8_t dummy = 0;
        if (gout.lookup(k64, dummy)) gp ^= 1u;
        return gp;
    }
    if (has_mid) {
        mid.forward_int(fb, il);
        uint8_t mp = 0;
        int32_t mm = 0;
        decode_int1(il, mp, mm);
        if (!has_spec) {
            if (sth_i > 0 && mm <= sth_i) return rib.query(k64);
            uint8_t dummy = 0;
            if (sout.lookup(k64, dummy)) mp ^= 1u;
            return mp;
        }
        if (mm > mth_i) {
            uint8_t dummy = 0;
            if (mout.lookup(k64, dummy)) mp ^= 1u;
            return mp;
        }
    }
    spec.forward_int(fb, il);
    uint8_t sp = 0;
    int32_t sm = 0;
    decode_int1(il, sp, sm);
    if (sth_i > 0 && sm <= sth_i) return rib.query(k64);
    uint8_t dummy = 0;
    if (sout.lookup(k64, dummy)) sp ^= 1u;
    return sp;
}

bool NNDecModel::read_stream(const std::string& mat_name, FILE* f) {
    if (!MaterialClass::parse(mat_name, mc)) return false;
    sc = FeatureSchema::build(mc, /*inc_turn=*/false, /*use_v2=*/true, /*use_fast=*/true);

    char magic[8] = {};
    uint8_t bflags = 0;
    if (std::fread(magic, 1, 8, f) != 8 || std::fread(&bflags, 1, 1, f) != 1) return false;
    if (std::memcmp(magic, "NNDEC3S1", 8) == 0) {
        is_v2 = true;
    } else if (std::memcmp(magic, "NNDEC001", 8) == 0) {
        is_v2 = false;
    } else {
        return false;
    }

    has_L = (bflags & 1u) != 0;
    has_B = (bflags & 2u) != 0;
    do_mode_b = (bflags & 4u) != 0;

    auto rd = [&](TurnCascade& T) { return is_v2 ? T.read_bin_v2(f) : T.read_bin_v1(f); };
    if (!rd(W)) return false;
    if (has_L && !rd(L)) return false;
    if (has_B && !rd(B)) return false;

    if (W.gate.K != sc.n_feat || W.gate.V != sc.total_V) return false;
    if (has_L && (L.gate.K != sc.n_feat || L.gate.V != sc.total_V)) return false;
    if (has_B && (B.gate.K != sc.n_feat || B.gate.V != sc.total_V)) return false;
    return true;
}

bool NNDecModel::load_file(const std::string& mat_name, const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    if (std::fseek(f, 0, SEEK_END) == 0) {
        long long sz = std::ftell(f);
        if (sz > 0) file_bytes = static_cast<size_t>(sz);
        std::fseek(f, 0, SEEK_SET);
    }
    bool ok = read_stream(mat_name, f);
    std::fclose(f);
    return ok;
}

template <typename EvalNoEpFn>
static inline uint8_t eval_ep_3val(const Position& pos,
                                   const EndgameRegistry& reg,
                                   const SubDecoderCache& sub_cache,
                                   const EvalNoEpFn& eval_no_ep) noexcept {
    const auto& bb = BB();
    const Color stm = pos.white_to_move ? WHITE : BLACK;
    const Color opp = pos.white_to_move ? BLACK : WHITE;
    uint64_t occ = 0ULL;
    for (int i = 0; i < pos.n_pieces; ++i) occ |= bit(pos.sq[i]);

    int best_ep = -1;
    const int cap_sq = (stm == WHITE) ? (pos.ep_sq - 8) : (pos.ep_sq + 8);
    int cap_idx = -1;
    if (pos.ep_sq >= 0 && pos.ep_sq < 64 && sq_rank(pos.ep_sq) == (stm == WHITE ? 5 : 2)) {
        const uint8_t opp_pawn = make_piece(opp, PT_PAWN);
        for (int k = 2; k < pos.n_pieces; ++k) {
            if (pos.sq[k] == cap_sq && pos.piece[k] == opp_pawn) { cap_idx = k; break; }
        }
    }
    if (cap_idx >= 0) {
        const uint8_t stm_pawn = make_piece(stm, PT_PAWN);
        for (int idx = 2; idx < pos.n_pieces; ++idx) {
            if (pos.piece[idx] != stm_pawn) continue;
            if (!(bb.pawn_att[stm][pos.sq[idx]] & bit(pos.ep_sq))) continue;
            uint64_t child_occ = (occ ^ bit(pos.sq[idx]) ^ bit(cap_sq)) | bit(pos.ep_sq);
            Position ch = pos;
            ch.sq[idx] = static_cast<uint8_t>(pos.ep_sq);
            for (int k = cap_idx + 1; k < ch.n_pieces; ++k) {
                ch.sq[k - 1] = ch.sq[k];
                ch.piece[k - 1] = ch.piece[k];
            }
            --ch.n_pieces;
            ch.white_to_move = !pos.white_to_move;
            ch.ep_sq = NO_EP;
            if (detail::king_safe_after_move(ch, stm, child_occ)) {
                normalize_piece_order(ch);
                int w = 2 - static_cast<int>(eval_sub_any(ch, reg, nullptr, nullptr, &sub_cache));
                if (w == WDL_WIN) return WDL_WIN;
                if (w > best_ep) best_ep = w;
            }
        }
    }
    Position q = pos;
    q.ep_sq = NO_EP;
    if (best_ep >= 0) {
        int n_non_ep = 0;
        for_each_legal_move<false>(q, [](const MoveInfo&) noexcept { return false; }, &n_non_ep);
        if (n_non_ep == 0) return static_cast<uint8_t>(best_ep);
    }
    uint8_t no_ep_v = eval_no_ep(q);
    return static_cast<uint8_t>(best_ep > static_cast<int>(no_ep_v) ? best_ep : no_ep_v);
}

template <bool Pawnless>
static inline uint8_t eval_wtm_impl(const NNDecModel& m, const Position& pos,
                                    const EndgameRegistry& reg,
                                    const SubDecoderCache& sub_cache) noexcept {
    if constexpr (!Pawnless) {
        if (pos.ep_sq != NO_EP) {
            return eval_ep_3val(pos, reg, sub_cache, [&](const Position& q) noexcept {
                return eval_wtm_impl<false>(m, q, reg, sub_cache);
            });
        }
    }
    bool clb = false;
    uint8_t r = eval_boundaries_and_caps<Pawnless>(pos, reg, clb, &sub_cache);
    if (r != WDL_ABSTAIN) return r;
    Position cp;
    int ai = 0;
    uint64_t k64 = 0;
    uint16_t fb[MAX_FEAT];
    canonicalize_for_nn(m.sc, pos, cp, ai, k64);
    extract_features(m.sc, cp, ai, clb, fb);
    if (!m.has_L) return m.W.eval_3v(fb, k64);
    if (m.W.eval_1b(fb, k64)) return WDL_WIN;
    if (clb) return WDL_DRAW;
    return m.L.eval_1b(fb, k64) ? WDL_LOSS : WDL_DRAW;
}

template <bool Pawnless>
static inline uint8_t eval_btm_modeA_fallback(const NNDecModel& m, const Position& pos,
                                              const EndgameRegistry& reg,
                                              const SubDecoderCache& sub_cache,
                                              uint8_t best, bool cert_nw) noexcept {
    const auto& bb = BB();
    uint64_t occ = 0ULL;
    for (int i = 0; i < pos.n_pieces; ++i) occ |= bit(pos.sq[i]);
    const int wksq = pos.sq[0], bksq = pos.sq[1];

    auto try_quiet_piece = [&](int idx, uint64_t mask) noexcept -> bool {
        const int from = pos.sq[idx];
        while (mask) {
            int to = pop_lsb(mask);
            uint64_t cocc = (occ ^ bit(from)) | bit(to);
            Position ch = pos;
            ch.sq[idx] = static_cast<uint8_t>(to);
            ch.white_to_move = true;
            ch.ep_sq = NO_EP;
            if (!detail::king_safe_after_move(ch, BLACK, cocc)) continue;
            uint8_t w = static_cast<uint8_t>(2u - eval_wtm_impl<Pawnless>(m, ch, reg, sub_cache));
            if (w > best) {
                best = w;
                if (best == WDL_WIN || (cert_nw && best == WDL_DRAW)) return true;
            }
        }
        return false;
    };

    for (int i = 2; i < pos.n_pieces; ++i) {
        if (is_white_piece(pos.piece[i])) continue;
        PieceType pt = piece_type(pos.piece[i]);
        if constexpr (!Pawnless) {
            if (pt == PT_PAWN) {
                const int from = pos.sq[i];
                const int to1 = from - 8;
                if (to1 >= 8 && !(occ & bit(to1))) {
                    uint64_t cocc1 = (occ ^ bit(from)) | bit(to1);
                    Position ch1 = pos;
                    ch1.sq[i] = static_cast<uint8_t>(to1);
                    ch1.white_to_move = true;
                    ch1.ep_sq = NO_EP;
                    if (detail::king_safe_after_move(ch1, BLACK, cocc1)) {
                        uint8_t w = static_cast<uint8_t>(2u - eval_wtm_impl<Pawnless>(m, ch1, reg, sub_cache));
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
                            ch2.ep_sq = NO_EP;
                            if (detail::king_safe_after_move(ch2, BLACK, cocc2)) {
                                detail::finalize_double_push_ep(ch2, static_cast<int8_t>(to1), cocc2);
                                uint8_t w = static_cast<uint8_t>(2u - eval_wtm_impl<Pawnless>(m, ch2, reg, sub_cache));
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
    try_quiet_piece(1, bb.king[bksq] & ~occ);
    return best;
}

template <bool Pawnless>
static inline uint8_t eval_quiet_impl(const NNDecModel& m, const Position& pos,
                                      const uint16_t* fb, uint64_t k64, bool clb,
                                      const EndgameRegistry& reg,
                                      const SubDecoderCache& sub_cache) noexcept {
    if (!m.has_B) {
        if (pos.white_to_move) return m.W.eval_3v(fb, k64);
        Position d = flip_color_dual(pos);
        return eval_wtm_impl<Pawnless>(m, d, reg, sub_cache);
    }
    if (pos.white_to_move) {
        if (!m.has_L) return m.W.eval_3v(fb, k64);
        if (m.W.eval_1b(fb, k64)) return WDL_WIN;
        if (clb) return WDL_DRAW;
        return m.L.eval_1b(fb, k64) ? WDL_LOSS : WDL_DRAW;
    }
    if (m.do_mode_b) {
        return m.B.eval_3v(fb, k64);
    }
    int32_t il[8] = {};
    m.B.gate.forward_int(fb, il);
    uint8_t bp = 0, b2 = 0;
    int32_t bm = 0, bm23 = 0, bwg = 0;
    decode_int3(il, bp, b2, bm, bm23, bwg);
    if (bm > m.B.gth_i) {
        uint8_t alt = 0;
        if (m.B.gout.lookup(k64, alt)) return static_cast<uint8_t>((bp + 1u + alt) % 3u);
        return bp;
    }
    uint8_t dummy = 0;
    const bool cert_nw = (bwg < -m.B.nw_th_i) && !m.B.nw_fn.lookup(k64, dummy);
    uint8_t best = clb ? WDL_DRAW : WDL_LOSS;
    if (cert_nw && best == WDL_DRAW) return WDL_DRAW;
    return eval_btm_modeA_fallback<Pawnless>(m, pos, reg, sub_cache, best, cert_nw);
}

template <bool Pawnless>
static inline uint8_t eval_full_impl(const NNDecModel& m, const Position& pos,
                                     const EndgameRegistry& reg,
                                     const SubDecoderCache& sub_cache) noexcept {
    if (!m.has_B) {
        if (pos.white_to_move) return eval_wtm_impl<Pawnless>(m, pos, reg, sub_cache);
        Position d = flip_color_dual(pos);
        return eval_wtm_impl<Pawnless>(m, d, reg, sub_cache);
    }
    if (pos.white_to_move) return eval_wtm_impl<Pawnless>(m, pos, reg, sub_cache);
    if constexpr (!Pawnless) {
        if (pos.ep_sq != NO_EP) {
            return eval_ep_3val(pos, reg, sub_cache, [&](const Position& q) noexcept {
                return eval_full_impl<false>(m, q, reg, sub_cache);
            });
        }
    }
    bool clb = false;
    uint8_t r = eval_boundaries_and_caps<Pawnless>(pos, reg, clb, &sub_cache);
    if (r != WDL_ABSTAIN) return r;
    Position cp;
    int ai = 0;
    uint64_t k64 = 0;
    uint16_t fb[MAX_FEAT];
    canonicalize_for_nn(m.sc, pos, cp, ai, k64);
    extract_features(m.sc, cp, ai, clb, fb);
    return eval_quiet_impl<Pawnless>(m, pos, fb, k64, clb, reg, sub_cache);
}

uint8_t NNDecModel::eval_wtm(const Position& pos, const EndgameRegistry& reg,
                             const SubDecoderCache& sub_cache) const noexcept {
    return mc.has_pawns ? eval_wtm_impl<false>(*this, pos, reg, sub_cache)
                        : eval_wtm_impl<true>(*this, pos, reg, sub_cache);
}

uint8_t NNDecModel::eval_quiet(const Position& pos, const uint16_t* fb, uint64_t k64, bool clb,
                               const EndgameRegistry& reg,
                               const SubDecoderCache& sub_cache) const noexcept {
    return mc.has_pawns ? eval_quiet_impl<false>(*this, pos, fb, k64, clb, reg, sub_cache)
                        : eval_quiet_impl<true>(*this, pos, fb, k64, clb, reg, sub_cache);
}

uint8_t NNDecModel::eval(const Position& pos, const EndgameRegistry& reg,
                         const SubDecoderCache& sub_cache) const noexcept {
    return mc.has_pawns ? eval_full_impl<false>(*this, pos, reg, sub_cache)
                        : eval_full_impl<true>(*this, pos, reg, sub_cache);
}

namespace {

struct NNDecCtx {
    NNDecModel model;
    const EndgameRegistry* reg = nullptr;
    SubDecoderCache sub_cache;
    std::string mat_name;
    std::string explicit_path;
};

struct SpecMapEntry {
    const DynamicNNDecSpec* owner = nullptr;
};

// We pass the DynamicNNDecSpec via a tiny static registry keyed by material pointer (spec->material).
// Since init() receives only (ctx, data_dir, reg), we store a lightweight map from material string
// to explicit path (empty = resolve "<MAT>.nndec" in data_dir).
static std::unordered_map<std::string, std::string>& explicit_path_map() {
    static std::unordered_map<std::string, std::string> m;
    return m;
}

static bool nndec_init_common(const char* mat_cstr, void** ctx_out,
                              const char* data_dir, const EndgameRegistry* reg) {
    if (!mat_cstr || !reg) return false;
    auto* c = new NNDecCtx();
    c->mat_name = mat_cstr;
    c->reg = reg;
    auto it = explicit_path_map().find(c->mat_name);
    std::string path;
    if (it != explicit_path_map().end() && !it->second.empty()) {
        path = it->second;
    } else {
        path = resolve_table_path(data_dir, c->mat_name + ".nndec");
    }
    if (path.empty() || !c->model.load_file(c->mat_name, path)) {
        delete c;
        return false;
    }
    c->sub_cache = SubDecoderCache::build(c->model.mc, *reg);
    *ctx_out = c;
    return true;
}

static void nndec_destroy(void* raw) {
    delete static_cast<NNDecCtx*>(raw);
}

static uint8_t nndec_eval(const void* raw, const Position* pos) {
    const auto* c = static_cast<const NNDecCtx*>(raw);
    return c->model.eval(*pos, *c->reg, c->sub_cache);
}

static size_t nndec_ext_bytes(const void* raw) {
    const auto* c = static_cast<const NNDecCtx*>(raw);
    return c ? c->model.file_bytes : 0ULL;
}

// Per-material trampoline table (up to 64 concurrent dynamic .nndec decoders; 5p needs at most ~25).
static constexpr size_t MAX_DYNAMIC_NNDEC = 64;
static std::string g_dyn_mats[MAX_DYNAMIC_NNDEC];

template <size_t I>
static bool nndec_init_slot(void** ctx, const char* data_dir, const EndgameRegistry* reg) {
    return nndec_init_common(g_dyn_mats[I].c_str(), ctx, data_dir, reg);
}

using InitFn = bool (*)(void**, const char*, const EndgameRegistry*);

template <size_t... Is>
static InitFn get_init_slot_impl(size_t idx, std::index_sequence<Is...>) {
    static constexpr InitFn table[sizeof...(Is)] = {&nndec_init_slot<Is>...};
    return table[idx];
}

static InitFn get_init_slot(size_t idx) {
    return get_init_slot_impl(idx, std::make_index_sequence<MAX_DYNAMIC_NNDEC>{});
}

static std::mutex g_dyn_mu;
static size_t g_dyn_next = 0;

}  // namespace

std::unique_ptr<DynamicNNDecSpec> DynamicNNDecSpec::create(const std::string& material,
                                                           const std::string& explicit_path) {
    std::lock_guard<std::mutex> lk(g_dyn_mu);
    auto holder = std::make_unique<DynamicNNDecSpec>();
    holder->material = material;
    holder->explicit_path = explicit_path;

    // Reuse slot if material was already assigned a slot, else allocate next slot.
    size_t slot = MAX_DYNAMIC_NNDEC;
    for (size_t i = 0; i < g_dyn_next; ++i) {
        if (!g_dyn_mats[i].empty() && material == g_dyn_mats[i]) {
            slot = i;
            break;
        }
    }
    if (slot == MAX_DYNAMIC_NNDEC) {
        if (g_dyn_next >= MAX_DYNAMIC_NNDEC) {
            std::fprintf(stderr, "[DynamicNNDecSpec] Exceeded MAX_DYNAMIC_NNDEC=%zu\n", MAX_DYNAMIC_NNDEC);
            return nullptr;
        }
        slot = g_dyn_next++;
    }
    g_dyn_mats[slot] = material;
    explicit_path_map()[material] = explicit_path;

    holder->spec.material = holder->material.c_str();
    holder->spec.supported_mode = WdlMode::UNBOUNDED;
    holder->spec.init = get_init_slot(slot);
    holder->spec.destroy = nndec_destroy;
    holder->spec.eval = nndec_eval;
    holder->spec.external_data_bytes = nndec_ext_bytes;
    return holder;
}

}  // namespace gnn

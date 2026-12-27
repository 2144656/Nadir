#include "r50_overlay.hpp"

#include "../core/bitboards.hpp"
#include "../core/canonical.hpp"
#include "../core/legality.hpp"
#include "../core/lookahead.hpp"

#include <cstdio>
#include <cstring>

namespace gnn {

using namespace syz;

bool Cascade5Val::read_bin(FILE* f) {
    uint8_t flags = 0;
    int32_t meta[3] = {};
    if (std::fread(&flags, 1, 1, f) != 1 || std::fread(meta, 4, 3, f) != 3) return false;
    has_spec = (flags & 1u) != 0;
    gth_i = meta[0];
    sth_i = meta[1];
    top345_m23_max = meta[2];
    if (!gate.read_bin(f) || !gout.read_bin(f)) return false;
    if (has_spec && !spec.read_bin(f)) return false;
    return rib1b.read_bin(f) && top345_out.read_bin(f) && sout.read_bin(f);
}

bool Cascade5Val::write_bin(FILE* f) const {
    uint8_t flags = has_spec ? 1u : 0u;
    int32_t meta[3] = {gth_i, sth_i, top345_m23_max};
    if (std::fwrite(&flags, 1, 1, f) != 1 || std::fwrite(meta, 4, 3, f) != 3) return false;
    if (!gate.write_bin(f) || !gout.write_bin(f)) return false;
    if (has_spec && !spec.write_bin(f)) return false;
    return rib1b.write_bin(f) && top345_out.write_bin(f) && sout.write_bin(f);
}

uint8_t Cascade5Val::eval(const uint16_t* fb, uint64_t k64, int best_cap) const noexcept {
    int32_t il[8] = {};
    gate.forward_int(fb, il);
    mask_logits5(il, best_cap);
    uint8_t gp = 0, g2 = 0;
    int32_t gm = 0, gm23 = 0;
    decode_int5(il, gp, g2, gm, gm23);

    if (!has_spec) {
        if (sth_i > 0 && gm <= sth_i) {
            uint8_t alt = 0;
            if (top345_out.count && gm23 <= top345_m23_max && top345_out.lookup(k64, alt))
                return decode_top345(gp, g2, alt);
            return rib1b.query(k64) ? g2 : gp;
        }
        uint8_t alt = 0;
        if (sout.lookup(k64, alt)) return decode_alt5(gp, alt);
        return gp;
    }

    if (gm > gth_i) {
        uint8_t alt = 0;
        if (gout.lookup(k64, alt)) return decode_alt5(gp, alt);
        return gp;
    }

    spec.forward_int(fb, il);
    mask_logits5(il, best_cap);
    uint8_t sp = 0, s2 = 0;
    int32_t sm = 0, sm23 = 0;
    decode_int5(il, sp, s2, sm, sm23);

    if (sth_i > 0 && sm <= sth_i) {
        uint8_t alt = 0;
        if (top345_out.count && sm23 <= top345_m23_max && top345_out.lookup(k64, alt))
            return decode_top345(sp, s2, alt);
        return rib1b.query(k64) ? s2 : sp;
    }
    uint8_t alt = 0;
    if (sout.lookup(k64, alt)) return decode_alt5(sp, alt);
    return sp;
}

bool Cascade1Bit::read_bin(FILE* f) {
    uint8_t flags = 0;
    if (std::fread(&flags, 1, 1, f) != 1) return false;
    has_gate = (flags & 1u) != 0;
    has_spec = (flags & 2u) != 0;
    if (!has_gate) return true;
    int32_t meta[2] = {};
    if (std::fread(meta, 4, 2, f) != 2) return false;
    gth_i = meta[0];
    sth_i = meta[1];
    if (!gate.read_bin(f) || !gout.read_bin(f)) return false;
    if (has_spec && !spec.read_bin(f)) return false;
    return rib1b.read_bin(f) && sout.read_bin(f);
}

bool Cascade1Bit::write_bin(FILE* f) const {
    uint8_t flags = (has_gate ? 1u : 0u) | (has_spec ? 2u : 0u);
    if (std::fwrite(&flags, 1, 1, f) != 1) return false;
    if (!has_gate) return true;
    int32_t meta[2] = {gth_i, sth_i};
    if (std::fwrite(meta, 4, 2, f) != 2) return false;
    if (!gate.write_bin(f) || !gout.write_bin(f)) return false;
    if (has_spec && !spec.write_bin(f)) return false;
    return rib1b.write_bin(f) && sout.write_bin(f);
}

uint8_t Cascade1Bit::eval(const uint16_t* fb, uint64_t k64) const noexcept {
    int32_t il[8] = {};
    gate.forward_int(fb, il);
    uint8_t gp = 0;
    int32_t gm = 0;
    decode_int1(il, gp, gm);

    if (!has_spec) {
        if (sth_i > 0 && gm <= sth_i) return rib1b.query(k64);
        uint8_t dummy = 0;
        if (sout.lookup(k64, dummy)) gp ^= 1u;
        return gp;
    }
    if (gm > gth_i) {
        uint8_t dummy = 0;
        if (gout.lookup(k64, dummy)) gp ^= 1u;
        return gp;
    }
    spec.forward_int(fb, il);
    uint8_t sp = 0;
    int32_t sm = 0;
    decode_int1(il, sp, sm);
    if (sth_i > 0 && sm <= sth_i) return rib1b.query(k64);
    uint8_t dummy = 0;
    if (sout.lookup(k64, dummy)) sp ^= 1u;
    return sp;
}

// -----------------------------------------------------------------------------
// Exact 5-valued capture / promotion / EP / terminal boundary resolver (Fathom-free)
// -----------------------------------------------------------------------------
template <bool Pawnless>
static inline void eval_boundaries_and_caps_5val(const Position& pos,
                                                 EvalSub5Fn sub5_fn, const void* sub5_ctx,
                                                 int& best_cap_out,
                                                 bool& cap_resolved_out,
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
    auto eval_child = [&](Position& ch) noexcept -> int {
        normalize_piece_order(ch);
        if (ch.n_pieces <= 2) return 2;
        return 4 - static_cast<int>(sub5_fn(sub5_ctx, ch));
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
                    uint64_t child_occ = (occ ^ bit(from_sq)) | bit(to_one);
                    static constexpr PieceType kPromos[4] = {PT_QUEEN, PT_ROOK, PT_BISHOP, PT_KNIGHT};
                    for (PieceType ppt : kPromos) {
                        Position ch = pos;
                        ch.sq[idx] = static_cast<uint8_t>(to_one);
                        ch.piece[idx] = make_piece(stm, ppt);
                        ch.white_to_move = !pos.white_to_move;
                        ch.ep_sq = NO_EP;
                        if (detail::king_safe_after_move(ch, stm, child_occ)) {
                            int w = eval_child(ch);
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
                    uint64_t child_occ = occ ^ bit(from_sq);
                    if (sq_rank(to_sq) == promo_rank) {
                        static constexpr PieceType kPromos[4] = {PT_QUEEN, PT_ROOK, PT_BISHOP, PT_KNIGHT};
                        for (PieceType ppt : kPromos) {
                            Position ch = pos;
                            ch.sq[idx] = static_cast<uint8_t>(to_sq);
                            ch.piece[idx] = make_piece(stm, ppt);
                            for (int k = cap_idx + 1; k < ch.n_pieces; ++k) { ch.sq[k-1] = ch.sq[k]; ch.piece[k-1] = ch.piece[k]; }
                            --ch.n_pieces; ch.white_to_move = !pos.white_to_move; ch.ep_sq = NO_EP;
                            if (detail::king_safe_after_move(ch, stm, child_occ)) {
                                int w = eval_child(ch);
                                if (w == 4) { best_cap_out = 4; cap_resolved_out = true; resolved_wdl_out = 4u; return; }
                                if (w > best_cap) best_cap = w;
                            }
                        }
                    } else {
                        Position ch = pos;
                        ch.sq[idx] = static_cast<uint8_t>(to_sq);
                        for (int k = cap_idx + 1; k < ch.n_pieces; ++k) { ch.sq[k-1] = ch.sq[k]; ch.piece[k-1] = ch.piece[k]; }
                        --ch.n_pieces; ch.white_to_move = !pos.white_to_move; ch.ep_sq = NO_EP;
                        if (detail::king_safe_after_move(ch, stm, child_occ)) {
                            int w = eval_child(ch);
                            if (w == 4) { best_cap_out = 4; cap_resolved_out = true; resolved_wdl_out = 4u; return; }
                            if (w > best_cap) best_cap = w;
                        }
                    }
                }
                if (pos.ep_sq >= 0 && pos.ep_sq < 64 && (bb.pawn_att[stm][from_sq] & bit(pos.ep_sq))) {
                    int cap_sq = (stm == WHITE) ? (pos.ep_sq - 8) : (pos.ep_sq + 8);
                    int cap_idx = -1;
                    for (int k = 2; k < pos.n_pieces; ++k)
                        if (pos.sq[k] == cap_sq && pos.piece[k] == make_piece(opp, PT_PAWN)) { cap_idx = k; break; }
                    if (cap_idx >= 0) {
                        uint64_t child_occ = (occ ^ bit(from_sq) ^ bit(cap_sq)) | bit(pos.ep_sq);
                        Position ch = pos;
                        ch.sq[idx] = static_cast<uint8_t>(pos.ep_sq);
                        for (int k = cap_idx + 1; k < ch.n_pieces; ++k) { ch.sq[k-1] = ch.sq[k]; ch.piece[k-1] = ch.piece[k]; }
                        --ch.n_pieces; ch.white_to_move = !pos.white_to_move; ch.ep_sq = NO_EP;
                        if (detail::king_safe_after_move(ch, stm, child_occ)) {
                            int w = eval_child(ch);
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
            uint64_t child_occ = occ ^ bit(from_sq);
            Position ch = pos;
            ch.sq[idx] = static_cast<uint8_t>(to_sq);
            for (int k = cap_idx + 1; k < ch.n_pieces; ++k) { ch.sq[k-1] = ch.sq[k]; ch.piece[k-1] = ch.piece[k]; }
            --ch.n_pieces; ch.white_to_move = !pos.white_to_move; ch.ep_sq = NO_EP;
            if (detail::king_safe_after_move(ch, stm, child_occ)) {
                int w = eval_child(ch);
                if (w == 4) { best_cap_out = 4; cap_resolved_out = true; resolved_wdl_out = 4u; return; }
                if (w > best_cap) best_cap = w;
            }
        }
    }

    // 2. Check whether ANY legal quiet (non-capture, non-promotion) move exists.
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
                    Position ch = pos;
                    ch.sq[idx] = static_cast<uint8_t>(to1);
                    if (detail::king_safe_after_move(ch, stm, (occ ^ bit(from_sq)) | bit(to1))) {
                        has_quiet = true;
                        break;
                    }
                    if (sq_rank(from_sq) == start_rank) {
                        const int to2 = from_sq + 2 * dir;
                        if (!(occ & bit(to2))) {
                            ch.sq[idx] = static_cast<uint8_t>(to2);
                            if (detail::king_safe_after_move(ch, stm, (occ ^ bit(from_sq)) | bit(to2))) {
                                has_quiet = true;
                                break;
                            }
                        }
                    }
                }
                continue;
            }
        }
        uint64_t qm = bb.piece_attacks(pos.piece[idx], from_sq, occ) & ~occ;
        while (qm) {
            int to_sq = pop_lsb(qm);
            Position ch = pos;
            ch.sq[idx] = static_cast<uint8_t>(to_sq);
            if (detail::king_safe_after_move(ch, stm, (occ ^ bit(from_sq)) | bit(to_sq))) {
                has_quiet = true;
                break;
            }
        }
    }

    if (!has_quiet) {
        best_cap_out = best_cap;
        cap_resolved_out = true;
        if (best_cap >= 0) {
            resolved_wdl_out = static_cast<uint8_t>(best_cap);
        } else {
            const int my_k = pos.sq[stm == WHITE ? 0 : 1];
            resolved_wdl_out = bb.is_attacked_by(pos, my_k, opp, occ) ? 0u : 2u;
        }
        return;
    }

    best_cap_out = best_cap;
    cap_resolved_out = false;
    resolved_wdl_out = WDL_ABSTAIN;
}

template <bool Pawnless, typename EvalOppFn>
static inline uint8_t eval_quiet_1ply_over_opp5(const Position& pos, int best_cap,
                                                const EvalOppFn& eval_opp5,
                                                int stop_at = 4) noexcept {
    if (best_cap >= stop_at) return static_cast<uint8_t>(best_cap);
    const auto& bb = BB();
    const Color stm = pos.white_to_move ? WHITE : BLACK;
    const int my_kidx = (stm == WHITE) ? 0 : 1;
    const int my_ksq  = pos.sq[my_kidx];
    const int opp_ksq = pos.sq[my_kidx ^ 1];

    uint64_t occ = 0ULL;
    for (int i = 0; i < pos.n_pieces; ++i) occ |= bit(pos.sq[i]);

    int best = best_cap;
    auto try_quiet_piece = [&](int idx, uint64_t m) noexcept -> bool {
        const int from = pos.sq[idx];
        while (m) {
            int to = pop_lsb(m);
            uint64_t cocc = (occ ^ bit(from)) | bit(to);
            Position ch = pos;
            ch.sq[idx] = static_cast<uint8_t>(to);
            ch.white_to_move = !pos.white_to_move;
            ch.ep_sq = NO_EP;
            if (!detail::king_safe_after_move(ch, stm, cocc)) continue;
            int w = 4 - static_cast<int>(eval_opp5(ch));
            if (w > best) {
                best = w;
                if (best >= stop_at) return true;
            }
        }
        return false;
    };

    for (int i = 2; i < pos.n_pieces; ++i) {
        if (piece_color(pos.piece[i]) != stm) continue;
        const PieceType pt = piece_type(pos.piece[i]);
        if constexpr (!Pawnless) {
            if (pt == PT_PAWN) {
                const int from = pos.sq[i];
                const int dir = (stm == WHITE) ? 8 : -8;
                const int promo_rank = (stm == WHITE) ? 7 : 0;
                const int start_rank = (stm == WHITE) ? 1 : 6;
                const int to1 = from + dir;
                if (to1 >= 0 && to1 < 64 && sq_rank(to1) != promo_rank && !(occ & bit(to1))) {
                    uint64_t cocc1 = (occ ^ bit(from)) | bit(to1);
                    Position ch1 = pos;
                    ch1.sq[i] = static_cast<uint8_t>(to1);
                    ch1.white_to_move = !pos.white_to_move;
                    ch1.ep_sq = NO_EP;
                    if (detail::king_safe_after_move(ch1, stm, cocc1)) {
                        int w = 4 - static_cast<int>(eval_opp5(ch1));
                        if (w > best) {
                            best = w;
                            if (best >= stop_at) return static_cast<uint8_t>(best);
                        }
                    }
                    if (sq_rank(from) == start_rank) {
                        const int to2 = from + 2 * dir;
                        if (!(occ & bit(to2))) {
                            uint64_t cocc2 = (occ ^ bit(from)) | bit(to2);
                            Position ch2 = pos;
                            ch2.sq[i] = static_cast<uint8_t>(to2);
                            ch2.white_to_move = !pos.white_to_move;
                            ch2.ep_sq = NO_EP;
                            if (detail::king_safe_after_move(ch2, stm, cocc2)) {
                                detail::finalize_double_push_ep(ch2, static_cast<int8_t>(to1), cocc2);
                                int w = 4 - static_cast<int>(eval_opp5(ch2));
                                if (w > best) {
                                    best = w;
                                    if (best >= stop_at) return static_cast<uint8_t>(best);
                                }
                            }
                        }
                    }
                }
                continue;
            }
        }
        uint64_t qm = bb.piece_attacks(pos.piece[i], pos.sq[i], occ) & ~occ;
        uint64_t chk_mask = bb.piece_attacks(pos.piece[i], opp_ksq, occ ^ bit(pos.sq[i]));
        if (try_quiet_piece(i, qm & chk_mask)) return static_cast<uint8_t>(best);
        if (try_quiet_piece(i, qm & ~chk_mask)) return static_cast<uint8_t>(best);
    }

    try_quiet_piece(my_kidx, bb.king[my_ksq] & ~occ);
    return static_cast<uint8_t>(best);
}

bool R50Overlay::write_sparse_exact(const std::string& path, const OutlierTable& keys_with_turn) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    uint8_t tag = 1u;
    bool ok = (std::fwrite("R50OVL01", 1, 8, f) == 8) &&
              (std::fwrite(&tag, 1, 1, f) == 1) &&
              keys_with_turn.write_bin(f);
    std::fclose(f);
    return ok;
}

bool R50Overlay::load_file(const std::string& mat_name, const std::string& path) {
    if (!MaterialClass::parse(mat_name, mc)) return false;
    sc = FeatureSchema::build(mc, /*inc_turn=*/false, /*use_v2=*/true, /*use_fast=*/true);
    sc_turn = FeatureSchema::build(mc, /*inc_turn=*/true, /*use_v2=*/false, /*use_fast=*/true);

    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    if (std::fseek(f, 0, SEEK_END) == 0) {
        long long sz = std::ftell(f);
        if (sz > 0) file_bytes = static_cast<size_t>(sz);
        std::fseek(f, 0, SEEK_SET);
    }

    char magic[8] = {};
    uint8_t tag = 255;
    if (std::fread(magic, 1, 8, f) != 8 || std::fread(&tag, 1, 1, f) != 1) {
        std::fclose(f);
        return false;
    }

    bool ok = false;
    if (std::memcmp(magic, "R50OVL01", 8) == 0) {
        if (tag == 1u) {
            kind = Kind::SPARSE_EXACT;
            ok = sparse_r50_keys.read_bin(f);
        } else if (tag == 2u) {
            kind = Kind::NN_OVERLAY_1B;
            uint8_t ov_flags = 0;
            if (std::fread(&ov_flags, 1, 1, f) == 1 && std::fread(&exc_m1_mask, 1, 1, f) == 1) {
                use_external_base = (ov_flags & 1u) != 0;
                use_mode_a = (ov_flags & 2u) != 0;
                wtm_targets_loss = (ov_flags & 4u) != 0;
                mode_a_primary_btm = (ov_flags & 8u) != 0;
                ok = (use_external_base || embedded_base.read_stream(mat_name, f)) &&
                     wtm_ov.read_bin(f) && btm_ov.read_bin(f) &&
                     wtm_cw_fallback.read_bin(f) && wtm_bl_out.read_bin(f) &&
                     btm_bl_fallback.read_bin(f) && btm_cw_out.read_bin(f) &&
                     mode_a_exc.read_bin(f);
            }
        }
    } else if (std::memcmp(magic, "NNDEC501", 8) == 0) {
        if (tag == 0u) {
            kind = Kind::DIRECT5_MODE_B;
            ok = wtm5.read_bin(f) && btm5.read_bin(f);
        } else if (tag == 1u) {
            kind = Kind::NN_OVERLAY_1B;
            use_external_base = false;
            use_mode_a = false;
            ok = embedded_base.read_stream(mat_name, f) &&
                 wtm_ov.read_bin(f) && btm_ov.read_bin(f) &&
                 wtm_cw_fallback.read_bin(f) && wtm_bl_out.read_bin(f) &&
                 btm_bl_fallback.read_bin(f) && btm_cw_out.read_bin(f);
        } else if (tag == 2u) {
            kind = Kind::NN_OVERLAY_1B;
            uint8_t ov_flags = 0;
            if (std::fread(&ov_flags, 1, 1, f) == 1 && std::fread(&exc_m1_mask, 1, 1, f) == 1) {
                use_external_base = (ov_flags & 1u) != 0;
                use_mode_a = (ov_flags & 2u) != 0;
                wtm_targets_loss = (ov_flags & 4u) != 0;
                mode_a_primary_btm = (ov_flags & 8u) != 0;
                ok = (use_external_base || embedded_base.read_stream(mat_name, f)) &&
                     wtm_ov.read_bin(f) && btm_ov.read_bin(f) &&
                     wtm_cw_fallback.read_bin(f) && wtm_bl_out.read_bin(f) &&
                     btm_bl_fallback.read_bin(f) && btm_cw_out.read_bin(f) &&
                     mode_a_exc.read_bin(f);
            }
        } else if (tag == 3u) {
            kind = Kind::DIRECT5_MODE_A_WTM;
            ok = (std::fread(&exc_m1_mask, 1, 1, f) == 1) && wtm5.read_bin(f) && mode_a_exc.read_bin(f);
        } else if (tag == 4u) {
            kind = Kind::DIRECT5_MODE_A_BTM;
            ok = (std::fread(&exc_m1_mask, 1, 1, f) == 1) && btm5.read_bin(f) && mode_a_exc.read_bin(f);
        }
    }

    std::fclose(f);
    if (!ok) kind = Kind::NONE;
    return ok;
}

template <typename EvalNoEpFn>
static inline uint8_t eval_ep_5val(const Position& pos,
                                   EvalSub5Fn sub5_fn, const void* sub5_ctx,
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
                int w = (ch.n_pieces <= 2) ? 2 : (4 - static_cast<int>(sub5_fn(sub5_ctx, ch)));
                if (w == 4) return 4u;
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
static inline uint8_t eval_r50_impl(const R50Overlay& ov, const Position& pos,
                                    EvalSub5Fn sub5_fn, const void* sub5_ctx,
                                    EvalUnbFn unb_fn, const void* unb_ctx,
                                    const EndgameRegistry* reg,
                                    const SubDecoderCache* sub3) noexcept {
    if constexpr (!Pawnless) {
        if (pos.ep_sq != NO_EP) {
            return eval_ep_5val(pos, sub5_fn, sub5_ctx, [&](const Position& q) noexcept {
                return eval_r50_impl<false>(ov, q, sub5_fn, sub5_ctx, unb_fn, unb_ctx, reg, sub3);
            });
        }
    }

    if (ov.kind == R50Overlay::Kind::SPARSE_EXACT) {
        const uint8_t w3 = unb_fn(unb_ctx, pos);
        if (w3 == WDL_DRAW) return 2u;
        Position cp;
        int ai = 0;
        uint64_t k64 = 0;
        canonicalize_for_nn(ov.sc_turn, pos, cp, ai, k64);
        uint8_t dummy = 0;
        const bool is_r50 = ov.sparse_r50_keys.lookup(k64, dummy);
        if (w3 == WDL_WIN) return is_r50 ? 3u : 4u;
        return is_r50 ? 1u : 0u;
    }

    if (ov.kind == R50Overlay::Kind::DIRECT5_MODE_B) {
        int best_cap = -1;
        bool cap_res = false;
        uint8_t res_w = 0;
        eval_boundaries_and_caps_5val<Pawnless>(pos, sub5_fn, sub5_ctx, best_cap, cap_res, res_w);
        if (cap_res) return res_w;
        Position cp; int ai = 0; uint64_t k64 = 0; uint16_t fb[MAX_FEAT];
        canonicalize_for_nn(ov.sc, pos, cp, ai, k64);
        extract_features(ov.sc, cp, ai, best_cap >= 2, fb);
        return pos.white_to_move ? ov.wtm5.eval(fb, k64, best_cap) : ov.btm5.eval(fb, k64, best_cap);
    }

    if (ov.kind == R50Overlay::Kind::DIRECT5_MODE_A_WTM ||
        ov.kind == R50Overlay::Kind::DIRECT5_MODE_A_BTM) {
        const bool prim_wtm = (ov.kind == R50Overlay::Kind::DIRECT5_MODE_A_WTM);
        const Cascade5Val& P5 = prim_wtm ? ov.wtm5 : ov.btm5;
        auto eval_prim = [&](const Position& q) noexcept -> uint8_t {
            if constexpr (!Pawnless) {
                if (q.ep_sq != NO_EP) {
                    return eval_r50_impl<false>(ov, q, sub5_fn, sub5_ctx, unb_fn, unb_ctx, reg, sub3);
                }
            }
            int bc = -1; bool cr = false; uint8_t rw = 0;
            eval_boundaries_and_caps_5val<Pawnless>(q, sub5_fn, sub5_ctx, bc, cr, rw);
            if (cr) return rw;
            Position cp; int ai = 0; uint64_t k64 = 0; uint16_t fb[MAX_FEAT];
            canonicalize_for_nn(ov.sc, q, cp, ai, k64);
            extract_features(ov.sc, cp, ai, bc >= 2, fb);
            return P5.eval(fb, k64, bc);
        };
        if (pos.white_to_move == prim_wtm) return eval_prim(pos);
        int best_cap = -1; bool cap_res = false; uint8_t res_w = 0;
        eval_boundaries_and_caps_5val<Pawnless>(pos, sub5_fn, sub5_ctx, best_cap, cap_res, res_w);
        if (cap_res) return res_w;
        uint8_t m1 = eval_quiet_1ply_over_opp5<Pawnless>(pos, best_cap, eval_prim);
        if (ov.mode_a_exc.count && ((ov.exc_m1_mask >> m1) & 1u)) {
            Position cp; int ai = 0; uint64_t k64 = 0;
            canonicalize_for_nn(ov.sc, pos, cp, ai, k64);
            uint8_t alt = 0;
            if (ov.mode_a_exc.lookup(k64, alt)) return decode_alt5(m1, alt);
        }
        return m1;
    }

    // Kind::NN_OVERLAY_1B
    auto eval_side5 = [&](const Position& q, bool is_wtm) noexcept -> uint8_t {
        int bc = -1; bool cr = false; uint8_t rw = 0;
        eval_boundaries_and_caps_5val<Pawnless>(q, sub5_fn, sub5_ctx, bc, cr, rw);
        if (cr) return rw;
        const bool clb = (bc >= 2);
        uint8_t dummy = 0;
        // When wtm_targets_loss==false: WTM primary classifies CW on WIN, BTM classifies BL on LOSS.
        // When wtm_targets_loss==true : WTM primary classifies BL on LOSS, BTM classifies CW on WIN.
        const bool nn_on_win = is_wtm ? !ov.wtm_targets_loss : ov.wtm_targets_loss;
        const Cascade1Bit& side_ov = is_wtm ? ov.wtm_ov : ov.btm_ov;
        const OutlierTable& cw_tbl = is_wtm ? ov.wtm_cw_fallback : ov.btm_cw_out;
        const OutlierTable& bl_tbl = is_wtm ? ov.wtm_bl_out : ov.btm_bl_fallback;

        if (ov.use_external_base) {
            const uint8_t unb = (bc == 3) ? WDL_WIN : unb_fn(unb_ctx, q);
            if (unb == WDL_DRAW) return 2u;
            const bool is_nn_branch = (unb == WDL_WIN) ? nn_on_win : !nn_on_win;
            if (is_nn_branch) {
                if (!side_ov.has_gate) {
                    const OutlierTable& fb_tbl = (unb == WDL_WIN) ? cw_tbl : bl_tbl;
                    if (!fb_tbl.count) return (unb == WDL_WIN) ? 4u : 0u;
                    Position cp; int ai = 0; uint64_t k64 = 0;
                    canonicalize_for_nn(ov.sc, q, cp, ai, k64);
                    bool flip = fb_tbl.lookup(k64, dummy);
                    return (unb == WDL_WIN) ? (flip ? 3u : 4u) : (flip ? 1u : 0u);
                }
                Position cp; int ai = 0; uint64_t k64 = 0; uint16_t fb[MAX_FEAT];
                canonicalize_for_nn(ov.sc, q, cp, ai, k64);
                extract_features(ov.sc, cp, ai, clb, fb);
                bool flip = (side_ov.eval(fb, k64) != 0u);
                return (unb == WDL_WIN) ? (flip ? 3u : 4u) : (flip ? 1u : 0u);
            }
            const OutlierTable& oth_tbl = (unb == WDL_WIN) ? cw_tbl : bl_tbl;
            if (!oth_tbl.count) return (unb == WDL_WIN) ? 4u : 0u;
            Position cp; int ai = 0; uint64_t k64 = 0;
            canonicalize_for_nn(ov.sc, q, cp, ai, k64);
            bool flip = oth_tbl.lookup(k64, dummy);
            return (unb == WDL_WIN) ? (flip ? 3u : 4u) : (flip ? 1u : 0u);
        }

        Position cp; int ai = 0; uint64_t k64 = 0; uint16_t fb[MAX_FEAT];
        canonicalize_for_nn(ov.sc, q, cp, ai, k64);
        extract_features(ov.sc, cp, ai, clb, fb);
        const uint8_t unb = (bc == 3) ? WDL_WIN : ov.embedded_base.eval_quiet(q, fb, k64, clb, *reg, *sub3);
        if (unb == WDL_DRAW) return 2u;
        const bool is_nn_branch = (unb == WDL_WIN) ? nn_on_win : !nn_on_win;
        const OutlierTable& tbl = (unb == WDL_WIN) ? cw_tbl : bl_tbl;
        bool flip = is_nn_branch
                        ? (side_ov.has_gate ? (side_ov.eval(fb, k64) != 0u) : (tbl.count && tbl.lookup(k64, dummy)))
                        : (tbl.count && tbl.lookup(k64, dummy));
        return (unb == WDL_WIN) ? (flip ? 3u : 4u) : (flip ? 1u : 0u);
    };

    if (ov.use_mode_a) {
        const bool prim_wtm = !ov.mode_a_primary_btm;
        auto eval_prim = [&](const Position& q) noexcept -> uint8_t {
            if constexpr (!Pawnless) {
                if (q.ep_sq != NO_EP) {
                    return eval_r50_impl<false>(ov, q, sub5_fn, sub5_ctx, unb_fn, unb_ctx, reg, sub3);
                }
            }
            return eval_side5(q, prim_wtm);
        };
        if (pos.white_to_move == prim_wtm) return eval_prim(pos);
        int stop_at = 4;
        if (ov.use_external_base) {
            const uint8_t unb = unb_fn(unb_ctx, pos);
            if (unb == WDL_DRAW) return 2u;
            if (unb == WDL_LOSS) stop_at = 1;
        }
        int best_cap = -1; bool cap_res = false; uint8_t res_w = 0;
        eval_boundaries_and_caps_5val<Pawnless>(pos, sub5_fn, sub5_ctx, best_cap, cap_res, res_w);
        if (cap_res) return res_w;
        uint8_t m1 = eval_quiet_1ply_over_opp5<Pawnless>(pos, best_cap, eval_prim, stop_at);
        if (ov.mode_a_exc.count && ((ov.exc_m1_mask >> m1) & 1u)) {
            Position cp; int ai = 0; uint64_t k64 = 0;
            canonicalize_for_nn(ov.sc, pos, cp, ai, k64);
            uint8_t alt = 0;
            if (ov.mode_a_exc.lookup(k64, alt)) return decode_alt5(m1, alt);
        }
        return m1;
    }

    return eval_side5(pos, pos.white_to_move);
}

uint8_t R50Overlay::eval(const Position& pos,
                         EvalSub5Fn sub5_fn, const void* sub5_ctx,
                         EvalUnbFn unb_fn, const void* unb_ctx,
                         const EndgameRegistry* reg,
                         const SubDecoderCache* sub3) const noexcept {
    return mc.has_pawns
               ? eval_r50_impl<false>(*this, pos, sub5_fn, sub5_ctx, unb_fn, unb_ctx, reg, sub3)
               : eval_r50_impl<true>(*this, pos, sub5_fn, sub5_ctx, unb_fn, unb_ctx, reg, sub3);
}

}  // namespace gnn

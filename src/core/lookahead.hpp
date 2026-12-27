#pragma once

#include "bitboards.hpp"
#include "canonical.hpp"
#include "legality.hpp"
#include "registry.hpp"
#include "types.hpp"

#include <cassert>
#include <cstdint>

namespace syz {

struct MoveInfo {
    Position child;
    bool is_capture   = false;
    bool is_promotion = false;
    bool is_ep        = false;
};

namespace detail {

inline bool king_safe_after_move(const Position& child, Color moved_side, uint64_t child_occ) noexcept {
    int ksq = (moved_side == WHITE) ? child.sq[0] : child.sq[1];
    Color opp = (moved_side == WHITE) ? BLACK : WHITE;
    return !BB().is_attacked_by(child, ksq, opp, child_occ);
}

inline void finalize_double_push_ep(Position& child, int8_t ep_target, uint64_t child_occ) noexcept {
    child.ep_sq = ep_target;
    if (!has_legal_ep_capture(child, child_occ)) {
        child.ep_sq = NO_EP;
    }
}

}  // namespace detail

// Iterates over every legal move of `pos`, invoking `cb(const MoveInfo&)` for each.
// If `cb` returns `false`, iteration stops early and `for_each_legal_move` returns `false`
// (so callers can short-circuit on the first winning move). Returns `true` if all moves were visited.
// Also sets `*out_move_count` (number of legal moves visited) if non-null.
template <bool Pawnless = false, typename Callback>
inline bool for_each_legal_move(const Position& pos, Callback&& cb, int* out_move_count = nullptr) {
    const auto& bb = BB();
    const Color stm = pos.white_to_move ? WHITE : BLACK;
    const Color opp = pos.white_to_move ? BLACK : WHITE;

    uint64_t occ = 0ULL;
    uint64_t friendly_occ = 0ULL;
    uint64_t enemy_occ = 0ULL;
    int8_t slot_at[64];
    if constexpr (!Pawnless) {
        for (int i = 0; i < 64; ++i) slot_at[i] = -1;
    }

    for (int i = 0; i < pos.n_pieces; ++i) {
        int s = pos.sq[i];
        uint64_t b = bit(s);
        occ |= b;
        if constexpr (!Pawnless) slot_at[s] = static_cast<int8_t>(i);
        if (piece_color(pos.piece[i]) == stm) friendly_occ |= b;
        else enemy_occ |= b;
    }

    int count = 0;
    auto emit_move = [&](const MoveInfo& mi) -> bool {
        ++count;
        return cb(mi);
    };

    for (int idx = 0; idx < pos.n_pieces; ++idx) {
        if (piece_color(pos.piece[idx]) != stm) continue;
        const int from_sq = pos.sq[idx];
        const PieceType pt = piece_type(pos.piece[idx]);

        if constexpr (!Pawnless) if (pt == PT_PAWN) {
            const int dir = (stm == WHITE) ? 8 : -8;
            const int start_rank = (stm == WHITE) ? 1 : 6;
            const int promo_rank = (stm == WHITE) ? 7 : 0;
            const int to_one = from_sq + dir;

            // 1. Single push (and promotions)
            if (to_one >= 0 && to_one < 64 && !(occ & bit(to_one))) {
                uint64_t child_occ = (occ ^ bit(from_sq)) | bit(to_one);
                if (sq_rank(to_one) == promo_rank) {
                    static constexpr PieceType kPromos[4] = {PT_QUEEN, PT_ROOK, PT_BISHOP, PT_KNIGHT};
                    for (PieceType ppt : kPromos) {
                        MoveInfo mi{};
                        mi.child = pos;
                        mi.child.sq[idx] = static_cast<uint8_t>(to_one);
                        mi.child.piece[idx] = make_piece(stm, ppt);
                        mi.child.white_to_move = !pos.white_to_move;
                        mi.child.ep_sq = NO_EP;
                        if (detail::king_safe_after_move(mi.child, stm, child_occ)) {
                            normalize_piece_order(mi.child);
                            mi.is_promotion = true;
                            if (!emit_move(mi)) { if (out_move_count) *out_move_count = count; return false; }
                        }
                    }
                } else {
                    MoveInfo mi{};
                    mi.child = pos;
                    mi.child.sq[idx] = static_cast<uint8_t>(to_one);
                    mi.child.white_to_move = !pos.white_to_move;
                    mi.child.ep_sq = NO_EP;
                    if (detail::king_safe_after_move(mi.child, stm, child_occ)) {
                        sort_identical_pieces(mi.child);
                        if (!emit_move(mi)) { if (out_move_count) *out_move_count = count; return false; }
                    }

                    // 2. Double push
                    if (sq_rank(from_sq) == start_rank) {
                        int to_two = from_sq + 2 * dir;
                        if (!(occ & bit(to_two))) {
                            uint64_t occ2 = (occ ^ bit(from_sq)) | bit(to_two);
                            MoveInfo mi2{};
                            mi2.child = pos;
                            mi2.child.sq[idx] = static_cast<uint8_t>(to_two);
                            mi2.child.white_to_move = !pos.white_to_move;
                            if (detail::king_safe_after_move(mi2.child, stm, occ2)) {
                                detail::finalize_double_push_ep(mi2.child, static_cast<int8_t>(to_one), occ2);
                                sort_identical_pieces(mi2.child);
                                if (!emit_move(mi2)) { if (out_move_count) *out_move_count = count; return false; }
                            }
                        }
                    }
                }
            }

            // 3. Normal pawn captures (and capture-promotions)
            uint64_t caps = bb.pawn_att[stm][from_sq] & enemy_occ;
            while (caps) {
                int to_sq = pop_lsb(caps);
                int cap_idx = slot_at[to_sq];
                uint64_t child_occ = occ ^ bit(from_sq); // to_sq remains occupied
                if (sq_rank(to_sq) == promo_rank) {
                    static constexpr PieceType kPromos[4] = {PT_QUEEN, PT_ROOK, PT_BISHOP, PT_KNIGHT};
                    for (PieceType ppt : kPromos) {
                        MoveInfo mi{};
                        mi.child = pos;
                        mi.child.sq[idx] = static_cast<uint8_t>(to_sq);
                        mi.child.piece[idx] = make_piece(stm, ppt);
                        // Remove captured piece
                        for (int k = cap_idx + 1; k < mi.child.n_pieces; ++k) {
                            mi.child.sq[k - 1] = mi.child.sq[k];
                            mi.child.piece[k - 1] = mi.child.piece[k];
                        }
                        --mi.child.n_pieces;
                        mi.child.white_to_move = !pos.white_to_move;
                        mi.child.ep_sq = NO_EP;
                        if (detail::king_safe_after_move(mi.child, stm, child_occ)) {
                            normalize_piece_order(mi.child);
                            mi.is_capture = true;
                            mi.is_promotion = true;
                            if (!emit_move(mi)) { if (out_move_count) *out_move_count = count; return false; }
                        }
                    }
                } else {
                    MoveInfo mi{};
                    mi.child = pos;
                    mi.child.sq[idx] = static_cast<uint8_t>(to_sq);
                    for (int k = cap_idx + 1; k < mi.child.n_pieces; ++k) {
                        mi.child.sq[k - 1] = mi.child.sq[k];
                        mi.child.piece[k - 1] = mi.child.piece[k];
                    }
                    --mi.child.n_pieces;
                    mi.child.white_to_move = !pos.white_to_move;
                    mi.child.ep_sq = NO_EP;
                    if (detail::king_safe_after_move(mi.child, stm, child_occ)) {
                        normalize_piece_order(mi.child);
                        mi.is_capture = true;
                        if (!emit_move(mi)) { if (out_move_count) *out_move_count = count; return false; }
                    }
                }
            }

            // 4. En-passant capture
            if (pos.ep_sq >= 0 && pos.ep_sq < 64 && (bb.pawn_att[stm][from_sq] & bit(pos.ep_sq))) {
                int cap_sq = (stm == WHITE) ? (pos.ep_sq - 8) : (pos.ep_sq + 8);
                int cap_idx = slot_at[cap_sq];
                if (cap_idx >= 2 && pos.piece[cap_idx] == make_piece(opp, PT_PAWN)) {
                    uint64_t child_occ = (occ ^ bit(from_sq) ^ bit(cap_sq)) | bit(pos.ep_sq);
                    MoveInfo mi{};
                    mi.child = pos;
                    mi.child.sq[idx] = static_cast<uint8_t>(pos.ep_sq);
                    for (int k = cap_idx + 1; k < mi.child.n_pieces; ++k) {
                        mi.child.sq[k - 1] = mi.child.sq[k];
                        mi.child.piece[k - 1] = mi.child.piece[k];
                    }
                    --mi.child.n_pieces;
                    mi.child.white_to_move = !pos.white_to_move;
                    mi.child.ep_sq = NO_EP;
                    if (detail::king_safe_after_move(mi.child, stm, child_occ)) {
                        normalize_piece_order(mi.child);
                        mi.is_capture = true;
                        mi.is_ep = true;
                        if (!emit_move(mi)) { if (out_move_count) *out_move_count = count; return false; }
                    }
                }
            }
            continue;
        }

        // Non-pawn piece (K, Q, R, B, N)
        (void)pt;
        uint64_t targets = bb.piece_attacks(pos.piece[idx], from_sq, occ) & ~friendly_occ;
        while (targets) {
            int to_sq = pop_lsb(targets);
            int cap_idx = -1;
            if constexpr (!Pawnless) {
                cap_idx = slot_at[to_sq];
            } else if (enemy_occ & bit(to_sq)) {
                for (int k = 2; k < pos.n_pieces; ++k) {
                    if (pos.sq[k] == to_sq) { cap_idx = k; break; }
                }
            }
            uint64_t child_occ = (occ ^ bit(from_sq)) | bit(to_sq);

            MoveInfo mi{};
            mi.child = pos;
            mi.child.sq[idx] = static_cast<uint8_t>(to_sq);
            mi.child.white_to_move = !pos.white_to_move;
            mi.child.ep_sq = NO_EP;

            if (cap_idx >= 0) {
                for (int k = cap_idx + 1; k < mi.child.n_pieces; ++k) {
                    mi.child.sq[k - 1] = mi.child.sq[k];
                    mi.child.piece[k - 1] = mi.child.piece[k];
                }
                --mi.child.n_pieces;
                mi.is_capture = true;
            }

            if (detail::king_safe_after_move(mi.child, stm, child_occ)) {
                if (cap_idx >= 0) normalize_piece_order(mi.child);
                else sort_identical_pieces(mi.child);
                if (!emit_move(mi)) { if (out_move_count) *out_move_count = count; return false; }
            }
        }
    }

    if (out_move_count) *out_move_count = count;
    return true;
}

// Reusable 1-ply side-to-move elimination template.
// - Only valid in WdlMode::UNBOUNDED (asserted).
// - Evaluates captures, promotions, and EP captures via `reg.eval_subposition(child)`.
// - Evaluates quiet moves via `eval_weak_quiet(const Position& child)`, which returns
//   0 (Loss), 1 (Draw), 2 (Win), or 255 (WDL_ABSTAIN) from child's STM perspective.
// - Short-circuits immediately on the first winning move (2 - child_wdl == WDL_WIN).
// - Returns WDL_ABSTAIN (255) only if no winning move was found and at least one quiet move abstained.
template <bool Pawnless = false, typename WeakEvalFn>
inline uint8_t eval_by_1ply_lookahead(const Position& pos,
                                      const EndgameRegistry& reg,
                                      WeakEvalFn&& eval_weak_quiet) {
    assert(reg.mode == WdlMode::UNBOUNDED);

    uint8_t best = WDL_LOSS;
    bool has_abstain = false;
    int legal_moves = 0;

    bool finished = for_each_legal_move<Pawnless>(pos, [&](const MoveInfo& mi) -> bool {
        uint8_t child_wdl;
        if (mi.is_capture || mi.is_promotion) {
            child_wdl = reg.eval_subposition(mi.child);
        } else {
            child_wdl = eval_weak_quiet(mi.child);
        }

        if (child_wdl == WDL_ABSTAIN) {
            has_abstain = true;
            return true; // keep searching for a winning move!
        }

        uint8_t our_wdl = static_cast<uint8_t>(2u - child_wdl);
        if (our_wdl > best) best = our_wdl;
        if (best == WDL_WIN) return false; // early exit on forced win
        return true;
    }, &legal_moves);

    if (!finished) return WDL_WIN;
    if (legal_moves == 0) {
        Color stm = pos.white_to_move ? WHITE : BLACK;
        return BB().in_check(pos, stm) ? WDL_LOSS : WDL_DRAW;
    }
    if (has_abstain) return WDL_ABSTAIN;
    return best;
}

}  // namespace syz

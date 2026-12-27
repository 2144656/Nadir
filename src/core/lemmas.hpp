#pragma once

#include "bitboards.hpp"
#include "lookahead.hpp"
#include "registry.hpp"
#include "types.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>

namespace syz {
namespace lemmas {

// Lazy, piece-agnostic tactical & endgame lemmas.
// Every helper evaluates only the bitboards it needs and uses zero global allocations.

inline int count_legal_moves(const Position& pos) noexcept {
    int cnt = 0;
    for_each_legal_move(pos, [](const MoveInfo&) { return true; }, &cnt);
    return cnt;
}

inline bool has_any_legal_move(const Position& pos) noexcept {
    int cnt = 0;
    for_each_legal_move(pos, [](const MoveInfo&) { return false; }, &cnt);
    return cnt > 0;
}

inline bool is_stalemate(const Position& pos) noexcept {
    Color stm = pos.white_to_move ? WHITE : BLACK;
    if (BB().in_check(pos, stm)) return false;
    return !has_any_legal_move(pos);
}

inline bool is_checkmate(const Position& pos) noexcept {
    Color stm = pos.white_to_move ? WHITE : BLACK;
    if (!BB().in_check(pos, stm)) return false;
    return !has_any_legal_move(pos);
}

// True iff side to move has a legal move that immediately checkmates the opponent.
inline bool is_mate_in_1(const Position& pos) noexcept {
    bool found = false;
    for_each_legal_move(pos, [&](const MoveInfo& mi) -> bool {
        if (is_checkmate(mi.child)) {
            found = true;
            return false;
        }
        return true;
    });
    return found;
}

// Returns true iff `sq` is defended by at least one piece of `defender_color` (ignoring pins).
inline bool is_square_defended(const Position& pos, int sq, Color defender_color, uint64_t occ) noexcept {
    return BB().is_attacked_by(pos, sq, defender_color, occ);
}

// Returns true iff piece at index `idx` is attacked by enemy and has zero defenders (pseudo-hanging).
inline bool is_piece_hanging(const Position& pos, int idx) noexcept {
    const auto& bb = BB();
    uint64_t occ = bb.occupancy(pos);
    Color own = piece_color(pos.piece[idx]);
    Color opp = (own == WHITE) ? BLACK : WHITE;
    int sq = pos.sq[idx];
    return bb.is_attacked_by(pos, sq, opp, occ) && !bb.is_attacked_by(pos, sq, own, occ);
}

// Returns bitboard of pinned pieces belonging to `side` (pinned to `side`'s king by enemy sliders),
// handling BOTH orthogonal AND diagonal rays.
inline uint64_t pinned_pieces_mask(const Position& pos, Color side, uint64_t occ) noexcept {
    const auto& bb = BB();
    int ksq = (side == WHITE) ? pos.sq[0] : pos.sq[1];
    Color opp = (side == WHITE) ? BLACK : WHITE;
    uint64_t friendly = 0ULL;
    for (int i = 0; i < pos.n_pieces; ++i) {
        if (piece_color(pos.piece[i]) == side) friendly |= bit(pos.sq[i]);
    }
    uint64_t pinned = 0ULL;
    for (int i = 2; i < pos.n_pieces; ++i) {
        if (piece_color(pos.piece[i]) != opp) continue;
        PieceType pt = piece_type(pos.piece[i]);
        int ssq = pos.sq[i];
        bool aligned = false;
        if (pt == PT_ROOK) aligned = bb.is_orth(ssq, ksq);
        else if (pt == PT_BISHOP) aligned = bb.is_diag(ssq, ksq);
        else if (pt == PT_QUEEN) aligned = bb.is_orth(ssq, ksq) || bb.is_diag(ssq, ksq);
        if (!aligned) continue;

        uint64_t between = bb.between[ssq][ksq] & occ;
        if (popcount64(between) == 1 && (between & friendly)) {
            pinned |= between;
        }
    }
    return pinned;
}

inline bool is_piece_pinned_to_king(const Position& pos, int idx) noexcept {
    uint64_t occ = BB().occupancy(pos);
    Color side = piece_color(pos.piece[idx]);
    return (pinned_pieces_mask(pos, side, occ) & bit(pos.sq[idx])) != 0ULL;
}

// True iff side to move is in single slider check (orthogonal OR diagonal) and a non-king piece
// can legally interpose on a square strictly between the checker and the king.
inline bool can_block_slider_check(const Position& pos) noexcept {
    const auto& bb = BB();
    Color stm = pos.white_to_move ? WHITE : BLACK;
    Color opp = pos.white_to_move ? BLACK : WHITE;
    int ksq = (stm == WHITE) ? pos.sq[0] : pos.sq[1];
    uint64_t occ = bb.occupancy(pos);
    uint64_t checkers = bb.attackers_to(pos, ksq, opp, occ);
    if (popcount64(checkers) != 1) return false;

    int csq = ctz64(checkers);
    int cidx = -1;
    for (int i = 2; i < pos.n_pieces; ++i) {
        if (pos.sq[i] == csq) { cidx = i; break; }
    }
    if (cidx < 0) return false;
    PieceType cpt = piece_type(pos.piece[cidx]);
    if (cpt != PT_BISHOP && cpt != PT_ROOK && cpt != PT_QUEEN) return false;

    uint64_t block_sqs = bb.between[csq][ksq];
    if (!block_sqs) return false;

    bool can_block = false;
    for_each_legal_move(pos, [&](const MoveInfo& mi) -> bool {
        if (!mi.is_capture) {
            int moved_ksq = (stm == WHITE) ? mi.child.sq[0] : mi.child.sq[1];
            if (moved_ksq == ksq) {
                // Non-king quiet move: check if any friendly piece now sits on block_sqs
                for (int i = 2; i < mi.child.n_pieces; ++i) {
                    if (piece_color(mi.child.piece[i]) == stm && (block_sqs & bit(mi.child.sq[i]))) {
                        can_block = true;
                        return false;
                    }
                }
            }
        }
        return true;
    });
    return can_block;
}

// True iff side to move has a legal capture (or capture-promo) whose subposition in `reg`
// gives us WDL_WIN (`2 - reg.eval_subposition(child) == WDL_WIN`).
inline bool has_safe_winning_capture(const Position& pos, const EndgameRegistry& reg) noexcept {
    bool found = false;
    for_each_legal_move(pos, [&](const MoveInfo& mi) -> bool {
        if (!mi.is_capture) return true;
        if (2 - reg.eval_subposition(mi.child) == WDL_WIN) {
            found = true;
            return false;
        }
        return true;
    });
    return found;
}

// True iff side to move has a legal capture (or capture-promo) whose subposition in `reg`
// guarantees at least a draw (`2 - reg.eval_subposition(child) >= WDL_DRAW`).
inline bool has_safe_drawing_capture(const Position& pos, const EndgameRegistry& reg) noexcept {
    bool found = false;
    for_each_legal_move(pos, [&](const MoveInfo& mi) -> bool {
        if (!mi.is_capture) return true;
        if (2 - reg.eval_subposition(mi.child) >= WDL_DRAW) {
            found = true;
            return false;
        }
        return true;
    });
    return found;
}

// True iff piece `idx` directly attacks at least 2 distinct enemy pieces simultaneously.
inline bool has_fork_attack(const Position& pos, int idx) noexcept {
    const auto& bb = BB();
    uint64_t occ = bb.occupancy(pos);
    Color own = piece_color(pos.piece[idx]);
    uint64_t enemy_occ = 0ULL;
    for (int i = 0; i < pos.n_pieces; ++i) {
        if (piece_color(pos.piece[i]) != own) enemy_occ |= bit(pos.sq[i]);
    }
    uint64_t hits = bb.piece_attacks(pos.piece[idx], pos.sq[idx], occ) & enemy_occ;
    return popcount64(hits) >= 2;
}

// True iff slider `idx` skewering an enemy king (or high-value piece) attacks another enemy piece right behind it on the same ray.
inline bool has_skewer_ray(const Position& pos, int idx) noexcept {
    PieceType pt = piece_type(pos.piece[idx]);
    if (pt != PT_ROOK && pt != PT_BISHOP && pt != PT_QUEEN) return false;
    const auto& bb = BB();
    uint64_t occ = bb.occupancy(pos);
    int ssq = pos.sq[idx];
    Color own = piece_color(pos.piece[idx]);
    Color opp = (own == WHITE) ? BLACK : WHITE;
    int opp_ksq = (opp == WHITE) ? pos.sq[0] : pos.sq[1];

    uint64_t att1 = bb.piece_attacks(pos.piece[idx], ssq, occ);
    if (!(att1 & bit(opp_ksq))) return false; // front target is enemy king
    // Remove enemy king and see if slider now attacks another enemy piece on the same line beyond opp_ksq
    uint64_t att2 = bb.piece_attacks(pos.piece[idx], ssq, occ ^ bit(opp_ksq));
    uint64_t beyond = att2 & ~att1 & bb.line[ssq][opp_ksq];
    for (int i = 2; i < pos.n_pieces; ++i) {
        if (piece_color(pos.piece[i]) == opp && (beyond & bit(pos.sq[i]))) return true;
    }
    return false;
}

// Rule of the square for an unassisted pawn: is `defender_king_sq` inside the promotion square
// (including pawn's own first-move double-step effective rank)?
inline bool king_in_pawn_square(int pawn_sq, Color pawn_color, bool defender_to_move, int defender_king_sq) noexcept {
    int pr = sq_rank(pawn_sq);
    int pf = sq_file(pawn_sq);
    int promo_rank = (pawn_color == WHITE) ? 7 : 0;
    int eff_pr = pr;
    if (pawn_color == WHITE && pr == 1) eff_pr = 2;
    else if (pawn_color == BLACK && pr == 6) eff_pr = 5;

    int steps_to_promo = std::abs(promo_rank - eff_pr);
    if (defender_to_move) ++steps_to_promo; // wait: if defender moves first, defender gets one extra step?
    // Wait: if pawn is on rank 4 (4 steps to 8), and defender is to move:
    // After defender moves, pawn advances (3 steps left)... so defender needs dist <= steps_to_promo!
    // If PAWN is to move, pawn steps first, so steps_to_promo reduces by 1 before defender moves ->
    // wait: if pawn moves first, effective dist for defender to catch is <= steps_to_promo - 1 + 1?
    // Let's use the exact standard rule:
    // Distance from defender king to promotion square (pf, promo_rank):
    //   - If pawn to move: defender catches iff chebyshev(dk, promo_sq) <= steps_to_promo
    //     (Wait: e.g. pawn on a6 -> 2 steps to a8. WTM: 1. a7 (1 left) Kb7, 2. a8Q Kxa8! Wait: Kb7 catches at dist=1? No, a8 is promo sq: Ka6 is dist 2 from a8 -> 1. a7 Kb7 2. a8Q Kxa8! So dist <= 2 catches!)
    //   - Let's verify: WTM, pawn a6 (steps=2), BK c6 (cheb(c6, a8)=2): 1. a7 Kb7 2. a8=Q Kxa8! Yes, dist <= steps!
    //   - If BTM (defender to move), pawn a6 (steps=2), BK d6 (cheb(d6, a8)=3): 1... Kc7 2. a7 Kb7 3. a8=Q Kxa8! Yes, dist <= steps + 1!
    int promo_sq = make_sq(pf, promo_rank);
    int dist = BB().chebyshev[defender_king_sq][promo_sq];
    int limit = defender_to_move ? (steps_to_promo + 1) : steps_to_promo;
    return dist <= limit;
}

// Wrong-rook-pawn + wrong-colored-bishop draw detector (no other pieces besides WK, BK, bishop, pawn(s)).
inline bool rook_pawn_wrong_bishop_draw(const Position& pos, int bishop_idx, int pawn_idx) noexcept {
    int bsq = pos.sq[bishop_idx];
    int psq = pos.sq[pawn_idx];
    int pf = sq_file(psq);
    if (pf != 0 && pf != 7) return false;
    Color pc = piece_color(pos.piece[pawn_idx]);
    int promo_sq = make_sq(pf, pc == WHITE ? 7 : 0);
    if (BB().same_sq_color(bsq, promo_sq)) return false; // right bishop
    int def_k = (pc == WHITE) ? pos.sq[1] : pos.sq[0];
    // Safe if defender king sits on the promotion square or adjacent to it (on a8/b8/a7/b7 for a-pawn)
    return BB().chebyshev[def_k][promo_sq] <= 1;
}

// Direct king opposition (same file or rank, distance == 2).
inline bool king_direct_opposition(int wk, int bk) noexcept {
    int df = std::abs(sq_file(wk) - sq_file(bk));
    int dr = std::abs(sq_rank(wk) - sq_rank(bk));
    return (df == 0 && dr == 2) || (dr == 0 && df == 2);
}

// Insufficient mating material (strictly dead 3-value WDL draws: only KvK, KBvK, KNvK).
// NOTE: All four 4-piece minor-only classes (KNNvK, KBvKB, KBvKN, KNvKN) contain rare corner/edge
// checkmates and mate-in-1s in Syzygy/Fathom UNBOUNDED WDL; never hardcode them as unconditional draws.
inline bool insufficient_mating_material(const Position& pos) noexcept {
    if (pos.n_pieces == 2) return true;
    if (pos.n_pieces == 3) {
        PieceType pt = piece_type(pos.piece[2]);
        return pt == PT_BISHOP || pt == PT_KNIGHT;
    }
    return false;
}

// ============================================================================
// Shared D8 / corner-edge geometry & exact bare-king conversion certificates
// (factored across 3p, 4p, and 5p decoders)
// ============================================================================

inline constexpr bool is_corner_sq(unsigned s) noexcept {
    return ((0x8100000000000081ULL >> s) & 1ULL) != 0ULL;
}

inline constexpr bool is_edge_sq(unsigned s) noexcept {
    return ((0xFF818181818181FFULL >> s) & 1ULL) != 0ULL;
}

inline constexpr unsigned transpose_sq(unsigned s) noexcept {
    return ((s & 7u) << 3) | (s >> 3);
}

// Exact bitboard inverse of D8 transform flags (bit 0 = flip-file, bit 1 = flip-rank, bit 2 = transpose).
inline uint64_t d8_inverse_mask(uint64_t v, unsigned t) noexcept {
    if (t & 4u) {
        uint64_t z = (v ^ (v >> 7)) & 0x00AA00AA00AA00AAULL;
        v ^= z ^ (z << 7);
        z = (v ^ (v >> 14)) & 0x0000CCCC0000CCCCULL;
        v ^= z ^ (z << 14);
        z = (v ^ (v >> 28)) & 0x00000000F0F0F0F0ULL;
        v ^= z ^ (z << 28);
    }
    if (t & 2u) {
        v = ((v & 0x00000000000000FFULL) << 56) | ((v & 0x000000000000FF00ULL) << 40) |
            ((v & 0x0000000000FF0000ULL) << 24) | ((v & 0x00000000FF000000ULL) << 8)  |
            ((v & 0x000000FF00000000ULL) >> 8)  | ((v & 0x0000FF0000000000ULL) >> 24) |
            ((v & 0x00FF000000000000ULL) >> 40) | ((v & 0xFF00000000000000ULL) >> 56);
    }
    if (t & 1u) {
        v = ((v >> 1) & 0x5555555555555555ULL) | ((v & 0x5555555555555555ULL) << 1);
        v = ((v >> 2) & 0x3333333333333333ULL) | ((v & 0x3333333333333333ULL) << 2);
        v = ((v >> 4) & 0x0F0F0F0F0F0F0F0FULL) | ((v & 0x0F0F0F0F0F0F0F0FULL) << 4);
    }
    return v;
}

// Exact KRvK corner stalemate test (17 canonical corner configurations).
// Preconditions: distinct 0..63 squares, nonadjacent kings, bare king `bk` to move,
// rook `r` is NOT legally capturable by `bk`.
inline bool safe_rook_conversion_stalemate_corner17(unsigned bk, unsigned wk, unsigned r) noexcept {
    if ((bk ^ (bk >> 1)) & 27u) return false;
    wk ^= bk;
    r ^= bk;
    return (wk == 2u && r >= 9u && r <= 15u) ||
           (wk == 16u && (r & 7u) == 1u && r >= 9u) ||
           (r == 9u && (wk == 10u || wk == 17u || wk == 18u));
}

// Exact KRvK Black-to-move loss certificate (UNBOUNDED WDL).
// Returns true iff the bare king `bk` loses against king `wk` + rook `r`.
inline bool krvk_bare_king_loses(unsigned wk, unsigned bk, unsigned r) noexcept {
    const auto& bb = BB();
    const uint64_t rb = bit(static_cast<int>(r));
    if ((bb.king[bk] & rb) && !(bb.king[wk] & rb)) return false;
    return !safe_rook_conversion_stalemate_corner17(bk, wk, r);
}

// Exact KQvK Black-to-move loss certificate (UNBOUNDED WDL).
// Returns true iff the bare king `bk` loses against king `wk` + queen `q`.
inline bool kqvk_bare_king_loses(unsigned wk, unsigned bk, unsigned q) noexcept {
    const auto& bb = BB();
    const uint64_t qb = bit(static_cast<int>(q));
    if ((bb.king[bk] & qb) && !(bb.king[wk] & qb)) return false;
    const uint64_t q_att = bb.queen_attacks(static_cast<int>(q), bit(static_cast<int>(wk)) | qb);
    if (q_att & bit(static_cast<int>(bk))) return true;
    return (bb.king[bk] & ~(bb.king[wk] | q_att)) != 0ULL;
}

// Unified Black-to-move WDL for 4p classes where White always wins on WTM and Black's ONLY
// draws on BTM are stalemate or a safe capture of a square in `draw_capture_mask`
// (exact for KQQvK, KQRvK, KQBvK, KQNvK, KRRvK, KRBvK, KRNvK).
// `attacked_no_bk` must be the union of all White attacks computed with BK removed from occupancy.
inline uint8_t eval_bare_king_two_attackers_btm(unsigned bk,
                                                uint64_t attacked_no_bk,
                                                uint64_t draw_capture_mask = 0ULL) noexcept {
    const uint64_t legal = BB().king[bk] & ~attacked_no_bk;
    if (legal & draw_capture_mask) return WDL_DRAW;
    if (legal == 0ULL && (attacked_no_bk & bit(static_cast<int>(bk))) == 0ULL) return WDL_DRAW;
    return WDL_LOSS;
}

}  // namespace lemmas
}  // namespace syz

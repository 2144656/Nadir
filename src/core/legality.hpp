#pragma once

#include "bitboards.hpp"
#include "types.hpp"

namespace syz {

// Check whether a specific en-passant capture from `from_sq` to `pos.ep_sq`
// leaves the moving side's king safe (handles 5p horizontal discovered pins!).
inline bool is_ep_capture_legal(const Position& pos, int from_sq, uint64_t occ) noexcept {
    if (pos.ep_sq < 0 || pos.ep_sq >= 64) return false;
    Color stm = pos.white_to_move ? WHITE : BLACK;
    Color opp = pos.white_to_move ? BLACK : WHITE;
    int cap_sq = pos.white_to_move ? (pos.ep_sq - 8) : (pos.ep_sq + 8);
    int ksq = (stm == WHITE) ? pos.sq[0] : pos.sq[1];

    uint64_t new_occ = (occ ^ bit(from_sq) ^ bit(cap_sq)) | bit(pos.ep_sq);
    const auto& bb = BB();
    uint64_t kbit = bit(ksq);
    for (int i = 0; i < pos.n_pieces; ++i) {
        if (piece_color(pos.piece[i]) != opp) continue;
        if (pos.sq[i] == cap_sq) continue; // captured pawn removed
        if (bb.piece_attacks(pos.piece[i], pos.sq[i], new_occ) & kbit) {
            return false;
        }
    }
    return true;
}

// Returns true iff the side to move has at least one legal en-passant capture to pos.ep_sq.
inline bool has_legal_ep_capture(const Position& pos, uint64_t occ) noexcept {
    if (pos.ep_sq < 0 || pos.ep_sq >= 64) return false;
    Color stm = pos.white_to_move ? WHITE : BLACK;
    int expected_rank = pos.white_to_move ? 5 : 2;
    if (sq_rank(pos.ep_sq) != expected_rank) return false;

    int cap_sq = pos.white_to_move ? (pos.ep_sq - 8) : (pos.ep_sq + 8);
    uint8_t opp_pawn = make_piece(pos.white_to_move ? BLACK : WHITE, PT_PAWN);
    bool has_cap_pawn = false;
    for (int i = 2; i < pos.n_pieces; ++i) {
        if (pos.sq[i] == cap_sq && pos.piece[i] == opp_pawn) { has_cap_pawn = true; break; }
    }
    if (!has_cap_pawn) return false;

    uint8_t stm_pawn = make_piece(stm, PT_PAWN);
    int ep_f = sq_file(pos.ep_sq);
    int cap_r = sq_rank(cap_sq);
    for (int i = 2; i < pos.n_pieces; ++i) {
        if (pos.piece[i] != stm_pawn) continue;
        if (sq_rank(pos.sq[i]) == cap_r && std::abs(sq_file(pos.sq[i]) - ep_f) == 1) {
            if (is_ep_capture_legal(pos, pos.sq[i], occ)) return true;
        }
    }
    return false;
}

// Strict local legality checker, unified across enumeration, sampling, and verification.
// Matches python-chess Board.status() for 3p-6p pawnless and pawned (+ en passant) positions.
inline bool is_locally_legal(const Position& pos) noexcept {
    if (pos.n_pieces < 2 || pos.n_pieces > MAX_PIECES) return false;

    const auto& bb = BB();
    uint64_t occ = 0ULL;
    bool has_wk = false, has_bk = false;
    int wk = -1, bk = -1;

    for (int i = 0; i < pos.n_pieces; ++i) {
        int s = pos.sq[i];
        if (s < 0 || s >= 64) return false;
        uint64_t b = bit(s);
        if (occ & b) return false; // overlapping pieces
        occ |= b;

        PieceType pt = piece_type(pos.piece[i]);
        if (pt == PT_NONE) return false;
        if (pt == PT_KING) {
            if (is_white_piece(pos.piece[i])) {
                if (has_wk) return false;
                has_wk = true; wk = s;
            } else {
                if (has_bk) return false;
                has_bk = true; bk = s;
            }
        } else if (pt == PT_PAWN) {
            int r = sq_rank(s);
            if (r == 0 || r == 7) return false; // no pawns on rank 1 or 8
        }
    }
    if (!has_wk || !has_bk) return false;
    if (bb.chebyshev[wk][bk] <= 1) return false; // adjacent kings

    Color stm = pos.white_to_move ? WHITE : BLACK;
    Color opp = pos.white_to_move ? BLACK : WHITE;
    int stm_king = (stm == WHITE) ? wk : bk;
    int opp_king = (opp == WHITE) ? wk : bk;

    // 1. Side that just moved cannot be in check.
    if (bb.is_attacked_by(pos, opp_king, stm, occ)) return false;

    // 2. Checkers on side to move: at most 2, never collinear, and valid double-check types.
    int checker_sq[3] = {-1, -1, -1};
    PieceType checker_pt[3] = {PT_NONE, PT_NONE, PT_NONE};
    int n_checkers = 0;
    uint64_t stm_kbit = bit(stm_king);
    for (int i = 2; i < pos.n_pieces; ++i) {
        if (piece_color(pos.piece[i]) != opp) continue;
        if (bb.piece_attacks(pos.piece[i], pos.sq[i], occ) & stm_kbit) {
            if (n_checkers < 3) {
                checker_sq[n_checkers] = pos.sq[i];
                checker_pt[n_checkers] = piece_type(pos.piece[i]);
            }
            ++n_checkers;
        }
    }
    if (n_checkers > 2) return false;
    if (n_checkers == 2) {
        // Two checkers cannot lie on the same line through the checked king.
        if (bb.aligned(stm_king, checker_sq[0], checker_sq[1])) return false;
        // At least one checker in a double check must be a slider (B/R/Q) discovered by the moved piece.
        auto is_slider = [](PieceType pt) {
            return pt == PT_BISHOP || pt == PT_ROOK || pt == PT_QUEEN;
        };
        if (!is_slider(checker_pt[0]) && !is_slider(checker_pt[1])) return false;
    }

    // 3. En passant state validation.
    if (pos.ep_sq != NO_EP) {
        if (pos.ep_sq < 0 || pos.ep_sq >= 64) return false;
        int expected_ep_rank = pos.white_to_move ? 5 : 2; // rank 6 if WTM, rank 3 if BTM
        if (sq_rank(pos.ep_sq) != expected_ep_rank) return false;

        int pushed_sq = pos.white_to_move ? (pos.ep_sq - 8) : (pos.ep_sq + 8);
        int origin_sq = pos.white_to_move ? (pos.ep_sq + 8) : (pos.ep_sq - 8);

        // Both ep_sq and origin_sq must be empty.
        if (occ & (bit(pos.ep_sq) | bit(origin_sq))) return false;

        // Enemy pawn must sit on pushed_sq.
        uint8_t opp_pawn = make_piece(opp, PT_PAWN);
        bool found_pushed = false;
        for (int i = 2; i < pos.n_pieces; ++i) {
            if (pos.sq[i] == pushed_sq && pos.piece[i] == opp_pawn) {
                found_pushed = true;
                break;
            }
        }
        if (!found_pushed) return false;

        // The previous move was a double pawn push from origin_sq to pushed_sq.
        // Therefore, before that push, stm_king could NOT already have been in check!
        // Reconstruct pre-push occupancy and verify every current checker was created by this push:
        //   either it is the pushed pawn itself, or a slider whose ray to stm_king passes through origin_sq.
        for (int c = 0; c < n_checkers; ++c) {
            if (checker_sq[c] == pushed_sq) continue;
            if ((bb.between[checker_sq[c]][stm_king] & bit(origin_sq)) == 0ULL) {
                return false; // impossible check-plus-EP state
            }
        }
        // Also, before the double push (pawn at origin_sq), opp_king was not allowed to be in check either,
        // wait: the double push could have blocked a check on opp_king (pushed_sq or ep_sq? no, pushed_sq blocks),
        // which is actually legal! What IS impossible is if the pushed pawn was pinned and left opp_king in check,
        // already checked by step 1 above.
    }

    return true;
}

}  // namespace syz

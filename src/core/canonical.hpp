#pragma once

#include "types.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <utility>

namespace syz {

struct SymmetryTables {
    uint8_t d8[8][64]   = {};
    uint8_t d8_inv[8]   = {0, 1, 2, 3, 4, 5, 7, 6}; // t=6 (rot90) <-> t=7 (rot270)
    int16_t kp_lut[64][64] = {}; // (canon_wk, canon_bk) -> 0..461 or -1
    uint8_t kp_wk[462]  = {};
    uint8_t kp_bk[462]  = {};
    uint8_t kp_stab_cnt[462] = {};
    uint8_t kp_stab[462][8]  = {};

    SymmetryTables() noexcept { init(); }

    void init() noexcept;
};

const SymmetryTables& SYM() noexcept;

inline bool position_has_pawns(const Position& pos) noexcept {
    for (int i = 2; i < pos.n_pieces; ++i) {
        if (piece_type(pos.piece[i]) == PT_PAWN) return true;
    }
    return false;
}

// Sort pieces into canonical layout:
//   index 0 = WK, index 1 = BK,
//   indices 2..n-1 = White (Q,R,B,N,P) then Black (Q,R,B,N,P),
//   with identical-piece slots sorted in ascending square order.
inline void normalize_piece_order(Position& pos) noexcept {
    // Ensure WK is at 0, BK is at 1
    int wk_idx = -1, bk_idx = -1;
    for (int i = 0; i < pos.n_pieces; ++i) {
        if (pos.piece[i] == make_piece(WHITE, PT_KING)) wk_idx = i;
        else if (pos.piece[i] == make_piece(BLACK, PT_KING)) bk_idx = i;
    }
    if (wk_idx > 0) {
        std::swap(pos.sq[0], pos.sq[wk_idx]);
        std::swap(pos.piece[0], pos.piece[wk_idx]);
        if (bk_idx == 0) bk_idx = wk_idx;
    }
    if (bk_idx > 1) {
        std::swap(pos.sq[1], pos.sq[bk_idx]);
        std::swap(pos.piece[1], pos.piece[bk_idx]);
    }
    // Insertion sort extras (n_pieces <= 6, tiny constant loop)
    for (int i = 3; i < pos.n_pieces; ++i) {
        uint8_t s = pos.sq[i], p = pos.piece[i];
        int key_c = piece_color(p);
        int key_o = piece_type_order(piece_type(p));
        int j = i - 1;
        while (j >= 2) {
            int jc = piece_color(pos.piece[j]);
            int jo = piece_type_order(piece_type(pos.piece[j]));
            bool greater = (jc > key_c) || (jc == key_c && jo > key_o) ||
                           (jc == key_c && jo == key_o && pos.sq[j] > s);
            if (!greater) break;
            pos.sq[j + 1] = pos.sq[j];
            pos.piece[j + 1] = pos.piece[j];
            --j;
        }
        pos.sq[j + 1] = s;
        pos.piece[j + 1] = p;
    }
    for (int i = pos.n_pieces; i < MAX_PIECES; ++i) {
        pos.sq[i] = NO_SQUARE;
        pos.piece[i] = 0;
    }
}

// Sort identical pieces only (assumes piece types are already in canonical order).
inline void sort_identical_pieces(Position& pos) noexcept {
    for (int i = 2; i < pos.n_pieces; ++i) {
        for (int j = i + 1; j < pos.n_pieces; ++j) {
            if (pos.piece[i] == pos.piece[j] && pos.sq[j] < pos.sq[i]) {
                std::swap(pos.sq[i], pos.sq[j]);
            }
        }
    }
}

// Apply a D8 symmetry t in 0..7 to a Position (for pawned positions only t=0 or t=1 is valid).
inline Position apply_symmetry(const Position& pos, int t) noexcept {
    const auto& sym = SYM();
    Position out = pos;
    for (int i = 0; i < out.n_pieces; ++i) {
        out.sq[i] = sym.d8[t][out.sq[i]];
    }
    if (out.ep_sq >= 0 && out.ep_sq < 64) {
        out.ep_sq = static_cast<int8_t>(sym.d8[t][out.ep_sq]);
    }
    sort_identical_pieces(out);
    return out;
}

// Color-dual transformation: swaps White <-> Black, flips ranks (sq ^ 56), flips white_to_move.
// Preserves side-to-move WDL identically!
inline Position flip_color_dual(const Position& pos) noexcept {
    Position out = pos;
    for (int i = 0; i < out.n_pieces; ++i) {
        out.sq[i] = static_cast<uint8_t>(flip_rank_sq(out.sq[i]));
        out.piece[i] = flip_piece_color(out.piece[i]);
    }
    out.white_to_move = !out.white_to_move;
    if (out.ep_sq >= 0 && out.ep_sq < 64) {
        out.ep_sq = static_cast<int8_t>(flip_rank_sq(out.ep_sq));
    }
    normalize_piece_order(out);
    return out;
}

// Compare two already-sorted Positions in canonical order:
//   - Pawnless: lexicographical on (sq[0], sq[1], sq[2..n-1]).
//   - Pawned: lexicographical on (pawn squares in piece order..., wk, bk, non-pawn extras..., ep_sq).
//     Putting pawns first guarantees that for any 1-pawn or White+Black 1v1 pawn class,
//     the leading pawn ALWAYS maps to files a..d (0..3) with zero stabilizer ties,
//     while multi-pawn classes (KPPvK, KPPvKP, etc.) break mirror ties deterministically.
inline int compare_canonical_tuple(const Position& a, const Position& b, bool has_pawns) noexcept {
    if (!has_pawns) {
        for (int i = 0; i < a.n_pieces; ++i) {
            if (a.sq[i] != b.sq[i]) return a.sq[i] < b.sq[i] ? -1 : 1;
        }
        return 0;
    }
    // 1. Compare all pawns in piece order
    for (int i = 2; i < a.n_pieces; ++i) {
        if (piece_type(a.piece[i]) == PT_PAWN) {
            if (a.sq[i] != b.sq[i]) return a.sq[i] < b.sq[i] ? -1 : 1;
        }
    }
    // 2. Compare kings
    if (a.sq[0] != b.sq[0]) return a.sq[0] < b.sq[0] ? -1 : 1;
    if (a.sq[1] != b.sq[1]) return a.sq[1] < b.sq[1] ? -1 : 1;
    // 3. Compare non-pawn extras
    for (int i = 2; i < a.n_pieces; ++i) {
        if (piece_type(a.piece[i]) != PT_PAWN) {
            if (a.sq[i] != b.sq[i]) return a.sq[i] < b.sq[i] ? -1 : 1;
        }
    }
    // 4. Compare ep_sq (only relevant if completely mirror-symmetric with EP)
    if (a.ep_sq != b.ep_sq) return a.ep_sq < b.ep_sq ? -1 : 1;
    return 0;
}

// Canonicalize any 3p..6p Position (pawnless via D8, pawned via file-mirror {0, 1}).
// Preserves white_to_move and side-to-move WDL.
inline Position canonicalize_position(const Position& in, int* out_sym = nullptr) noexcept {
    Position base = in;
    normalize_piece_order(base);
    bool has_pawns = position_has_pawns(base);
    int n_syms = has_pawns ? 2 : 8; // t=0 (id), t=1 (file mirror ^ 7) for pawned; full D8 for pawnless

    Position best = apply_symmetry(base, 0);
    int best_t = 0;
    for (int t = 1; t < n_syms; ++t) {
        Position cand = apply_symmetry(base, t);
        if (compare_canonical_tuple(cand, best, has_pawns) < 0) {
            best = cand;
            best_t = t;
        }
    }
    if (out_sym) *out_sym = best_t;
    return best;
}

inline bool is_canonical_position(const Position& pos) noexcept {
    bool has_pawns = position_has_pawns(pos);
    // Check identical pieces are strictly sorted
    for (int i = 2; i < pos.n_pieces; ++i) {
        for (int j = i + 1; j < pos.n_pieces; ++j) {
            if (pos.piece[i] == pos.piece[j] && pos.sq[j] <= pos.sq[i]) return false;
        }
    }
    int n_syms = has_pawns ? 2 : 8;
    for (int t = 1; t < n_syms; ++t) {
        Position cand = apply_symmetry(pos, t);
        if (compare_canonical_tuple(cand, pos, has_pawns) < 0) return false;
    }
    return true;
}

}  // namespace syz

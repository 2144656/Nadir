#pragma once

#include "canonical.hpp"
#include "types.hpp"
#include <array>
#include <cstdint>

namespace syz {

// General 3p..5p combinatorial indexer (64-bit offsets/indices, zero heap allocations).
// Maps a canonical Position (for fixed side-to-move) into a dense [0, total_slots_per_turn)
// integer space without gaps for overlapping squares or duplicate-piece permutations.
//
// Pawnless (D8):
//   kp = SYM().kp_lut[wk][bk] in 0..461 (462 canonical king pairs).
//   Remaining extra pieces occupy distinct squares from the 62 non-king squares.
//   Grouped by identical (color, piece_type):
//     - Group of size 1: r in [0, rem)            -> factor rem
//     - Group of size 2: r0 < r1 -> C(r1,2) + r0  -> factor C(rem, 2)
//     - Group of size 3: r0 < r1 < r2 -> C(r2,3) + C(r1,2) + r0 -> factor C(rem, 3)
//
// Pawned (file-mirror):
//   Leading pawn (first pawn in piece order) is on files a..d, ranks 2..7 -> 24 squares (0..23).
//   Remaining pieces occupy distinct squares:
//     - Additional pawns of same color (grouped with leading pawn if identical, or in 48 pawn squares).
//     - Kings & non-pawn pieces in remaining available squares.
//   To stay maximally simple, bug-free, and fast for 3p..5p:
//     - Leading pawn: c0 = (rank-1)*4 + file in [0..23] (24)
//     - WK (excluding leading pawn): [0..62] (63)
//     - BK (excluding leading pawn, WK): [0..61] (62)
//     - Remaining extras in groups (same piece type & color sorted ascending):
//       if pawn group: rank over remaining non-occupied squares in 8..55 (48 squares minus occupied pawn sqs -> tight upper bound 48)
//       if piece group: rank over remaining non-occupied squares in 0..63.
struct CombinatorialSpec {
    MaterialClass mat;
    bool has_pawns = false;
    int lead_pawn_idx = -1; // index in Position::sq for leading pawn (if has_pawns)
    uint64_t slots_per_turn = 0;

    // Group decomposition for extras (excluding lead_pawn_idx if pawned).
    struct Group {
        uint8_t start = 0; // first index in Position::sq
        uint8_t count = 0; // 1, 2, or 3
        uint8_t piece = 0;
        bool is_pawn  = false;
    };
    Group groups[MAX_PIECES] = {};
    int n_groups = 0;

    static constexpr uint64_t binom(uint64_t n, uint64_t k) noexcept {
        if (k > n) return 0;
        if (k == 0 || k == n) return 1;
        if (k == 1) return n;
        if (k == 2) return n * (n - 1) / 2;
        if (k == 3) return n * (n - 1) * (n - 2) / 6;
        uint64_t r = 1;
        for (uint64_t i = 1; i <= k; ++i) r = r * (n - k + i) / i;
        return r;
    }

    static CombinatorialSpec build(const MaterialClass& mc) noexcept {
        CombinatorialSpec sp{};
        sp.mat = mc;
        sp.has_pawns = mc.has_pawns;

        // Find leading pawn (first pawn in piece[2..n-1]) if pawned
        if (sp.has_pawns) {
            for (int i = 2; i < mc.n_pieces; ++i) {
                if (piece_type(mc.piece[i]) == PT_PAWN) {
                    sp.lead_pawn_idx = i;
                    break;
                }
            }
        }

        // Partition extras (excluding lead_pawn_idx) into contiguous identical-piece groups
        int i = 2;
        while (i < mc.n_pieces) {
            if (i == sp.lead_pawn_idx) { ++i; continue; }
            uint8_t p = mc.piece[i];
            int start = i;
            int cnt = 0;
            while (i < mc.n_pieces && mc.piece[i] == p) {
                if (i == sp.lead_pawn_idx) { ++i; continue; }
                ++cnt;
                ++i;
            }
            if (cnt > 0) {
                sp.groups[sp.n_groups++] = Group{
                    static_cast<uint8_t>(start),
                    static_cast<uint8_t>(cnt),
                    p,
                    piece_type(p) == PT_PAWN
                };
            }
        }

        // Compute total dense slots per side-to-move
        if (!sp.has_pawns) {
            uint64_t total = 462ULL;
            uint64_t rem = 62ULL;
            for (int g = 0; g < sp.n_groups; ++g) {
                total *= binom(rem, sp.groups[g].count);
                rem -= sp.groups[g].count;
            }
            sp.slots_per_turn = total;
        } else {
            // Leading pawn: 24 canonical squares (files a..d, ranks 2..7)
            // Note: for multi-pawn same-color classes (e.g. KPPvK), the second pawn is >= lead_pawn
            // and can be on any of the remaining 47 pawn squares (ranks 2..7).
            // Using remaining board squares (63, 62, 61, ...) keeps rank/unrank completely uniform
            // and handles both pawn and non-pawn extras identically without subtle rank-window shifts!
            uint64_t total = 24ULL * 63ULL * 62ULL;
            uint64_t rem = 61ULL;
            for (int g = 0; g < sp.n_groups; ++g) {
                total *= binom(rem, sp.groups[g].count);
                rem -= sp.groups[g].count;
            }
            sp.slots_per_turn = total;
        }
        return sp;
    }

    // Rank a canonical Position into [0, slots_per_turn).
    // Precondition: pos is canonicalized (canonicalize_position) and matches this spec's material.
    uint64_t rank_canonical(const Position& pos) const noexcept {
        uint8_t placed[MAX_PIECES] = {};
        int n_placed = 0;

        auto rank_sq = [&](int s) noexcept -> uint64_t {
            uint64_t r = static_cast<uint64_t>(s);
            for (int k = 0; k < n_placed; ++k) {
                if (placed[k] < s) --r;
            }
            return r;
        };

        uint64_t idx = 0;
        uint64_t rem = 64;

        if (!has_pawns) {
            int kp = SYM().kp_lut[pos.sq[0]][pos.sq[1]];
            idx = static_cast<uint64_t>(kp);
            placed[n_placed++] = pos.sq[0];
            placed[n_placed++] = pos.sq[1];
            rem = 62;
        } else {
            int lp = pos.sq[lead_pawn_idx];
            uint64_t c0 = static_cast<uint64_t>((sq_rank(lp) - 1) * 4 + sq_file(lp));
            placed[n_placed++] = static_cast<uint8_t>(lp);

            uint64_t c1 = rank_sq(pos.sq[0]);
            placed[n_placed++] = pos.sq[0];

            uint64_t c2 = rank_sq(pos.sq[1]);
            placed[n_placed++] = pos.sq[1];

            idx = (c0 * 63ULL + c1) * 62ULL + c2;
            rem = 61;
        }

        for (int g = 0; g < n_groups; ++g) {
            const Group& grp = groups[g];
            uint64_t r[MAX_PIECES] = {};
            for (int k = 0; k < grp.count; ++k) {
                r[k] = rank_sq(pos.sq[grp.start + k]);
            }
            // Identical pieces in pos are sorted ascending, so r[0] < r[1] < ... < r[count-1]
            uint64_t g_rank = 0;
            for (int k = 0; k < grp.count; ++k) {
                g_rank += binom(r[k], static_cast<uint64_t>(k + 1));
            }
            uint64_t g_card = binom(rem, grp.count);
            idx = idx * g_card + g_rank;

            for (int k = 0; k < grp.count; ++k) {
                placed[n_placed++] = pos.sq[grp.start + k];
            }
            rem -= grp.count;
        }
        return idx;
    }

    // Convenience: canonicalize an arbitrary Position and return its dense index [0, slots_per_turn).
    uint64_t rank(const Position& pos) const noexcept {
        Position c = canonicalize_position(pos);
        return rank_canonical(c);
    }
};

}  // namespace syz

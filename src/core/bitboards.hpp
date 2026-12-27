#pragma once

#include "bits.hpp"
#include "types.hpp"
#include <cstdlib>

namespace syz {

static constexpr uint64_t FILE_A_BB = 0x0101010101010101ULL;
static constexpr uint64_t FILE_H_BB = 0x8080808080808080ULL;
static constexpr uint64_t RANK_1_BB = 0x00000000000000FFULL;
static constexpr uint64_t RANK_2_BB = 0x000000000000FF00ULL;
static constexpr uint64_t RANK_7_BB = 0x00FF000000000000ULL;
static constexpr uint64_t RANK_8_BB = 0xFF00000000000000ULL;
static constexpr uint64_t LIGHT_SQ_BB = 0x55AA55AA55AA55AAULL;
static constexpr uint64_t DARK_SQ_BB  = 0xAA55AA55AA55AA55ULL;

// Ray directions: 0..3 positive-index rays (N, E, NE, NW), 4..7 negative-index rays (S, W, SW, SE).
enum RayDir : int {
    RAY_N  = 0,
    RAY_E  = 1,
    RAY_NE = 2,
    RAY_NW = 3,
    RAY_S  = 4,
    RAY_W  = 5,
    RAY_SW = 6,
    RAY_SE = 7,
};

struct Bitboards {
    uint64_t king[64]           = {};
    uint64_t knight[64]         = {};
    uint64_t pawn_att[2][64]    = {}; // [WHITE/BLACK][sq] = squares attacked BY a pawn of color c at sq
    uint64_t ray[8][64]         = {}; // directional ray from sq (exclusive of sq)
    uint64_t between[64][64]    = {}; // strictly between a and b if aligned, else 0
    uint64_t line[64][64]       = {}; // full board line through a and b if aligned, else 0
    uint8_t  chebyshev[64][64]  = {};
    uint8_t  manhattan[64][64]  = {};

    Bitboards() noexcept { init(); }

    void init() noexcept;

    // Classical ray-bitboard slider attacks (zero magic tables, branch-light, exact).
    inline uint64_t pos_ray_attacks(int sq, RayDir d, uint64_t occ) const noexcept {
        uint64_t att = ray[d][sq];
        uint64_t blk = att & occ;
        if (blk) att ^= ray[d][ctz64(blk)];
        return att;
    }

    inline uint64_t neg_ray_attacks(int sq, RayDir d, uint64_t occ) const noexcept {
        uint64_t att = ray[d][sq];
        uint64_t blk = att & occ;
        if (blk) att ^= ray[d][msb64(blk)];
        return att;
    }

    inline uint64_t rook_attacks(int sq, uint64_t occ) const noexcept {
        return pos_ray_attacks(sq, RAY_N, occ) |
               pos_ray_attacks(sq, RAY_E, occ) |
               neg_ray_attacks(sq, RAY_S, occ) |
               neg_ray_attacks(sq, RAY_W, occ);
    }

    inline uint64_t bishop_attacks(int sq, uint64_t occ) const noexcept {
        return pos_ray_attacks(sq, RAY_NE, occ) |
               pos_ray_attacks(sq, RAY_NW, occ) |
               neg_ray_attacks(sq, RAY_SW, occ) |
               neg_ray_attacks(sq, RAY_SE, occ);
    }

    inline uint64_t queen_attacks(int sq, uint64_t occ) const noexcept {
        return rook_attacks(sq, occ) | bishop_attacks(sq, occ);
    }

    inline uint64_t piece_attacks(uint8_t p, int sq, uint64_t occ) const noexcept {
        switch (piece_type(p)) {
            case PT_KING:   return king[sq];
            case PT_KNIGHT: return knight[sq];
            case PT_PAWN:   return pawn_att[piece_color(p)][sq];
            case PT_BISHOP: return bishop_attacks(sq, occ);
            case PT_ROOK:   return rook_attacks(sq, occ);
            case PT_QUEEN:  return queen_attacks(sq, occ);
            default:        return 0ULL;
        }
    }

    inline bool aligned(int a, int b, int c) const noexcept {
        return (line[a][b] & bit(c)) != 0ULL;
    }

    inline bool is_orth(int a, int b) const noexcept {
        return a != b && (sq_file(a) == sq_file(b) || sq_rank(a) == sq_rank(b));
    }

    inline bool is_diag(int a, int b) const noexcept {
        int df = std::abs(sq_file(a) - sq_file(b));
        int dr = std::abs(sq_rank(a) - sq_rank(b));
        return a != b && df == dr;
    }

    inline bool same_sq_color(int a, int b) const noexcept {
        return (((sq_file(a) + sq_rank(a)) ^ (sq_file(b) + sq_rank(b))) & 1) == 0;
    }

    inline uint64_t occupancy(const Position& pos) const noexcept {
        uint64_t occ = 0ULL;
        for (int i = 0; i < pos.n_pieces; ++i) occ |= bit(pos.sq[i]);
        return occ;
    }

    // Returns bitboard of squares of pieces of `attacker_color` attacking `target_sq`.
    inline uint64_t attackers_to(const Position& pos, int target_sq, Color attacker_color, uint64_t occ) const noexcept {
        uint64_t res = 0ULL;
        uint64_t b = bit(target_sq);
        for (int i = 0; i < pos.n_pieces; ++i) {
            if (piece_color(pos.piece[i]) != attacker_color) continue;
            if (piece_attacks(pos.piece[i], pos.sq[i], occ) & b) {
                res |= bit(pos.sq[i]);
            }
        }
        return res;
    }

    inline bool is_attacked_by(const Position& pos, int target_sq, Color attacker_color, uint64_t occ) const noexcept {
        return attackers_to(pos, target_sq, attacker_color, occ) != 0ULL;
    }

    inline bool in_check(const Position& pos, Color side, uint64_t occ) const noexcept {
        int ksq = (side == WHITE) ? pos.sq[0] : pos.sq[1];
        return is_attacked_by(pos, ksq, side == WHITE ? BLACK : WHITE, occ);
    }

    inline bool in_check(const Position& pos, Color side) const noexcept {
        return in_check(pos, side, occupancy(pos));
    }
};

// Singleton accessor (defined once in core/tables.cpp so decoders don't duplicate BSS/init).
const Bitboards& BB() noexcept;

}  // namespace syz

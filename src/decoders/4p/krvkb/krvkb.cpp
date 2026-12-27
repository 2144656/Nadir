// KRvKB: exact symbolic decoder with compact exception table.
#include "../../../core/bitboards.hpp"
#include "../../../core/bits.hpp"
#include "../../../core/lemmas.hpp"
#include "../../../core/registry.hpp"
#include "krvkb_data.hpp"
#include <cstdint>

namespace syz {
namespace decoders_4p {
namespace krvkb_detail {

using namespace krvkb;

struct P { int w, b, r, s; };

static inline int x(int s) noexcept { return s & 7; }
static inline int y(int s) noexcept { return s >> 3; }
static inline bool near(int a, int b) noexcept { return BB().chebyshev[a][b] <= 1u; }
static inline int sign(int v) noexcept { return (v > 0) - (v < 0); }

static inline bool r_attack(int a, int b, uint64_t occ) noexcept {
    const auto& bb = BB();
    return bb.is_orth(a, b) && (bb.between[a][b] & occ) == 0ULL;
}

static inline bool b_attack(int a, int b, uint64_t occ) noexcept {
    const auto& bb = BB();
    return bb.is_diag(a, b) && (bb.between[a][b] & occ) == 0ULL;
}

static inline bool checked(P p, bool white) noexcept {
    return white ? b_attack(p.s, p.w, bit(p.b) | bit(p.r))
                 : r_attack(p.r, p.b, bit(p.w) | bit(p.s));
}

static inline bool capture_win(P p) noexcept {
    if (near(p.w, p.s) && !near(p.b, p.s) &&
        lemmas::krvk_bare_king_loses(static_cast<unsigned>(p.s),
                                     static_cast<unsigned>(p.b),
                                     static_cast<unsigned>(p.r))) {
        return true;
    }
    return r_attack(p.r, p.s, bit(p.w) | bit(p.b)) &&
           lemmas::krvk_bare_king_loses(static_cast<unsigned>(p.w),
                                        static_cast<unsigned>(p.b),
                                        static_cast<unsigned>(p.s));
}

// Every legal Black move permits an immediately winning bishop capture;
// checkmate is covered, stalemate explicitly excluded.
static bool forced(P p) noexcept {
    const auto& bb = BB();
    bool any = false;
    uint64_t km = bb.king[p.b] & ~(bb.king[p.w] | bit(p.w) | bit(p.s));
    if (km & bit(p.r)) return false;
    while (km) {
        const int q = pop_lsb(km);
        P z = p;
        z.b = q;
        if (checked(z, false)) continue;
        any = true;
        if (!capture_win(z)) return false;
    }
    // A bishop capture of the rook always draws.
    if (b_attack(p.s, p.r, bit(p.w) | bit(p.b))) return false;
    if (checked(p, false)) {
        // Only the adjacent interposition square can refute a rook recapture check,
        // unless defended by WK.
        const int q = p.b + sign(x(p.r) - x(p.b)) + 8 * sign(y(p.r) - y(p.b));
        return q == p.r || near(p.w, q) || !b_attack(p.s, q, bit(p.w) | bit(p.b));
    }
    const uint64_t occ = bit(p.w) | bit(p.b) | bit(p.r);
    uint64_t bm = bb.bishop_attacks(p.s, occ) & ~occ;
    while (bm) {
        const int q = pop_lsb(bm);
        P z = p;
        z.s = q;
        if (checked(z, false)) continue;
        any = true;
        if (!capture_win(z)) return false;
    }
    return any;
}

static inline void canonical(P& p) noexcept {
    if (x(p.w) > 3) { p.w ^= 7; p.b ^= 7; p.r ^= 7; p.s ^= 7; }
    if (y(p.w) > 3) { p.w ^= 56; p.b ^= 56; p.r ^= 56; p.s ^= 56; }
    if (y(p.w) > x(p.w) || (y(p.w) == x(p.w) && y(p.b) > x(p.b))) {
        p.w = static_cast<int>(lemmas::transpose_sq(static_cast<unsigned>(p.w)));
        p.b = static_cast<int>(lemmas::transpose_sq(static_cast<unsigned>(p.b)));
        p.r = static_cast<int>(lemmas::transpose_sq(static_cast<unsigned>(p.r)));
        p.s = static_cast<int>(lemmas::transpose_sq(static_cast<unsigned>(p.s)));
    }
}

static uint64_t dict_mask(unsigned j) noexcept {
    if (!j) return 0ULL;
    --j;
    constexpr unsigned n_sparse = static_cast<unsigned>(sizeof(dict_sparse) / sizeof(*dict_sparse));
    if (j >= n_sparse) return dict_dense[j - n_sparse];
    const uint32_t v = dict_sparse[j];
    return (1ULL << (v & 63u)) |
           (1ULL << ((v >> 6) & 63u)) |
           (1ULL << ((v >> 12) & 63u)) |
           (1ULL << ((v >> 18) & 63u)) |
           (1ULL << (v >> 24));
}

static uint64_t residual_mask(P p, unsigned k) noexcept {
    const unsigned a = presence_id[k];
    unsigned j;
    if (a < 64u) {
        if (a != static_cast<unsigned>(p.s)) return 0ULL;
        j = prefix[k];
    } else {
        const uint64_t m = presence[a - 64u];
        const uint64_t sb = bit(p.s);
        if (!(m & sb)) return 0ULL;
        j = prefix[k] + static_cast<unsigned>(popcount64(m & (sb - 1ULL)));
    }
    const unsigned q = j * 12u;
    const unsigned i = q >> 3;
    const unsigned id = ((unsigned(ids[i]) | (unsigned(ids[i + 1u]) << 8)) >> (q & 7u)) & 4095u;
    return lemmas::d8_inverse_mask(dict_mask(id >> 3), id & 7u);
}

static inline unsigned pair_index(P p) noexcept {
    static constexpr uint8_t index[28] = {
        0, 1, 3, 6, 0, 0, 0, 0,
        0, 2, 4, 7, 0, 0, 0, 0,
        0, 0, 5, 8, 0, 0, 0, 0,
        0, 0, 0, 9
    };
    const unsigned j = index[p.w];
    return offsets[j] + static_cast<unsigned>(popcount64(allowed[j] & (bit(p.b) - 1ULL)));
}

static inline bool gate_hit(P p) noexcept {
    return (x(p.r) == x(p.b) || y(p.r) == y(p.b)) && (!near(p.b, p.r) || near(p.w, p.r));
}

static bool loss(P p) noexcept {
    canonical(p);
    const unsigned k = pair_index(p);
    if ((residual_mask(p, k) >> p.r) & 1ULL) return true;
    return gate_hit(p) && forced(p);
}

static bool king_child_wins(P p) noexcept {
    canonical(p);
    const unsigned k = pair_index(p);
    const bool hit = ((residual_mask(p, k) >> p.r) & 1ULL) != 0ULL;
    if (!hit && !gate_hit(p)) return false;
    return !checked(p, true) && (hit || forced(p));
}

static inline uint64_t gate_mask(P p) noexcept {
    const auto& bb = BB();
    const uint64_t aligned = (0xFFULL << (8 * y(p.b))) | (0x0101010101010101ULL << x(p.b));
    return aligned & ~(bb.king[p.b] & ~bb.king[p.w]);
}

static uint8_t eval_fn(const void*, const Position* pos) {
    P p = {pos->sq[0], pos->sq[1], pos->sq[2], pos->sq[3]};
    if (!pos->white_to_move) return loss(p) ? WDL_LOSS : WDL_DRAW;
    if (capture_win(p)) return WDL_WIN;
    canonical(p);
    const unsigned k = pair_index(p);
    const uint64_t m = residual_mask(p, k);
    const uint64_t g = gate_mask(p);
    const auto& bb = BB();
    const uint64_t occ = bit(p.w) | bit(p.b) | bit(p.s);
    uint64_t targets = (m | g) & bb.rook_attacks(p.r, occ) & ~occ;
    while (targets) {
        const int q = pop_lsb(targets);
        P z = p;
        z.r = q;
        if (checked(z, true)) continue;
        if (((m >> q) & 1ULL) || forced(z)) return WDL_WIN;
    }
    uint64_t km = bb.king[p.w] & ~(bb.king[p.b] | bit(p.b) | bit(p.r) | bit(p.s));
    while (km) {
        const int q = pop_lsb(km);
        P z = p;
        z.w = q;
        if (king_child_wins(z)) return WDL_WIN;
    }
    return WDL_DRAW;
}

}  // namespace krvkb_detail
}  // namespace decoders_4p

const DecoderSpec* decoder_krvkb() {
    static const DecoderSpec spec = {
        "KRvKB", WdlMode::UNBOUNDED, nullptr, nullptr, decoders_4p::krvkb_detail::eval_fn, nullptr
    };
    return &spec;
}

}  // namespace syz

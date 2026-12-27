// KRvKN: weak-turn relative-coordinate sparse residual + strong-turn shared 1-ply lookahead.
#include "../../../core/bits.hpp"
#include "../../../core/lemmas.hpp"
#include "../../../core/lookahead.hpp"
#include "../../../core/registry.hpp"
#include "krvkn_data.hpp"
#include <cstdint>

namespace syz {
namespace decoders_4p {
namespace krvkn_detail {

using namespace krvkn_data;

static inline unsigned ad(unsigned a, unsigned b) noexcept { return a > b ? a - b : b - a; }
static inline unsigned dist(unsigned a, unsigned b) noexcept { return BB().chebyshev[a][b]; }
static inline bool interior(unsigned s) noexcept { return !lemmas::is_edge_sq(s); }
static inline bool aligned(unsigned a, unsigned b) noexcept { return (a & 7u) == (b & 7u) || (a >> 3) == (b >> 3); }
static inline bool knight_attacks(unsigned a, unsigned b) noexcept {
    return (BB().knight[a] & bit(static_cast<int>(b))) != 0ULL;
}

struct PairIndex {
    unsigned pair, b, n, flip, wflip, anchor;
    bool trans, wtrans;
    unsigned square(unsigned s) const noexcept {
        s ^= flip;
        return trans ? lemmas::transpose_sq(s) : s;
    }
    unsigned wk_index(unsigned s) const noexcept {
        s = (wtrans ? lemmas::transpose_sq(s) : s) ^ wflip;
        return ((s + 5u - anchor) & 7u) | ((((s >> 3) + 2u - (anchor >> 3)) & 7u) << 3);
    }
};

static inline PairIndex make_pair(unsigned b, unsigned n) noexcept {
    const unsigned flip = ((b & 4u) ? 7u : 0u) ^ ((b & 32u) ? 56u : 0u);
    b ^= flip;
    n ^= flip;
    const bool trans = (b & 7u) < (b >> 3) || ((b & 7u) == (b >> 3) && (n & 7u) < (n >> 3));
    if (trans) {
        b = lemmas::transpose_sq(b);
        n = lemmas::transpose_sq(n);
    }
    const unsigned x = b & 7u, y = b >> 3;
    const unsigned a = y * 4u - y * (y + 1u) / 2u + x;
    constexpr uint16_t prefix[10] = {0, 35, 98, 161, 224, 259, 322, 385, 420, 483};
    unsigned q = n;
    if (x == y) {
        const unsigned ny = n >> 3;
        q = ny * 8u - ny * (ny + 1u) / 2u + (n & 7u);
    }
    q -= (n > b) ? 1u : 0u;
    const bool wtrans = ad(b & 7u, n & 7u) < ad(b >> 3, n >> 3);
    const unsigned nn = wtrans ? lemmas::transpose_sq(n) : n;
    const unsigned bb = wtrans ? lemmas::transpose_sq(b) : b;
    const unsigned wflip = ((nn & 7u) < (bb & 7u) ? 7u : 0u) ^ ((nn >> 3) < (bb >> 3) ? 56u : 0u);
    return {unsigned(prefix[a]) + q, b, n, flip, wflip, nn ^ wflip, trans, wtrans};
}

static inline bool knight_mate_in_one(unsigned w, unsigned b, unsigned r, unsigned n) noexcept {
    if (!lemmas::is_corner_sq(w)) return false;
    b ^= w; r ^= w; n ^= w;
    if (b == 2u && r == 8u) return knight_attacks(n, 17u);
    if (b == 16u && r == 1u) return knight_attacks(n, 10u);
    return false;
}

static inline bool white_fortress(unsigned w, unsigned b, unsigned n) noexcept {
    return dist(b, n) == 1u && interior(b) && dist(w, b) >= 4u;
}

static inline bool black_draw_certificate(unsigned w, unsigned b, unsigned r, unsigned n) noexcept {
    if (knight_attacks(n, r) || (dist(b, r) == 1u && dist(w, r) > 1u)) return true;
    const unsigned dbn = dist(b, n);
    if (dbn == 1u && (dist(w, b) >= 5u || dist(w, n) >= 5u || (interior(b) && interior(n) && !aligned(b, r)))) {
        return true;
    }
    return dbn <= 3u && !(ad(b & 7u, n & 7u) == 3u && ad(b >> 3, n >> 3) == 3u) &&
           interior(b) && dist(w, b) >= 4u && !aligned(b, r);
}

struct Rank { unsigned before; bool hit; };

static inline Rank rank(const uint64_t* bits, const uint16_t* prefix, unsigned i) noexcept {
    const unsigned j = i >> 6, k = i & 63u;
    const uint64_t m = bits[j];
    unsigned p = prefix[j >> 2];
    for (unsigned z = j & ~3u; z < j; ++z) p += static_cast<unsigned>(popcount64(bits[z]));
    p += static_cast<unsigned>(popcount64(m & ((uint64_t(1) << k) - 1ULL)));
    return {p, ((m >> k) & 1ULL) != 0ULL};
}

static inline unsigned packed_id(const uint8_t* p, unsigned i, unsigned width) noexcept {
    const unsigned off = i * width;
    p += off >> 3;
    const uint32_t v = uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16);
    return (v >> (off & 7u)) & ((1u << width) - 1u);
}

static inline uint32_t mask_at(unsigned tier, unsigned i) noexcept {
    const unsigned g = dict_group[tier] + (i >> 5);
    const unsigned width = dict_width[g];
    const unsigned off = (i & 31u) * width;
    const uint8_t* p = dict_bytes + dict_off[g] + (off >> 3);
    const uint64_t v = uint64_t(p[0]) | (uint64_t(p[1]) << 8) | (uint64_t(p[2]) << 16) |
                       (uint64_t(p[3]) << 24) | (uint64_t(p[4]) << 32);
    return dict_base[g] + uint32_t((v >> (off & 7u)) & ((uint64_t(1) << width) - 1ULL));
}

static inline uint32_t lookup_mask(unsigned index) noexcept {
    if (!(present_bits[index >> 6] & (uint64_t(1) << (index & 63u)))) return 0u;
    unsigned i = rank(present_bits, present_prefix, index).before;
    Rank a = rank(tier0_bits, tier0_prefix, i);
    if (a.hit) return mask_at(0u, packed_id(codes0, a.before, code_width[0]));
    i -= a.before;
    a = rank(tier1_bits, tier1_prefix, i);
    if (a.hit) return mask_at(1u, packed_id(codes1, a.before, code_width[1]));
    i -= a.before;
    a = rank(tier2_bits, tier2_prefix, i);
    if (a.hit) return mask_at(2u, packed_id(codes2, a.before, code_width[2]));
    i -= a.before;
    return mask_at(3u, packed_id(codes3, i, code_width[3]));
}

static inline uint8_t weak_with_mask(unsigned w, unsigned b, unsigned r, unsigned n,
                                     unsigned wi, uint32_t mask) noexcept {
    if (knight_mate_in_one(w, b, r, n)) return WDL_WIN;
    if (!((mask >> (wi & 31u)) & 1u)) return WDL_DRAW;
    return black_draw_certificate(w, b, r, n) ? WDL_DRAW : WDL_LOSS;
}

static inline uint8_t weak(const Position* p) noexcept {
    const auto q = make_pair(p->sq[1], p->sq[3]);
    const unsigned w = q.square(p->sq[0]);
    const unsigned r = q.square(p->sq[2]);
    const unsigned wi = q.wk_index(w);
    return weak_with_mask(w, q.b, r, q.n, wi, lookup_mask(q.pair * 128u + r * 2u + (wi >> 5)));
}

static inline bool white_no_win(const PairIndex& q, unsigned w, unsigned r) noexcept {
    if (dist(w, q.n) <= 1u || aligned(r, q.n) || knight_attacks(q.n, w)) return false;
    const uint64_t* p = present_bits + q.pair * 2u;
    const unsigned wi = q.wk_index(w);
    const unsigned half = wi >> 5;
    const uint64_t file = UINT64_C(0x0001000100010001) << (2u * (r & 7u) + half);
    if ((p[0] | p[1]) & file) return false;
    const uint64_t row = UINT64_C(0x5555) << (2u * (r & 24u) + half);
    if (p[r >> 5] & row) return false;
    const unsigned wrank = wi >> 3;
    if ((wrank == 0u || wrank == 3u || wrank == 4u || wrank == 7u) &&
        (p[r >> 5] & (UINT64_C(3) << (2u * (r & 31u))))) {
        return false;
    }
    return true;
}

struct Quiet {
    PairIndex q;
    mutable unsigned last = ~0u;
    mutable uint32_t mask = 0u;
    uint8_t operator()(const Position& p) const noexcept {
        const unsigned w = q.square(p.sq[0]);
        const unsigned r = q.square(p.sq[2]);
        const unsigned wi = q.wk_index(w);
        const unsigned index = r * 2u + (wi >> 5);
        if (index != last) {
            last = index;
            mask = lookup_mask(q.pair * 128u + index);
        }
        return weak_with_mask(w, q.b, r, q.n, wi, mask);
    }
};

struct Ctx { const EndgameRegistry* reg; };

static bool init_fn(void** ctx, const char*, const EndgameRegistry* reg) {
    if (!reg) return false;
    *ctx = new Ctx{reg};
    return true;
}

static void destroy_fn(void* ctx) {
    delete static_cast<Ctx*>(ctx);
}

static uint8_t eval_fn(const void* raw, const Position* p) {
    if (!p->white_to_move) return weak(p);
    if (white_fortress(p->sq[0], p->sq[1], p->sq[3])) return WDL_DRAW;
    const auto* ctx = static_cast<const Ctx*>(raw);
    const auto q = make_pair(p->sq[1], p->sq[3]);
    if (white_no_win(q, q.square(p->sq[0]), q.square(p->sq[2]))) return WDL_DRAW;
    return eval_by_1ply_lookahead<true>(*p, *ctx->reg, Quiet{q});
}

}  // namespace krvkn_detail
}  // namespace decoders_4p

const DecoderSpec* decoder_krvkn() {
    static const DecoderSpec spec = {
        "KRvKN", WdlMode::UNBOUNDED,
        decoders_4p::krvkn_detail::init_fn,
        decoders_4p::krvkn_detail::destroy_fn,
        decoders_4p::krvkn_detail::eval_fn,
        nullptr
    };
    return &spec;
}

}  // namespace syz

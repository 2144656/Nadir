// KQvKQ: rare-loss sparse factorized decoder with 1-ply preimage + shared KQvK lemma.
#include "../../../core/bitboards.hpp"
#include "../../../core/bits.hpp"
#include "../../../core/lemmas.hpp"
#include "../../../core/registry.hpp"
#include "kqvkq_data.hpp"
#include <cstdint>

namespace syz {
namespace decoders_4p {
namespace kqvkq_detail {

using namespace kqvkq_data;

static inline unsigned tr(unsigned s, unsigned t) noexcept {
    if (t & 1u) s ^= 7u;
    if (t & 2u) s ^= 56u;
    if (t & 4u) s = lemmas::transpose_sq(s);
    return s;
}

struct Frame { unsigned k, t, o; };

static inline Frame frame(unsigned a, unsigned b) noexcept {
    const unsigned c = canon[a];
    unsigned t = c & 7u;
    unsigned bb = tr(b, t);
    const unsigned i = c >> 3;
    if ((0x291u >> i) & 1u) {
        const unsigned bt = tr(bb, 4u);
        if (bt < bb) { bb = bt; t ^= 4u; }
    }
    const uint64_t p = king_presence[i];
    const uint64_t z = bit(static_cast<int>(bb));
    return {(p & z) ? 1u + king_offset[i] + static_cast<unsigned>(popcount64(p & (z - 1ULL))) : 0u, t, i};
}

static inline uint64_t unmask(unsigned i) noexcept {
    const auto* ids = patterns + 4u * i;
    return uint64_t(chunks[ids[0]]) |
           (uint64_t(chunks[ids[1]]) << 16) |
           (uint64_t(chunks[ids[2]]) << 32) |
           (uint64_t(chunks[ids[3]]) << 48);
}

static inline uint64_t candidates(Frame f, unsigned q) noexcept {
    if (!f.k) return 0ULL;
    const unsigned k = f.k - 1u;
    const uint64_t b = bit(static_cast<int>(tr(q, f.t)));
    const uint64_t s = support_p[f.o];
    if (!(s & b)) return 0ULL;
    const uint64_t p = unmask(presids[k]) & s;
    if (!(p & b)) return 0ULL;
    const unsigned j = 3u * k;
    const unsigned h = (unsigned(offset_hi[j >> 3]) | (unsigned(offset_hi[(j >> 3) + 1u]) << 8)) >> (j & 7u);
    const unsigned off = offset_lo[k] | ((h & 7u) << 8);
    const unsigned z = 6u * (off + static_cast<unsigned>(popcount64(p & (b - 1ULL))));
    const unsigned id = ((unsigned(pool[z >> 3]) | (unsigned(pool[(z >> 3) + 1u]) << 8)) >> (z & 7u)) & 63u;
    return unmask(id) & support_m[f.o];
}

static inline bool q_attacks(unsigned a, unsigned b, uint64_t occ) noexcept {
    const auto& bb = BB();
    const int ia = static_cast<int>(a), ib = static_cast<int>(b);
    return (bb.is_orth(ia, ib) || bb.is_diag(ia, ib)) && (bb.between[ia][ib] & occ) == 0ULL;
}

static inline bool loss_care(unsigned a, unsigned b, unsigned q, unsigned r) noexcept {
    const auto& bb = BB();
    const uint64_t R = bit(static_cast<int>(r));
    return r != a && r != b && r != q &&
           !((bb.king[a] & R) && !(bb.king[b] & R)) &&
           !q_attacks(q, r, bit(static_cast<int>(a)) | bit(static_cast<int>(b)));
}

static uint8_t eval_fn(const void*, const Position* p) {
    unsigned a = p->sq[0], b = p->sq[1], q = p->sq[2], r = p->sq[3];
    if (!p->white_to_move) {
        unsigned z = a; a = b; b = z;
        z = q; q = r; r = z;
    }
    const auto& bb = BB();
    const uint64_t A = bit(static_cast<int>(a));
    const uint64_t B = bit(static_cast<int>(b));
    const uint64_t Q = bit(static_cast<int>(q));
    const uint64_t R = bit(static_cast<int>(r));

    const bool kc = (bb.king[a] & R) && !(bb.king[b] & R);
    if (kc && lemmas::kqvk_bare_king_loses(r, b, q)) return WDL_WIN;
    const bool qc = q_attacks(q, r, A | B);
    if (qc && lemmas::kqvk_bare_king_loses(a, b, r)) return WDL_WIN;

    if (!kc && !qc) {
        const Frame f = frame(a, b);
        if (candidates(f, q) & bit(static_cast<int>(tr(r, f.t)))) return WDL_LOSS;
    }

    const Frame g = frame(b, a);
    uint64_t dest = candidates(g, r);
    if (dest) {
        const unsigned x = tr(q, g.t), aa = tr(a, g.t), bb_sq = tr(b, g.t), rr = tr(r, g.t);
        const uint64_t occ = bit(static_cast<int>(aa)) | bit(static_cast<int>(bb_sq)) | bit(static_cast<int>(rr));
        while (dest) {
            const unsigned y = static_cast<unsigned>(pop_lsb(dest));
            if (q_attacks(x, y, occ) && loss_care(bb_sq, aa, rr, y)) return WDL_WIN;
        }
    }

    const unsigned c = canon[b];
    if (!q_attacks(q, b, R) && !(exceptions[c >> 3] & bit(static_cast<int>(tr(q, c & 7u))))) {
        return WDL_DRAW;
    }
    uint64_t km = bb.king[a] & ~(Q | R | B | bb.king[b]);
    while (km) {
        const unsigned s = static_cast<unsigned>(pop_lsb(km));
        const Frame h = frame(b, s);
        if ((candidates(h, r) & bit(static_cast<int>(tr(q, h.t)))) && loss_care(b, s, r, q)) {
            return WDL_WIN;
        }
    }
    return WDL_DRAW;
}

}  // namespace kqvkq_detail
}  // namespace decoders_4p

const DecoderSpec* decoder_kqvkq() {
    static const DecoderSpec spec = {
        "KQvKQ", WdlMode::UNBOUNDED, nullptr, nullptr, decoders_4p::kqvkq_detail::eval_fn, nullptr
    };
    return &spec;
}

}  // namespace syz

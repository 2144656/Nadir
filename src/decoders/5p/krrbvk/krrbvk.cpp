#include "../../../core/bitboards.hpp"
#include "../../../core/lemmas.hpp"
#include "../../../core/registry.hpp"
#include <cstdint>

namespace syz {
namespace decoders_5p {
namespace {

static inline unsigned tsq(unsigned s) noexcept {
    return ((s & 7u) << 3) | (s >> 3);
}

// 6 canonical D8 orbits (1 parametric family) where every legal White move stalemates BK on a1:
// Normalized to bk=a1(0), b=a2(8): wk=c1(2), one rook on c2(10), other rook in {d2..h2, c3}.
static inline bool is_krrb_wtm_draw(unsigned wk, unsigned bk,
                                    unsigned r0, unsigned r1, unsigned b) noexcept {
    if (!lemmas::is_corner_sq(static_cast<int>(bk))) return false;
    const unsigned flip = ((bk & 7u) ? 7u : 0u) | ((bk & 56u) ? 56u : 0u);
    wk ^= flip; r0 ^= flip; r1 ^= flip; b ^= flip;
    if (b == 1u) { wk = tsq(wk); r0 = tsq(r0); r1 = tsq(r1); b = 8u; }
    if (b != 8u || wk != 2u) return false;
    unsigned other;
    if (r0 == 10u) other = r1;
    else if (r1 == 10u) other = r0;
    else return false;
    return ((1ULL << other) & 0x000000000004F800ULL) != 0ULL;
}

static uint8_t krrb_eval(const void*, const Position* p) {
    const unsigned wk = p->sq[0], bk = p->sq[1];
    const unsigned r0 = p->sq[2], r1 = p->sq[3], b = p->sq[4];
    if (p->white_to_move) {
        return is_krrb_wtm_draw(wk, bk, r0, r1, b) ? WDL_DRAW : WDL_WIN;
    }
    const auto& bb = BB();
    const uint64_t occ = bit(static_cast<int>(wk)) | bit(static_cast<int>(r0)) |
                         bit(static_cast<int>(r1)) | bit(static_cast<int>(b));
    const uint64_t att = bb.king[wk] |
                         bb.rook_attacks(static_cast<int>(r0), occ) |
                         bb.rook_attacks(static_cast<int>(r1), occ) |
                         bb.bishop_attacks(static_cast<int>(b), occ);
    // Capturing R leaves KRBvK (100% WTM win); capturing B leaves KRRvK (100% WTM win);
    // zero BTM preimages of the WTM stalemate cage exist.
    return lemmas::eval_bare_king_two_attackers_btm(static_cast<int>(bk), att, 0ULL);
}

}  // namespace
}  // namespace decoders_5p

const DecoderSpec* decoder_krrbvk() {
    static const DecoderSpec spec = {
        "KRRBvK", WdlMode::UNBOUNDED, nullptr, nullptr, decoders_5p::krrb_eval, nullptr
    };
    return &spec;
}

}  // namespace syz

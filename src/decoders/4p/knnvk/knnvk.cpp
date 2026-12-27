#include "../../../core/lemmas.hpp"
#include "../../../core/registry.hpp"
#include "knnvk_data.hpp"
#include <cstdint>

namespace syz {
namespace decoders_4p {
namespace {

using U64 = std::uint64_t;
using namespace knnvk_data;

// Exactly two distinct squares; membership in either orientation of A x B.
constexpr bool pair_in(U64 nn, U64 a, U64 b) noexcept {
    return (nn & a) && (nn & b) && !(nn & ~(a | b));
}

uint8_t knnvk_eval(const void*, const Position* p) {
    using lemmas::transpose_sq;
    unsigned b = p->sq[1], w = p->sq[0];
    const unsigned f = b & 7u, r = b >> 3;
    const bool vertical = (f == 0u || f == 7u), horizontal = (r == 0u || r == 7u);
    if (!vertical && !horizontal) return WDL_DRAW;
    unsigned n = p->sq[2], m = p->sq[3];
    if (vertical && horizontal) {
        const unsigned flip = (f == 7u ? 7u : 0u) | (r == 7u ? 56u : 0u);
        w ^= flip;
        if (w == 16u || w == 17u) {
            w = transpose_sq(w); n = transpose_sq(n ^ flip); m = transpose_sq(m ^ flip);
        } else {
            if (w != 2u && w != 10u) return WDL_DRAW;
            n ^= flip; m ^= flip;
        }
        const U64 nn = bit(static_cast<int>(n)) | bit(static_cast<int>(m));
        if (p->white_to_move) {
            const bool win = (w == 2u)
                ? pair_in(nn, cw2_a, cw2_b)
                : (pair_in(nn, cw10a_a, cw10a_b) || pair_in(nn, cw10b_a, cw10b_b));
            return win ? WDL_WIN : WDL_DRAW;
        }
        const bool mate = (w == 2u) ? pair_in(nn, cm2_a, cm2_b) : pair_in(nn, cm10_a, cm10_b);
        return mate ? WDL_LOSS : WDL_DRAW;
    }
    // Rotate a noncorner edge to rank one, then reflect so WK is to BK's right.
    if (vertical) { b = transpose_sq(b); w = transpose_sq(w); }
    if ((b & 7u) < 2u || (b & 7u) > 5u) return WDL_DRAW;
    const unsigned rankflip = (b >> 3) == 7u ? 56u : 0u;
    b ^= rankflip; w ^= rankflip;
    const unsigned fileflip = (w & 7u) < b ? 7u : 0u;
    b ^= fileflip; w ^= fileflip;
    if (w != b + 2u && w != b + 10u) return WDL_DRAW;
    if (vertical) { n = transpose_sq(n); m = transpose_sq(m); }
    n ^= rankflip ^ fileflip; m ^= rankflip ^ fileflip;
    const unsigned anchor = b + 14u;
    if (n == anchor) n = m;
    else if (m != anchor) return WDL_DRAW;
    if (p->white_to_move) return (edge_win[b - 2u] & bit(static_cast<int>(n))) ? WDL_WIN : WDL_DRAW;
    return (n == b + 17u) ? WDL_LOSS : WDL_DRAW;
}

}  // namespace
}  // namespace decoders_4p

const DecoderSpec* decoder_knnvk() {
    static const DecoderSpec spec = {
        "KNNvK", WdlMode::UNBOUNDED, nullptr, nullptr, decoders_4p::knnvk_eval, nullptr
    };
    return &spec;
}

}  // namespace syz

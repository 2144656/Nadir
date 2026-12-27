#include "../../../core/bitboards.hpp"
#include "../../../core/lemmas.hpp"
#include "../../../core/registry.hpp"
#include <cstdint>

namespace syz {
namespace decoders_4p {
namespace {

constexpr bool corner_draw(unsigned w, unsigned a, unsigned b) noexcept {
    return (w == 2u || w == 10u) && (a == 8u || b == 8u);
}

// Normalize a boundary king to a1..d1. The corner retains a diagonal symmetry.
bool edge_fortress(unsigned w, unsigned k, unsigned a, unsigned b, bool white) noexcept {
    using lemmas::transpose_sq;
    if (k >= 8u && k < 56u) {
        w = transpose_sq(w);
        k = transpose_sq(k);
        a = transpose_sq(a);
        b = transpose_sq(b);
    }
    const unsigned mask = (k >= 56u ? 56u : 0u) ^ ((k & 7u) > 3u ? 7u : 0u);
    w ^= mask; k ^= mask; a ^= mask; b ^= mask;
    if (white && k == 0u) {
        return corner_draw(w, a, b) ||
               corner_draw(transpose_sq(w), transpose_sq(a), transpose_sq(b));
    }
    if (white ? (k != 1u || (w != 3u && w != 11u && w != 18u)) : (k != 2u || w != 18u)) {
        return false;
    }
    if (a != 0u && b != 0u) return false;
    const unsigned s = a | b; // exactly one bishop is on a1
    return s >= 17u && s <= 62u && (s - 8u) % 9u == 0u;
}

uint8_t kbbvk_eval(const void*, const Position* p) {
    const unsigned w = p->sq[0], k = p->sq[1], a = p->sq[2], b = p->sq[3];
    // Same-colored bishops can never mate a bare king.
    const unsigned d = a ^ b;
    if (((d ^ (d >> 3)) & 1u) == 0u) return WDL_DRAW;

    const bool boundary = lemmas::is_edge_sq(k);
    if (p->white_to_move) {
        if (!boundary) return WDL_WIN;
        return edge_fortress(w, k, a, b, true) ? WDL_DRAW : WDL_WIN;
    }
    const auto& bb = BB();
    const uint64_t moves = bb.king[k] & ~bb.king[w];
    if (moves & (bit(static_cast<int>(a)) | bit(static_cast<int>(b)))) return WDL_DRAW;
    if (!boundary) return WDL_LOSS;
    if (edge_fortress(w, k, a, b, false)) return WDL_DRAW;
    // Opposite-colored bishops cannot block one another; omit moving BK from occupancy.
    const uint64_t attacks = bb.bishop_attacks(static_cast<int>(a), bit(static_cast<int>(w))) |
                             bb.bishop_attacks(static_cast<int>(b), bit(static_cast<int>(w)));
    return ((moves & ~attacks) || (attacks & bit(static_cast<int>(k)))) ? WDL_LOSS : WDL_DRAW;
}

}  // namespace
}  // namespace decoders_4p

const DecoderSpec* decoder_kbbvk() {
    static const DecoderSpec spec = {
        "KBBvK", WdlMode::UNBOUNDED, nullptr, nullptr, decoders_4p::kbbvk_eval, nullptr
    };
    return &spec;
}

}  // namespace syz

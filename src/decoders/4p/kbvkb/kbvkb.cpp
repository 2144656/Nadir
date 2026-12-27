#include "../../../core/lemmas.hpp"
#include "../../../core/registry.hpp"
#include "kbvkb_data.hpp"
#include <cstdint>

namespace syz {
namespace decoders_4p {
namespace {

uint8_t kbvkb_eval(const void*, const Position* p) {
    using namespace kbvkb_detail;
    const unsigned a = p->sq[0], b = p->sq[1];
    const bool ac = lemmas::is_corner_sq(a), bc = lemmas::is_corner_sq(b);
    if (!ac && !bc) return WDL_DRAW;
    const bool lose = p->white_to_move ? ac : bc;
    const bool defender_white = (lose == p->white_to_move);
    const unsigned k = defender_white ? a : b;
    unsigned ak = (defender_white ? b : a) ^ k;
    unsigned db = (defender_white ? p->sq[2] : p->sq[3]) ^ k;
    if (db != 1u && db != 8u) return WDL_DRAW;
    unsigned ab = (defender_white ? p->sq[3] : p->sq[2]) ^ k;
    if (db == 1u) {
        ak = lemmas::transpose_sq(ak);
        ab = lemmas::transpose_sq(ab);
    }
    if (lose) return ((ak == 2u || ak == 10u) && ((mate >> ab) & 1u)) ? WDL_LOSS : WDL_DRAW;
    // win10 differs from win2 only at c1, occupied by the king when ak==2.
    if ((ak & ~8u) == 2u) return static_cast<uint8_t>(1u + ((win10 >> ab) & 1u));
    if (ak == 18u) return static_cast<uint8_t>(1u + ((win18 >> ab) & 1u));
    return WDL_DRAW;
}

}  // namespace
}  // namespace decoders_4p

const DecoderSpec* decoder_kbvkb() {
    static const DecoderSpec spec = {
        "KBvKB", WdlMode::UNBOUNDED, nullptr, nullptr, decoders_4p::kbvkb_eval, nullptr
    };
    return &spec;
}

}  // namespace syz

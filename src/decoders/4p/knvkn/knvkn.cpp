#include "../../../core/lemmas.hpp"
#include "../../../core/registry.hpp"
#include <cstdint>

namespace syz {
namespace decoders_4p {
namespace {

constexpr uint64_t mate_sources = (UINT64_C(1) << 4)  | (UINT64_C(1) << 16) |
                                  (UINT64_C(1) << 20) | (UINT64_C(1) << 25) |
                                  (UINT64_C(1) << 27);

// Normalize the prospective mated king to a1 and its knight to b1.
uint8_t pattern(unsigned dk, unsigned ak, unsigned dn, unsigned an,
                bool defender_to_move) noexcept {
    ak ^= dk; dn ^= dk; an ^= dk;
    if (dn == 8u) {
        ak = lemmas::transpose_sq(ak);
        an = lemmas::transpose_sq(an);
    } else if (dn != 1u) {
        return WDL_DRAW;
    }
    if (ak != 17u) return WDL_DRAW;
    if (defender_to_move) return an == 10u ? WDL_LOSS : WDL_DRAW;
    return ((mate_sources >> an) & 1u) ? WDL_WIN : WDL_DRAW;
}

uint8_t knvkn_eval(const void*, const Position* p) {
    const unsigned wk = p->sq[0], bk = p->sq[1];
    if (lemmas::is_corner_sq(wk)) {
        return pattern(wk, bk, p->sq[2], p->sq[3], p->white_to_move);
    }
    if (lemmas::is_corner_sq(bk)) {
        return pattern(bk, wk, p->sq[3], p->sq[2], !p->white_to_move);
    }
    return WDL_DRAW;
}

}  // namespace
}  // namespace decoders_4p

const DecoderSpec* decoder_knvkn() {
    static const DecoderSpec spec = {
        "KNvKN", WdlMode::UNBOUNDED, nullptr, nullptr, decoders_4p::knvkn_eval, nullptr
    };
    return &spec;
}

}  // namespace syz

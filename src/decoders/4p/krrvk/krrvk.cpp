#include "../../../core/bitboards.hpp"
#include "../../../core/lemmas.hpp"
#include "../../../core/registry.hpp"
#include <cstdint>

namespace syz {
namespace decoders_4p {
namespace {

uint8_t krrvk_eval(const void*, const Position* p) {
    if (p->white_to_move) return WDL_WIN;
    const auto& bb = BB();
    const unsigned wk = p->sq[0], bk = p->sq[1];
    const unsigned r1 = p->sq[2], r2 = p->sq[3];
    const uint64_t occ = bit(static_cast<int>(wk)) |
                         bit(static_cast<int>(r1)) |
                         bit(static_cast<int>(r2));
    const uint64_t attacked = bb.king[wk] |
                              bb.rook_attacks(static_cast<int>(r1), occ) |
                              bb.rook_attacks(static_cast<int>(r2), occ);
    return lemmas::eval_bare_king_two_attackers_btm(bk, attacked);
}

}  // namespace
}  // namespace decoders_4p

const DecoderSpec* decoder_krrvk() {
    static const DecoderSpec spec = {
        "KRRvK", WdlMode::UNBOUNDED, nullptr, nullptr, decoders_4p::krrvk_eval, nullptr
    };
    return &spec;
}

}  // namespace syz

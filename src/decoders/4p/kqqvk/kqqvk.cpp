#include "../../../core/bitboards.hpp"
#include "../../../core/lemmas.hpp"
#include "../../../core/registry.hpp"
#include <cstdint>

namespace syz {
namespace decoders_4p {
namespace {

uint8_t kqqvk_eval(const void*, const Position* p) {
    if (p->white_to_move) return WDL_WIN;
    const auto& bb = BB();
    const unsigned wk = p->sq[0], bk = p->sq[1];
    const unsigned q1 = p->sq[2], q2 = p->sq[3];
    const uint64_t occ = bit(static_cast<int>(wk)) |
                         bit(static_cast<int>(q1)) |
                         bit(static_cast<int>(q2));
    const uint64_t attacked = bb.king[wk] |
                              bb.queen_attacks(static_cast<int>(q1), occ) |
                              bb.queen_attacks(static_cast<int>(q2), occ);
    return lemmas::eval_bare_king_two_attackers_btm(bk, attacked);
}

}  // namespace
}  // namespace decoders_4p

const DecoderSpec* decoder_kqqvk() {
    static const DecoderSpec spec = {
        "KQQvK", WdlMode::UNBOUNDED, nullptr, nullptr, decoders_4p::kqqvk_eval, nullptr
    };
    return &spec;
}

}  // namespace syz

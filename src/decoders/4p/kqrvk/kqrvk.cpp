#include "../../../core/bitboards.hpp"
#include "../../../core/lemmas.hpp"
#include "../../../core/registry.hpp"
#include <cstdint>

namespace syz {
namespace decoders_4p {
namespace {

uint8_t kqrvk_eval(const void*, const Position* p) {
    if (p->white_to_move) return WDL_WIN;
    const auto& bb = BB();
    const unsigned wk = p->sq[0], bk = p->sq[1];
    const unsigned q  = p->sq[2], r  = p->sq[3];
    const uint64_t occ = bit(static_cast<int>(wk)) |
                         bit(static_cast<int>(q))  |
                         bit(static_cast<int>(r));
    const uint64_t attacked = bb.king[wk] |
                              bb.queen_attacks(static_cast<int>(q), occ) |
                              bb.rook_attacks(static_cast<int>(r), occ);
    return lemmas::eval_bare_king_two_attackers_btm(bk, attacked);
}

}  // namespace
}  // namespace decoders_4p

const DecoderSpec* decoder_kqrvk() {
    static const DecoderSpec spec = {
        "KQRvK", WdlMode::UNBOUNDED, nullptr, nullptr, decoders_4p::kqrvk_eval, nullptr
    };
    return &spec;
}

}  // namespace syz

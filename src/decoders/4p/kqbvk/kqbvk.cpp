#include "../../../core/bitboards.hpp"
#include "../../../core/lemmas.hpp"
#include "../../../core/registry.hpp"
#include <cstdint>

namespace syz {
namespace decoders_4p {
namespace {

uint8_t kqbvk_eval(const void*, const Position* p) {
    if (p->white_to_move) return WDL_WIN;
    const auto& bb = BB();
    const unsigned wk = p->sq[0], bk = p->sq[1];
    const unsigned q  = p->sq[2], b  = p->sq[3];
    const uint64_t qb = bit(static_cast<int>(q));
    const uint64_t occ = bit(static_cast<int>(wk)) | qb | bit(static_cast<int>(b));
    const uint64_t attacked = bb.king[wk] |
                              bb.queen_attacks(static_cast<int>(q), occ) |
                              bb.bishop_attacks(static_cast<int>(b), occ);
    return lemmas::eval_bare_king_two_attackers_btm(bk, attacked, qb);
}

}  // namespace
}  // namespace decoders_4p

const DecoderSpec* decoder_kqbvk() {
    static const DecoderSpec spec = {
        "KQBvK", WdlMode::UNBOUNDED, nullptr, nullptr, decoders_4p::kqbvk_eval, nullptr
    };
    return &spec;
}

}  // namespace syz

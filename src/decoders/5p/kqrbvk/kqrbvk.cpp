#include "../../../core/bitboards.hpp"
#include "../../../core/lemmas.hpp"
#include "../../../core/registry.hpp"
#include <cstdint>

namespace syz {
namespace decoders_5p {
namespace {

uint8_t eval_fn(const void*, const Position* p) {
    if (p->white_to_move) return WDL_WIN;
    const auto& bb = BB();
    const unsigned wk = p->sq[0], bk = p->sq[1];
    const unsigned q = p->sq[2], r = p->sq[3], b = p->sq[4];
    const uint64_t occ = bit(static_cast<int>(wk)) | bit(static_cast<int>(q)) |
                         bit(static_cast<int>(r)) | bit(static_cast<int>(b));
    const uint64_t att = bb.king[wk] |
                         bb.queen_attacks(static_cast<int>(q), occ) |
                         bb.rook_attacks(static_cast<int>(r), occ) |
                         bb.bishop_attacks(static_cast<int>(b), occ);
    return lemmas::eval_bare_king_two_attackers_btm(bk, att);
}

}  // namespace
}  // namespace decoders_5p

const DecoderSpec* decoder_kqrbvk() {
    static const DecoderSpec spec = {
        "KQRBvK", WdlMode::UNBOUNDED, nullptr, nullptr, decoders_5p::eval_fn, nullptr
    };
    return &spec;
}

}  // namespace syz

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
    const unsigned q = p->sq[2], r0 = p->sq[3], r1 = p->sq[4];
    const uint64_t occ = bit(static_cast<int>(wk)) | bit(static_cast<int>(q)) |
                         bit(static_cast<int>(r0)) | bit(static_cast<int>(r1));
    const uint64_t att = bb.king[wk] |
                         bb.queen_attacks(static_cast<int>(q), occ) |
                         bb.rook_attacks(static_cast<int>(r0), occ) |
                         bb.rook_attacks(static_cast<int>(r1), occ);
    return lemmas::eval_bare_king_two_attackers_btm(bk, att);
}

}  // namespace
}  // namespace decoders_5p

const DecoderSpec* decoder_kqrrvk() {
    static const DecoderSpec spec = {
        "KQRRvK", WdlMode::UNBOUNDED, nullptr, nullptr, decoders_5p::eval_fn, nullptr
    };
    return &spec;
}

}  // namespace syz

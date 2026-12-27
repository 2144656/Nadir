#include "../../../core/bitboards.hpp"
#include "../../../core/lemmas.hpp"
#include "../../../core/registry.hpp"
#include <cstdint>

namespace syz {
namespace decoders_4p {
namespace {

uint8_t krnvk_eval(const void*, const Position* p) {
    if (p->white_to_move) return WDL_WIN;
    const auto& bb = BB();
    const unsigned wk = p->sq[0], bk = p->sq[1];
    const unsigned r  = p->sq[2], n  = p->sq[3];
    const uint64_t rb = bit(static_cast<int>(r));
    const uint64_t occ = bit(static_cast<int>(wk)) | rb | bit(static_cast<int>(n));
    const uint64_t attacked = bb.king[wk] |
                              bb.rook_attacks(static_cast<int>(r), occ) |
                              bb.knight[n];
    return lemmas::eval_bare_king_two_attackers_btm(bk, attacked, rb);
}

}  // namespace
}  // namespace decoders_4p

const DecoderSpec* decoder_krnvk() {
    static const DecoderSpec spec = {
        "KRNvK", WdlMode::UNBOUNDED, nullptr, nullptr, decoders_4p::krnvk_eval, nullptr
    };
    return &spec;
}

}  // namespace syz

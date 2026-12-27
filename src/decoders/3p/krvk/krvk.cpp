#include "../../../core/bitboards.hpp"
#include "../../../core/registry.hpp"
#include "../../../core/types.hpp"

namespace syz {
namespace decoders_3p {

static uint8_t krvk_eval(const void*, const Position* pos) {
    if (pos->white_to_move) return WDL_WIN;
    const auto& bb = BB();
    const int wk = pos->sq[0];
    const int bk = pos->sq[1];
    const int r  = pos->sq[2];

    // Legal capture of undefended rook -> K vs K (Draw)
    if (bb.chebyshev[bk][r] == 1 && bb.chebyshev[wk][r] > 1) {
        return WDL_DRAW;
    }

    // Stalemate check: BK not in check and all adjacent squares are attacked by WK or R
    const uint64_t occ_no_bk = bit(wk) | bit(r);
    const uint64_t r_att = bb.rook_attacks(r, occ_no_bk);
    if ((r_att & bit(bk)) == 0ULL) {
        uint64_t escapes = bb.king[bk] & ~bb.king[wk] & ~r_att;
        if (escapes == 0ULL) return WDL_DRAW;
    }
    return WDL_LOSS;
}

}  // namespace decoders_3p

const DecoderSpec* decoder_krvk() {
    static const DecoderSpec spec = {
        "KRvK",
        WdlMode::UNBOUNDED,
        nullptr,
        nullptr,
        decoders_3p::krvk_eval,
        nullptr,
    };
    return &spec;
}

}  // namespace syz

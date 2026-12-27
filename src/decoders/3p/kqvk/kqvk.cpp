#include "../../../core/bitboards.hpp"
#include "../../../core/registry.hpp"
#include "../../../core/types.hpp"

namespace syz {
namespace decoders_3p {

static uint8_t kqvk_eval(const void*, const Position* pos) {
    if (pos->white_to_move) return WDL_WIN;
    const auto& bb = BB();
    const int wk = pos->sq[0];
    const int bk = pos->sq[1];
    const int q  = pos->sq[2];

    // Legal capture of undefended queen -> K vs K (Draw)
    if (bb.chebyshev[bk][q] == 1 && bb.chebyshev[wk][q] > 1) {
        return WDL_DRAW;
    }

    // Stalemate check: BK not in check and all adjacent squares are attacked by WK or Q
    const uint64_t occ_no_bk = bit(wk) | bit(q);
    const uint64_t q_att = bb.queen_attacks(q, occ_no_bk);
    if ((q_att & bit(bk)) == 0ULL) {
        uint64_t escapes = bb.king[bk] & ~bb.king[wk] & ~q_att;
        if (escapes == 0ULL) return WDL_DRAW;
    }
    return WDL_LOSS;
}

}  // namespace decoders_3p

const DecoderSpec* decoder_kqvk() {
    static const DecoderSpec spec = {
        "KQvK",
        WdlMode::UNBOUNDED,
        nullptr,
        nullptr,
        decoders_3p::kqvk_eval,
        nullptr,
    };
    return &spec;
}

}  // namespace syz

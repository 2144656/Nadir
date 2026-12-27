#include "../../../core/bitboards.hpp"
#include "../../../core/bits.hpp"
#include "../../../core/lemmas.hpp"
#include "../../../core/registry.hpp"
#include <cstdint>

namespace syz {
namespace decoders_5p {
namespace {

// Single mirror orbit where every legal White move stalemates BK on a8/h8:
// k7/P7/1K6/QR6/8/8/8/8 w - - 0 1
static inline bool is_kqrp_wtm_draw(unsigned wk, unsigned bk, unsigned q,
                                    unsigned r, unsigned p) noexcept {
    if ((bk ^ (bk >> 3)) != 0u && bk != 63u) {
        // Quick check: bk must be a8 (56) or h8 (63).
    }
    if (bk != 56u && bk != 63u) return false;
    const unsigned flip = (bk & 4u) ? 7u : 0u;
    return (wk ^ flip) == 41u && (p ^ flip) == 48u &&
           (q ^ flip) == 32u && (r ^ flip) == 33u;
}

uint8_t kqrp_eval(const void*, const Position* pos) {
    const unsigned wk = pos->sq[0], bk = pos->sq[1];
    const unsigned q = pos->sq[2], r = pos->sq[3], p = pos->sq[4];
    if (pos->white_to_move) {
        return is_kqrp_wtm_draw(wk, bk, q, r, p) ? WDL_DRAW : WDL_WIN;
    }
    const auto& bb = BB();
    const uint64_t occ = bit(static_cast<int>(wk)) | bit(static_cast<int>(q)) |
                         bit(static_cast<int>(r)) | bit(static_cast<int>(p));
    const uint64_t att = bb.king[wk] |
                         bb.queen_attacks(static_cast<int>(q), occ) |
                         bb.rook_attacks(static_cast<int>(r), occ) |
                         bb.pawn_att[WHITE][p];
    const uint64_t legal = bb.king[bk] & ~att;
    if (legal == 0ULL) {
        return (att & bit(static_cast<int>(bk))) ? WDL_LOSS : WDL_DRAW;
    }
    // All 4p captures (KRPvK, KQPvK, KQRvK) are 100% WTM win.
    // Only non-collapse draw is 1k6/P7/1K6/QR6/8/8/8/8 b moving to a8/h8.
    const uint64_t corner8 = legal & 0x8100000000000000ULL;
    if (corner8 && is_kqrp_wtm_draw(wk, static_cast<unsigned>(ctz64(corner8)), q, r, p)) {
        return WDL_DRAW;
    }
    return WDL_LOSS;
}

}  // namespace
}  // namespace decoders_5p

const DecoderSpec* decoder_kqrpvk() {
    static const DecoderSpec spec = {
        "KQRPvK", WdlMode::UNBOUNDED, nullptr, nullptr, decoders_5p::kqrp_eval, nullptr
    };
    return &spec;
}

}  // namespace syz

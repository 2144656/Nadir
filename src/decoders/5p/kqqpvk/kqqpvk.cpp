#include "../../../core/bitboards.hpp"
#include "../../../core/registry.hpp"
namespace syz {
namespace {
uint8_t eval(const void*, const Position* p) {
    if (p->white_to_move) return WDL_WIN;
    const auto& bb = BB();
    const int w=p->sq[0], b=p->sq[1], pawn=p->sq[4];
    const uint64_t blockers=bit(w)|bit(pawn);
    const uint64_t fixed=bb.king[w]|bb.pawn_att[WHITE][pawn];
    // Queens are transparent to their combined attack set. A stalemate
    // has no attack on the current BK square, and every neighbor is
    // attacked. The fixed king/pawn attacks remove already-covered neighbors.
    if (fixed & bit(b)) return WDL_LOSS;
    uint64_t targets=(bb.king[b] & ~fixed)|bit(b);
    while(targets) {
        const int t=ctz64(targets); targets &= targets-1;
        bool covered=false;
        for (int i=2;i<4;++i) {
            const int q=p->sq[i];
            if (bb.line[q][t] && !(bb.between[q][t]&blockers)) { covered=true; break; }
        }
        // The center must be uncovered, all remaining neighbors covered.
        if (covered == (t==b)) return WDL_LOSS;
    }
    return WDL_DRAW;
}
}
const DecoderSpec* decoder_kqqpvk() {
    static const DecoderSpec spec={"KQQPvK",WdlMode::UNBOUNDED,nullptr,nullptr,eval,nullptr};
    return &spec;
}
}

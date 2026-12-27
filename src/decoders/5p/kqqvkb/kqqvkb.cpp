// Exact symbolic WDL decoder for KQQvKB (unbounded).
#include "../../../core/bitboards.hpp"
#include "../../../core/registry.hpp"

namespace syz {
namespace {
using U = uint64_t;

bool init(void** ctx, const char*, const EndgameRegistry* reg) {
    if (!reg->find("KQvKB")) return false;
    *ctx = const_cast<EndgameRegistry*>(reg);
    return true;
}

// A queen attacks the target iff aligned and the open interval is empty.
inline bool hits(const Bitboards& bb, int q, int k, U occ) {
    return bb.line[q][k] && !(bb.between[q][k] & occ);
}

// Capturing queen victim by either black piece produces KQvKB, White to move.
static bool drawing_capture(const EndgameRegistry& reg, const Position& p,
                            int victim, bool king) {
    Position child = p;
    child.n_pieces = 4;
    child.white_to_move = true;
    child.sq[2] = p.sq[5-victim];
    child.piece[3] = p.piece[4];
    child.sq[3] = king ? p.sq[4] : p.sq[victim];
    if (king) child.sq[1] = p.sq[victim];
    return reg.eval_subposition(child) == WDL_DRAW;
}

uint8_t eval(const void* ctx, const Position* p) {
    if (p->white_to_move) return WDL_WIN;
    const auto& reg = *static_cast<const EndgameRegistry*>(ctx);
    const auto& bb = BB();
    const int a=p->sq[0], k=p->sq[1], x=p->sq[2], y=p->sq[3], b=p->sq[4];
    const U A=bit(a), K=bit(k), X=bit(x), Y=bit(y), B=bit(b);
    const U queens=X|Y, occ=A|K|queens|B;
    // King captures: the victim disappears, and only the surviving queen
    // can attack the destination (besides the white king).
    const U km=bb.king[k] & ~bb.king[a] & ~(A|B);
    bool capture_exists=false;
    for (int i=2; i<=3; ++i) {
        const int q=p->sq[i], r=p->sq[5-i];
        if ((km & bit(q)) && !hits(bb,r,q,occ^K)) {
            capture_exists=true;
            if (drawing_capture(reg,*p,i,true)) return WDL_DRAW;
        }
        // The bishop moves along its diagonal; its destination remains
        // occupied, so only its original square is removed from occupancy.
        if (bb.is_diag(b,q) && !(bb.between[b][q] & occ) &&
            !hits(bb,r,k,occ^B)) {
            capture_exists=true;
            if (drawing_capture(reg,*p,i,false)) return WDL_DRAW;
        }
    }
    if (capture_exists || hits(bb,x,k,occ) || hits(bb,y,k,occ)) return WDL_LOSS;

    // No check: a legal quiet bishop ray exists iff a legal first step
    // exists. A pin constrains that step to the queen-king open interval.
    const U color=((b^(b>>3))&1) ? LIGHT_SQ_BB : DARK_SQ_BB;
    U adj=bb.king[b] & color & ~occ;
    if (adj) {
        if (hits(bb,x,k,occ^B)) adj &= bb.between[x][k];
        if (hits(bb,y,k,occ^B)) adj &= bb.between[y][k];
        if (adj) return WDL_LOSS;
    }
    // No bishop move; test only the remaining possible king moves.
    U quiet=km & ~queens;
    while (quiet) {
        const int d=pop_lsb(quiet);
        if (!hits(bb,x,d,occ^K) && !hits(bb,y,d,occ^K)) return WDL_LOSS;
    }
    return WDL_DRAW;
}
} // namespace
const DecoderSpec* decoder_kqqvkb() {
    static const DecoderSpec spec={"KQQvKB",WdlMode::UNBOUNDED,init,nullptr,eval,nullptr};
    return &spec;
}
} // namespace syz

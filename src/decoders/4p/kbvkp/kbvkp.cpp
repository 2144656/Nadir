#include "../../../core/registry.hpp"
#include "../../../core/bitboards.hpp"
#include "../../../core/row_codec.hpp"
#ifdef KBVKP_USE_PROMOTION_REGISTRY
#include "../../../core/lookahead.hpp"
#endif
#include "kbvkp_data.hpp"
#include <algorithm>

namespace syz { namespace kbvkp {
using namespace kbvkp_data;
struct Ctx { const EndgameRegistry* reg; };
static bool init(void** ctx, const char*, const EndgameRegistry* reg) {
    *ctx = new Ctx{reg}; return true;
}
static void destroy(void* ctx) { delete static_cast<Ctx*>(ctx); }

static unsigned row_id(int w,int s,int p) noexcept {
    return (((p>>3)-1)*4+(p&3))*4096+w*64+s;
}
static uint64_t loss_mask(int w,int s,int p) noexcept {
    if (p>=40) return 0; // Black pawn on rank 6 or 7: no WTM loss.
    unsigned row=row_id(w,s,p);
    if (p<24) {
        // Groups (12,14) and (0,3) vary inside shared tiles. Remaining
        // bits form the compact top index. Each lookup returns a whole row.
        unsigned top=((row>>1)&3)|((row>>2)&0x3fc)|((row>>3)&0x400);
        unsigned n=PackedBitArray{loss_top,loss_top_width}.get(top);
        n=PackedBitArray{loss_level1,loss_level1_width}.get(n*4+((row&1)|((row>>2)&2)));
        n=PackedBitArray{loss_level0,loss_level0_width}.get(n*4+(((row>>12)&1)|((row>>13)&2)));
        return loss_dict[n];
    }
    unsigned start=row*64;
    auto i=std::lower_bound(std::begin(late_losses),std::end(late_losses),start);
    uint64_t result=0;
    while(i!=std::end(late_losses) && *i<start+64) result|=bit(*i++&63);
    return result;
}
static bool corner(int b,int p) noexcept { return (b==0 || b==56) && p==(8^b); }
static bool bishop_mate(int w,int b,int s,int p) noexcept {
    if (!corner(b,p)) return false;
    w^=b; s^=b;
    return (w==2 || w==10) && (0x8040201008040200ULL&bit(s));
}
static bool bishop_mate_in_one(int w,int b,int s,int p) noexcept {
    if (!corner(b,p)) return false;
    w^=b; s^=b;
    uint64_t m= w==2 ? 0x2a158a45a251a850ULL : w==10 ? 0x2a158a45a251a854ULL : w==18 ? 0x8040201008000000ULL : 0;
    return (m&bit(s))!=0;
}
static bool capture_wins(const Ctx* ctx,int w,int b,int p) {
    Position c{}; c.n_pieces=3; c.white_to_move=true; c.ep_sq=NO_EP;
    c.sq[0]=w; c.sq[1]=b; c.sq[2]=p;
    c.piece[0]=make_piece(WHITE,PT_KING); c.piece[1]=make_piece(BLACK,PT_KING); c.piece[2]=make_piece(BLACK,PT_PAWN);
    return ctx->reg->eval_subposition(c)==WDL_LOSS;
}
static uint8_t eval(const void* raw, const Position* pos) {
    const auto* ctx=static_cast<const Ctx*>(raw);
    int w=pos->sq[0],b=pos->sq[1],s=pos->sq[2],p=pos->sq[3];
    if(p&4) {w^=7;b^=7;s^=7;p^=7;}
    uint64_t losses=loss_mask(w,s,p);
    if(pos->white_to_move) {
        if(losses&bit(b)) return WDL_LOSS;
        return bishop_mate_in_one(w,b,s,p)?WDL_WIN:WDL_DRAW;
    }
    if(bishop_mate(w,b,s,p)) return WDL_LOSS;
    const auto& bb=BB();
    uint64_t wb=bit(w),sb=bit(s),pb=bit(p),kb=bit(b);
    // Inverse image of a whole loss row: legal quiet king destinations, with
    // the departing king removed from ray occupancy.
    if(losses & bb.king[b] & ~(bb.king[w]|wb|sb|pb)) {
        uint64_t att=bb.bishop_attacks(s,wb|sb|pb);
        if(losses & bb.king[b] & ~(bb.king[w]|wb|sb|pb|att)) return WDL_WIN;
    }
    if(p<16) {
#ifndef KBVKP_USE_PROMOTION_REGISTRY
        // Rank-2 conversion predictor with an exact one-sided veto. The
        // complement can win only via a KPvK king capture (oracle-audited).
        // No pawnless providers needed in this build.
        int to=p-8;
        uint64_t dest=bit(to);
        bool pred=false;
        if (!(dest&(wb|sb|kb)) && !(bb.is_diag(s,b) && !(bb.between[s][b]&(wb|dest)))) {
            bool capking=(bb.king[w]&dest) && !(bb.king[b]&dest);
            bool capbish=bb.is_diag(s,to) && !(bb.between[s][to]&(wb|kb));
            pred=!capking && !capbish;
        }
        pred=pred || ((bb.pawn_att[BLACK][p]&sb) && (!(bb.king[w]&sb) || (bb.king[b]&sb)));
        if (pred) {
            // Storage permutation only: cyclically align all three square
            // coordinates by pawn file, without assuming chess symmetry.
            unsigned f=p&3;
            unsigned row=f*4096+((w-f)&63)*64+((s-f)&63);
            unsigned top=((row>>2)&1)|((row>>4)&0xfe);
            unsigned n=PackedBitArray{promo_top,promo_top_width}.get(top);
            n=PackedBitArray{promo_level1,promo_level1_width}.get(n*8+(((row>>1)&1)|((row>>2)&6)));
            n=PackedBitArray{promo_level0,promo_level0_width}.get(n*8+((row&1)|((row>>11)&6)));
            bool veto=(promo_dict[n]&bit((b-f)&63))!=0;
            return veto?WDL_DRAW:WDL_WIN;
        }
        return ((bb.king[b]&sb) && !(bb.king[w]&sb) && capture_wins(ctx,w,s,p))?WDL_WIN:WDL_DRAW;
#else
        // All four promotions and capture-promotions; use existing providers.
        bool win=false;
        for_each_legal_move(*pos,[&](const MoveInfo& mi) {
            if ((mi.is_capture || mi.is_promotion) && ctx->reg->eval_subposition(mi.child)==WDL_LOSS) { win=true; return false; }
            return true;
        });
        return win?WDL_WIN:WDL_DRAW;
#endif
    }
    // A pawn push changes the pawn coordinate but not the other row axes.
    uint64_t occ=wb|sb|kb;
    int to=p-8;
    if (!(occ&bit(to))) {
        if ((loss_mask(w,s,to)&kb) && !(bb.bishop_attacks(s,occ|bit(to))&kb)) return WDL_WIN;
        if(p>=48) {to-=8; if (!(occ&bit(to)) && (loss_mask(w,s,to)&kb) && !(bb.bishop_attacks(s,occ|bit(to))&kb)) return WDL_WIN;}
    }
    // Capturing the bishop leaves KPvK; a king capture must avoid WK.
    if ((bb.king[b]&sb) && !(bb.king[w]&sb) && capture_wins(ctx,w,s,p)) return WDL_WIN;
    if ((bb.pawn_att[BLACK][p]&sb) && capture_wins(ctx,w,b,s)) return WDL_WIN;
    return WDL_DRAW;
}
} // namespace kbvkp
uint64_t kbvkp_wtm_loss_mask(int w,int s,int p) noexcept {
    return kbvkp::loss_mask(w,s,p);
}
const DecoderSpec* decoder_kbvkp() {
    static const DecoderSpec spec={"KBvKP",WdlMode::UNBOUNDED,kbvkp::init,kbvkp::destroy,kbvkp::eval,nullptr};
    return &spec;
}
} // namespace syz

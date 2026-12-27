// KQQvKP -- zero-residual rank-decreasing WDL reconstruction.
#include "../../../core/bitboards.hpp"
#include "../../../core/registry.hpp"
#include <algorithm>

namespace syz {
namespace kqqvkp_detail {
using U = uint64_t;
static inline bool hits(const Bitboards& bb,int q,int t,U occ) {
    return bb.line[q][t] && !(bb.between[q][t] & occ);
}
static inline bool safe(const Bitboards& bb,int x,int y,int b,U occ) {
    return !hits(bb,x,b,occ) && !hits(bb,y,b,occ);
}
static bool init(void** ctx,const char*,const EndgameRegistry* reg) {
    if (!reg) return false;
    for (const char* s : {"KQQvK","KQvKP","KQQvKQ","KQQvKR","KQQvKB","KQQvKN","KQvKQ","KQvKR","KQvKB","KQvKN"})
        if (!reg->find(s)) return false;
    *ctx=const_cast<EndgameRegistry*>(reg); return true;
}
static uint8_t black(const EndgameRegistry&,const Position&);
static uint8_t white(const EndgameRegistry& reg,const Position& pos) {
    const auto& bb=BB();
    const int w=pos.sq[0],b=pos.sq[1],x=pos.sq[2],y=pos.sq[3],p=pos.sq[4];
    if (!(bb.pawn_att[BLACK][p]&bit(w))) return 2;
    const U queens=bit(x)|bit(y), occ=queens|bit(w)|bit(b)|bit(p);
    uint8_t best=0;
    Position child=pos; child.white_to_move=false;
    // Pawn checks cannot be interposed. A legal evasion is king relocation
    // or capture of the checking pawn; no other white move can help.
    if (hits(bb,x,p,occ)) {
        child.n_pieces=4; child.sq[2]=p;
        best=2-reg.eval_subposition(child); if (best==2) return 2;
        child.sq[2]=x; child.n_pieces=5;
    }
    if (hits(bb,y,p,occ)) {
        child.n_pieces=4; child.sq[3]=p;
        best=std::max(best,uint8_t(2-reg.eval_subposition(child))); if (best==2) return 2;
        child.sq[3]=y; child.n_pieces=5;
    }
    U km=bb.king[w]&~(bb.king[b]|bit(b)|queens|bb.pawn_att[BLACK][p]);
    while(km) {
        int t=pop_lsb(km); child.sq[0]=t;
        uint8_t v;
        if(t==p) { child.n_pieces=4; v=2-reg.eval_subposition(child); child.n_pieces=5; }
        else v=2-black(reg,child);
        if(v==2) return 2;
        best=std::max(best,v);
    }
    return best;
}
static inline uint8_t promotion(const EndgameRegistry& reg,Position child,bool capture) {
    const auto& bb=BB();
    const int p=child.sq[child.n_pieces-1], w=child.sq[0];
    uint8_t best=0;
    const U occ=bb.occupancy(child);
    for(PieceType pt : {PT_QUEEN,PT_ROOK,PT_KNIGHT,PT_BISHOP}) {
        // All quiet promotions to a bishop lose; other quiet promotions
        // only matter when checking, by verified pawnless WTM support.
        if(!capture && (pt==PT_BISHOP || !(bb.piece_attacks(make_piece(BLACK,pt),p,occ)&bit(w)))) continue;
        child.piece[child.n_pieces-1]=make_piece(BLACK,pt);
        best=std::max(best,uint8_t(2-reg.eval_subposition(child)));
        if(best==2) break;
    }
    return best;
}
static uint8_t black(const EndgameRegistry& reg,const Position& pos) {
    const auto& bb=BB();
    const int w=pos.sq[0],b=pos.sq[1],x=pos.sq[2],y=pos.sq[3],p=pos.sq[4];
    const U queens=bit(x)|bit(y), fixed=queens|bit(w)|bit(p);
    const U kdest=bb.king[b]&~(bb.king[w]|bit(w)|bit(p));
    uint8_t best=0;
    bool mobile=false;
    Position child=pos; child.white_to_move=true;
    // King captures can have nonwin WTM KQvKP even without pawn check.
    U kc=kdest&queens;
    while(kc) {
        int t=pop_lsb(kc), q=t==x?y:x;
        if(hits(bb,q,t,fixed)) continue;
        mobile=true; child.sq[1]=t; child.sq[2]=q; child.sq[3]=p;
        child.piece[3]=make_piece(BLACK,PT_PAWN); child.n_pieces=4;
        best=std::max(best,uint8_t(2-reg.eval_subposition(child))); if(best==2) return 2;
        child=pos; child.white_to_move=true;
    }
    // Pawn capture changes material; after removing the pawn's old square,
    // only the surviving queen can attack BK. Destination stays occupied.
    U pc=bb.pawn_att[BLACK][p]&queens;
    while(pc) {
        int t=pop_lsb(pc),q=t==x?y:x;
        if(hits(bb,q,b,queens|bit(w))) continue;
        mobile=true; child.n_pieces=4; child.sq[2]=q; child.sq[3]=t;
        child.piece[3]=make_piece(BLACK,PT_PAWN);
        uint8_t v=t<8?promotion(reg,child,true):uint8_t(2-reg.eval_subposition(child));
        if(v==2) return 2;
        best=std::max(best,v); child=pos; child.white_to_move=true;
    }
    // Both push lengths must be considered independently: a double push
    // may interpose even when the single push does not resolve a check.
    int t=p-8;
    U rest=queens|bit(w)|bit(b);
    if(!(rest&bit(t))) {
        for(int z=0;z<2;++z,t-=8) {
            if(z && (p<48 || (rest&bit(t)))) break;
            if(!safe(bb,x,y,b,queens|bit(w)|bit(t))) continue;
            mobile=true; child.sq[4]=t;
            uint8_t v=0;
            if(t<8) v=promotion(reg,child,false);
            else if(bb.pawn_att[BLACK][t]&bit(w)) v=2-white(reg,child);
            if(v==2) return 2;
            best=std::max(best,v);
        }
    }
    if(best || mobile) return best;
    // A quiet king move cannot create a pawn check; it only rules out stalemate.
    if(!safe(bb,x,y,b,fixed)) return 0;
    U km=kdest&~queens;
    while(km) if(safe(bb,x,y,pop_lsb(km),fixed)) return 0;
    return 1;
}
static uint8_t eval(const void* ctx,const Position* pos) {
    const auto& reg=*static_cast<const EndgameRegistry*>(ctx);
    return pos->white_to_move?white(reg,*pos):black(reg,*pos);
}
} // namespace kqqvkp_detail
const DecoderSpec* decoder_kqqvkp() {
    static const DecoderSpec spec={"KQQvKP",WdlMode::UNBOUNDED,kqqvkp_detail::init,nullptr,kqqvkp_detail::eval,nullptr};
    return &spec;
}
} // namespace syz

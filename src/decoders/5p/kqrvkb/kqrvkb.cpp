// Exact symbolic WDL decoder for KQRvKB (unbounded).
#include "../../../core/bitboards.hpp"
#include "../../../core/registry.hpp"
#include <cstdint>
namespace syz { namespace kqrvkb_detail {
using U = uint64_t;
struct P { int w,k,q,r,b; };
static P unpack(const Position& p) { return {p.sq[0],p.sq[1],p.sq[2],p.sq[3],p.sq[4]}; }
static Position pack(P p,bool wtm) {
    Position x{}; x.n_pieces=5; x.white_to_move=wtm;
    x.sq[0]=p.w; x.sq[1]=p.k; x.sq[2]=p.q; x.sq[3]=p.r; x.sq[4]=p.b;
    x.piece[0]=make_piece(WHITE,PT_KING); x.piece[1]=make_piece(BLACK,PT_KING);
    x.piece[2]=make_piece(WHITE,PT_QUEEN); x.piece[3]=make_piece(WHITE,PT_ROOK); x.piece[4]=make_piece(BLACK,PT_BISHOP); return x;
}
static bool checked(P p) {
    const auto& bb=BB(); return bb.is_diag(p.w,p.b) && !(bb.between[p.w][p.b] & (bit(p.k)|bit(p.q)|bit(p.r)));
}
static bool capture_draw(const EndgameRegistry& reg,P p,int target,bool king) {
    const bool queen=target==p.q;
    Position x=pack(p,true); x.n_pieces=4;
    x.sq[1]=king?target:p.k; x.sq[2]=queen?p.r:p.q; x.sq[3]=king?p.b:target;
    x.piece[2]=make_piece(WHITE,queen?PT_ROOK:PT_QUEEN); x.piece[3]=make_piece(BLACK,PT_BISHOP);
    return reg.eval_subposition(x)==WDL_DRAW;
}
// Masks of legal Black king and bishop destinations, including captures.
struct BlackMoves { U km,bm; bool check; };
static BlackMoves black_moves(P p) {
    const auto& bb=BB(); const U w=bit(p.w),k=bit(p.k),q=bit(p.q),r=bit(p.r),b=bit(p.b);
    U qa=bb.queen_attacks(p.q,w|r|b),ra=bb.rook_attacks(p.r,w|q|b);
    U km=bb.king[p.k] & ~(bb.king[p.w]|w|b|qa|ra);
    U bm=bb.bishop_attacks(p.b,w|k|q|r)&~(w|k);
    bool ch=((qa|ra)&k)!=0;
    if ((bb.is_diag(p.q,p.k)||bb.is_orth(p.q,p.k)) && !(bb.between[p.q][p.k]&(w|r))) bm &= bb.between[p.q][p.k]|q;
    if (bb.is_orth(p.r,p.k) && !(bb.between[p.r][p.k]&(w|q))) bm &= bb.between[p.r][p.k]|r;
    return {km,bm,ch};
}
static bool base(const EndgameRegistry& reg,P p,BlackMoves m) {
    const U qr=bit(p.q)|bit(p.r);
    U a=m.km&qr; while(a) if(capture_draw(reg,p,pop_lsb(a),true)) return true;
    a=m.bm&qr; while(a) if(capture_draw(reg,p,pop_lsb(a),false)) return true;
    return !(m.km|m.bm) && !m.check;
}
// stage 0 = capture/stalemate; 1 = additionally W1 preimages;
// stage 2 = additionally the gated W2 preimages.
static bool black_draw(const EndgameRegistry& reg,P p,unsigned stage);
static bool white_capture_draw(const EndgameRegistry& reg,P p,int mover) {
    Position x=pack(p,false); x.n_pieces=4; x.sq[mover]=p.b;
    return reg.eval_subposition(x)==WDL_DRAW;
}
// Called only on checked White positions. All legal evasions are king moves,
// capture of the checker, or interpositions on the open bishop ray.
static bool white_all(const EndgameRegistry& reg,P p,unsigned stage) {
    const auto& bb=BB(); const U w=bit(p.w),k=bit(p.k),q=bit(p.q),r=bit(p.r),b=bit(p.b);
    U km=bb.king[p.w]&~(bb.king[p.k]|k|q|r|bb.bishop_attacks(p.b,k|q|r));
    if((km&b) && !white_capture_draw(reg,p,0)) return false;
    km &= ~b;
    while(km) { P c=p; c.w=pop_lsb(km); if(!black_draw(reg,c,stage)) return false; }
    const U ray=bb.between[p.w][p.b]|b;
    U a=bb.queen_attacks(p.q,w|k|r|b)&ray;
    if((a&b) && !white_capture_draw(reg,p,2)) return false;
    a &= ~b;
    while(a) { P c=p; c.q=pop_lsb(a); if(!black_draw(reg,c,stage)) return false; }
    a=bb.rook_attacks(p.r,w|k|q|b)&ray;
    if((a&b) && !white_capture_draw(reg,p,3)) return false;
    a &= ~b;
    while(a) { P c=p; c.r=pop_lsb(a); if(!black_draw(reg,c,stage)) return false; }
    return true;
}
static bool white_draw(const EndgameRegistry& reg,P p,bool deep) {
    if(!checked(p)) return false;
    if(white_all(reg,p,0)) return true;
    const auto& bb=BB();
    if (!deep || (p.k!=0 && p.k!=7 && p.k!=56 && p.k!=63) ||
        !(bb.knight[p.k]&bit(p.w)) || bb.chebyshev[p.k][p.r]!=1 ||
        !bb.is_diag(p.k,p.r) || !bb.is_orth(p.w,p.q)) return false;
    return white_all(reg,p,1);
}
static bool black_draw(const EndgameRegistry& reg,P p,unsigned stage) {
    auto m=black_moves(p); if(base(reg,p,m)) return true;
    if(!stage) return false;
    const auto& bb=BB(); U occ=bit(p.q)|bit(p.r); U a=0;
    if(bb.is_diag(p.w,p.b) && !(bb.between[p.w][p.b]&occ)) {
        a=m.km & ~(occ|bb.between[p.w][p.b]);
        while(a) { P c=p; c.k=pop_lsb(a); if(white_draw(reg,c,stage==2)) return true; }
    }
    a=m.bm & ~occ & bb.bishop_attacks(p.w,occ|bit(p.k));
    while(a) { P c=p; c.b=pop_lsb(a); if(white_draw(reg,c,stage==2)) return true; }
    return false;
}
static bool init(void** c,const char*,const EndgameRegistry* r) { *c=const_cast<EndgameRegistry*>(r); return true; }
static uint8_t eval(const void* c,const Position* p) {
    const auto& r=*static_cast<const EndgameRegistry*>(c);
    return p->white_to_move ? (white_draw(r,unpack(*p),true)?WDL_DRAW:WDL_WIN) : (black_draw(r,unpack(*p),2)?WDL_DRAW:WDL_LOSS);
}
} const DecoderSpec* decoder_kqrvkb() {
    static const DecoderSpec spec={"KQRvKB",WdlMode::UNBOUNDED,kqrvkb_detail::init,nullptr,kqrvkb_detail::eval,nullptr}; return &spec;
}}

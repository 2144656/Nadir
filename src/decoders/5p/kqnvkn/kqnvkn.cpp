// Exact symbolic WDL decoder for KQvKN (unbounded).
#include "../../../core/registry.hpp"
#include "../../../core/bitboards.hpp"
#include "../../../core/canonical.hpp"
#include "../../../core/lemmas.hpp"
#include <algorithm>
#include <cstdint>
namespace syz { namespace decoders_5p { namespace kqnvkn_detail {
// Query only the target squares needed for king safety. Old BK is not
// included in occupancy; Q does not attack its own square.
static inline bool q_attack(const Bitboards& bb,int q,int t,uint64_t occ) noexcept {
    return bb.line[q][t] && !(bb.between[q][t]&occ);
}
static bool has_king_move(const Bitboards& bb,int w,int b,int q,int h,uint64_t extra) noexcept {
    uint64_t m=bb.king[b]&~(bb.king[w]|bb.knight[h]|extra);
    uint64_t occ=bit(w)|bit(h)|extra;
    while(m)if(!q_attack(bb,q,pop_lsb(m),occ))return true;
    return false;
}
static inline bool black_in_check(const Bitboards& bb,int w,int b,int q,int h,uint64_t extra) noexcept {
    return (bb.knight[h]&bit(b)) || q_attack(bb,q,b,bit(w)|bit(h)|extra);
}
static bool bare_draw(const Bitboards& bb,int w,int b,int q,int h) noexcept {
    if((bb.king[b]&bit(q)) && !((bb.king[w]|bb.knight[h])&bit(q)))return true;
    return !black_in_check(bb,w,b,q,h,0) && !has_king_move(bb,w,b,q,h,0);
}
static inline bool qcap(const Bitboards& bb,int w,int b,int q,int h,int n) noexcept {
    return q_attack(bb,q,n,bit(w)|bit(b)|bit(h));
}
// Capture exit value: 0 = none, 1 = drawing capture(s), 2 = winning capture.
static uint8_t capture_exit(const Bitboards& bb,int w,int b,int q,int h,int n) noexcept {
    uint8_t v=0;
    if(bb.knight[n]&bit(h)) {
        if(!bare_draw(bb,w,b,q,n))return 2;
        v=1;
    }
    if(qcap(bb,w,b,q,h,n))return bare_draw(bb,w,b,n,h)?1:2;
    return v;
}
static uint64_t king_evasions(const Bitboards& bb,int w,int b,int q,int h,int n) noexcept {
    return bb.king[w]&~(bb.king[b]|bb.knight[n]|bit(q)|bit(h));
}
static uint64_t knight_moves(const Bitboards& bb,int w,int b,int q,int h,int n) noexcept {
    uint64_t nm=bb.knight[n]&~(bit(w)|bit(b));
    if (bb.knight[h]&bit(b)) nm&=bit(h);
    if (bb.line[q][b] && !(bb.between[q][b]&(bit(w)|bit(h)))) nm&=bb.between[q][b]|bit(q);
    return nm;
}
// A stationary-triple local certificate: one fork, stalemate, or a
// reversible two-check component whose second vertex has only the return evasion.
static bool black_certificate(const Bitboards& bb,int old,int w,int b,int q,int h,int n) noexcept {
    uint64_t nm=knight_moves(bb,w,b,q,h,n);
    uint64_t checks=nm&bb.knight[w]&~(bit(q)|bit(h));
    while(checks){
        int d=pop_lsb(checks);
        if(!(bb.knight[d]&bit(q)) && (king_evasions(bb,w,b,q,h,d)&~bit(old)))continue;
        // n -> d is reversible. The original WTM state is locally legal,
        // so d -> n after the return king move needs no separate pin test.
        if(capture_exit(bb,w,b,q,h,d)!=2)return true;
    }
    if(nm)return false;
    return !black_in_check(bb,w,b,q,h,bit(n)) && !has_king_move(bb,w,b,q,h,bit(n));
}
static uint8_t white_checked(const Bitboards& bb,int w,int b,int q,int h,int n) noexcept {
    uint8_t cv=capture_exit(bb,w,b,q,h,n);
    if(cv==2)return WDL_WIN;
    uint64_t km=king_evasions(bb,w,b,q,h,n);
    if(!km)return cv?WDL_DRAW:WDL_LOSS;
    if(bb.knight[n]&bit(q))return WDL_DRAW;
    while(km)if(!black_certificate(bb,w,pop_lsb(km),b,q,h,n))return WDL_WIN;
    return WDL_DRAW;
}
static uint8_t white_eval(const Bitboards& bb,int w,int b,int q,int h,int n) noexcept {
    return (bb.knight[n]&bit(w))?white_checked(bb,w,b,q,h,n):WDL_WIN;
}
// Restricted KNvKN WTM after BNxQ: the only decisive positions
// are the known corner mate/mate-in-one patterns.
static uint8_t queen_capture(const Bitboards& bb,int w,int b,int q,int h) noexcept {
    if(lemmas::is_corner_sq(w)) {
        int dn=h^w;
        if((dn==1 && (b^w)==17 && (q^w)==10) ||
           (dn==8 && (b^w)==10 && (q^w)==17))return WDL_WIN;
    }
    if(lemmas::is_corner_sq(b)) {
        int dn=q^b;
        if((dn==1 && (w^b)==17 && (bb.knight[h]&bit(b^10))) ||
           (dn==8 && (w^b)==10 && (bb.knight[h]&bit(b^17))))return WDL_LOSS;
    }
    return WDL_DRAW;
}
static uint8_t knight_capture(const EndgameRegistry::Entry& reg,const Position& p) {
    Position c=p;
    c.sq[3]=p.sq[3];c.piece[3]=p.piece[4];
    c.n_pieces=4;c.white_to_move=true;c.ep_sq=NO_EP;
    c.sq[4]=NO_SQUARE;c.piece[4]=0;
    return static_cast<uint8_t>(2-EndgameRegistry::eval_direct(reg,c));
}
static uint8_t black_eval(const EndgameRegistry::Entry& reg,const Position& p,const Bitboards& bb,int w,int b,int q,int h,int n) {
    const uint64_t qb=bit(q),hb=bit(h),nb=bit(n);
    // A quiet knight mate needs WK on an edge. In the interior there
    // are 8 escapes, at most 3 covered by BK, 1 by a checking BN,
    // and 2 occupied by White's own pieces. BNxQ mate also needs edge.
    uint8_t best=WDL_LOSS;
    // On its own square the queen attacks nothing. Only the stationary
    // king and knight need to be tested for safety of the king capture.
    if((bb.king[b]&qb) && !((bb.king[w]|bb.knight[h])&qb)) {
        best=WDL_DRAW;
    }
    uint64_t nm=knight_moves(bb,w,b,q,h,n);
    if(!nm) {
        if(!has_king_move(bb,w,b,q,h,nb))return black_in_check(bb,w,b,q,h,nb)?WDL_LOSS:WDL_DRAW;
        return best;
    }
    if(nm&qb) {
        best=std::max(best,queen_capture(bb,w,b,q,h));
        if(best==WDL_WIN)return best;
    }
    if(best==WDL_LOSS && (nm&hb&bb.knight[w])) {
        best=knight_capture(reg,p); if(best==WDL_WIN)return best;
    }
    uint64_t checks=nm&bb.knight[w]&~(qb|hb);
    if(best==WDL_DRAW){
        uint64_t free=bb.king[w]&~(bb.king[b]|qb|hb);
        if(free&(free-1))return best;
    }
    while(checks) {
        uint8_t v=2-white_checked(bb,w,b,q,h,pop_lsb(checks));
        if(v>best)best=v;
        if(best==WDL_WIN)return best;
    }
    return best;
}
static bool init(void** ctx,const char*,const EndgameRegistry* reg) {
    if(!reg)return false;
    auto e=reg->find("KQvKN");if(!e)return false;
    *ctx=const_cast<EndgameRegistry::Entry*>(e);return true;
}
static uint8_t eval(const void* ctx,const Position* p) {
    const auto& bb=BB();int w=p->sq[0],b=p->sq[1],q=p->sq[2],h=p->sq[3],n=p->sq[4];
    if(p->white_to_move)return white_eval(bb,w,b,q,h,n);
    return black_eval(*static_cast<const EndgameRegistry::Entry*>(ctx),*p,bb,w,b,q,h,n);
}
}} // decoders_5p::kqnvkn_detail
const DecoderSpec* decoder_kqnvkn(){
    static const DecoderSpec spec={"KQNvKN",WdlMode::UNBOUNDED,decoders_5p::kqnvkn_detail::init,nullptr,decoders_5p::kqnvkn_detail::eval,nullptr};
    return &spec;
}
} // syz



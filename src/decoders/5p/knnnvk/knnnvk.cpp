#include "../../../core/bitboards.hpp"
#include "../../../core/canonical.hpp"
#include "../../../core/registry.hpp"
#include "knnnvk_data.hpp"
#include <algorithm>
namespace syz { namespace decoders_5p { namespace {
using U = uint64_t;
struct Ctx { const EndgameRegistry* reg; };
// The persistent safety kernel factors into two rectangles plus one singleton.
// BK is normalized to the D8 fundamental triangle; all knight permutations work.
inline bool residual(unsigned b,unsigned w,unsigned a,unsigned c,unsigned d) {
    using namespace knnnvk_data;
    unsigned k=orbit[b]; if(k<6)return false;
    const auto* t=SYM().d8[transform[b]];
    U nn=bit(t[a])|bit(t[c])|bit(t[d]); if(!(nn&1ULL))return false;
    U wb=bit(t[w]);nn^=1ULL;
    constexpr U W0=0xfffff1f0c0c0c0e0ULL, Z0=0xfaf5e0c080408040ULL;
    constexpr U W1=0xffe0e08080808080ULL, Z1=0xc080000000000000ULL;
    if(k==6||k==7){
        U pair=k==6?bit(3):bit(9)|bit(13)|bit(41);
        return (wb&W0)&&(nn&pair)&&(nn&Z0);
    }
    if(k==8&&wb==bit(23)&&nn==(bit(3)|bit(6)))return true;
    return (wb&W1)&&(nn&bit(k==8?3:9))&&(nn&Z1);
}
// No need to probe KNNvK when the king is interior: its WTM result is necessarily draw.
inline bool capture_draw(const Ctx& ctx,unsigned w,unsigned z,unsigned a,unsigned c) {
    if (((z&7)!=0 && (z&7)!=7 && (z>>3)!=0 && (z>>3)!=7) || BB().chebyshev[w][z]!=2) return true;
    Position p{};p.n_pieces=4;p.white_to_move=true;p.ep_sq=NO_EP;
    p.sq[0]=w;p.sq[1]=z;p.sq[2]=a;p.sq[3]=c;
    p.piece[0]=make_piece(WHITE,PT_KING);p.piece[1]=make_piece(BLACK,PT_KING);
    p.piece[2]=p.piece[3]=make_piece(WHITE,PT_KNIGHT);
    return ctx.reg->eval_subposition(p)==WDL_DRAW;
}
inline bool base_draw(const Ctx& ctx,unsigned b,unsigned w,unsigned a,unsigned c,unsigned d,U legal,U att) {
    if(!legal) return !(att&bit(b));
    if ((legal&bit(a))&&capture_draw(ctx,w,a,c,d))return true;
    if ((legal&bit(c))&&capture_draw(ctx,w,c,a,d))return true;
    if ((legal&bit(d))&&capture_draw(ctx,w,d,a,c))return true;
    return false;
}
inline bool immediate_draw(const Ctx& ctx,unsigned b,unsigned w,unsigned a,unsigned c,unsigned d) {
    const auto& bb=BB(); U att=bb.king[w]|bb.knight[a]|bb.knight[c]|bb.knight[d];
    return base_draw(ctx,b,w,a,c,d,bb.king[b]&~att,att);
}
// Exact universal one-move draw certificate, including every white king and knight move.
inline bool all_moves_draw(const Ctx& ctx,unsigned b,unsigned w,unsigned a,unsigned c,unsigned d) {
    const auto& bb=BB(); U occ=bit(b)|bit(w)|bit(a)|bit(c)|bit(d);
    U moves=bb.king[w]&~(occ|bb.king[b]);
    while(moves){unsigned z=ctz64(moves);moves&=moves-1;if(!immediate_draw(ctx,b,z,a,c,d))return false;}
    unsigned n[3]={a,c,d};
    // Try each knight move; stop at the first non-drawing child.
    for(unsigned h=0;h<3;h++) { unsigned x=n[h],y=n[(h+1)%3],z=n[(h+2)%3]; moves=bb.knight[x]&~occ;
        while(moves){unsigned v=ctz64(moves);moves&=moves-1;if(!immediate_draw(ctx,b,w,v,y,z))return false;}
    }
    return true;
}
inline bool w1(const Ctx& ctx,unsigned b,unsigned w,unsigned a,unsigned c,unsigned d) {
    const auto& bb=BB(); U nn=bit(a)|bit(c)|bit(d), att=bb.king[w]|bb.knight[a]|bb.knight[c]|bb.knight[d];
    // Exhaustively audited support: the only no-hanging W1 draws have an edge BK and Chebyshev-2 WK.
    if (!(bb.king[b]&nn&~att) && !(((b&7)==0||(b&7)==7||(b>>3)==0||(b>>3)==7)&&bb.chebyshev[b][w]==2)) return false;
    return all_moves_draw(ctx,b,w,a,c,d);
}
inline bool b1(const Ctx& ctx,unsigned b,unsigned w,unsigned a,unsigned c,unsigned d) {
    const auto& bb=BB(); U nn=bit(a)|bit(c)|bit(d),att=bb.king[w]|bb.knight[a]|bb.knight[c]|bb.knight[d],legal=bb.king[b]&~att;
    if(base_draw(ctx,b,w,a,c,d,legal,att))return true;
    U quiet=legal&~nn;while(quiet){unsigned z=ctz64(quiet);quiet&=quiet-1;if(w1(ctx,z,w,a,c,d))return true;}
    return false;
}
inline bool w2(const Ctx& ctx,unsigned b,unsigned w,unsigned a,unsigned c,unsigned d) {
    const auto& bb=BB(); U occ=bit(b)|bit(w)|bit(a)|bit(c)|bit(d);
    U moves=bb.king[w]&~(occ|bb.king[b]);
    while(moves){unsigned z=ctz64(moves);moves&=moves-1;if(!b1(ctx,b,z,a,c,d))return false;}
    unsigned n[3]={a,c,d};
    for(unsigned h=0;h<3;h++) { unsigned x=n[h],y=n[(h+1)%3],z=n[(h+2)%3]; moves=bb.knight[x]&~occ;
        while(moves){unsigned v=ctz64(moves);moves&=moves-1;if(!b1(ctx,b,w,v,y,z))return false;}
    }
    return true;
}
inline bool white_draw(const Ctx& ctx,unsigned b,unsigned w,unsigned a,unsigned c,unsigned d) {
    if(w1(ctx,b,w,a,c,d))return true;
    if(!(knnnvk_data::anchor[b]&(bit(a)|bit(c)|bit(d))))return false;
    if(residual(b,w,a,c,d))return true;
    return w2(ctx,b,w,a,c,d);
}
static bool init(void** raw,const char*,const EndgameRegistry* reg) { if(!reg||!reg->find("KNNvK"))return false;*raw=new Ctx{reg};return true; }
static void destroy(void* raw){delete static_cast<Ctx*>(raw);}
static uint8_t eval(const void* raw,const Position* p){
    const auto& ctx=*static_cast<const Ctx*>(raw);const auto& bb=BB();
    unsigned b=p->sq[1],w=p->sq[0],a=p->sq[2],c=p->sq[3],d=p->sq[4];
    if(p->white_to_move)return white_draw(ctx,b,w,a,c,d)?WDL_DRAW:WDL_WIN;
    U nn=bit(a)|bit(c)|bit(d),att=bb.king[w]|bb.knight[a]|bb.knight[c]|bb.knight[d], legal=bb.king[b]&~att;
    if(base_draw(ctx,b,w,a,c,d,legal,att))return WDL_DRAW;
    U quiet=legal&~nn;while(quiet){unsigned z=ctz64(quiet);quiet&=quiet-1;if(white_draw(ctx,z,w,a,c,d))return WDL_DRAW;}
    return WDL_LOSS;
}
} } 
const DecoderSpec* decoder_knnnvk(){static const DecoderSpec s={"KNNNvK",WdlMode::UNBOUNDED,decoders_5p::init,decoders_5p::destroy,decoders_5p::eval,nullptr};return &s;}
}

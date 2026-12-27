// KBBPvK: WTM geometry + KBPvK projections + cared-domain XOR residual;
// BTM is the exact one-ply preimage, requiring no additional stored outcomes.
#include "../../../core/bitboards.hpp"
#include "../../../core/registry.hpp"
#include <algorithm>
#include <cstdint>
namespace syz {
namespace decoders_5p { namespace kbbpvk_detail {
#include "kbbpvk_data.hpp"
struct Ctx { const EndgameRegistry::Entry* bp; const EndgameRegistry::Entry* bb; };
static inline int color(int s) noexcept { return (s^(s>>3))&1; }
static inline int frame(int p,int a,int b) noexcept {
    return 3*((p/8-1)*4+(p&3))+(color(a)==color(b)?color(a):2);
}
static inline Position make4(int w,int k,int a,int b,bool pawn) noexcept {
    Position t{}; t.n_pieces=4; t.white_to_move=true;
    t.sq[0]=w;t.sq[1]=k;t.sq[2]=a;t.sq[3]=b;
    t.piece[0]=make_piece(WHITE,PT_KING);t.piece[1]=make_piece(BLACK,PT_KING);
    t.piece[2]=make_piece(WHITE,PT_BISHOP);t.piece[3]=make_piece(WHITE,pawn?PT_PAWN:PT_BISHOP);
    return t;
}
static inline bool bpdraw(const Ctx& ctx,int w,int k,int a,int p) noexcept {
    return EndgameRegistry::eval_direct(*ctx.bp,make4(w,k,a,p,true))==WDL_DRAW;
}
// If the pawn cannot advance and neither bishop can protect its square,
// every move loses the pawn unless the white king can rescue it in one step.
static inline bool forced_pawn_loss(int w,int k,int a,int b,int p) noexcept {
    const auto& bb=BB();
    if(color(a)!=color(b)||color(a)==color(p)||bb.chebyshev[k][p]!=1||
       (p+8!=a&&p+8!=b&&p+8!=k&&p+8!=w)||bb.chebyshev[w][p]<=1) return false;
    return !(bb.king[w]&bb.king[p]&~(bb.king[k]|bit(k)|bit(a)|bit(b)));
}
// Exhaustively checked opposite-color corner/edge cages, after file reflection.
static inline bool opposite_draw(int w,int k,int a,int b,int p) noexcept {
    if((p&7)||p>=48)return false;
    int fixed,diag;uint64_t ws;
    if(k==48){fixed=56;diag=8;ws=bit(32)|bit(33)|bit(42);}
    else if(k==57){fixed=56;diag=6;ws=bit(42)|bit(51)|bit(59);}
    else if((p==8||p==24)&&k==p+8){fixed=k+8;diag=k/8+2;ws=bit(p-8)|bit(p-7);}
    else return false;
    if(!(ws&bit(w))||(a!=fixed&&b!=fixed))return false;
    int other=a==fixed?b:a;
    return other/8+(other&7)==diag;
}
static inline uint64_t opposite_support(int p) noexcept {
    if((p&7)||p>=48)return 0;
    return bit(48)|bit(57)|((p==8||p==24)?bit(p+8):0);
}
// Mask IDs 0/1 are constant and 2..65 are single-square masks.
static inline bool maskbit(unsigned id,int w) noexcept {
    if(id<2)return id!=0;
    if(id<66)return id==unsigned(w+2);
    return (chunks[mask_chunks[4*(id-66)+(w>>4)]]>>(w&15))&1;
}
static inline bool vertex_bit(uint32_t support,unsigned off,int b,int w) noexcept {
    const uint32_t m=uint32_t(1)<<(b>>1);
    return (support&m)&&maskbit(vertex_ids[off+popcount64(support&(m-1))],w);
}
static inline bool modebit(unsigned id,int w) noexcept {
    return (chunks[mode_chunks[4*id+(w>>4)]]>>(w&15))&1;
}
static inline unsigned read_bits(const uint8_t* p,unsigned n,unsigned mask) noexcept {
    p+=n>>3;unsigned v=unsigned(p[0])|(unsigned(p[1])<<8)|(unsigned(p[2])<<16)|(unsigned(p[3])<<24);
    return (v>>(n&7))&mask;
}
static inline uint64_t read64(const uint8_t* p) noexcept {
    uint64_t x=0;for(unsigned i=0;i<8;++i)x|=uint64_t(p[i])<<(8*i);return x;
}
static inline bool correction(unsigned g,unsigned key,int w) noexcept {
    const unsigned off=row_offsets[g],start=off&32767,end=row_offsets[g+1]&32767;
    const uint8_t* p=row_packed+start;
    if(off&32768){
        unsigned word=key>>6;uint64_t m=bit(key&63),x=read64(p+8*word);
        if(!(x&m))return false;
        unsigned rank=popcount64(x&(m-1));
        for(unsigned j=0;j<word;++j)rank+=popcount64(read64(p+8*j));
        return maskbit(read_bits(p+64,rank*9,511),w);
    }
    unsigned lo=0,hi=(end-start)*8/18,n=hi;
    while(lo<hi){unsigned mid=(lo+hi)/2;if((read_bits(p,mid*18,262143)&511)<key)lo=mid+1;else hi=mid;}
    if(lo<n){unsigned v=read_bits(p,lo*18,262143);if((v&511)==key)return maskbit(v>>9,w);}
    return false;
}
static bool white_draw(const Ctx& ctx,int w,int k,int a,int b,int p,int f) noexcept {
    if(color(a)!=color(b))return opposite_draw(w,k,a,b,p);
    const uint64_t kb=bit(k),sup=support[f];
    if(!(sup&kb))return false;
    if(forced_pawn_loss(w,k,a,b,p))return true;
    unsigned g=group_offsets[f]+popcount64(sup&(kb-1));
    const uint8_t* modes=group_modes+3*g;
    const unsigned exid=extra_index[g];const Extra* ex=exid?extras+exid-1:nullptr;
    bool d=modebit(modes[0],w);
    // Reference projection: bounded rank or defending-king relocation, only on legal reference domain.
    if(ex&&modebit(ex->ref,w)&&ex->ref_p!=w&&ex->ref_p!=a&&ex->ref_p!=b)
        d=white_draw(ctx,w,ex->ref_k,a,b,ex->ref_p,frame(ex->ref_p,a,b));
    else if(modebit(modes[1],w)||modebit(modes[2],w)){
        auto child=[&](int q){return bpdraw(ctx,w,k,q,p)^(ex&&vertex_bit(ex->delta,ex->d_off,q,w));};
        if(modebit(modes[1],w))d=child(a)&&child(b);
        else d=child(a)||child(b);
    }
    if(ex&&ex->star){
        bool x=vertex_bit(ex->star,ex->s_off,a,w),y=vertex_bit(ex->star,ex->s_off,b,w);
        if(modebit(ex->xor_m,w))d^=x^y;
        else if(modebit(ex->or_m,w))d^=x||y;
        else if(modebit(ex->and_m,w))d^=x&&y;
    }
    // Pair graph over 32 squares of one color; rank an unordered edge.
    unsigned ai=a>>1,bi=b>>1,key=ai*(63-ai)/2+bi-ai-1;
    return d^correction(g,key,w);
}
static uint8_t eval(const void* raw,const Position* pos) noexcept {
    const auto& ctx=*static_cast<const Ctx*>(raw);
    const int flip=(pos->sq[4]&4)?7:0;
    const int w=pos->sq[0]^flip,k=pos->sq[1]^flip,p=pos->sq[4]^flip;
    int a=pos->sq[2]^flip,b=pos->sq[3]^flip;if(a>b)std::swap(a,b);
    const int f=frame(p,a,b);
    if(pos->white_to_move)return white_draw(ctx,w,k,a,b,p,f)?WDL_DRAW:WDL_WIN;
    const auto& bb=BB();const uint64_t extras=bit(a)|bit(b)|bit(p),occ=bit(w)|extras;
    const uint64_t att=bb.king[w]|bb.bishop_attacks(a,occ)|bb.bishop_attacks(b,occ)|bb.pawn_att[WHITE][p];
    uint64_t legal=bb.king[k]&~att;
    if(!legal)return (att&bit(k))?WDL_LOSS:WDL_DRAW;
    if((legal&bit(p))&&EndgameRegistry::eval_direct(*ctx.bb,make4(w,p,a,b,false))==WDL_DRAW)return WDL_DRAW;
    if((legal&bit(a))&&bpdraw(ctx,w,a,b,p))return WDL_DRAW;
    if((legal&bit(b))&&bpdraw(ctx,w,b,a,p))return WDL_DRAW;
    legal &= ~extras & (color(a)==color(b)?support[f]:opposite_support(p));
    while(legal){if(white_draw(ctx,w,pop_lsb(legal),a,b,p,f))return WDL_DRAW;}
    return WDL_LOSS;
}
static bool init(void** raw,const char*,const EndgameRegistry* reg){
    if(!reg)return false;
    const auto* bp=reg->find("KBPvK");const auto* bb=reg->find("KBBvK");
    if(!bp||!bb)return false;
    *raw=new Ctx{bp,bb};return true;
}
static void destroy(void* raw){delete static_cast<Ctx*>(raw);}
}}
const DecoderSpec* decoder_kbbpvk(){using namespace decoders_5p::kbbpvk_detail;
    static const DecoderSpec spec={"KBBPvK",WdlMode::UNBOUNDED,init,destroy,eval,nullptr};return &spec;
}
}

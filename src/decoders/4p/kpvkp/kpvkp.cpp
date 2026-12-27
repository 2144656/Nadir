#include "../../../core/registry.hpp"
#include "../../../core/lookahead.hpp"
#include "../../../core/row_codec.hpp"
#include "kpvkp_data.hpp"
#include <algorithm>
namespace syz { namespace kpvkp {
using namespace kpvkp_data;
struct Ctx { const EndgameRegistry* reg; };
static bool init(void** ctx,const char*,const EndgameRegistry* reg){*ctx=new Ctx{reg};return true;}
static void destroy(void* ctx){delete static_cast<Ctx*>(ctx);}
struct Norm { int w,b,p,q,e; };
static inline Norm mirror(Norm n){if(n.p&4){n.w^=7;n.b^=7;n.p^=7;n.q^=7;if(n.e>=0)n.e^=7;}return n;}
static inline Norm dual(Norm n){return mirror({n.b^56,n.w^56,n.q^56,n.p^56,n.e<0?-1:n.e^56});}
static inline unsigned pid(int p,int q){return ((p>>3)-1)*192+(p&3)*48+q-8;}
template<unsigned W> static inline __attribute__((always_inline)) unsigned get(const uint8_t* p,unsigned i){unsigned off=i*W;return (load_u32_le(p+(off>>3))>>(off&7))&((1u<<W)-1);}
template<unsigned W> static inline unsigned sparse(const uint8_t* p,const uint64_t* presence,const uint16_t* prefix,unsigned i){uint64_t word=presence[i>>6],b=bit(i&63);if(!(word&b))return 0;return get<W>(p,prefix[i>>6]+popcount64(word&(b-1)));}
static inline unsigned root(const Norm& n){return get<level4_width>(level4,pid(n.p,n.q));}
// Shared path to the two rank halves of one defender-king row.
static inline unsigned row_prefix(unsigned r,unsigned w){
    if(r<2)return r;
    unsigned i=(r-2)*8+(((w>>2)&1)*4+((w>>5)&1)*2+((w>>1)&1));
    unsigned id=sparse<level3_width>(level3,level3_presence,level3_prefix,i);
    if(id<2)return id;
    i=(id-2)*4+(((w>>4)&1)*2+(w&1));
    return sparse<level2_width>(level2,level2_presence,level2_prefix,i);
}
static inline uint32_t half(unsigned id,unsigned w,unsigned high){
    if(id<2)return uint32_t(0)-id;
    unsigned i=(id-2)*4+(((w>>3)&1)*2+high);
    id=sparse<level1_width>(level1,level1_presence,level1_prefix,i);
    if(id<2)return uint32_t(0)-id;
    return leaf[id-2];
}
static inline bool loss_no_ep(const Norm& n){return (half(row_prefix(root(n),n.w),n.w,n.b>>5)>>(n.b&31))&1;}
static inline uint8_t kpk(const Ctx* ctx,int w,int b,int p){
    Position c{};c.n_pieces=3;c.white_to_move=false;c.ep_sq=NO_EP;c.sq[0]=w;c.sq[1]=b;c.sq[2]=p;
    c.piece[0]=make_piece(WHITE,PT_KING);c.piece[1]=make_piece(BLACK,PT_KING);c.piece[2]=make_piece(WHITE,PT_PAWN);
    return 2-ctx->reg->eval_subposition(c);
}
static uint8_t promotions(const Ctx* ctx,const Norm& n){
    Position p{};p.n_pieces=4;p.white_to_move=true;p.ep_sq=NO_EP;p.sq[0]=n.w;p.sq[1]=n.b;p.sq[2]=n.p;p.sq[3]=n.q;
    p.piece[0]=make_piece(WHITE,PT_KING);p.piece[1]=make_piece(BLACK,PT_KING);p.piece[2]=make_piece(WHITE,PT_PAWN);p.piece[3]=make_piece(BLACK,PT_PAWN);
    uint8_t v=WDL_LOSS;
    for_each_legal_move(p,[&](const MoveInfo& mi){if(mi.is_promotion)v=std::max<uint8_t>(v,2-ctx->reg->eval_subposition(mi.child));return v!=WDL_WIN;});
    return v;
}
static inline bool ep_available(const Norm& n){return n.e>=0 && (BB().pawn_att[WHITE][n.p]&bit(n.e)) && n.q==n.e-8;}
// A legal EP capture cannot be a losing move in KPvKP, because it removes
// the opposing pawn and leaves a bare king. So EP can only erase a loss.
static inline bool loss(const Norm& n){return !ep_available(n)&&loss_no_ep(n);}
static inline uint64_t rank_flip(uint64_t x){
    x=((x&0x00ff00ff00ff00ffULL)<<8)|((x>>8)&0x00ff00ff00ff00ffULL);
    x=((x&0x0000ffff0000ffffULL)<<16)|((x>>16)&0x0000ffff0000ffffULL);
    return (x<<32)|(x>>32);
}
static inline uint64_t file_flip(uint64_t x){
    x=((x&0x5555555555555555ULL)<<1)|((x>>1)&0x5555555555555555ULL);
    x=((x&0x3333333333333333ULL)<<2)|((x>>2)&0x3333333333333333ULL);
    return ((x&0x0f0f0f0f0f0f0f0fULL)<<4)|((x>>4)&0x0f0f0f0f0f0f0f0fULL);
}
static inline bool quiet_win(const Norm& n,uint64_t km){
    if(!km)return false;
    Norm ch=dual({n.w,n.b,n.p,n.q,-1});
    unsigned r=row_prefix(root(ch),ch.w);if(r<2)return r==1;
    km=rank_flip(km);if(n.q&4)km=file_flip(km);
    uint32_t lo=uint32_t(km),hi=uint32_t(km>>32);
    return (lo&&(lo&half(r,ch.w,0)))||(hi&&(hi&half(r,ch.w,1)));
}
static uint8_t solve(const Ctx* ctx,Norm n){
    const auto& bb=BB();
    bool ep=ep_available(n);
    if(loss_no_ep(n))return ep?kpk(ctx,n.w,n.b,n.e):WDL_LOSS;
    // Nonloss is known. Any child loss or winning conversion proves win;
    // otherwise nonloss + nonwin implies draw (including stalemate).
    uint64_t km=bb.king[n.w]&~(bb.king[n.b]|bit(n.b)|bit(n.p)|bit(n.q)|bb.pawn_att[BLACK][n.q]);
    if(quiet_win(n,km))return WDL_WIN;
    if((bb.king[n.w]&bit(n.q)) && !(bb.king[n.b]&bit(n.q)) && kpk(ctx,n.q,n.b,n.p)==WDL_WIN)return WDL_WIN;
    if((bb.pawn_att[WHITE][n.p]&bit(n.q)) && kpk(ctx,n.w,n.b,n.q)==WDL_WIN)return WDL_WIN;
    if(ep && kpk(ctx,n.w,n.b,n.e)==WDL_WIN)return WDL_WIN;
    uint64_t occ=bit(n.w)|bit(n.b)|bit(n.q);int to=n.p+8;
    if(!(bb.pawn_att[BLACK][n.q]&bit(n.w)) && !(occ&bit(to))){
        if(to>=56){if(promotions(ctx,n)==WDL_WIN)return WDL_WIN;}
        else{
            if(loss(dual({n.w,n.b,to,n.q,-1})))return WDL_WIN;
            if(n.p<16 && !(occ&bit(to+8)) && loss(dual({n.w,n.b,to+8,n.q,to})))return WDL_WIN;
        }
    }
    return WDL_DRAW;
}
static uint8_t eval(const void* raw,const Position* pos){Norm n{pos->sq[0],pos->sq[1],pos->sq[2],pos->sq[3],pos->ep_sq};return solve(static_cast<const Ctx*>(raw),pos->white_to_move?mirror(n):dual(n));}
}}
namespace syz {const DecoderSpec* decoder_kpvkp(){static const DecoderSpec spec={"KPvKP",WdlMode::UNBOUNDED,kpvkp::init,kpvkp::destroy,kpvkp::eval,nullptr};return &spec;}}

#include "../../../core/registry.hpp"
#include "../../../core/row_codec.hpp"
#include "lemmas_proposed.hpp"
#include "knnvkq_data.hpp"
#include "quiet_gate.hpp"
#include "orient.hpp"
#include <algorithm>
namespace syz::knnvkq_detail {
using namespace knnvkq_data;
struct Ctx {const EndgameRegistry* reg; const EndgameRegistry::Entry* lower;};
static bool init(void** ctx,const char* data_dir,const EndgameRegistry* reg){auto lower=reg->find("KQvKN");if(!lower||!knnvkq_data::load_syzbin(data_dir))return false;*ctx=new Ctx{reg,lower};return true;}
static size_t ext_bytes(const void*){return knnvkq_data::loaded_bytes();}
static void destroy(void* ctx){delete static_cast<Ctx*>(ctx);}
inline bool edge(int b){return (b&7)==0||(b&7)==7||b<8||b>=56;}
inline unsigned trans(unsigned s){return ((s&7)<<3)|(s>>3);}
inline uint32_t ordered_key(unsigned w,unsigned n,unsigned m,unsigned b,unsigned q){
    if(n>m)std::swap(n,m);
    return (w<<24)|(n<<18)|(m<<12)|(b<<6)|q;
}
inline uint32_t normalized_key(unsigned w,unsigned b,unsigned n,unsigned m,unsigned q){
    uint32_t k=ordered_key(w,n,m,b,q);
    if((w&7)==(w>>3)) k=std::min(k,ordered_key(w,trans(n),trans(m),trans(b),trans(q)));
    return k;
}
inline uint32_t key(unsigned w,unsigned b,unsigned n,unsigned m,unsigned q){
    unsigned flip=((w&7)>3?7:0)|(w>=32?56:0);
    w^=flip;b^=flip;n^=flip;m^=flip;q^=flip;
    if((w&7)<(w>>3)){w=trans(w);b=trans(b);n=trans(n);m=trans(m);q=trans(q);}
    return normalized_key(w,b,n,m,q);
}
// Rank-indexed nibble dictionary: only the queried four-square block is read.
inline bool mask_bit(unsigned i,unsigned q){
#if KNNVKQ_NIBBLE
    unsigned j=i>>2,s=(i&3)*16+(q>>2);uint64_t p=mask_presence[j],v=bit(s);
    if(!(p&v))return false;
    unsigned k=mask_base[j]+(j>=mask_cut?65536:0)+popcount64(p&(v-1));
    return (mask_nibbles[k>>1]>>((k&1)*4+(q&3)))&1;
#else
    return (mask_dict[i]&bit(q))!=0;
#endif
}
inline unsigned packed_code(const uint8_t* p,unsigned i,unsigned width){
    unsigned off=i*width;
    return (load_u32_le(p+(off>>3))>>(off&7))&((1u<<width)-1);
}
inline uint64_t split_mask(const uint8_t* p,unsigned n){return load_u64_le(p)&(bit(n)-1);}
inline unsigned split_code(const uint8_t* p,unsigned i,uint64_t mask){
    uint64_t v=bit(i);p+=i+popcount64(mask&(v-1));
    return mask&v?load_u16_le(p):p[0];
}
inline unsigned tier_bytes(const uint8_t* p,unsigned k){
    unsigned wh=*p++,w=wh&15,hi=(wh>>4)+1,sz=(k+7)>>3;unsigned n=popcount64(split_mask(p,k));
    return 1+sz+(!w?2:((k-n)*w+7)/8)+(n*hi+7)/8;
}
inline unsigned tier_code(const uint8_t* p,unsigned k,unsigned r){
    unsigned wh=*p++,w=wh&15,hi=(wh>>4)+1;uint64_t mask=split_mask(p,k),v=bit(r);p+=(k+7)>>3;
    unsigned rank=popcount64(mask&(v-1));
    if(!w)return mask&v?packed_code(p+2,rank,hi):load_u16_le(p);
    return mask&v?packed_code(p+(((k-popcount64(mask))*w+7)>>3),rank,hi):packed_code(p,r-rank,w);
}
inline unsigned formation_offset(unsigned j){
    uint64_t x=load_u64_le(lengths+(j&~7u))&(bit((j&7)*8)-1);
    x=(x&0x00ff00ff00ff00ffULL)+((x>>8)&0x00ff00ff00ff00ffULL);
    return (load_u32_le(base8+3*(j>>3))&0xffffff)+unsigned((x*0x0001000100010001ULL)>>48);
}
inline unsigned formation_code(unsigned j,unsigned b){
    const uint8_t* p=row_blob+formation_offset(j);
    unsigned h=*p++,k=h&7,md=(h>>3)&7,r=0;
    if(h&128){if((h&63)!=b)return 0;return h&64?load_u16_le(p):p[0];}
    if(k){while(r<k&&p[r]<b)++r;if(r==k||p[r]!=b)return 0;p+=k;}
    else if(h&64){unsigned rp=*p++,v=1u<<(b>>3);if(!(rp&v))return 0;unsigned i=popcount64(rp&(v-1)),n=popcount64(rp),v2=1u<<(b&7);if(!(p[i]&v2))return 0;uint64_t x=load_u64_le(p);r=popcount64(x&(bit(i*8)-1))+popcount64(p[i]&(v2-1));k=popcount64(x&(bit(n*8)-1));p+=n;}
    else{uint64_t mask=load_u64_le(p),v=bit(b);if(!(mask&v))return 0;r=popcount64(mask&(v-1));k=popcount64(mask);p+=8;}
    if(md==0){unsigned width=*p++;return packed_code(p,r,width);}
    if(md==2){uint64_t mask=split_mask(p,k);return split_code(p+((k+7)>>3),r,mask);}
    if(md==4)return tier_code(p,k,r);
    if(md==6){unsigned ab=*p++,a=ab&15,b=ab>>4,hi=*p++,sz=(k+7)>>3;uint64_t f=split_mask(p,k),g=split_mask(p+sz,k),v=bit(r);p+=2*sz;unsigned rf=popcount64(f&(v-1)),rg=popcount64(g&(v-1));if(!(f&v))return packed_code(p,r-rf,a);p+=((k-popcount64(f))*a+7)>>3;if(!(g&v))return packed_code(p,rf-rg,b);p+=((popcount64(f^g)*b+7)>>3);return packed_code(p,rg,hi);}
    unsigned u=*p++,bits=u==1?0:msb64(u-1)+1;
    if(md==1){unsigned width=*p++;unsigned v=packed_code(p+((u*width+7)>>3),r,bits);return packed_code(p,v,width);}
    if(md==5){unsigned v=packed_code(p+tier_bytes(p,u),r,bits);return tier_code(p,u,v);}
    uint64_t mask=split_mask(p,u);p+=(u+7)>>3;
    unsigned v=packed_code(p+u+popcount64(mask),r,bits);return split_code(p,v,mask);
}
// Returns 0 for a predicted win, 1 for a candidate draw, 3 if the checking
// fork certificate must also be tested. Direct captures always screened.
inline unsigned residual(uint32_t k){
    unsigned w=k>>24,n=(k>>18)&63,m=(k>>12)&63,b=(k>>6)&63,q=k&63;
    unsigned r=w>>3,f=w&7,i=(f+r*(7-r)/2)*64+m;
    uint64_t pm=support[i],pb=bit(n);if(!(pm&pb))return 0;
    unsigned j=support_prefix[i]+popcount64(pm&(pb-1));
    unsigned code=formation_code(j,b);if(!code)return 0;
    unsigned ix=code>>2,gate=(code&2)?3:1;
    bool pred=bool(code&1);
    if(ix)pred^=mask_bit(ix-1,oriented_q(w,b,n,m,q,3));
    return pred?gate+1:0;
}
template<bool normalized=false> inline uint8_t black_quick(const Ctx& ctx,int w,int b,int n,int m,int q,bool need_loss){
    const auto& bb=BB();
    // All certified nonwins in this material are checked positions, exhaustively validated.
    if(((bb.knight[n]|bb.knight[m])&bit(b)) && all_moves_queen_capturable(w,b,n,m,q)){
        if(need_loss&&edge(b)&&bb.chebyshev[w][b]==2&&std::binary_search(loss_keys,loss_keys+loss_keys_count,(normalized?normalized_key(w,b,n,m,q):key(w,b,n,m,q))))return WDL_LOSS;
        return WDL_DRAW;
    }
    unsigned v=residual(normalized?normalized_key(w,b,n,m,q):key(w,b,n,m,q));
    if(!v)return WDL_WIN;
    if(v>=2&&winning_capture(*ctx.lower,w,b,n,m,q))return WDL_WIN;
    return v>=3?v:WDL_DRAW;
}
inline uint8_t finish(const Ctx& ctx,int w,int b,int n,int m,int q,unsigned v){
    if(v>=3&&checking_fork_win(*ctx.lower,w,b,n,m,q))return WDL_WIN;
    if(v>=4&&quiet_threat_win(*ctx.lower,w,b,n,m,q))return WDL_WIN;
    return WDL_DRAW;
}
inline uint8_t black(const Ctx& ctx,int w,int b,int n,int m,int q,bool need_loss){
    unsigned v=black_quick(ctx,w,b,n,m,q,need_loss);
    return v<=2?v:finish(ctx,w,b,n,m,q,v);
}
static uint8_t capture_q(const Ctx& ctx,const Position& p,int idx,int q){
    Position child=p;child.sq[idx]=q;child.n_pieces=4;child.white_to_move=false;
    return 2-ctx.reg->eval_subposition(child);
}
// Exactly the legal K and N quiet moves; an N pinned by Q must stay
// on the Q-WK segment or capture Q. A king removes its old blocker first.
// Dihedral board maps, applied to whole sets of knight destinations.
inline uint64_t transpose_bb(uint64_t x){
    uint64_t t=(x^(x<<28))&0x0f0f0f0f00000000ULL;x^=t^(t>>28);
    t=(x^(x<<14))&0x3333000033330000ULL;x^=t^(t>>14);
    t=(x^(x<<7))&0x5500550055005500ULL;x^=t^(t>>7);return x;
}
inline uint64_t supported_partners(int w,int stationary){
    unsigned r=w>>3,f=w&7,i=(f+r*(7-r)/2)*64;
    uint64_t v=support[i+stationary];
    if(f==r)v|=transpose_bb(support[i+trans(stationary)]);
    return v;
}
static uint8_t white(const Ctx& ctx,const Position& p){
    int w=p.sq[0],b=p.sq[1],n=p.sq[2],m=p.sq[3],q=p.sq[4];
    const auto& bb=BB();
    uint64_t Q=bit(q);
    bool need_win=edge(b)&&bb.chebyshev[w][b]<=3;
    uint8_t best=WDL_LOSS;bool legal=false;
    // Exact queen capture through lower material. Check all possible captures
    // if a win is geometrically possible, otherwise a draw is sufficient.
    if((bb.king[w]&~bb.king[b])&Q){best=capture_q(ctx,p,0,q);legal=true;if(best==WDL_WIN||!need_win)return best;}
    if(bb.knight[n]&Q){uint8_t v=capture_q(ctx,p,2,q);best=std::max(best,v);legal=true;if(best==WDL_WIN||!need_win)return best;}
    if(bb.knight[m]&Q){uint8_t v=capture_q(ctx,p,3,q);best=std::max(best,v);legal=true;if(best==WDL_WIN||!need_win)return best;}
    // Normalize once for all knight successors. King moves may leave the
    // fundamental triangle, so their probes still normalize independently.
    unsigned flip=((w&7)>3?7:0)|(w>=32?56:0);
    w^=flip;b^=flip;n^=flip;m^=flip;q^=flip;
    if((w&7)<(w>>3)){w=trans(w);b=trans(b);n=trans(n);m=trans(m);q=trans(q);}
    uint64_t W=bit(w),B=bit(b),N=bit(n),M=bit(m),occ=W|B|N|M|bit(q);Q=bit(q);
    bool aligned=bb.line[q][w]!=0;
    uint64_t segment=bb.between[q][w],blockers=segment&occ;
    uint64_t nm=bb.knight[n]&~(W|B|M|Q),mm=bb.knight[m]&~(W|B|N|Q);
    if(aligned&&!(blockers&~N))nm&=segment;
    if(aligned&&!(blockers&~M))mm&=segment;

    // Two-stage minimax: postpone expensive certificate tests until all
    // cheap ways to save the position have been examined. All Black losses
    // are checked, so only the first stage can produce a White win.
    uint16_t pending[24];unsigned np=0;
    auto visit=[&](int s,int piece,bool loss)->bool{
        legal=true;
        unsigned v=piece?black_quick<true>(ctx,w,b,piece==1?s:n,piece==2?s:m,q,loss):black_quick(ctx,s,b,n,m,q,loss);
        if(v>2){pending[np++]=s|(piece<<6)|(v<<8);return false;}
        best=std::max<unsigned>(best,2-v);
        return best==WDL_WIN||(!loss&&best==WDL_DRAW);
    };
    uint64_t checks=nm&bb.knight[b];nm^=checks;
    while(checks){if(visit(pop_lsb(checks),1,need_win))return best;}
    checks=mm&bb.knight[b];mm^=checks;
    while(checks){if(visit(pop_lsb(checks),2,need_win))return best;}
    if(best==WDL_DRAW)return best;
    // Nonchecking children cannot use C1, and an absent formation
    // contains no residual draw or loss. Discard those legal losing moves.
    legal|=bool(nm|mm);
    if(nm)nm&=supported_partners(w,m);
    if(mm)mm&=supported_partners(w,n);
    while(nm){if(visit(pop_lsb(nm),1,false))return best;}
    while(mm){if(visit(pop_lsb(mm),2,false))return best;}
    uint64_t km=bb.king[w]&~(bb.king[b]|B|N|M|Q|bb.queen_attacks(q,occ^W));
    while(km){if(visit(pop_lsb(km),0,false))return best;}
    for(unsigned i=0;i<np;++i){unsigned s=pending[i]&63,piece=(pending[i]>>6)&3,v=pending[i]>>8;
        if(finish(ctx,piece==0?s:w,b,piece==1?s:n,piece==2?s:m,q,v)==WDL_DRAW)return WDL_DRAW;
    }
    if(!legal)return aligned&&!blockers?WDL_LOSS:WDL_DRAW;
    return best;
}
static uint8_t eval(const void* raw,const Position* p){
    if(p->white_to_move)return white(*static_cast<const Ctx*>(raw),*p);
    return black(*static_cast<const Ctx*>(raw),p->sq[0],p->sq[1],p->sq[2],p->sq[3],p->sq[4],true);
}
}
namespace syz {
const DecoderSpec* decoder_knnvkq(){static const DecoderSpec spec{"KNNvKQ",WdlMode::UNBOUNDED,knnvkq_detail::init,knnvkq_detail::destroy,knnvkq_detail::eval,knnvkq_detail::ext_bytes};return &spec;}
}

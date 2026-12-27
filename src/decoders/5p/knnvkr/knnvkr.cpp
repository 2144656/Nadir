// KNNvKR: finite capture attractor + stationary knight geometry + sparse deep seeds.
#include "../../../core/bitboards.hpp"
#include "../../../core/canonical.hpp"
#include "../../../core/registry.hpp"
#include "knnvkr_data.hpp"
#include <algorithm>
#include <cstdint>
namespace syz { namespace knnvkr_detail {
using namespace knnvkr_data;
struct S { int a,b,n,m,r; };
struct F { S s; unsigned k; };
struct Ctx { const EndgameRegistry::Entry *rn,*nn; };
static inline int tr(int x) {return ((x&7)<<3)|(x>>3);}
static inline bool edge(int x){return !(x&7)||(x&7)==7||x<8||x>=56;}
static inline bool orth(int x,int y){return (x&7)==(y&7)||(x>>3)==(y>>3);}
static inline uint64_t occ(S s){return bit(s.a)|bit(s.b)|bit(s.n)|bit(s.m)|bit(s.r);}
static inline F frame(S s){
    int f=((s.a&4)?7:0)|((s.a&32)?56:0);
    s.a^=f;s.b^=f;s.n^=f;s.m^=f;s.r^=f;
    if(tr(s.a)<s.a||(tr(s.a)==s.a&&tr(s.b)<s.b)){
        s.a=tr(s.a);s.b=tr(s.b);s.n=tr(s.n);s.m=tr(s.m);s.r=tr(s.r);
    }
    if(s.n>s.m)std::swap(s.n,s.m);
    return {s,unsigned(SYM().kp_lut[s.a][s.b])};
}
// Only exact residuals break the remaining diagonal stabilizer.
static inline F seed_frame(F f){S& s=f.s;if(tr(s.a)==s.a&&tr(s.b)==s.b){int n=tr(s.n),m=tr(s.m),r=tr(s.r);if(n>m)std::swap(n,m);if((n*4096+m*64+r)<(s.n*4096+s.m*64+s.r)){s.n=n;s.m=m;s.r=r;}}return f;}
static inline unsigned row_rank(uint64_t mask,unsigned r){return popcount64(mask&(bit(r)-1));}
static inline unsigned pair_rank(unsigned n,unsigned m){return n*(127-n)/2+m-n-1;}
static inline unsigned read_pair(const uint8_t* p,unsigned i){unsigned o=i*11;p+=o>>3;return ((unsigned(p[0])|(unsigned(p[1])<<8)|(unsigned(p[2])<<16))>>(o&7))&2047;}
static inline unsigned seed_id(unsigned k){uint64_t m=res_ctx_mask[k>>6],b=bit(k&63);return m&b?res_ctx_pre[k>>6]+popcount64(m&(b-1)):255;}
static inline bool sparse(F f,const uint64_t* masks,const uint16_t* pre,const uint16_t* off,const uint8_t* pairs){
    unsigned k=seed_id(f.k);if(k==255)return false;uint64_t mask=masks[k];if(!(mask&bit(f.s.r)))return false;
    unsigned i=pre[k]+row_rank(mask,f.s.r),v=pair_rank(f.s.n,f.s.m),lo=off[i],hi=off[i+1];
    while(lo<hi){unsigned mid=(lo+hi)/2,x=read_pair(pairs,mid);if(x<v)lo=mid+1;else hi=mid;}
    return lo<off[i+1]&&read_pair(pairs,lo)==v;
}
static inline unsigned wk_index(int a){unsigned y=a>>3,x=a&7;return y*4-y*(y+1)/2+x;}
static inline unsigned rep_index(int a){unsigned y=a>>3,x=a&7;return y*8-y*(y+1)/2+x;}
static inline unsigned st_index(F f){S s=f.s;unsigned w=wk_index(s.a);
    unsigned o=st_wkoff[w];if(tr(s.a)!=s.a)return o+pair_rank(s.n,s.m);
    int n=s.n,m=s.m,u=std::min(n,tr(n)),v=std::min(m,tr(m));
    if(u>v){std::swap(u,v);std::swap(n,m);}unsigned i=rep_index(u);o+=diag_anchor_off[i];
    if(u==tr(u))return o+rep_index(v)-i-1;
    if(u==v)return o;
    if(n!=u)m=tr(m);
    return o+1+row_rank(diag_partner_mask[i],m);
}
static inline unsigned st_code(unsigned i){return (st_rank[i>>5]>>(2*(i&31)))&3;}
static inline bool stationary_gate(F f){return st_code(st_index(f))!=0;}
static inline unsigned knight_cell(int x){return ((x&7)>>1)+4*(x>>4);}
static inline unsigned kn_code(F f){auto mask=kn_rank[f.k];return std::min(unsigned(mask>>(2*knight_cell(f.s.n)))&3,unsigned(mask>>(2*knight_cell(f.s.m)))&3);}
static inline bool wrn_gate(unsigned wk,S s){
    int r=s.r,n=s.n,m=s.m;unsigned i=r;
    if(tr(s.a)==s.a){if(tr(r)<r){r=tr(r);n=tr(n);m=tr(m);}i=rep_index(r);}
    uint64_t v=wrn_dict[wrn_dctoff[wk]+wrn_idx[wrn_rowoff[wk]+i]];
    return !((bit(n)|bit(m))&~v);
}
static inline int loss_gate(F f){S s=f.s;uint64_t ns=bit(s.n)|bit(s.m);unsigned wk=wk_index(s.a);
    if(!(w_rook[f.k]&bit(s.r)))return -1;
    unsigned k=kn_code(f);if(!k)return -1;
    unsigned i=st_index(f),v=st_code(i);if(!v)return -1;
    if(!wrn_gate(wk,s))return -1;
    unsigned cap=std::min(k,v)-1;
    
    
    return cap;
}
// Exact lower-material boundary: Black captures a knight, yielding KRvKN.
static inline bool lower_rook_win(const Ctx& c,int a,int b,int n,int r){
    Position p{};p.n_pieces=4;p.white_to_move=false;
    p.piece[0]=make_piece(WHITE,PT_KING);p.piece[1]=make_piece(BLACK,PT_KING);
    p.piece[2]=make_piece(WHITE,PT_ROOK);p.piece[3]=make_piece(BLACK,PT_KNIGHT);
    p.sq[0]=b^56;p.sq[1]=a^56;p.sq[2]=r^56;p.sq[3]=n^56;
    return EndgameRegistry::eval_direct(*c.rn,p)==WDL_LOSS;
}
static inline bool capture_win(const Ctx& c,S s){const auto& b=BB();uint64_t ns=bit(s.n)|bit(s.m);
    uint64_t kcap=b.king[s.b]&ns&~b.king[s.a];
    if((kcap&bit(s.n))&&!(b.knight[s.m]&bit(s.n))&&lower_rook_win(c,s.a,s.n,s.m,s.r))return true;
    if((kcap&bit(s.m))&&!(b.knight[s.n]&bit(s.m))&&lower_rook_win(c,s.a,s.m,s.n,s.r))return true;
    if(!orth(s.r,s.n)&&!orth(s.r,s.m))return false;
    uint64_t rc=b.rook_attacks(s.r,occ(s))&ns;
    if((rc&bit(s.n))&&!(b.knight[s.m]&bit(s.b))&&lower_rook_win(c,s.a,s.b,s.m,s.n))return true;
    if((rc&bit(s.m))&&!(b.knight[s.n]&bit(s.b))&&lower_rook_win(c,s.a,s.b,s.n,s.m))return true;
    return false;
}
// Visit exact White legal moves. Callback gets postmove state and rook capture flag.
// Rook rays through vacated WK and knight pins are handled separately.
template<class CB> static bool white_moves(S s,CB&& cb,bool& any){const auto& b=BB();uint64_t o=occ(s),ns=bit(s.n)|bit(s.m);
    uint64_t k=b.king[s.a]&~(ns|bit(s.b)|b.king[s.b]|b.rook_attacks(s.r,o^bit(s.a)));
    while(k){int t=pop_lsb(k);S q=s;q.a=t;any=true;if(!cb(q,t==s.r))return false;}
    uint64_t line=orth(s.a,s.r)?b.between[s.a][s.r]:0;
    bool al=orth(s.a,s.r);
    uint64_t nm=b.knight[s.n]&~(bit(s.a)|bit(s.b)|bit(s.m));
    if(al&&!(line&(bit(s.b)|bit(s.m))))nm&=line|bit(s.r);
    while(nm){int t=pop_lsb(nm);S q=s;q.n=t;any=true;if(!cb(q,t==s.r))return false;}
    nm=b.knight[s.m]&~(bit(s.a)|bit(s.b)|bit(s.n));
    if(al&&!(line&(bit(s.b)|bit(s.n))))nm&=line|bit(s.r);
    while(nm){int t=pop_lsb(nm);S q=s;q.m=t;any=true;if(!cb(q,t==s.r))return false;}
    return true;
}
static bool loss_frame(const Ctx&,F,int);
static bool quiet_win(const Ctx& c,F f,unsigned st,int depth){
    S s=f.s;uint64_t ns=bit(s.n)|bit(s.m);
    depth=std::min(depth,int(st));
    const auto& b=BB();uint64_t attacks=b.knight[s.n]|b.knight[s.m];
    // Rook moves preserve king-pair frame and the stationary knight pair.
    if(!(attacks&bit(s.b))&&kn_code(f)){uint64_t rm=b.rook_attacks(s.r,occ(s))&~occ(s)&w_rook[f.k];
        while(rm){F q=f;q.s.r=pop_lsb(rm);if(loss_frame(c,q,depth-1))return true;}
    }
    unsigned y=s.a>>3,x=s.a&7,wk=y*4-y*(y+1)/2+x;
    if(!wrn_gate(wk,s))return false;
    uint64_t km=b.king[s.b]&~(occ(s)|b.king[s.a]|attacks);
    while(km){S q=s;q.b=pop_lsb(km);if(loss_frame(c,frame(q),depth-1))return true;}
    return false;
}
static bool black_win(const Ctx& c,S s,int depth){
    if(capture_win(c,s))return true;
    if(depth<=0)return false;
    F f=frame(s);unsigned st=st_code(st_index(f));return st&&quiet_win(c,f,st,depth);
}
static bool loss_frame(const Ctx& c,F f,int depth){
    int i=loss_gate(f);if(i<0)return false;
    if(sparse(seed_frame(f),res_mask,res_prefix,res_off,res_pairs))return true;
    // The maximum finite rank in this geometric context is sufficient.
    depth=std::min(depth,i);
    bool any=false;
    struct Pending{F f;unsigned st;};Pending p[24];unsigned count=0;
    bool all=white_moves(f.s,[&](S q,bool cap){if(cap)return false;if(capture_win(c,q))return true;if(!depth)return false;F g=frame(q);unsigned st=st_code(st_index(g));if(!st)return false;p[count++]={g,st};return true;},any);
    if(!all)return false;
    if(!any)return BB().rook_attacks(f.s.r,occ(f.s))&bit(f.s.a);
    for(unsigned st=1;st<=3;st++)for(unsigned i=0;i<count;i++)if(p[i].st==st&&!quiet_win(c,p[i].f,p[i].st,depth))return false;
    return true;
}
// The six nonterminal Black losses are three corner mating-net families.
// All other Black losses are immediate knight checkmates (777 canonical states).
static inline bool black_loss(F f){const S s=f.s;const auto& b=BB();
    if(s.a==2&&s.b==0&&s.m==27){
        if(s.n==18&&(s.r&7)==0&&s.r>=32)return true;
        if(s.n==10&&s.r==16)return true;
    }
    if(s.a==2&&s.b==8&&s.n==25&&s.m==27&&s.r==16)return true;
    uint64_t an=b.knight[s.n],am=b.knight[s.m],att=an|am;
    if(!(att&bit(s.b)))return false;
    if(b.king[s.b]&~(bit(s.a)|bit(s.r)|b.king[s.a]|att))return false;
    // In legal pawnless KNNvKR a knight check is single and cannot be blocked.
    int checker=(an&bit(s.b))?s.n:s.m;
    return !(b.rook_attacks(s.r,occ(s))&bit(checker));
}
static inline bool nn_win(const Ctx& c,S s){Position p{};p.n_pieces=4;p.white_to_move=false;
    p.piece[0]=make_piece(WHITE,PT_KING);p.piece[1]=make_piece(BLACK,PT_KING);p.piece[2]=p.piece[3]=make_piece(WHITE,PT_KNIGHT);
    p.sq[0]=s.a;p.sq[1]=s.b;p.sq[2]=std::min(s.n,s.m);p.sq[3]=std::max(s.n,s.m);
    return EndgameRegistry::eval_direct(*c.nn,p)==WDL_LOSS;
}
static bool white_win(const Ctx& c,F f){S s=f.s;
    if(!edge(s.b)||BB().chebyshev[s.a][s.b]>3)return false;
    auto it=std::lower_bound(std::begin(ww_k),std::end(ww_k),f.k);
    if(it==std::end(ww_k)||*it!=f.k)return false;
    auto i=it-std::begin(ww_k);if(!(ww_rook[i]&bit(s.r))||((bit(s.n)|bit(s.m))&~ww_knight[i]))return false;
    bool any=false;return !white_moves(s,[&](S q,bool cap){return cap?!nn_win(c,q):!(BB().chebyshev[q.a][q.b]==2&&black_loss(frame(q)));},any);
}
static bool init(void** p,const char*,const EndgameRegistry* reg){if(!reg)return false;auto* rn=reg->find("KRvKN");auto* nn=reg->find("KNNvK");if(!rn||!nn)return false;*p=new Ctx{rn,nn};return true;}
static void destroy(void* p){delete static_cast<Ctx*>(p);}
static uint8_t eval(const void* ctx,const Position* p){const auto& c=*static_cast<const Ctx*>(ctx);S s{p->sq[0],p->sq[1],p->sq[2],p->sq[3],p->sq[4]};
    if(p->white_to_move){F f=frame(s);if(white_win(c,f))return WDL_WIN;return loss_frame(c,f,proof_depth)?WDL_LOSS:WDL_DRAW;}
    if(edge(s.b)&&BB().chebyshev[s.a][s.b]==2&&black_loss(frame(s)))return WDL_LOSS;
    return black_win(c,s,proof_depth+1)?WDL_WIN:WDL_DRAW;
}
} // detail
const DecoderSpec* decoder_knnvkr(){static const DecoderSpec spec={"KNNvKR",WdlMode::UNBOUNDED,knnvkr_detail::init,knnvkr_detail::destroy,knnvkr_detail::eval,nullptr};return &spec;}
}

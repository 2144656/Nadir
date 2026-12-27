// Exact symbolic WDL decoder for KRRvKR (unbounded).
#include "../../../core/registry.hpp"
#include "../../../core/canonical.hpp"
#include "../../../core/bitboards.hpp"
#include "../../../core/lemmas.hpp"
#include <algorithm>
namespace syz { namespace krrvkr_detail {
struct Ctx { const EndgameRegistry::Entry* rr; };
struct S { int a,b,x,y,r; };
static inline S state(const Position& p){return {p.sq[0],p.sq[1],p.sq[2],p.sq[3],p.sq[4]};}
static inline uint64_t occ(S s){return bit(s.a)|bit(s.b)|bit(s.x)|bit(s.y)|bit(s.r);}
static inline bool ray(int a,int b,uint64_t o) {return BB().is_orth(a,b) && !(BB().between[a][b]&o);}
static inline bool check(S s){return ray(s.r,s.a,occ(s));}
static inline uint8_t rr_eval(const Ctx& c,int a,int b,int x,int r) {
    Position p{};p.n_pieces=4;p.white_to_move=true;p.ep_sq=NO_EP;
    p.piece[0]=make_piece(WHITE,PT_KING);p.piece[1]=make_piece(BLACK,PT_KING);
    p.piece[2]=make_piece(WHITE,PT_ROOK);p.piece[3]=make_piece(BLACK,PT_ROOK);
    p.sq[0]=a;p.sq[1]=b;p.sq[2]=x;p.sq[3]=r;
    return EndgameRegistry::eval_direct(*c.rr,p);
}
// White's WDL after capture of BR. Exact KRRvK BTM collapse.
static inline uint8_t bare(S s){
    uint64_t o=bit(s.a)|bit(s.x)|bit(s.y);
    uint64_t att=BB().king[s.a]|BB().rook_attacks(s.x,o)|BB().rook_attacks(s.y,o);
    return 2-lemmas::eval_bare_king_two_attackers_btm(s.b,att);
}
// All black quiet/capture legal destinations. Removing the moving king is
// essential; each exposed slider imposes a line constraint on BR.
struct Moves {uint64_t k,r;};
static inline Moves black_moves(S s,uint64_t o){
    const auto& bb=BB();
    uint64_t no_b=o^bit(s.b),no_r=o^bit(s.r);
    uint64_t att=bb.king[s.a]|bb.rook_attacks(s.x,no_b)|bb.rook_attacks(s.y,no_b);
    uint64_t km=bb.king[s.b]&~(att|bit(s.r)|bit(s.a));
    uint64_t rm=bb.rook_attacks(s.r,o)&~(bit(s.a)|bit(s.b));
    if(ray(s.x,s.b,no_r))rm&=bb.between[s.x][s.b]|bit(s.x);
    if(ray(s.y,s.b,no_r))rm&=bb.between[s.y][s.b]|bit(s.y);
    return {km,rm};
}
static inline uint8_t black_caps(const Ctx& c,S s,uint64_t km,uint64_t rm){
    uint8_t best=2;
    if(km&bit(s.x)){best=rr_eval(c,s.a,s.x,s.y,s.r);if(!best)return 0;}
    if(km&bit(s.y)){best=std::min(best,rr_eval(c,s.a,s.y,s.x,s.r));if(!best)return 0;}
    if(rm&bit(s.x)){best=std::min(best,rr_eval(c,s.a,s.b,s.y,s.x));if(!best)return 0;}
    if(rm&bit(s.y)){best=std::min(best,rr_eval(c,s.a,s.b,s.x,s.y));}
    return best;
}
// Cheap conversion bound: if no capture is geometrically possible, skip
// lower-class probing. A legal quiet rook or king step is enough to rule out stalemate.
static uint8_t boundary(const Ctx& c,S s){
    const auto& bb=BB();uint64_t o=occ(s);uint8_t best=2;bool cap=false;
    for(int i=0;i<2;++i){int t=i?s.y:s.x,u=i?s.x:s.y;
        if((bb.king[s.b]&bit(t)) && !(bb.king[s.a]&bit(t)) && !ray(u,t,bit(s.a)|bit(s.r))){
            cap=true;best=std::min(best,rr_eval(c,s.a,t,u,s.r));if(!best)return 0;
        }
        if(ray(s.r,t,o)&&!ray(u,s.b,bit(s.a)|bit(t))){
            cap=true;best=std::min(best,rr_eval(c,s.a,s.b,u,t));if(!best)return 0;
        }
    }
    if(best==1)return 1;
    if(cap||ray(s.x,s.b,o)||ray(s.y,s.b,o))return 2;
    // Outside check, a quiet legal rook move exists iff an adjacent
    // orthogonal step is legal: the path to any farther legal move
    // stays inside the same pin line and traverses empty squares.
    uint64_t rb=bit(s.r),no_r=o^rb;
    uint64_t step=((rb<<8)|(rb>>8)|((rb&~FILE_H_BB)<<1)|((rb&~FILE_A_BB)>>1))&~o;
    if(ray(s.x,s.b,no_r))step&=bb.between[s.x][s.b];
    if(ray(s.y,s.b,no_r))step&=bb.between[s.y][s.b];
    if(step)return 2;
    uint64_t no_b=o^bit(s.b);
    uint64_t att=bb.king[s.a]|bb.rook_attacks(s.x,no_b)|bb.rook_attacks(s.y,no_b);
    return (bb.king[s.b]&~(att|o))?2:1;
}
// Exact winning White rook capture veto. Removing the only black rook
// makes any unobstructed WR capture legal; KRRvK loses except stalemate.
static inline bool capture_veto(S s){
    uint64_t o=occ(s);
    if(ray(s.x,s.r,o)){S q=s;q.x=s.r;if(bare(q)==2)return true;}
    if(ray(s.y,s.r,o)){S q=s;q.y=s.r;if(bare(q)==2)return true;}
    return false;
}
// Graph vertices are checked White-to-move pairs (WK,BR), with BK and
// both White rooks fixed. Changed triples may exit only via P0.
struct WhiteMoves {uint64_t k;int x,y;};
static WhiteMoves white_moves(S s){
 const auto& bb=BB();uint64_t o=occ(s);
 WhiteMoves m{bb.king[s.a]&~(bb.king[s.b]|bit(s.b)|bit(s.x)|bit(s.y)|bb.rook_attacks(s.r,o^bit(s.a))),64,64};
 bool h=(s.a>>3)==(s.r>>3);uint64_t target=bb.between[s.a][s.r]|bit(s.r);
 for(int i=0;i<2;++i){int t=i?s.y:s.x;int z=h?((t&56)==(s.a&56)?s.r:((t&7)|(s.a&56))):((t&7)==(s.a&7)?s.r:((t&56)|(s.a&7)));
 if((target&bit(z))&&ray(t,z,o))(i?m.y:m.x)=z;}
 return m;
}
static uint8_t proof0(const Ctx& c,S s){
 auto m=white_moves(s);uint8_t v=0;
 while(m.k){S q=s;q.a=pop_lsb(m.k);v=std::max(v,q.a==s.r?bare(q):boundary(c,q));if(v==2)return 2;}
 if(m.x<64){S q=s;q.x=m.x;v=std::max(v,q.x==s.r?bare(q):boundary(c,q));if(v==2)return 2;}
 if(m.y<64){S q=s;q.y=m.y;v=std::max(v,q.y==s.r?bare(q):boundary(c,q));}
 return v;
}
static inline uint64_t rook_checks(S q,Moves m,uint64_t o){return m.r&~(bit(q.x)|bit(q.y))&BB().rook_attacks(q.a,o^bit(q.r));}
static inline uint64_t king_checks(S q,Moves m,uint64_t o){return ray(q.r,q.a,o^bit(q.b))?(m.k&~(bit(q.x)|bit(q.y))&~BB().between[q.r][q.a]):0;}
static inline bool graph_gate(S s);
struct Frozen {
 const Ctx& c;
 // 0=unvisited; 1=permanently rejected; epoch>=2=optimistic alive
 uint16_t mark[4096]{};uint16_t epoch=1;bool changed=false;
 bool visit(S s){
  unsigned id=s.a*64+s.r;auto& t=mark[id];
  if(t==1)return false;if(t==epoch)return true;t=epoch;
  if(!graph_gate(s)){if(proof0(c,s)<2)return true;goto fail;}
  {auto m=white_moves(s);
  if(m.x<64){S q=s;q.x=m.x;if(!answer(q,q.x==s.r,false))goto fail;}
  if(m.y<64){S q=s;q.y=m.y;if(!answer(q,q.y==s.r,false))goto fail;}
  while(m.k){S q=s;q.a=pop_lsb(m.k);if(!answer(q,q.a==s.r,true))goto fail;}}
  return true;
 fail:t=1;changed=true;return false;
 }
 bool answer(S q,bool cap,bool same){
  if(cap)return bare(q)<2;
  if(!same)return boundary(c,q)<2;
  auto& t=mark[q.a*64+q.r];
  if(t==1)return false;if(t==epoch)return true;t=epoch;
  if(boundary(c,q)<2)return true;
  const auto& bb=BB();uint64_t o=occ(q),nr=o^bit(q.r);
  // After a quiet king evasion, the rook and king are noncollinear.
  int z1=(q.r&7)|(q.a&56),z2=(q.a&7)|(q.r&56);
  for(int z:{z1,z2}){
    if((bit(z)|bb.between[q.r][z]|bb.between[z][q.a])&o)continue;
    uint64_t on=nr|bit(z);
    if(ray(q.x,q.b,on)||ray(q.y,q.b,on))continue;
    S w=q;w.r=z;if(visit(w))return true;
  }
  t=1;changed=true;return false;
 }
 bool solve(S s){do{changed=false;++epoch;if(!visit(s))return false;}while(changed);return true;}
};
static bool frozen_draw(const Ctx& c,S s){Frozen g{c};return g.solve(s);}
// BEGIN GENERATED DATA
static constexpr uint64_t nc_gate[] = {
    0x20400ULL,0x30000ULL,0x48000ULL,0x88000ULL,
    0x100100ULL,0x200100ULL,0xc00000ULL,0x402000ULL,
    0x404ULL,0x1000008ULL,0x10ULL,0x20ULL,
    0x4ULL,0x8ULL,0x80000010ULL,0x2020ULL,
    0x200000000040000ULL,0x100000000ULL,0x0ULL,0x0ULL,
    0x0ULL,0x0ULL,0x8000000000ULL,0x4000000000200000ULL,
    0x200000004000000ULL,0x10000000000ULL,0x0ULL,0x0ULL,
    0x0ULL,0x0ULL,0x800000000000ULL,0x4000000020000000ULL,
    0x400000002ULL,0x10000ULL,0x0ULL,0x0ULL,
    0x0ULL,0x0ULL,0x800000ULL,0x2000000040ULL,
    0x40000000002ULL,0x1000000ULL,0x0ULL,0x0ULL,
    0x0ULL,0x0ULL,0x80000000ULL,0x200000000040ULL,
    0x404000000000000ULL,0x800000100000000ULL,0x1000000000000000ULL,0x2000000000000000ULL,
    0x400000000000000ULL,0x800000000000000ULL,0x1000008000000000ULL,0x2020000000000000ULL,
    0x4020000000000ULL,0x30000000000ULL,0x80040000000000ULL,0x80080000000000ULL,
    0x1100000000000ULL,0x1200000000000ULL,0xc00000000000ULL,0x20400000000000ULL,
};
static constexpr uint64_t nc_dict[] = {
    0x101ULL,0x202ULL,0x300ULL,0x2200ULL,
    0xc000ULL,0xc303ULL,0xe000ULL,0xe1e0ULL,
    0xf000ULL,0xf0f0ULL,0x600000ULL,0xf6f40000ULL,
    0xfc000000ULL,0xf0f2000000ULL,0xf6f6f60000ULL,0xf20200000000ULL,
    0xf6f6f6f6f60000ULL,0x101010000000000ULL,0x101010000000100ULL,0x101010100000000ULL,
    0x202020200000000ULL,0x303030300000100ULL,0x1010101000100000ULL,0x1010101010100000ULL,
    0x1818181800181000ULL,0x2020202020200000ULL,0x3030302000000000ULL,0x4040404040400000ULL,
    0x6060606000004000ULL,0x6060606000606000ULL,0x7070707000700000ULL,0x7070707000706000ULL,
    0x8080808000008000ULL,0xc0c0c0c000000000ULL,0xc3c3c3c300000000ULL,0xe1e1e1e100000000ULL,
    0xf0f0f0000000f000ULL,0xf0f0f0f000000000ULL,0xf0f0f0f00000e000ULL,0xf2f2000000000000ULL,
};
static constexpr uint16_t nc_keys2[] = {
    10,80,81,143,146,207,211,579,644,709,
};
static constexpr uint8_t nc_off[] = {
    0,3,4,8,9,20,21,33,34,35,36,
};
static constexpr uint8_t nc_rect[] = {
    3,103,80,3,79,78,3,77,75,25,76,84,24,101,88,72,24,88,24,97,93,68,24,93,
    6,22,8,64,25,102,68,25,94,13,25,86,73,27,83,25,97,95,27,97,83,25,32,100,
    25,81,102,25,90,86,27,90,83,27,36,82,6,22,66,28,99,85,71,28,85,26,98,92,
    69,26,92,26,97,74,68,26,74,26,84,96,65,26,96,28,83,17,8,28,17,28,37,67,
    26,33,67,12,87,70,13,89,68,14,91,15,
};
static constexpr uint64_t graph_plane[] = {
    0xff80c082c28804fcULL,0xff81c183c39100f0ULL,0xff81c183c3a301e1ULL,0xff8181838fc703c3ULL,
    0xffffffffffef06c7ULL,0xffffffffffcf0c8fULL,0xbf8181818181001fULL,0x0ULL,
    0xff80808282048484ULL,0xff81818383008080ULL,0xff81818383018180ULL,0xff81818f8f038383ULL,
    0xff81819fbf068707ULL,0xff010101330c8d0fULL,0xbf81818181000119ULL,0x0ULL,
    0xff808282048404ffULL,0xff818383088008ffULL,0xff818383118111ffULL,0xff818f87238323ffULL,
    0xff819fbf468746ffULL,0xff0101330c8d007fULL,0xbf818181000100bfULL,0x0ULL,
    0xff828004840488ffULL,0xff838108800891ffULL,0xff8383118111a3ffULL,0xff8f87238323c7ffULL,
    0xff9fbf468746bfffULL,0xff01330c8d0c33ffULL,0xbf818100010081bfULL,0x0ULL,
};
static constexpr uint64_t graph_geo[] = {
    0xe0e0e7efefc00ULL,0xe0e0e0e7e7e0600ULL,0x202020e7efe3c00ULL,0x20022222fefe7c00ULL,
    0xe0e0e1e064800ULL,0x20e0e0e0e0600ULL,0x20202020e1c00ULL,0x2020c3c00ULL,
    0x2021e1e4000ULL,0x202061e0200ULL,0x20202020c00ULL,0x202041c00ULL,
    0x21e0e0000ULL,0x1e1e0e0000ULL,0x202020000ULL,0x202020000ULL,
    0x202020202020600ULL,0x202020202020600ULL,0x202020202020200ULL,0x202020202020200ULL,
    0x2020202020200ULL,0x2020202020200ULL,0x2020202020200ULL,0x2020202020200ULL,
    0x20202020200ULL,0x20202020200ULL,0x20202020200ULL,0x20202020200ULL,
    0x202020200ULL,0x202020200ULL,0x202020200ULL,0x202020200ULL,
};
// END GENERATED DATA
static inline uint64_t nc_mask(unsigned id){return id<64?bit(id):nc_dict[id-64];}
static inline uint64_t nc_row(S s){
    const auto& sy=SYM();int t0=0,best=4096;
    for(int t=0;t<8;t++){int k=64*sy.d8[t][s.a]+sy.d8[t][s.b];if(k<best){best=k;t0=t;}}
    int x=sy.d8[t0][s.x],y=sy.d8[t0][s.y];if(x>y)std::swap(x,y);
    const auto* it=std::lower_bound(std::begin(nc_keys2),std::end(nc_keys2),best);
    if(it==std::end(nc_keys2)||*it!=best)return 0;
    unsigned i=it-nc_keys2;uint64_t ans=0;
    for(unsigned j=nc_off[i];j<nc_off[i+1];++j){const uint8_t* p=nc_rect+3*j;
        if((nc_mask(p[0])&bit(x))&&(nc_mask(p[1])&bit(y)))ans|=nc_mask(p[2]);}
    constexpr uint8_t inv[8]={0,1,2,3,4,7,6,5};
    return lemmas::d8_inverse_mask(ans,inv[t0]);
}
static inline bool loss_gate(S s){
    constexpr uint64_t edge=FILE_A_BB|FILE_H_BB|RANK_1_BB|RANK_8_BB;
    return (edge&bit(s.a))&&BB().chebyshev[s.a][s.b]==2;
}

static inline bool graph_gate(S s){
 const auto& bb=BB();if(bb.is_orth(s.b,s.x)||bb.is_orth(s.b,s.y))return false;
 int a=s.a,b=s.b,r=s.r;
 if((a&7)==(r&7)){a=SYM().d8[4][a];b=SYM().d8[4][b];r=SYM().d8[4][r];}
 int f=(r<a?7:0)^(a>=32?56:0);a^=f;b^=f;
 if(!(graph_plane[a]&bit(b)))return false;
 int fx=s.a&7,fy=s.a>>3;
 unsigned k=std::min(bb.chebyshev[s.b][s.x],bb.chebyshev[s.b][s.y])|(bb.chebyshev[s.a][s.r]<<3)|
        (std::min(3,std::min(std::abs(fx-(s.b&7)),std::abs(fy-(s.b>>3))))<<6)|
        (std::min(std::min(fx,7-fx),std::min(fy,7-fy))<<8)|(unsigned(bb.is_orth(s.x,s.y))<<10);
 return graph_geo[k>>6]&bit(k&63);
}
static inline uint8_t wtm(const Ctx& c,S s){
 if(!check(s))return ((nc_gate[s.a]&bit(s.b))&&(nc_row(s)&bit(s.r))&&!capture_veto(s))?1:2;
 uint8_t v=proof0(c,s);if(v!=2)return v;
 return graph_gate(s)&&!capture_veto(s)&&frozen_draw(c,s)?1:2;
}
static uint8_t btm(const Ctx& c,S s){
    uint64_t o=occ(s);Moves m=black_moves(s,o);uint64_t wr=bit(s.x)|bit(s.y);
    if(!(m.k|m.r))return (ray(s.x,s.b,o)||ray(s.y,s.b,o))?0:1;
    uint8_t best=black_caps(c,s,m.k,m.r);if(!best)return 2;
    uint64_t k=m.k&~wr,r=m.r&~wr;
    uint64_t rc=r&BB().rook_attacks(s.a,o^bit(s.r));
    uint64_t kc=ray(s.r,s.a,o^bit(s.b))?(k&~BB().between[s.r][s.a]):0;
    // Nonchecking White nonwins are draw-only, so do not return early
    // until every checking move that might produce a loss was considered.
    if(best==2){
        if(nc_gate[s.a]&bit(s.b)){
            uint64_t rn=nc_row(s)&r&~rc;while(rn){S z=s;z.r=pop_lsb(rn);if(!capture_veto(z)){best=1;break;}}
        }
        if(best==2){uint64_t kn=k&~kc&nc_gate[s.a];while(kn){S z=s;z.b=pop_lsb(kn);if((nc_row(z)&bit(z.r))&&!capture_veto(z)){best=1;break;}}}
    }
    while(rc){S z=s;z.r=pop_lsb(rc);if(best==1){if(loss_gate(z)&&proof0(c,z)==0)return 2;}else{best=wtm(c,z);if(!best)return 2;}}
    while(kc){S z=s;z.b=pop_lsb(kc);if(best==1){if(loss_gate(z)&&proof0(c,z)==0)return 2;}else{best=wtm(c,z);if(!best)return 2;}}
    return 2-best;
}
static bool init(void** p,const char*,const EndgameRegistry* reg){auto* e=reg->find("KRvKR");if(!e)return false;*p=new Ctx{e};return true;}
static void destroy(void* p){delete static_cast<Ctx*>(p);}
static uint8_t eval(const void* p,const Position* pos){const auto& c=*static_cast<const Ctx*>(p);S s=state(*pos);return pos->white_to_move?wtm(c,s):btm(c,s);}
} // namespace krrvkr_detail
const DecoderSpec* decoder_krrvkr(){static const DecoderSpec spec={"KRRvKR",WdlMode::UNBOUNDED,krrvkr_detail::init,krrvkr_detail::destroy,krrvkr_detail::eval,nullptr};return &spec;}
} // namespace syz

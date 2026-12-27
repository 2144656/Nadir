// Exact symbolic WDL decoder for KRvKB (unbounded).
#include "../../../core/bitboards.hpp"
#include "../../../core/canonical.hpp"
#include "../../../core/registry.hpp"
#include <algorithm>
#include <new>
namespace syz { namespace kqbvkr_detail {
using U=uint64_t;
// Five six-bit squares in a portable, explicitly specified 30-bit word.
struct S { uint32_t v;
 constexpr S(int A,int K,int Q,int B,int R):v(uint32_t(A)|(uint32_t(K)<<6)|(uint32_t(Q)<<12)|(uint32_t(B)<<18)|(uint32_t(R)<<24)){}
 explicit constexpr S(uint32_t x):v(x){}
 int a()const{return (v>>0)&63;} void set_a(int x){v=(v&~(63u<<0))|(uint32_t(x)<<0);}
 int k()const{return (v>>6)&63;} void set_k(int x){v=(v&~(63u<<6))|(uint32_t(x)<<6);}
 int q()const{return (v>>12)&63;} void set_q(int x){v=(v&~(63u<<12))|(uint32_t(x)<<12);}
 int b()const{return (v>>18)&63;} void set_b(int x){v=(v&~(63u<<18))|(uint32_t(x)<<18);}
 int r()const{return (v>>24)&63;} void set_r(int x){v=(v&~(63u<<24))|(uint32_t(x)<<24);}
};
struct M { U k,q,b; };
struct Ctx { const EndgameRegistry::Entry *rb,*qr,*qb; };
static bool edge(int x){return (x&7)==0||(x&7)==7||x<8||x>=56;}
static bool corner(int x){return ((x&7)==0||(x&7)==7)&&(x<8||x>=56);}
static bool orth(int a,int r){return BB().is_orth(a,r);}
static U rays(int x){return BB().rook_attacks(x,0);}
static bool qhit(int q,int k,U o){return (BB().is_orth(q,k)||BB().is_diag(q,k))&&!(BB().between[q][k]&o);}
static bool bhit(int b,int k,U o){return BB().is_diag(b,k)&&!(BB().between[b][k]&o);}
static bool wcheck(S s){return orth(s.a(),s.r())&&!(BB().between[s.a()][s.r()]&(bit(s.k())|bit(s.q())|bit(s.b())));}
static bool bcheck(S s){return qhit(s.q(),s.k(),bit(s.a())|bit(s.b())|bit(s.r()))||bhit(s.b(),s.k(),bit(s.a())|bit(s.q())|bit(s.r()));}
static M wm(S s){const auto& t=BB();U A=bit(s.a()),K=bit(s.k()),Q=bit(s.q()),B=bit(s.b()),R=bit(s.r()),o=A|K|Q|B|R;
 M m{t.king[s.a()]&~(t.king[s.k()]|Q|B|t.rook_attacks(s.r(),o^A)),t.queen_attacks(s.q(),o)&~(A|B|K),t.bishop_attacks(s.b(),o)&~(A|Q|K)};
 if(orth(s.a(),s.r())){U l=t.between[s.a()][s.r()];if(!(l&(K|B)))m.q&=l|R;if(!(l&(K|Q)))m.b&=l|R;}return m;}
static M bm(S s){const auto& t=BB();U A=bit(s.a()),K=bit(s.k()),Q=bit(s.q()),B=bit(s.b()),R=bit(s.r()),o=A|K|Q|B|R;
 M m{t.king[s.k()]&~(t.king[s.a()]|t.queen_attacks(s.q(),o^K)|t.bishop_attacks(s.b(),o^K)|R),0,t.rook_attacks(s.r(),o)&~(A|K)};
 if(qhit(s.q(),s.k(),A|B))m.b&=t.between[s.q()][s.k()]|Q;if(bhit(s.b(),s.k(),A|Q))m.b&=t.between[s.b()][s.k()]|B;return m;}
static uint8_t four(const EndgameRegistry::Entry* e,int a,int k,int x,int y,bool wt,int xp,int yp,bool yy=false){Position p{};p.n_pieces=4;p.white_to_move=wt;p.sq[0]=a;p.sq[1]=k;p.sq[2]=x;p.sq[3]=y;p.piece[0]=make_piece(WHITE,PT_KING);p.piece[1]=make_piece(BLACK,PT_KING);p.piece[2]=make_piece(WHITE,PieceType(xp));p.piece[3]=make_piece(yy?WHITE:BLACK,PieceType(yp));return EndgameRegistry::eval_direct(*e,p);}
// Color-dual KRvKB: all squares can be left unreflected (pawnless D8).
static uint8_t cq(const Ctx& c,S s){return four(c.rb,s.k(),s.a(),s.r(),s.b(),false,PT_ROOK,PT_BISHOP);}
static uint8_t cb(const Ctx& c,S s){return four(c.qr,s.a(),s.k(),s.q(),s.r(),true,PT_QUEEN,PT_ROOK);}
static uint8_t cr(const Ctx& c,S s){return four(c.qb,s.a(),s.k(),s.q(),s.b(),false,PT_QUEEN,PT_BISHOP,true);}
static uint8_t caps(const Ctx& c,S s,M m){U Q=bit(s.q()),B=bit(s.b());uint8_t v=0;S t=s;
 if(m.b&Q){t.set_r(s.q());v=2-cq(c,t);}if(v==2)return v;t=s;
 if(m.k&Q){t.set_k(s.q());v=std::max(v,uint8_t(2-cq(c,t)));}if(v==2)return v;t=s;
 if(m.b&B){t.set_r(s.b());v=std::max(v,uint8_t(2-cb(c,t)));}if(v==2)return v;t=s;
 if(m.k&B){t.set_k(s.b());v=std::max(v,uint8_t(2-cb(c,t)));}return v;}
static bool cage(S s){return edge(s.q())&&(BB().king[s.q()]&bit(s.a()))&&orth(s.q(),s.r());}
// Empirical necessary support: WK/BR aligned with no intervening BK or WB,
// or the rare edge-queen cage (nine non-orthogonal draws, proved at d=1).
static bool rook_support(S s){return orth(s.a(),s.r())&&!(BB().between[s.a()][s.r()]&(bit(s.k())|bit(s.b())));}
static bool support(S s){return rook_support(s)||cage(s);}
static bool init(void** ctx,const char*,const EndgameRegistry* r){auto* c=new(std::nothrow) Ctx{r->find("KRvKB"),r->find("KQvKR"),r->find("KQBvK")};if(!c||!c->rb||!c->qr||!c->qb){delete c;return false;}*ctx=c;return true;}
static void destroy(void* p){delete static_cast<Ctx*>(p);}
// BEGIN GENERATED ARRAYS
static constexpr uint64_t res_bmasks[] = {
    0x8ULL,0x40ULL,0x100ULL,0x400000ULL,0x1000000ULL,0x4000120ULL,0x8100000ULL,0x20000000ULL,0x102000000ULL,0x400000000ULL,0x1000000000ULL,0x2000000000ULL,
    0x10204000000ULL,0x80000000000ULL,0x100000000000ULL,0x4040000000000ULL,0x5000400002040ULL,0x80000000000000ULL,0x80400000000000ULL,0x100040004004080ULL,0x200000000000000ULL,0x204080000000000ULL,0x480c0c08000020cULL,0x800000000000000ULL,
    0xc04000000000000ULL,0x1001000000000000ULL,0x1008040204000000ULL,0x1209080200000000ULL,0x2011000000000000ULL,0x2810804000000000ULL,0x2a14080000008000ULL,0x3001000000000000ULL,0x3001000400000000ULL,0x4000000000000000ULL,0x4000100000001000ULL,0x4020000000000000ULL,
    0x40a0400000020000ULL,0x40a0502000020000ULL,0x44a0c0c08002000cULL,0x5428100000000000ULL,0x5428100001000000ULL,0x5428108040000000ULL,0x54a8512204000000ULL,0x552a140801804080ULL,0x7c38100000000000ULL,0x7f3e1c080080c080ULL,0x7fbfdfeff7011d7eULL,0x8040000000000001ULL,
    0x8040000000080000ULL,0x8040200000040001ULL,0x8040200004000001ULL,0x8040202010000000ULL,0xaa54281102008000ULL,0xc060300000000000ULL,0xffffffeff7c1cdaeULL,
};
static constexpr uint16_t seed_keys[] = {
    128,136,640,704,839,1024,1025,1037,1038,1039,1088,1089,
    1090,1101,1102,1103,1120,1144,1153,1154,1155,1160,1166,1167,
    1218,1224,1231,1359,1415,1600,1602,1665,1667,1680,1696,1730,
    1744,1863,1879,2200,2216,2495,2680,2720,2736,3007,3240,3256,
    3263,3304,3320,3391,3455,3760,3768,
};
static constexpr uint16_t seed_offsets[] = {
    0,1,3,12,17,24,27,30,32,34,36,48,
    53,56,58,60,62,66,67,72,75,77,83,85,
    87,89,92,94,96,98,109,115,121,125,130,131,
    133,135,137,139,148,150,151,173,177,180,187,195,
    210,212,214,215,216,228,236,239,
};
static constexpr uint16_t res_records[] = {
    5972,92,97,5944,6225,6227,5972,2902,2908,4961,6253,6255,
    2389,2263,2395,2269,2274,209,223,865,228,232,235,237,
    307,309,311,565,566,567,5802,5806,5803,5807,5676,5680,
    682,6958,6959,6962,6963,5940,6965,5942,5943,6506,6509,751,
    2866,2867,2869,2870,2871,1075,1077,1079,5546,5550,3883,3887,
    5164,5168,3118,3122,3123,3125,2610,4658,4787,4789,4662,4663,
    5941,5942,5943,1590,1591,4787,4789,4662,4663,4694,4700,6699,
    6703,5036,5040,6326,6327,6837,6838,6839,5420,5424,5292,5296,
    1364,998,6831,4528,4529,6834,4531,4532,4533,4534,4535,4561,
    4563,563,565,566,567,593,595,6579,6196,6581,6199,6609,
    6227,1078,1079,1105,1107,6451,6068,6453,6070,6099,2112,2358,
    2359,4534,4535,2732,2736,3756,3760,3369,4273,4278,4279,4301,
    4329,4332,4334,4335,2518,2524,1492,3363,2473,4013,4017,4150,
    4151,1233,1235,3413,3290,3419,4064,1249,4069,1256,4201,1258,
    1259,4204,1261,4206,4207,1187,1188,1193,1249,2006,2012,2017,
    6557,6563,2388,6613,6619,6630,6634,1955,1956,1961,2005,3414,
    2011,3420,3425,2744,842,1742,1745,1747,6996,2646,2649,2650,
    3676,3553,1762,1773,1774,1775,1848,1876,3037,3042,447,311,
    6837,4407,1848,4541,6851,6856,6860,6863,6865,1875,4589,1903,
    2083,3108,3113,2133,3158,2139,3164,3169,2774,2780,2785,
};
static constexpr uint8_t gall_p0[] = {
    168,170,60,85,252,255,172,10,172,42,140,170,
    12,170,168,170,160,0,49,85,128,0,161,170,
    160,42,128,170,0,170,160,170,138,170,2,0,
    128,0,0,2,132,170,0,170,0,170,0,170,
    42,0,42,1,8,0,0,2,0,8,16,170,
    0,168,0,170,
};
static constexpr uint8_t gall_p1[] = {
    32,0,30,63,112,0,109,65,36,16,2,4,
    1,128,0,48,0,28,62,140,31,0,0,180,
    0,2,0,1,128,0,0,128,31,255,15,231,
    199,255,221,123,223,221,223,246,31,0,139,239,
    62,8,0,68,0,99,0,2,0,1,128,0,
    0,0,240,61,16,0,68,0,34,128,49,0,
    1,128,0,0,0,248,59,192,2,8,0,99,
    0,17,192,24,128,0,0,0,252,55,0,0,
    0,0,4,128,49,128,8,64,4,0,0,252,
    47,80,0,8,0,20,0,14,208,216,65,4,
};
static constexpr uint8_t gall_p2[] = {
    255,255,255,110,78,30,46,126,255,255,250,98,
    6,14,6,110,255,50,255,250,6,6,6,110,
    126,14,58,255,250,6,6,110,126,14,14,42,
    255,250,6,110,126,14,14,14,40,254,250,126,
    126,14,14,14,46,56,56,250,
};
static constexpr uint8_t g1_p0[] = {
    0,0,64,10,60,224,127,8,160,0,1,72,
    68,32,2,0,
};
static constexpr uint8_t g1_p1[] = {
    0,1,253,139,254,255,255,11,208,242,191,0,
    32,248,47,0,40,77,0,0,168,0,0,128,
    130,0,2,128,0,0,
};
static constexpr uint8_t g2_p0[] = {
    0,8,0,0,128,2,255,10,160,170,254,2,
    168,168,0,0,58,42,0,128,174,10,0,162,
    131,162,2,224,32,0,
};
static constexpr uint8_t g2_p1[] = {
    0,0,0,0,64,0,0,0,20,0,14,252,
    120,64,4,48,22,232,0,80,0,40,0,20,
    0,10,0,5,0,
};
// END GENERATED ARRAYS
static unsigned gall_index0(S s){return ((((0*4+(s.a()>>3))*8+(s.k()>>3))*8+(s.q()>>3))*2+edge(s.k()));}
static bool gall_test0(S s){unsigned i=gall_index0(s);
 return gall_p0[i>>3]&(1u<<(i&7));
}
static unsigned gall_index1(S s){return (((0*8+(s.k()>>3))*8+(s.q()>>3))*15+((s.k()&7)-(s.q()&7)+7));}
static bool gall_test1(S s){unsigned i=gall_index1(s);
 return gall_p1[i>>3]&(1u<<(i&7));
}
static unsigned gall_index2(S s){return (((0*7+(s.a()&7))*8+(s.k()&7))*8+(s.q()>>3));}
static bool gall_test2(S s){unsigned i=gall_index2(s);
 return gall_p2[i>>3]&(1u<<(i&7));
}
static bool gall_proj(S s){return gall_test0(s)&&gall_test1(s)&&gall_test2(s);}
static bool g1_test0(S s){unsigned i=((0*11+((s.q()>>3)-(s.a()>>3)+3))*11+((s.k()>>3)-(s.a()>>3)+3));return g1_p0[i>>3]&(1u<<(i&7));}
static bool g1_test1(S s){unsigned i=(((0*8+(s.q()>>3))*15+((s.k()&7)-(s.q()&7)+7))*2+edge(s.k()));return g1_p1[i>>3]&(1u<<(i&7));}
static bool g1_proj(S s){return g1_test0(s)&&g1_test1(s);}
static bool g2_test0(S s){unsigned i=(((0*8+(s.q()>>3))*15+((s.k()&7)-(s.q()&7)+7))*2+edge(s.k()));return g2_p0[i>>3]&(1u<<(i&7));}
static bool g2_test1(S s){unsigned i=((0*15+((s.k()&7)-(s.q()&7)+7))*15+((s.k()>>3)-(s.q()>>3)+7));return g2_p1[i>>3]&(1u<<(i&7));}
static bool g2_proj(S s){return g2_test0(s)&&g2_test1(s);}
struct Key { S s; unsigned i; };
static Key norm(S s){constexpr uint32_t F=0x071c71c7u; // 7 in each of the five six-bit fields
 if((s.a()>>3)!=(s.r()>>3))s.v=((s.v&F)<<3)|((s.v>>3)&F);
 if(s.r()<s.a())s.v^=F;
 if(s.a()>=32)s.v^=F<<3;
 int f=s.a()&7;return {s,unsigned(28*(s.a()>>3)+f*(15-f)/2+(s.r()&7)-f-1)};}
static bool loss_possible(Key n){S s=n.s;if(s.a()>=8)return false;
 int a=s.a(),r=s.r(),k=s.k();
 if(r-a==1)return (a==4&&k==14)||(a==5&&k==15);
 if(k<16||k>=24)return false;
 int f=k-16;
 return f==a||f==a+1||(a>=2&&r-a>=3&&f==a-1)||(a==4&&r==7&&f==7);}
static bool gall(S s){return gall_proj(s);}
static bool residual(Key n){if(!g2_test1(n.s))return false;unsigned key=n.s.q()*64+n.s.k();auto it=std::lower_bound(seed_keys,seed_keys+sizeof(seed_keys)/2,key);if(it==seed_keys+sizeof(seed_keys)/2||*it!=key)return false;unsigned i=it-seed_keys;unsigned l=seed_offsets[i],h=seed_offsets[i+1];for(;l<h;l++){unsigned v=res_records[l],a=v&127;if(a==n.i)return res_bmasks[v>>7]&bit(n.s.b());if(a>n.i)break;}return false;}
static uint32_t skey(S s){return s.v;}
// A leaf is either an exact stored draw or a repeat on this proof's path.
// Do not read the compiled seed table while constructing the seed basis.
static bool seed_leaf(Key z){
 S s=z.s;
 if(BB().between[s.a()][s.r()]&(bit(s.k())|bit(s.b())))return false;
 return residual(z);
}
static M quiet_support(S s,M m){ U quiet=~(bit(s.q())|bit(s.b()));U k=m.k&quiet,r=m.b&quiet;
 U sup=rays(s.a())|(edge(s.q())&&(BB().king[s.q()]&bit(s.a()))?rays(s.q()):0);if(!(sup&bit(s.r())))k=0;r&=sup;return {k,0,r};}
static bool prove(const Ctx& c,S s,int d,int target,int& budget,uint32_t* path,int n);
static bool respond(const Ctx& c,S s,int d,int target,int& budget,uint32_t* path,int n){M m=bm(s);if(caps(c,s,m)>=2-target)return true;if(!(m.k|m.b))return target==1&&!bcheck(s);if(!d||budget<=0)return false;
 M z=quiet_support(s,m);U k=z.k,r=z.b;
 for(int j=0;j<2;j++){
 bool rook=j==0;
U moves=rook?r:k;while(moves){S t=s;int to=pop_lsb(moves);if(rook)t.set_r(to);else t.set_k(to);if(support(t)&&prove(c,t,d-1,target,budget,path,n+1))return true;}}return false;}
static bool prove(const Ctx& c,S s,int d,int target,int& budget,uint32_t* path,int n){if(path){if(orth(s.a(),s.r())){Key z=norm(s);s=z.s;if(!orth(s.q(),s.r())&&!gall(s))return false;if(n&&seed_leaf(z))return true;}uint32_t key=skey(s);for(int j=0;j<n;j++)if(path[j]==key)return true;path[n]=key;}if(--budget<0)return false;M m=wm(s);U R=bit(s.r());if(!(m.k|m.q|m.b))return target==1||wcheck(s);
 U moves[3]={m.q,m.b,m.k};int shifts[3]={12,18,0};
 for(int j=0;j<3;j++)if(moves[j]&R){int sh=shifts[j];S t((s.v&~(63u<<sh))|(uint32_t(s.r())<<sh));if(2-cr(c,t)>target)return false;}
 for(int j=0;j<3;j++){int sh=shifts[j];U u=moves[j]&~R;uint32_t base=s.v&~(63u<<sh);while(u){S t(base|(uint32_t(pop_lsb(u))<<sh));if(!respond(c,t,d,target,budget,path,n))return false;}}return true;}
static bool upper(const Ctx& c,S s,int d,int target,int& budget){return prove(c,s,d,target,budget,nullptr,0);}
static bool cyc(const Ctx& c,S s,int d,int& budget,uint32_t* path,int n){return prove(c,s,d,1,budget,path,n);}
static bool wl(const Ctx& c,S s){if(!edge(s.a())||!wcheck(s))return false;Key n=norm(s);if(!loss_possible(n))return false;int budget=128;return upper(c,s,0,0,budget);}
static bool wn(const Ctx& c,S s){if(!rook_support(s)){if(!cage(s))return false;int budget=128;return upper(c,s,1,1,budget);}
 Key n=norm(s);s=n.s;if(!orth(s.q(),s.r())&&!gall(s))return false;if(residual(n))return true;
 {int budget=128;if(upper(c,s,0,1,budget))return true;}
 if(g1_proj(s)){int budget=128;if(upper(c,s,1,1,budget))return true;}
 if(g2_proj(s))for(int d=2;d<=6;d+=2){int budget=256;uint32_t path[8];if(cyc(c,s,d,budget,path,0))return true;}
 return false;}
static uint8_t eval(const void* p,const Position* pos){const auto& c=*static_cast<const Ctx*>(p);S s{pos->sq[0],pos->sq[1],pos->sq[2],pos->sq[3],pos->sq[4]};
 if(pos->white_to_move){if(wl(c,s))return 0;return wn(c,s)?1:2;}
 M m=bm(s);if(!(m.k|m.b))return bcheck(s)?0:1;uint8_t v=caps(c,s,m);if(v==2)return 2;
 M z=quiet_support(s,m);U k=z.k,r=z.b;
 for(int loss=1;loss>=0;loss--){if(loss&&!edge(s.a()))continue;if(!loss&&v==1)return 1;for(int j=0;j<2;j++){U u=j?r:k;int sh=j?24:6;uint32_t base=s.v&~(63u<<sh);while(u){S t(base|(uint32_t(pop_lsb(u))<<sh));if(loss?wl(c,t):wn(c,t))return loss?2:1;}}}return 0;
}
}}
namespace syz {const DecoderSpec* decoder_kqbvkr(){static const DecoderSpec spec{"KQBvKR",WdlMode::UNBOUNDED,kqbvkr_detail::init,kqbvkr_detail::destroy,kqbvkr_detail::eval,nullptr};return &spec;}}







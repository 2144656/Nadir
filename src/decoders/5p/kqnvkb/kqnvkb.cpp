// Exact symbolic WDL decoder for KQNvKB (unbounded).
#include "../../../core/registry.hpp"
#include "../../../core/bitboards.hpp"
#include "../../../core/canonical.hpp"
#include "../../../core/lemmas.hpp"
#include <algorithm>
#include <cstdint>
namespace syz { namespace kqnvkb_detail {
// BEGIN GENERATED TABLES
static constexpr uint64_t aq_active[] = {
    0x201008040200ULL,0x2010080400ULL,0x20100800ULL,0x201400ULL,0x201008040000ULL,0x2010080000ULL,0x20140000ULL,0x201008000000ULL,0x2014000000ULL,0x201000140000ULL,
};
static constexpr uint8_t aq_offsets[] = {
    0,5,9,12,15,19,22,25,28,31,
};
static constexpr uint16_t aq_ranges[] = {
    6144,5126,4107,3087,2066,5140,4121,3101,2080,4130,3110,2089,
    2091,3117,2096,5170,4151,3131,2110,4160,3140,2119,2121,3147,
    2126,4176,3156,2135,2137,3163,2142,2144,2146,3172,2151,
};
static constexpr uint16_t fiber_headers[] = {
    10240,14337,18438,22537,26636,30734,14351,18448,22548,26647,30746,18459,
    22556,26656,30755,22564,26661,30760,26665,30762,10283,14380,18481,22581,
    26680,14394,18491,22592,26691,18501,22598,26699,22605,26702,10320,14417,
    18519,22618,14428,18525,22626,18532,22629,8295,12393,10347,14444,18545,
    14451,18548,10358,14455,18555,22654,26753,14466,18563,22663,26762,18571,
    22668,26767,22672,26769,10386,14483,18584,22683,14493,18590,22691,18597,
    22694,8360,12457,10411,14508,18609,14515,18612,10422,14519,18619,22718,
    14527,18624,22723,18628,22725,8390,12487,10441,14538,18639,14545,18642,
    55508,59605,53462,57560,10457,14554,18653,14558,18655,224,
};
static constexpr uint8_t rect_k[] = {
    26,5,31,24,40,26,8,40,21,13,38,49,
    36,20,47,5,4,22,21,5,13,38,49,39,
    36,20,47,4,10,34,35,4,39,36,20,47,
    10,12,10,48,47,12,12,27,6,25,32,51,
    24,3,41,42,35,11,45,18,37,48,6,3,
    6,42,45,38,11,45,18,37,48,3,1,3,
    37,39,9,37,48,1,1,12,29,2,22,43,
    41,42,30,14,42,45,46,50,2,9,34,2,
    18,45,46,52,9,20,9,23,50,16,23,30,
    7,28,33,44,30,44,18,7,18,7,5,4,
    22,21,5,13,38,49,39,36,20,47,4,10,
    34,35,4,39,36,20,47,10,12,10,48,47,
    12,12,6,3,6,42,45,38,11,45,18,37,
    48,3,1,3,37,39,9,37,48,1,1,12,
    16,17,16,2,9,34,2,18,45,46,52,9,
    20,9,4,10,34,35,4,39,36,20,47,10,
    12,10,48,47,12,12,17,19,17,3,1,3,
    37,39,9,37,48,1,1,12,5,5,15,43,
    15,10,12,10,48,47,12,12,
};
static constexpr uint8_t rect_n[] = {
    21,29,46,64,53,9,48,12,57,53,43,35,
    57,58,53,23,25,47,50,12,36,43,35,46,
    36,58,36,31,28,60,59,3,50,36,58,13,
    38,37,6,45,16,15,5,1,3,32,59,39,
    6,30,35,51,40,40,50,49,51,43,6,9,
    11,56,55,57,34,50,49,55,43,11,12,54,
    52,36,56,44,43,18,33,50,2,4,7,45,
    54,66,44,35,34,65,44,45,7,10,39,22,
    47,45,41,45,22,27,61,13,62,16,22,5,
    8,42,61,59,17,41,63,17,19,38,23,25,
    47,50,12,36,43,35,46,36,58,36,31,28,
    60,59,3,50,36,58,13,38,37,6,45,16,
    15,5,6,9,11,56,55,57,34,50,49,55,
    43,11,12,54,52,36,56,44,43,18,33,50,
    14,20,18,7,10,39,22,47,45,41,45,22,
    27,61,31,28,60,59,3,50,36,58,13,38,
    37,6,45,16,15,5,15,26,21,11,12,54,
    52,36,56,44,43,18,33,50,1,15,33,54,
    24,38,37,6,45,16,15,5,
};
static constexpr uint64_t kmasks[] = {
    0xffffffffffffffffULL,0x80e0a0c000000000ULL,0x7050600000ULL,0x705060000000ULL,0x302830000000ULL,0x1814180103ULL,0x3828100000ULL,0xe0a0400000ULL,0x382810000000ULL,0xe0a040000000ULL,0x60506000000000ULL,0x8060a04000000000ULL,
    0xc0a0c00000000000ULL,0x20506000000000ULL,0x40a0c0000000ULL,0x40e0ULL,0x303010000ULL,0x30301000000ULL,0xc04080000000ULL,0x3020100000000ULL,0xc0408000000000ULL,0x830000000ULL,0x80810200000ULL,0x3010000ULL,
    0xc180000ULL,0x8300000ULL,0xc080000ULL,0x18100000ULL,0x20c00000ULL,0x30200000ULL,0x60400000ULL,0x404080000ULL,0x808100000ULL,0x2020400000ULL,0x101020c0000000ULL,0x106000000000ULL,
    0xa0400000000000ULL,0x80c0800000000000ULL,0x102000000000ULL,0x20400000000000ULL,0x1810000000ULL,0x1020000000ULL,0x6040000000ULL,0x4000408000ULL,0xc080000000ULL,0x604000000000ULL,0x408000000000ULL,0x4080000000000000ULL,
    0xa000000000000000ULL,0x10000000000000ULL,0x80000100000000ULL,0x2000000000ULL,0x80000000000000ULL,
};
static constexpr uint64_t nmasks[] = {
    0xffffffffffffffffULL,0x7ef5aaeb9c7d9961ULL,0xfcea55d619ea33c2ULL,0xab55d72988bbc041ULL,0x56ab8f5311638182ULL,0xf8d4aaac72f46684ULL,0xead5d619fa33c25cULL,0xd4aaac32d46684b8ULL,0xac565ea622ce0284ULL,0xab8f5311638182d6ULL,0x565ea622ce0284a8ULL,0xaaac32d46684b850ULL,
    0x5ea622e60204acf0ULL,0xf152a3a24943312ULL,0x152a1a241433120fULL,0x2a1ae454f3b21f35ULL,0x1f373d3026b12010ULL,0xa854582428cc48f0ULL,0x5824a9cc48f8a400ULL,0xecbc0c648c040850ULL,0x373d30263120100aULL,0x41c8f0c8bcccb0ULL,0x545824a9cc48f8a4ULL,0x8080e080709860aeULL,
    0x50b884669c36ULL,0xc020c030c048eaULL,0x3c30263120100a05ULL,0x3c0c648c040850a0ULL,0x804080608090d4f8ULL,0x80806090609860a4ULL,0xab85020100018040ULL,0xc000e030c05ca8ULL,0x8443240005010ULL,0x8814d8bc7c5aa4a2ULL,0x4a04428002089050ULL,0xf40a244200060880ULL,
    0x80009000008040a8ULL,0x8000c04020a8f000ULL,0xc07080b87000ULL,0xe050c80040404008ULL,0x4a24020000008040ULL,0xbc9c8c04143420a0ULL,0xa050c800004040ULL,0x4400000080000ULL,0x9c8c04143020a080ULL,0x9010001080000010ULL,0x80201010c06010ULL,0x40202080402000ULL,
    0xc00080808040a0ULL,0x40ULL,0x4e0840018905000ULL,0x9804008000008000ULL,0x840a00000ULL,0x80008000008040a0ULL,0x840a80008500040ULL,0x8824009024009000ULL,0x1008048040200000ULL,0xe0004800804000ULL,0x4000ULL,0x400000026204020ULL,
    0x8040400080400000ULL,0x1080100098200000ULL,0x200000000000000ULL,0x4490000000000000ULL,0x8808ULL,0x240000000000000ULL,0x200000040000ULL,
};
// END GENERATED TABLES
using U=uint64_t;
struct P {int a,k,q,n,b;};
struct Moves {U km,bm; bool check;};
static Moves black_moves(P p){
 const auto& bb=BB(); U a=bit(p.a),q=bit(p.q),n=bit(p.n),b=bit(p.b),k=bit(p.k),occ=a|q|n|b|k;
 U qa=bb.queen_attacks(p.q,occ^k),na=bb.knight[p.n];
 U km=bb.king[p.k]&~(a|b|bb.king[p.a]|qa|na);
 U bm=bb.bishop_attacks(p.b,occ)&~(a|k);
 U between=bb.between[p.q][p.k];
 if(bb.line[p.q][p.k] && !(between&(a|n)))bm&=between|q;
 if(na&k)bm&=n;
 return {km,bm,bool((qa|na)&k)};
}
struct Ctx {const EndgameRegistry::Entry* qkb; const EndgameRegistry::Entry* bkn;};
static bool init(void** c,const char*,const EndgameRegistry* r){auto q=r->find("KQvKB"),b=r->find("KBvKN");if(!q||!b)return false;*c=new Ctx{q,b};return true;}
static void destroy(void* c){delete static_cast<Ctx*>(c);}
static int sub(const EndgameRegistry::Entry* e,int a,int k,int u,int v,bool w,PieceType pu,PieceType pv){Position pos{};pos.n_pieces=4;pos.white_to_move=w;pos.ep_sq=NO_EP;pos.sq[0]=a;pos.sq[1]=k;pos.sq[2]=u;pos.sq[3]=v;pos.piece[0]=make_piece(WHITE,PT_KING);pos.piece[1]=make_piece(BLACK,PT_KING);pos.piece[2]=make_piece(WHITE,pu);pos.piece[3]=make_piece(BLACK,pv);return EndgameRegistry::eval_direct(*e,pos);}
static int capq(const Ctx& c,P p,bool byking){if(byking)p.k=p.q;else p.b=p.q;return 2-sub(c.bkn,p.k,p.a,p.b,p.n,false,PT_BISHOP,PT_KNIGHT);}
static int capn(const Ctx& c,P p,bool byking){if(byking)p.k=p.n;else p.b=p.n;return 2-sub(c.qkb,p.a,p.k,p.q,p.b,true,PT_QUEEN,PT_BISHOP);}
static int base(const Ctx& c,P p,Moves m){if(!(m.km|m.bm))return m.check?0:1;U q=bit(p.q),n=bit(p.n);int v=0;if(m.km&q)v=capq(c,p,true);if(m.bm&q)v=std::max(v,capq(c,p,false));if(m.km&n)v=std::max(v,capn(c,p,true));if(m.bm&n)v=std::max(v,capn(c,p,false));return v;}
static bool support(P p){auto& bb=BB();return bb.is_diag(p.a,p.b)&&!(bb.between[p.a][p.b]&(bit(p.k)|bit(p.n)));}
static int capb(P p,int i){if(i==0)p.a=p.b;else if(i==1)p.q=p.b;else p.n=p.b;auto& bb=BB();U q=bit(p.q),n=bit(p.n),a=bit(p.a);return lemmas::eval_bare_king_two_attackers_btm(p.k,bb.king[p.a]|bb.queen_attacks(p.q,a|q|n)|bb.knight[p.n],q);}
// Return upper bound on WTM outcome, using lower-bound black base evaluator.
template<class F> static int upper(P p,F&& lower){
 auto& bb=BB();U a=bit(p.a),k=bit(p.k),q=bit(p.q),n=bit(p.n),b=bit(p.b),occ=a|k|q|n|b;
 U ba=bb.bishop_attacks(p.b,occ^a);U km=bb.king[p.a]&~(bb.king[p.k]|k|q|n|ba); // bishop's own square excluded from ba
 U qm=bb.queen_attacks(p.q,occ)&~(a|k|n),nm=bb.knight[p.n]&~(a|k|q);
 U between=bb.between[p.a][p.b];if(bb.is_diag(p.a,p.b)){
  if(!(between&(k|n)))qm&=between|b;
  if(!(between&(k|q)))nm&=between|b;
 }
 if(!(km|qm|nm))return ba&a?0:1;
 int v=0;
 for(int i=0;i<3;i++){U m=i==0?km:i==1?qm:nm;while(m){int d=pop_lsb(m);int w;if(d==p.b)w=2-capb(p,i);else{P c=p;if(i==0)c.a=d;else if(i==1)c.q=d;else c.n=d;w=2-lower(c);}v=std::max(v,w);if(v==2)return v;}}
 return v;
}
static int wcert(const Ctx& c,P p){return support(p)?upper(p,[&](P t){return base(c,t,black_moves(t));}):2;}
struct Frame { unsigned key; int a,q,n,k,b; };
static Frame frame(P p){
    const auto& s=SYM(); unsigned a=p.a;
    unsigned t=((a&4)?1u:0u)|((a&32)?2u:0u);
    unsigned swap=4+((4-t)&3u);
    unsigned w=s.d8[t][a], x=w&7u,y=w>>3;
    if(y>x || (y==x && (s.d8[swap][p.q]<s.d8[t][p.q] ||
       (s.d8[swap][p.q]==s.d8[t][p.q] && s.d8[swap][p.n]<s.d8[t][p.n])))) t=swap;
    const auto* d=s.d8[t]; unsigned key=(unsigned(d[a])<<12)|(unsigned(d[p.q])<<6)|d[p.n];
    return {key,d[a],d[p.q],d[p.n],d[p.k],d[p.b]};
}

static bool residual(P p){
    auto f=frame(p); unsigned r=unsigned(f.a)>>3, file=unsigned(f.a)&7;
    unsigned ai=file+r*(7-r)/2; U active=aq_active[ai], q=bit(f.q);
    if(!(active&q))return false;
    unsigned range=aq_ranges[aq_offsets[ai]+popcount64(active&(q-1))];
    unsigned start=range&1023u,end=start+(range>>10);
    U n=bit(f.n),k=bit(f.k);
    for(unsigned g=start;g<end;++g){unsigned h=fiber_headers[g];int d=(int(h>>12)^8)-8;int bs=f.a+d*(7+2*int((h>>11)&1u));if(bs!=f.b)continue;
      for(unsigned i=h&2047u;i<(fiber_headers[g+1]&2047u);++i)if((kmasks[rect_k[i]]&k)&&(nmasks[rect_n[i]]&n))return true;
      return false;
    }return false;
}
static int white(const Ctx& c,P p){if(!support(p))return 2;int v=upper(p,[&](P t){return base(c,t,black_moves(t));});return v==2&&residual(p)?1:v;}
static bool mate_preimage(P p,U km,U bm){
    if(!(bit(p.a)&0x8100000000000081ULL))return false;
    unsigned n=p.n^p.a,q=p.q^p.a; if(n==1)q=((q&7)<<3)|(q>>3);else if(n!=8)return false;
    if(!(bit(q)&0x793999c9e0f000f0ULL))return false;
    int k=p.a^(n==8?10:17),b=p.a^9;
    return (p.b==b&&(km&bit(k)))||(p.k==k&&(bm&bit(b)));
}
static uint8_t eval(const void* ctx,const Position* pos){
 const auto& c=*static_cast<const Ctx*>(ctx);P p{pos->sq[0],pos->sq[1],pos->sq[2],pos->sq[3],pos->sq[4]};
 if(pos->white_to_move)return white(c,p);
 auto m=black_moves(p);int v=base(c,p,m);if(v==2)return 2;
 U cap=bit(p.q)|bit(p.n),km=m.km&~cap,bm=m.bm&~cap;
 if(mate_preimage(p,km,bm))return 2;
 if(v==1)return 1;
 auto& bb=BB(); if(!bb.same_sq_color(p.a,p.b))return 0;
 if(bb.is_diag(p.a,p.b)&&!(bb.between[p.a][p.b]&bit(p.n))){km&=~bb.between[p.a][p.b];while(km){P t=p;t.k=pop_lsb(km);if(white(c,t)!=2)return 1;}}
 bm&=bb.bishop_attacks(p.a,0);while(bm){P t=p;t.b=pop_lsb(bm);if(white(c,t)!=2)return 1;}
 return 0;
}
}} // namespace syz::kqnvkb_detail
namespace syz {const DecoderSpec* decoder_kqnvkb(){static const DecoderSpec spec={"KQNvKB",WdlMode::UNBOUNDED,kqnvkb_detail::init,kqnvkb_detail::destroy,kqnvkb_detail::eval,nullptr};return &spec;}}


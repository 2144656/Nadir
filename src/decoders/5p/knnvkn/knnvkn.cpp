/* KNNvKN round 3 -- independent geometric attractor + coalesced tensor cover.
 * 4,081 nonterminal Black losses, 23 normalized king contexts.
 * 104 unordered knight-pair x defending-knight products, 95 distinct masks.
 * 21 independent literal anchors + 58 binary XOR nodes (18 auxiliary nodes).
 * Square/knight-neighborhood/color primitives are implicit or shared.
 * No external storage, heap, BSS, initialization cache, or recursive chess search.
 * Terminal mates and mate-in-one (including captures) use reverse checker sets.
 * White wins are the legal quiet one-move preimage of the nonterminal losses.
 * See NOTES.md and pack_knnvkn.py for reproducible generation and audit.
 */
#include "../../../core/registry.hpp"
#include "../../../core/bitboards.hpp"
#include "../../../core/canonical.hpp"
// BEGIN GENERATED DATA
namespace syz::knnvkn_data {
static constexpr struct {
 uint64_t literals[21];
 uint8_t expr[58][2];
 uint8_t rect[104][4];
 uint8_t base[6];
} data={
{0xd5a8408011800080ULL,0x2a5fbf7fbf7dbb7eULL,0x204090808ULL,0xd580000000000000ULL,0xa15081008ULL,0x50a000a1002ULL,0x2142204281100ULL,0x50a170814ULL,0x50a110a100aULL,0xa15281528ULL,0x2142214281122ULL,0x50a110a150a00ULL,0xf1b0f180eULL,0x50f1f1e181eULL,0xa15271f2c1926ULL,0xa152f1f2f183eULL,0xfff5eac080918080ULL,0xa152f5f3d593aULL,0xfff5ead0a0c4a2c0ULL,0xa152f5f3f5d3a5eULL,0x152a5fbf7dbf7cULL},
{{11,18},{12,19},{17,66},{2,25},{2,72},{3,73},{1,33},{26,33},{10,80},{16,153},{65,152},{2,27},{11,160},{160,32},{11,162},{161,34},{153,163},{27,34},{26,166},{32,166},{72,167},{5,11},{170,63},{18,19},{172,26},{3,35},{174,63},{0,149},{176,74},{64,75},{178,155},{65,153},{180,168},{4,159},{182,166},{17,153},{184,164},{32,185},{20,180},{187,162},{28,128},{49,128},{24,189},{51,191},{49,191},{16,20},{194,193},{14,30},{196,192},{196,129},{19,65},{199,132},{26,72},{201,136},{153,157},{203,139},{4,194},{205,142}},
{{2,11,25,189},{2,17,157,190},{2,18,163,40},{2,25,74,190},{2,25,32,128},{2,25,168,1},{2,25,81,3},{2,153,177,193},{2,153,163,51},{2,153,167,26},{2,153,168,171},{2,153,81,32},{2,153,81,197},{2,153,135,144},{2,153,145,131},{2,155,135,63},{2,157,186,63},{3,18,154,63},{3,26,185,63},{10,2,154,190},{10,4,18,30},{10,17,157,146},{10,17,139,190},{10,18,27,197},{10,18,206,192},{10,18,198,63},{10,149,25,197},{10,65,141,63},{10,25,168,1},{10,25,181,3},{10,152,134,190},{10,152,138,189},{10,153,167,26},{10,153,168,171},{10,153,181,30},{10,153,206,131},{10,72,81,250},{10,72,138,193},{10,72,142,192},{10,72,129,63},{10,158,158,197},{10,161,136,193},{10,162,133,128},{10,163,133,189},{10,163,136,51},{10,163,202,192},{10,165,147,63},{10,188,140,63},{10,157,186,192},{10,157,143,63},{10,186,204,63},{11,18,154,63},{11,26,169,63},{18,149,72,193},{18,65,153,197},{18,65,157,63},{18,150,188,63},{18,151,72,63},{18,159,132,63},{18,156,183,63},{19,18,154,63},{19,149,26,63},{3,18,173,193},{3,18,154,192},{3,26,200,63},{3,154,155,63},{11,2,16,63},{11,3,18,131},{11,18,173,193},{11,18,154,192},{11,18,135,9},{11,26,200,63},{11,154,155,63},{16,149,177,2},{17,11,12,151},{17,11,151,8},{17,11,151,189},{17,16,151,153},{17,18,150,19},{17,149,150,40},{17,149,151,195},{17,65,150,153},{17,65,151,78},{17,65,151,146},{17,150,179,175},{17,151,80,175},{17,151,179,3},{17,151,137,197},{17,151,148,63},{18,149,153,72},{18,19,200,63},{18,150,130,63},{24,16,19,63},{25,16,19,63},{0,20,81,11},{4,16,83,9},{8,20,81,149},{12,16,83,9},{18,151,67,63},{1,21,82,12},{5,17,84,64},{9,21,82,150},{13,17,84,64},{11,26,164,63}},
{0,62,94,99,103,104}};
}
// END GENERATED DATA
namespace syz {
namespace {
using U=uint64_t;
using namespace knnvkn_data;
inline bool edge(unsigned s){return bit(s)&0xff818181818181ffULL;}
// Checker destinations: all escapes must be covered and no defending
// knight may capture the checker. A captured knight at z cannot attack z
// and z is never adjacent to the king, so the same mask handles captures.
// Intersect the possible checkers with the reverse attack sets of every
// unguarded escape and exclude all defender-knight attacks. Captures are
// handled by the same algebra: a captured knight cannot attack its own square.
uint8_t tactical(const Bitboards& a,const Position* p,unsigned i){
 bool white=i<4; unsigned w=p->sq[!white],b=p->sq[white];
 if(!edge(b))return WDL_DRAW;
 unsigned n=p->sq[i],m=white?p->sq[i^1]:64;
 U defenders=white?bit(p->sq[4]):bit(p->sq[2])|bit(p->sq[3]);
 bool move=p->white_to_move==white;
 U x=a.knight[b]&(move?a.knight[n]:bit(n));
 if(move){
  U owncheck=a.knight[w]&defenders;
  if(owncheck)x&=owncheck;
  x&=~bit(w);
  if(m<64)x&=~bit(m);
 }
 if(!x)return WDL_DRAW;
 U e=a.king[b]&~(a.king[w]|(m<64?a.knight[m]:0)|defenders);
 while(e&&x)x&=a.knight[pop_lsb(e)];
 while(defenders&&x)x&=~a.knight[pop_lsb(defenders)];
 return x?(move?WDL_WIN:WDL_LOSS):WDL_DRAW;
}
// A x B x Q, unordered knight pair. Membership is the same preimage
// calculation with x=n and y=m; in a real move x/y contain destinations.
// Mask DAG: square and knight-neighborhood leaves, binary XOR of two children.
U mask(const Bitboards& a,unsigned id){
 if(id<64)return bit(id);
 if(id<128)return a.knight[id-64];
 if(id==250)return DARK_SQ_BB;
 if(id<149)return data.literals[id-128];
 const auto& e=data.expr[id-149];
 return mask(a,e[0])^mask(a,e[1]);
}
bool nonterminal(const Bitboards& a,unsigned w,unsigned b,unsigned n,unsigned m,unsigned q,bool wt){
 const auto& sym=SYM();
 unsigned ow=w,ob=b,on=n,om=m,oq=q;
 for(unsigned j=0;j<8;j++){
  const auto* t=sym.d8[j]; b=t[ob];
  if(b>3&&b!=9)continue;
  unsigned bi=b==9?4:b;
  w=t[ow];n=t[on];m=t[om];q=t[oq];
  U N=bit(n),M=bit(m),Q=bit(q),W=bit(w),X=N,Y=M,K=W;
  if(wt){
   U occ=W|bit(b)|N|M|Q;
   K=a.king[w]&~(a.king[b]|a.knight[q]|occ);
   if(!(a.knight[q]&W)){X=a.knight[n]&~occ;Y=a.knight[m]&~occ;K|=W;}
  }
  for(unsigned i=data.base[bi];i<data.base[bi+1];i++){
    const auto& r=data.rect[i]; if(!(K&bit(r[0])))continue;
    if(!(mask(a,r[3])&Q))continue;
    U x=r[0]==w?X:N,y=r[0]==w?Y:M;
    U A=mask(a,r[1]),B=mask(a,r[2]);
    if(((A&N)&&(B&y))||((B&N)&&(A&y))||((A&M)&&(B&x))||((B&M)&&(A&x)))return true;
  }
 }
 return false;
}
uint8_t eval(const void*,const Position* p){
 const auto& a=BB(); bool wt=p->white_to_move;
 for(unsigned i=2;i<5;i++){unsigned r=tactical(a,p,i);if(r!=WDL_DRAW)return r;}
 unsigned w=p->sq[0],b=p->sq[1];
 if(a.chebyshev[w][b]<=3+wt && nonterminal(a,w,b,p->sq[2],p->sq[3],p->sq[4],wt))return wt?WDL_WIN:WDL_LOSS;
 return WDL_DRAW;
}
}
const DecoderSpec* decoder_knnvkn(){static const DecoderSpec s={"KNNvKN",WdlMode::UNBOUNDED,nullptr,nullptr,eval,nullptr};return &s;}
}

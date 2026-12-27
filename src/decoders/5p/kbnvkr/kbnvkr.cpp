#include "../../../core/registry.hpp"
#include "../../../core/canonical.hpp"
#include "kbnvkr_tactics.hpp"
#include "kbnvkr_data.hpp"
#include "kbnvkr_gate.hpp"
namespace syz { namespace bn_detail {
using namespace bn_data;
struct Ctx{const EndgameRegistry* reg;};
static bool init(void** c,const char*,const EndgameRegistry* r){if(!r)return false;*c=new Ctx{r};return true;}
static void destroy(void* c){delete static_cast<Ctx*>(c);}
// Canonical king pair suffices. Both residual stabilizer orientations are stored.
// Reflect into the nearest corner then transpose into the lexicographic triangle.
// Only when WK is on the diagonal can BK break the remaining stabilizer tie.
static int canon(const Ctx&,Position& p){const auto& s=SYM();int w=p.sq[0],z=p.sq[1];int k=s.kp_lut[w][z];if(k>=0)return k;
 int f=((w&4)?7:0)|((w&32)?56:0);w^=f;z^=f;bool tr=(w>>3)>(w&7)||((w>>3)==(w&7)&&(z>>3)>(z&7));
 int t=(f&1)|((f>>2)&2);if(tr){static constexpr int trans[4]={4,7,6,5};t=trans[t];}const auto* m=s.d8[t];for(int i=0;i<5;i++)p.sq[i]=m[p.sq[i]];return s.kp_lut[p.sq[0]][p.sq[1]];}
// Exact quiet-move king safety. Distinct king squares and occupancy are known.
static bool safe(const Position& p,Color side,uint64_t occ){const auto&bb=BB();int w=p.sq[0],z=p.sq[1];if(bb.king[w]&bit(z))return false;if(side==WHITE){int r=p.sq[4];return !bb.is_orth(w,r)||(bb.between[w][r]&occ);}int b=p.sq[2],n=p.sq[3];return !(bb.knight[n]&bit(z))&&(!bb.is_diag(b,z)||(bb.between[b][z]&occ));}
static bool capwin(const Ctx& c,const Position& p){const auto&bb=BB();int w=p.sq[0],z=p.sq[1],b=p.sq[2],n=p.sq[3],r=p.sq[4];uint64_t occ=bit(w)|bit(z)|bit(b)|bit(n)|bit(r);
 if(p.white_to_move){
  int slots[3]={0,2,3};bool can[3]={bool((bb.king[w]&bit(r))&&!(bb.king[z]&bit(r))),bool(bb.is_diag(b,r)&&!(bb.between[b][r]&occ)),bool(bb.knight[n]&bit(r))};
  for(int i=0;i<3;i++)if(can[i]){Position q=p;q.sq[slots[i]]=r;q.n_pieces=4;q.white_to_move=false;if(c.reg->eval_subposition(q)==WDL_LOSS)return true;}return false;
 }
 for(int j=2;j<=3;j++){int dst=p.sq[j],other=p.sq[5-j];bool kc=(bb.king[z]&bit(dst))&&!(bb.king[w]&bit(dst));bool rc=bb.is_orth(r,dst)&&!(bb.between[r][dst]&occ);if(!kc&&!rc)continue;
  for(int i:{1,4}){if((i==1&&!kc)||(i==4&&!rc))continue;int nk=i==1?dst:z;uint64_t o=occ^bit(p.sq[i]);if(j==2?(bb.knight[other]&bit(nk)):(bb.is_diag(other,nk)&&!(bb.between[other][nk]&o)))continue;
   Position q=p;q.sq[i]=dst;for(int a=j+1;a<5;a++){q.sq[a-1]=q.sq[a];q.piece[a-1]=q.piece[a];}q.n_pieces=4;q.white_to_move=true;if(c.reg->eval_subposition(q)==WDL_LOSS)return true;}
 }return false;
}
struct Rows{const uint16_t* km;const uint64_t* outer;const uint16_t* opref;const uint64_t* inner;const uint16_t* ipref;const uint64_t* dict;const uint16_t* ids;const uint16_t* gb;const uint16_t* gn;const uint16_t* gr;const uint16_t* hlast;const uint64_t* ho;const uint16_t* hp;};
static constexpr Rows rows[2]={{km0,outer0,opref0,nullptr,ipref0,dict0,ids0,g0_0,g0_1,g0_2,hlast0,ho0,hp0},{km1,outer1,opref1,nullptr,ipref1,dict1,ids1,g1_0,g1_1,g1_2,hlast1,ho1,hp1}};
static uint64_t rect(uint16_t z){uint64_t x=z>>8;x=(x|(x<<28))&0x0000000f0000000fULL;x=(x|(x<<14))&0x0003000300030003ULL;x=(x|(x<<7))&FILE_A_BB;return (uint64_t(z&255)*FILE_A_BB)&(x*255ULL);}
static bool has(uint16_t z,int sq){return (z&(1u<<(sq&7)))&&(z&(256u<<(sq>>3)));}
static int inner_index(const Rows&a,int k,int b){int j=a.km[k];if(j==65535)return -1;uint64_t m=a.outer[j],q=bit(b);return m&q?int(a.opref[j]+popcount64(m&(q-1))):-1;}
// Sparse geometric slices: pack the varying inner coordinate and mask ID.
static uint64_t rmask(const Rows&a,int k,int b){int i=inner_index(a,k,b);if(i<0)return 0;uint64_t m=0;for(int j=a.ipref[i];j<a.ipref[i+1];++j)m|=bit(a.ids[j]>>10);return m;}
static uint64_t nmask(const Rows&a,int k,int b,int r){int i=inner_index(a,k,b);if(i<0)return 0;int lo=a.ipref[i],hi=a.ipref[i+1];while(lo<hi){int mid=(lo+hi)/2;unsigned z=a.ids[mid]>>10;if(z<unsigned(r))lo=mid+1;else hi=mid;}return lo<a.ipref[i+1]&&(a.ids[lo]>>10)==r?a.dict[a.ids[lo]&1023]:0;}
// Exact refutation of a two-ply capture certificate: a quiet move leaving
// every friendly nonking piece geometrically unattacked prevents any capture.
// Evaluate the stationary slider rays with the moving piece removed.
static bool escape2(const Position&p){const auto&bb=BB();int w=p.sq[0],k=p.sq[1],b=p.sq[2],n=p.sq[3],r=p.sq[4];uint64_t occ=bb.occupancy(p);
 if(!p.white_to_move){
  uint64_t o=occ^bit(r),att=bb.king[w]|bb.knight[n]|bb.bishop_attacks(b,o);
  if(!(bb.knight[n]&bit(k))){uint64_t safe=bb.rook_attacks(r,occ)&~occ&~att;if(bb.bishop_attacks(b,o)&bit(k))safe&=bb.between[b][k];if(safe)return true;}
  o=occ^bit(k);att=bb.king[w]|bb.knight[n]|bb.bishop_attacks(b,o);return !(att&bit(r))&&(bb.king[k]&~occ&~att);
 }
 uint64_t ka=bb.king[k];
 for(int slot:{0,2,3}){int z=p.sq[slot];uint64_t o=occ^bit(z),ra=bb.rook_attacks(r,o),att=ra|ka;uint64_t stationary=(bit(b)|bit(n))&~bit(z);
  if(att&stationary)continue;
  if(slot!=0&&(ra&bit(w)))continue;
  if(bb.piece_attacks(p.piece[slot],z,occ)&~occ&~att)return true;
 }
 return false;}
static bool proof2(const Ctx& c,const Position& p,int k){const auto&a=rows[p.white_to_move];int b=p.sq[2],n=p.sq[3],r=p.sq[4];
 if(!has(a.gb[k],b)||!has(a.gn[k],n)||!has(a.gr[k],r)||!bnresearch::tactical_gate(p)||escape2(p))return false;
 return bnresearch::loss2(p,[&](const Position& q){return c.reg->eval_subposition(q);});
}
// Empirical necessary geometric support for depth-four losses outside direct tactics.
static bool gate4(const Position&p){if(bnresearch::tactical_gate(p))return true;const auto&bb=BB();int t=p.white_to_move,z=p.sq[1-t],other=p.sq[t];
 if((z%8!=0&&z%8!=7&&z/8!=0&&z/8!=7)||bb.chebyshev[z][other]>3)return false;
 uint64_t occ=bb.occupancy(p),m=bb.king[z]&~bb.king[other]&~occ;int nsafe=0;
 while(m){int dst=pop_lsb(m);uint64_t o=(occ^bit(z))|bit(dst);
 Position q=p;q.sq[1-t]=dst;if(safe(q,t?WHITE:BLACK,o)&&++nsafe>(t?2:0))return false;}
 return true;}
template<int Depth> static bool win(const Ctx&,Position,int,bool skipcap=false);
// The support relation uses exact rows only in exceptional king frames or
// when the bishop aligns with the black king. Otherwise knight-check geometry
// is necessary. For white, rook alignment suffices outside eight frames.
static uint64_t hmid(const Rows&a,int k,int b,bool white){uint64_t m=a.ho[k],q=bit(b);if(!(m&q))return 0;
 const auto&bb=BB();const auto&sym=SYM();int w=sym.kp_wk[k],z=sym.kp_bk[k];
 bool ex=((white?hexcept1:hexcept0)[k/8]>>(k%8))&1;
 if(white){if(!ex)return (bb.ray[0][w]|bb.ray[1][w]|bb.ray[4][w]|bb.ray[5][w]);}
 else if(!ex){uint64_t d=bb.ray[2][z]|bb.ray[3][z]|bb.ray[6][z]|bb.ray[7][z];if(!(d&q))return bb.knight[z];m&=d;}
 unsigned i=a.hp[k]+popcount64(m&(q-1));if(white)return rect(hi1[i]);unsigned u=i*10,j=u/8;unsigned id=(unsigned(hi0[j])|(unsigned(hi0[j+1])<<8)|(unsigned(hi0[j+2])<<16))>>(u%8);return rect(hdict0[id&1023]);}
static bool proof4(const Ctx&c,const Position&p,int k){const auto&a=rows[p.white_to_move];if(!(has(a.hlast[k],p.sq[p.white_to_move?3:4]))||!(hmid(a,k,p.sq[2],p.white_to_move)&bit(p.sq[p.white_to_move?4:3]))||!gate4(p))return false;
 int count=0;bool all=for_each_legal_move<true>(p,[&](const MoveInfo&m){if(m.is_capture)return c.reg->eval_subposition(m.child)==WDL_WIN;Position q=m.child;int j=canon(c,q);return win<2>(c,q,j);},&count);
 return all&&(count||BB().in_check(p,p.white_to_move?WHITE:BLACK));
}
static bool proof6(const Ctx&c,const Position&p,int k){
 if(!p.white_to_move||k!=6)return false;
 int b=p.sq[2],n=p.sq[3],r=p.sq[4];if(!(c_bn[b]&bit(n))||!(c_br[b]&c_nr[n]&bit(r)))return false;
 int count=0;bool all=for_each_legal_move<true>(p,[&](const MoveInfo&m){if(m.is_capture)return c.reg->eval_subposition(m.child)==WDL_WIN;Position q=m.child;int j=canon(c,q);return win<4>(c,q,j);},&count);
 return all&&(count||BB().in_check(p,WHITE));
}
template<int Depth> static bool loss_at(const Ctx& c,const Position& p,int k){const auto&a=rows[p.white_to_move];if constexpr(Depth>=5){if(p.white_to_move?bool(nmask(a,k,p.sq[2],p.sq[4])&bit(p.sq[3])):bool(nmask(a,k,p.sq[4],p.sq[3])&bit(p.sq[2])))return true;}
 if(proof2(c,p,k))return true;if constexpr(Depth>=4){if(proof4(c,p,k))return true;}if constexpr(Depth==6)return proof6(c,p,k);return false;}
// Pull the geometric support of the opposite-turn loss relation back along a single moving coordinate.
// The masks are supersets; the child is still tested for legality and exact loss.
static uint64_t proof_targets(const Rows&a,const Position&p,int k,int slot,uint64_t occ){
 const auto&bb=BB();int w=p.sq[0],z=p.sq[1],b=p.sq[2],n=p.sq[3],r=p.sq[4];
 if(slot==4){if(!has(a.gb[k],b)||!has(a.gn[k],n))return 0;uint64_t g=rect(a.gr[k]);if(bb.king[z]&(bit(b)|bit(n)))return g;uint64_t o=occ^bit(r);return g&(bb.rook_attacks(w,o)|bb.rook_attacks(b,o)|bb.rook_attacks(n,o));}
 if(slot==2){if(!has(a.gn[k],n)||!has(a.gr[k],r))return 0;uint64_t g=rect(a.gb[k]);if((bb.knight[n]&(bit(z)|bit(r)))||(bb.king[w]&bit(r)))return g;uint64_t o=occ^bit(b);return g&(bb.bishop_attacks(z,o)|bb.bishop_attacks(r,o));}
 if(!has(a.gb[k],b)||!has(a.gr[k],r))return 0;uint64_t g=rect(a.gn[k]);if((bb.bishop_attacks(b,occ^bit(n))&(bit(z)|bit(r)))||(bb.king[w]&bit(r)))return g;return g&(bb.knight[z]|bb.knight[r]);
}
template<int Depth> static bool win(const Ctx&c,Position p,int k,bool skipcap){const auto&bb=BB();const Color side=p.white_to_move?WHITE:BLACK;const auto&a=rows[!p.white_to_move];
 if(!skipcap&&capwin(c,p))return true;
 uint64_t occ=bb.occupancy(p);Position q=p;q.white_to_move=!p.white_to_move;
 // Quiet non-king moves preserve the king-pair frame and two extra-piece coordinates.
 for(int slot=p.white_to_move?2:4;slot<=(p.white_to_move?3:4);slot++){
  uint64_t support=proof_targets(a,p,k,slot,occ);if constexpr(Depth>=4){
   if(slot==4){if(has(a.hlast[k],p.sq[3]))support|=hmid(a,k,p.sq[2],true);}
   else if(slot==2){if(has(a.hlast[k],p.sq[4]))support|=a.ho[k];}
   else {if(has(a.hlast[k],p.sq[4]))support|=hmid(a,k,p.sq[2],false);}
  }
  if constexpr(Depth>=5){
   if(slot==4){support|=rmask(a,k,p.sq[2]);}
   else if(slot==2)support|=nmask(a,k,p.sq[4],p.sq[3]);
   else support|=rmask(a,k,p.sq[4]);
  }
  uint64_t m=bb.piece_attacks(p.piece[slot],p.sq[slot],occ)&~occ&support;
  while(m){int dst=pop_lsb(m);q.sq[slot]=dst;uint64_t o=(occ^bit(p.sq[slot]))|bit(dst);if(safe(q,side,o)&&loss_at<Depth>(c,q,k))return true;}
  q.sq[slot]=p.sq[slot];
 }
 int slot=p.white_to_move?0:1;uint64_t m=bb.king[p.sq[slot]]&~occ&~bb.king[p.sq[1-slot]];
 while(m){int dst=pop_lsb(m);q.sq[slot]=dst;uint64_t o=(occ^bit(p.sq[slot]))|bit(dst);if(safe(q,side,o) ){Position child=q;int j=canon(c,child);if(loss_at<Depth>(c,child,j))return true;}}
 return false;
}
// Delayed depth-six predecessor: a black rook move preserves the cage;
// a black king move can create it only from a neighbouring square.
static bool win6cage(const Ctx&c,const Position&p,int k){if(p.white_to_move||p.sq[0]!=0)return false;
 const auto&bb=BB();uint64_t occ=bb.occupancy(p);Position q=p;q.white_to_move=true;
 if(k==6){int b=p.sq[2],n=p.sq[3],r=p.sq[4];if(c_bn[b]&bit(n)){
  uint64_t m=bb.rook_attacks(r,occ)&~occ&c_br[b]&c_nr[n];while(m){int dst=pop_lsb(m);q.sq[4]=dst;if(safe(q,BLACK,(occ^bit(r))|bit(dst))&&proof6(c,q,6))return true;}q.sq[4]=r;}}
 uint64_t m=bb.king[p.sq[1]]&~occ&(bit(10)|bit(17));while(m){int dst=pop_lsb(m);q.sq[1]=dst;if(!safe(q,BLACK,(occ^bit(p.sq[1]))|bit(dst)))continue;Position child=q;int j=canon(c,child);if(j==6&&proof6(c,child,j))return true;}
 return false;}
// Winning captures are decided exactly; the projected noncapture decisive
// relation contains all remaining losses and wins. Absence implies draw.
static uint8_t eval(const void* v,const Position* in){const auto&c=*static_cast<const Ctx*>(v);Position p=*in;if(capwin(c,p))return WDL_WIN;int k=canon(c,p);unsigned i=k*64+p.sq[p.white_to_move?4:2];uint8_t x=p.white_to_move?bn_gate::g1[i>>1]:bn_gate::g0[i>>1];unsigned id=((k/8)*16)+((x>>((i&1)*4))&15);uint16_t h=p.white_to_move?bn_gate::d1[id]:bn_gate::d0[id];if(!has(h,p.sq[3]))return WDL_DRAW;if(loss_at<6>(c,p,k))return WDL_LOSS;return (win<5>(c,p,k,true)||win6cage(c,p,k))?WDL_WIN:WDL_DRAW;}
}}
namespace syz {const DecoderSpec* decoder_kbnvkr(){static const DecoderSpec s={"KBNvKR",WdlMode::UNBOUNDED,bn_detail::init,bn_detail::destroy,bn_detail::eval,nullptr};return &s;}}

#include "../../../core/registry.hpp"
#include "../../../core/canonical.hpp"
#include "../../../core/lookahead.hpp"
#include "../../../core/row_codec.hpp"
#include "kbbvkq_data.hpp"
#include <algorithm>
#include <cstdint>
#include <iterator>
namespace syz {
namespace kbbvkq_detail {
using namespace kbbvkq_data;
struct Ctx {const EndgameRegistry* reg;};
static bool init(void** c,const char*,const EndgameRegistry* r){*c=new Ctx{r};return true;}
static void destroy(void* c){delete static_cast<Ctx*>(c);}
inline int color(int s){return (s^(s>>3))&1;}
inline unsigned choose2(unsigned n){return n*(n-1)/2;}
inline unsigned choose3(unsigned n){return n<3?0:n*(n-1)*(n-2)/6;}
// Small masks: singleton/duple as two six-bit squares; triple in combinadic rank.
static bool mask_test(unsigned code,unsigned q){
 if(code==65535)return false;
 if(code<4096)return (code>>6)==q||(code&63)==q;
 if(code>=45760)return (large_masks[code-45760]&bit(q))!=0;
 unsigned n=code-4096,lo=2,hi=64;
 while(lo+1<hi){unsigned m=(lo+hi)/2;if(choose3(m)<=n)lo=m;else hi=m;}
 if(lo==q)return true;n-=choose3(lo);hi=lo;lo=1;
 while(lo+1<hi){unsigned m=(lo+hi)/2;if(choose2(m)<=n)lo=m;else hi=m;}
 return lo==q||n-choose2(lo)==q;
}
struct Canon {int kp,t;};
inline Canon king_pair(int w,int k){
 const auto&s=SYM();unsigned ts=wk_trans[w];int t=ts&15;int kp=s.kp_lut[s.d8[t][w]][s.d8[t][k]];if(kp>=0)return {kp,t};t=ts>>4;return {s.kp_lut[s.d8[t][w]][s.d8[t][k]],t};
}
static uint8_t residual(int w,int k,int a,int b,int q,bool checked,int kp){
 const auto&bb=BB();
 unsigned key=(a>>1)*32+(b>>1);
 if(checked){
  // Only the bishop on BK's square color can be a checker.
  int c=color(k)?b:a,other=color(k)?a:b;
  uint64_t diag=bb.bishop_attacks(k,bit(w))&~bit(w);
  unsigned row=32*popcount64(diag&(bit(c)-1))+(other>>1);
  auto f=check_keys+check_off[kp],l=check_keys+check_off[kp+1];
  auto it=std::lower_bound(f,l,static_cast<uint16_t>(row));
  if(it!=l&&*it==row&&mask_test(check_codes[it-check_keys],q))return WDL_DRAW;
  auto first=loss_keys+loss_off[kp],last=loss_keys+loss_off[kp+1];
  if(std::binary_search(first,last,static_cast<uint16_t>(key*64+q)))return WDL_LOSS;
 }else{
  auto first=un_keys+un_off[kp],last=un_keys+un_off[kp+1];
  auto it=std::lower_bound(first,last,static_cast<uint16_t>(key));
  if(it!=last&&*it==key&&mask_test(un_codes[it-un_keys],q))return WDL_DRAW;
 }
 return WDL_ABSTAIN;
}
// Quotient by White formation and distance of BK from that formation.
// The generator proves the mask universal over all locally legal positions
// in the corresponding class by a closed safety kernel (plus base exits).
static unsigned abs_find(int w,unsigned x,unsigned y){
 if(!(abs_x[w]&(1u<<x))||!(abs_y[w]&(1u<<y)))return 65535;
 auto f=abs_keys+abs_off[w],l=abs_keys+abs_off[w+1];unsigned key=x*32+y;
 auto i=std::lower_bound(f,l,static_cast<uint16_t>(key));return i!=l&&*i==key?unsigned(i-abs_keys):65535;
}
static bool abs_mask(unsigned i,int d,bool checked,int q){
 unsigned flag=1u<<(d+8*checked),bits=abs_bits[i];
 return (bits&flag)&&mask_test(abs_codes[abs_idx[i]+popcount64(bits&(flag-1))],q);
}
static bool abs_direct(int w,int k,int a,int b,int q,bool checked){
 unsigned i=abs_find(w,a>>1,b>>1);if(i==65535)return false;
 const auto&bb=BB();int d=bb.chebyshev[w][k];if(checked)d=std::min({d,int(bb.chebyshev[a][k]),int(bb.chebyshev[b][k])});
 return abs_mask(i,d,checked,q);
}
static bool closure_gate(int kp,int w,int k,int a,int b,int q){
 if(!(gate_kp[kp>>6]&bit(kp&63)))return false;
 unsigned x=a>>1,y=b>>1;
 if(!(gate_x[w]&(1u<<x))||!(gate_y[w]&(1u<<y)))return false;
 unsigned key=w*1024+x*32+y;auto f=std::lower_bound(std::begin(gate_keys),std::end(gate_keys),static_cast<uint16_t>(key));
 return f!=std::end(gate_keys)&&*f==key&&(gate_masks[f-gate_keys]&(1u<<(2*(BB().chebyshev[w][k]-2)+color(q))));
}
// Target squares are distinct and kings nonadjacent by geometric move path.
// For abstract membership, unlike exact residual membership, explicitly test
// that White's king is safe. Opposite-color bishops cannot double-check BK.
static bool abs_target(unsigned i,int w,int k,int a,int b,int q){
 const auto&bb=BB();uint64_t bs=bit(a)|bit(b),occ=bit(w)|bit(k)|bs|bit(q);
 bool checked=(bb.bishop_attacks(k,occ)&bs)!=0;int d=bb.chebyshev[w][k];
 if(checked)d=std::min({d,int(bb.chebyshev[a][k]),int(bb.chebyshev[b][k])});
 return abs_mask(i,d,checked,q)&&!(bb.queen_attacks(w,occ)&bit(q));
}
// Capture Q removes the sole non-king enemy attacker. Hence every bishop ray
// hit on Q is a legal capture; a king capture needs only BK non-adjacency.
static uint8_t white_capture(const Position& p,const EndgameRegistry& reg){
 const auto&bb=BB();int w=p.sq[0],k=p.sq[1],a=p.sq[2],b=p.sq[3],q=p.sq[4];
 uint64_t bs=bit(a)|bit(b),occ=bit(w)|bit(k)|bs|bit(q);
 uint64_t attackers=(bb.bishop_attacks(q,occ)&bs)|((bb.king[w]&bit(q))&&!(bb.king[k]&bit(q))?bit(w):0);
 if(!attackers)return WDL_LOSS;
 if(color(a)==color(b))return WDL_DRAW;
 Position ch=p;ch.n_pieces=4;ch.white_to_move=false;uint8_t best=0;
 while(attackers){int x=pop_lsb(attackers);ch.sq[0]=w;ch.sq[2]=a;ch.sq[3]=b;ch.sq[x==w?0:x==a?2:3]=q;uint8_t v=2-reg.eval_subposition(ch);if(v>best)best=v;if(best==WDL_WIN)break;}
 return best;
}
// An escape is a legal QUIET Black move after which White cannot capture Q.
// Queen destination is constrained by each open checking ray after Q removal.
// If a bishop sees Q with BK removed, no legal BK destination can screen that
// ray: any such square is itself attacked by the bishop.
static bool quiet_escape(int w,int k,int a,int b,int q,uint64_t occ){
 const auto&bb=BB();uint64_t bs=bit(a)|bit(b),qbit=bit(q),kb=bit(k);
 uint64_t noQ=occ^qbit;
 uint64_t qmoves=bb.queen_attacks(q,occ)&~occ;
 uint64_t checkers=bb.bishop_attacks(k,noQ)&bs;
 while(checkers&&qmoves){int c=pop_lsb(checkers);qmoves&=bb.between[k][c];}
 if(qmoves){uint64_t unsafe=bb.bishop_attacks(a,noQ)|bb.bishop_attacks(b,noQ)|(bb.king[w]&~bb.king[k]);if(qmoves&~unsafe)return true;}
 uint64_t noK=occ^kb;
 if(bb.bishop_attacks(q,noK)&bs)return false;
 uint64_t kmoves=bb.king[k]&~(occ|bb.king[w]|bb.bishop_attacks(a,noK)|bb.bishop_attacks(b,noK));
 if(bb.king[w]&qbit)kmoves&=bb.king[q];
 return kmoves!=0;
}
// Sound upper bound via all legal Black options. The sparse loss residual
// contains EVERY true loss not certified by upper==0. After its lookup misses,
// upper==1 is exact: no omitted loss can be mislabeled as draw.
static uint8_t black_certificate(const Position&p,const EndgameRegistry&reg,bool checked){
 int upper=0,n=0;
 for_each_legal_move<true>(p,[&](const MoveInfo&mi){++n;int v;if(mi.is_capture){v=2-reg.eval_subposition(mi.child);}else v=2-white_capture(mi.child,reg);upper=std::max(upper,v);return upper!=2;});
 if(!n)return checked?WDL_LOSS:WDL_DRAW;
 if(upper<2)return upper;
 return WDL_ABSTAIN;
}
// White can reach an exact unchecked seed or a coinductive quotient seed
// with a quiet bishop move or king step. Exact stored membership certifies
// legality; quotient membership also needs the explicit king-safety test.
// No recursive target probe.
static bool seed_reply(const Position&p){
 const auto&bb=BB();const auto&s=SYM();Canon ca=king_pair(p.sq[0],p.sq[1]);
 auto f=un_off[ca.kp],l=un_off[ca.kp+1];
 const auto*d=s.d8[ca.t];int w=d[p.sq[0]],k=d[p.sq[1]],a=d[p.sq[2]],b=d[p.sq[3]],q=d[p.sq[4]];
 if(color(a))std::swap(a,b);
 unsigned ar=a>>1,br=b>>1;uint64_t occ=bit(w)|bit(k)|bit(a)|bit(b)|bit(q);
 uint64_t am=bb.bishop_attacks(a,occ)&~occ,bm=bb.bishop_attacks(b,occ)&~occ;
 for(unsigned i=f;i<l;i++){
  unsigned x=un_keys[i]>>5,y=un_keys[i]&31;
  if(x==ar&&y!=br){int dst=2*y+(1^((y>>2)&1));if((bm&bit(dst))&&mask_test(un_codes[i],q))return true;}
  if(y==br&&x!=ar){int dst=2*x+((x>>2)&1);if((am&bit(dst))&&mask_test(un_codes[i],q))return true;}
 }
 // Abstract formation targets: same inverse path test, but explicit safety.
 if((abs_x[w]&(1u<<ar))||(abs_y[w]&(1u<<br)))for(unsigned i=abs_off[w];i<abs_off[w+1];i++){
  unsigned x=abs_keys[i]>>5,y=abs_keys[i]&31;
  if(x==ar&&y!=br){int dst=2*y+(1^((y>>2)&1));if((bm&bit(dst))&&abs_target(i,w,k,a,dst,q))return true;}
  if(y==br&&x!=ar){int dst=2*x+((x>>2)&1);if((am&bit(dst))&&abs_target(i,w,k,dst,b,q))return true;}
 }
 // King relocation: exact seed membership certifies safety; quotient
 // membership is combined with the explicit safety test.
 const int ow=p.sq[0],ok=p.sq[1],oa=p.sq[2],ob=p.sq[3],oq=p.sq[4];
 uint64_t km=bb.king[ow]&~(bit(ok)|bit(oa)|bit(ob)|bit(oq)|bb.king[ok]);
 while(km){int dst=pop_lsb(km);Canon z=king_pair(dst,ok);
  auto f=un_off[z.kp],l=un_off[z.kp+1];
  const auto*t=s.d8[z.t];int x=t[oa],y=t[ob];if(color(x))std::swap(x,y);
  unsigned key=(x>>1)*32+(y>>1);auto i=std::lower_bound(un_keys+f,un_keys+l,static_cast<uint16_t>(key));
  if(i!=un_keys+l&&*i==key&&mask_test(un_codes[i-un_keys],t[oq]))return true;
  unsigned j=abs_find(t[dst],x>>1,y>>1);
  if(j!=65535&&abs_target(j,t[dst],t[ok],x,y,t[oq]))return true;
 }
 return false;
}
static bool seed_certificate(const Position&p,const EndgameRegistry&reg){
 bool good=true;int n=0;
 for_each_legal_move<true>(p,[&](const MoveInfo&mi){++n;
  good=mi.is_capture?reg.eval_subposition(mi.child)>=WDL_DRAW:(white_capture(mi.child,reg)>=WDL_DRAW||seed_reply(mi.child));
  return good;
 });return n&&good;
}
static uint8_t black(const Position&p,const EndgameRegistry&reg,Canon ca={-1,0}){
 const auto&bb=BB();int w=p.sq[0],k=p.sq[1],a=p.sq[2],b=p.sq[3],q=p.sq[4];uint64_t bs=bit(a)|bit(b),occ=bit(w)|bit(k)|bs|bit(q);
 bool same=color(a)==color(b);bool checked=(bb.bishop_attacks(k,occ)&bs)!=0;
 int cw=0,ck=0,ca0=0,cb0=0,cq=0;
 if(!same){
  // No unchecked independent seed has both bishops more than 3 squares from WK.
  // Skip king-pair normalization altogether when that invariant excludes the residual.
  if(checked||bb.chebyshev[w][a]<=3||bb.chebyshev[w][b]<=3){
   if(ca.kp<0)ca=king_pair(w,k);const auto*d=SYM().d8[ca.t];
   cw=d[w];ck=d[k];ca0=d[a];cb0=d[b];cq=d[q];if(color(ca0))std::swap(ca0,cb0);
   if(checked||((un_x[cw]&(1u<<(ca0>>1)))&&(un_y[cw]&(1u<<(cb0>>1))))){
    auto r=residual(cw,ck,ca0,cb0,cq,checked,ca.kp);if(r!=WDL_ABSTAIN)return r;
    if(!checked&&abs_direct(cw,ck,ca0,cb0,cq,false))return WDL_DRAW;
   }
  }
 }
 // Empirically exhaustive support: every unchecked non-win not stored in the
 // residual has Q attacked by a white bishop or geometrically adjacent WK.
 if(!checked&&!(bb.bishop_attacks(q,occ)&bs)&&!(bb.king[w]&bit(q)))return WDL_WIN;
 if(!quiet_escape(w,k,a,b,q,occ)){
  auto r=black_certificate(p,reg,checked);if(r!=WDL_ABSTAIN)return r;
 }
 if(!same&&checked){
  if(abs_direct(cw,ck,ca0,cb0,cq,true))return WDL_DRAW;
  if(closure_gate(ca.kp,cw,ck,ca0,cb0,cq)&&seed_certificate(p,reg))return WDL_DRAW;
 }
 return WDL_WIN;
}
static uint8_t eval(const void*c,const Position*p){
 const auto&reg=*static_cast<const Ctx*>(c)->reg;
 if(!p->white_to_move)return black(*p,reg);
 // Pre-check direct queen capture and reuse the stationary king-pair orientation
 // for bishop moves. Exact Bellman reconstruction; no White-turn labels stored.
 uint8_t best=white_capture(*p,reg);if(best==WDL_WIN)return best;
 bool same=color(p->sq[2])==color(p->sq[3]);if(same&&best==WDL_DRAW)return best;
 Canon ca=same?Canon{-1,0}:king_pair(p->sq[0],p->sq[1]);int moves=0;
 for_each_legal_move<true>(*p,[&](const MoveInfo&mi){++moves;if(mi.is_capture)return true;if(best==WDL_DRAW&&!BB().in_check(mi.child,BLACK))return true;uint8_t v=2-black(mi.child,reg,mi.child.sq[0]==p->sq[0]?ca:Canon{-1,0});best=std::max(best,v);return best!=(same?WDL_DRAW:WDL_WIN);});
 if(!moves)return BB().in_check(*p,WHITE)?WDL_LOSS:WDL_DRAW;
 return best;
}
}
const DecoderSpec* decoder_kbbvkq(){static const DecoderSpec s{"KBBvKQ",WdlMode::UNBOUNDED,kbbvkq_detail::init,kbbvkq_detail::destroy,kbbvkq_detail::eval,nullptr};return &s;}
}

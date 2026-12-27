#pragma once
#include "../../../core/bitboards.hpp"
#include "../../../core/types.hpp"
#include <algorithm>
namespace syz::kbpq2 {
using U=uint64_t;
constexpr unsigned NC=5, S=24*64;
struct Masks{U m[5];};
inline Masks regimes(int p,int b,int k,int w){const auto&bb=BB();U occ=bit(p)|bit(b)|bit(k)|bit(w),pa=bb.pawn_att[WHITE][p],ba=bb.bishop_attacks(b,occ);U pc=(pa&bit(k))?~U(0):0,bc=(ba&bit(k))?~bb.between[b][k]:0;return {{pc,bc&~pc,pa&~(pc|bc),ba&~(pc|bc|pa),~(pc|bc|pa|ba)}};}
inline int regime(int p,int b,int k,int w,int q){const auto&bb=BB();U pa=bb.pawn_att[WHITE][p];if(pa&bit(k))return 0;if(bb.is_diag(b,k)&&!(bb.between[b][k]&(bit(p)|bit(w)|bit(q))))return 1;if(pa&bit(q))return 2;if(bb.is_diag(b,q)&&!(bb.between[b][q]&(bit(p)|bit(w)|bit(k))))return 3;return 4;}
template<unsigned N> struct SupportT{U x[N][6][S]{};
 inline bool fixed(int c,int pi,int b,int k,int w)const{auto& a=x[c];return (a[0][pi*64+w]&bit(k))&&(a[1][pi*64+w]&bit(b))&&(a[2][pi*64+b]&bit(k));}
 inline U qmask(int c,int pi,int b,int k,int w)const{auto&a=x[c];return a[3][pi*64+w]&a[4][pi*64+b]&a[5][pi*64+k];}
 inline bool maybe(int p,int b,int k,int w,int q)const{int pi=(p/8-1)*4+(p&3),c=regime(p,b,k,w,q);return fixed(c,pi,b,k,w)&&(qmask(c,pi,b,k,w)&bit(q));}
 inline void add(int c,int pi,int b,int k,int w,U q){if(!q)return;auto&a=x[c];a[0][pi*64+w]|=bit(k);a[1][pi*64+w]|=bit(b);a[2][pi*64+b]|=bit(k);a[3][pi*64+w]|=q;a[4][pi*64+b]|=q;a[5][pi*64+k]|=q;}
};
using Support=SupportT<5>;using LossSupport=SupportT<1>;
// White legal destination sets; independent of WDL. Queen capture retained.
struct WhiteMoves { U km,bm,pm;bool check; };
inline WhiteMoves white_moves(int p,int b,int k,int w,int q){const auto&bb=BB();U W=bit(w),K=bit(k),B=bit(b),P=bit(p),Q=bit(q),o=W|K|B|P|Q;U km=bb.king[w]&~(B|P|K|bb.king[k]|bb.queen_attacks(q,B|P|K)),bm=bb.bishop_attacks(b,o)&~(W|P|K),pm=bb.pawn_att[WHITE][p]&Q;if(!(o&bit(p+8))){pm|=bit(p+8);if(p<16&&!(o&bit(p+16)))pm|=bit(p+16);}bool check=false;if(bb.is_diag(w,q)||bb.is_orth(w,q)){U l=bb.between[w][q];if(!(l&(P|K)))bm&=l|Q;if(!(l&(B|K)))pm&=l|Q;check=!(l&(P|B|K));}return {km,bm,pm,check};}
// Black legal destination sets, including B/P captures. King destinations remove
// the captured white attacker; bishop cannot attack its own square, pawn ditto.
struct BlackMoves {U km,qm;bool check;};
inline BlackMoves black_moves(int p,int b,int k,int w,int q){const auto&bb=BB();U W=bit(w),K=bit(k),B=bit(b),P=bit(p),Q=bit(q),o=W|K|B|P|Q,pa=bb.pawn_att[WHITE][p],ba=bb.bishop_attacks(b,W|P|Q);U km=bb.king[k]&~(W|Q|bb.king[w]|pa|ba); // pawn capture can uncover bishop ray: remove P for that destination (ray already includes P).
 U qm=bb.queen_attacks(q,o)&~(W|K);if(pa&K)qm&=P; // pawn check can only be captured by queen
 if(bb.is_diag(b,k)&&!(bb.between[b][k]&(P|W)))qm&=bb.between[b][k]|B; // even if Q currently pins itself on ray
 return {km,qm,bool((pa|ba)&K)};}
// Upper bound on White's WDL: if no legal boundary move and no legal quiet
// child in nonwin support, White loses (unless stalemated).
inline bool white_dead(const Support&s,int p,int b,int k,int w,int q){auto m=white_moves(p,b,k,w,q);U Q=bit(q);if(!(m.km|m.bm|m.pm))return m.check;if((m.km|m.bm|m.pm)&Q)return false;if(p>=48&&m.pm)return false;while(m.pm)if(s.maybe(pop_lsb(m.pm),b,k,w,q))return false;while(m.bm)if(s.maybe(p,pop_lsb(m.bm),k,w,q))return false;while(m.km)if(s.maybe(p,b,k,pop_lsb(m.km),q))return false;return true;}
// Only checking queen moves, no captures. A single dead child certifies a win.
inline bool checking_win(const Support&s,int p,int b,int k,int w,int q){const auto&bb=BB();U o=bit(p)|bit(b)|bit(k)|bit(w);auto m=black_moves(p,b,k,w,q);U qs=m.qm&~o&bb.queen_attacks(w,o);while(qs){int d=pop_lsb(qs);if(white_dead(s,p,b,k,w,d))return true;}return false;}
}
namespace syz::kbpq2 {
// Lower bound for White: only queen captures, promotions, and terminal draws.
// Callback accepts square coordinates, absent B/P/Q = -1; promotion 0=none,
// 1=queen, 2=rook, 3=bishop, 4=knight. Return child WDL (Black to move).
template<class Eval> inline int white_floor(int p,int b,int k,int w,int q,Eval&& eval,int target=2){auto m=white_moves(p,b,k,w,q);U Q=bit(q);if(!(m.km|m.bm|m.pm))return m.check?0:1;if(target==1&&((m.km|m.bm|m.pm)&Q))return 1;int best=0;if(m.km&Q){best=std::max(best,2-eval(p,b,k,q,-1,0));if(best>=target)return best;}if(m.bm&Q){best=std::max(best,2-eval(p,q,k,w,-1,0));if(best>=target)return best;}if(m.pm&Q){if(p<48){best=std::max(best,2-eval(q,b,k,w,-1,0));if(best>=target)return best;}else for(int a=1;a<=4;a++){best=std::max(best,2-eval(q,b,k,w,-1,a));if(best>=target)return best;}}
 if(p>=48&&(m.pm&bit(p+8)))for(int a=1;a<=4;a++){best=std::max(best,2-eval(p+8,b,k,w,q,a));if(best>=target)return best;}return best;}
// Upper bound on Black. Noncapture replies evaluated by white_floor; capture
// replies evaluated by exact lower class. Early exit if one reply is unproved.
template<class Lower,class Eval> inline int black_ceiling(int p,int b,int k,int w,int q,Lower&& lower,Eval&& eval,int target=1){auto m=black_moves(p,b,k,w,q);if(!(m.km|m.qm))return m.check?0:1;int worst=0;auto reply=[&](int pp,int bb,int kk,int qq){int f=(pp<0||bb<0)?lower(pp,bb,kk,w,qq):white_floor(pp,bb,kk,w,qq,eval,2-target);worst=std::max(worst,2-f);return worst<=target;};
 // Black queen evasions are often the refutation, visit first.
 while(m.qm){int d=pop_lsb(m.qm);if(!reply(d==p?-1:p,d==b?-1:b,k,d))return 2;}
 while(m.km){int d=pop_lsb(m.km);if(!reply(d==p?-1:p,d==b?-1:b,d,q))return 2;}return worst;}
}
namespace syz::kbpq2 {
// Maximum guaranteed Black value from material-reducing captures. No capture
// is represented by 0, which is also the lower bound if all captures lose.
template<class Lower> inline int capture_best(const BlackMoves&m,int p,int b,int k,int w,int q,Lower&& lower){int best=0;if(m.qm&bit(b)){best=std::max(best,2-lower(p,-1,k,w,b));if(best==2)return 2;}if(m.qm&bit(p)){best=std::max(best,2-lower(-1,b,k,w,p));if(best==2)return 2;}if(m.km&bit(b)){best=std::max(best,2-lower(p,-1,b,w,q));if(best==2)return 2;}if(m.km&bit(p)){best=std::max(best,2-lower(-1,b,p,w,q));if(best==2)return 2;}return best;}
inline bool proofmode(int cat,int p){return cat<2||(cat<4&&p<40);}
// Exact upper bound via boundary-only White reply policy. Restrict to legal
// queen/king noncaptures; material-reducing Black moves are already evaluated.
template<class Eval> inline int ceiling(const BlackMoves&m,int p,int b,int k,int w,int q,int cap,Eval&& eval){if(!(m.km|m.qm))return m.check?0:1;int worst=cap;U fixed=bit(p)|bit(b),qm=m.qm&~fixed,km=m.km&~fixed;int target=2-cap;while(qm){int d=pop_lsb(qm);worst=std::max(worst,2-white_floor(p,b,k,w,d,eval,target));if(worst==2)return 2;}while(km){int d=pop_lsb(km);worst=std::max(worst,2-white_floor(p,b,d,w,q,eval,target));if(worst==2)return 2;}return worst;}
}
namespace syz::kbpq2 {
// Refine the projection-only White-dead certificate. A material transition
// can be ruled out by an exact boundary probe, and every remaining quiet
// reply can be refuted by a winning Black capture even inside support.
template<class Lower,class Eval> inline bool white_dead2(const Support&s,int p,int b,int k,int w,int q,Lower&&lo,Eval&&ev){auto m=white_moves(p,b,k,w,q);U Q=bit(q);if(!(m.km|m.bm|m.pm))return m.check;if((m.km|m.bm|m.pm)&Q)return false;if(p>=48&&m.pm){for(int a=1;a<=4;a++)if(ev(p+8,b,k,w,q,a)<2)return false;m.pm=0;}
 auto refute=[&](int pp,int bb,int ww){if(!s.maybe(pp,bb,k,ww,q))return true;auto m=black_moves(pp,bb,k,ww,q);return capture_best(m,pp,bb,k,ww,q,lo)==2;};while(m.pm)if(!refute(pop_lsb(m.pm),b,w))return false;while(m.km)if(!refute(p,b,pop_lsb(m.km)))return false;while(m.bm)if(!refute(p,pop_lsb(m.bm),w))return false;return true;}
template<class Lower,class Eval> inline bool tactical_win(const Support&s,int p,int b,int k,int w,int q,Lower&&lo,Eval&&ev){const auto&bb=BB();U o=bit(p)|bit(b)|bit(k)|bit(w);auto m=black_moves(p,b,k,w,q);U quiet=m.qm&~o,qs=quiet&bb.queen_attacks(w,o);quiet&=~qs;while(qs){int d=pop_lsb(qs);if(white_dead2(s,p,b,k,w,d,lo,ev))return true;}
 if(p>=40){int d=p+8;if(quiet&bit(d)){quiet&=~bit(d);if(white_dead2(s,p,b,k,w,d,lo,ev))return true;}U ks=m.km&~o&(bb.king[p]|bb.king[d]|bit(d));while(ks){int d=pop_lsb(ks);if(white_dead2(s,p,b,d,w,q,lo,ev))return true;}
 // Remote interception: queen attacks the pawn or its next square.
 qs=quiet&(bb.queen_attacks(p,o)|bb.queen_attacks(d,o&~bit(p)));while(qs){int d=pop_lsb(qs);if(white_dead2(s,p,b,k,w,d,lo,ev))return true;}}
 return false;}
}

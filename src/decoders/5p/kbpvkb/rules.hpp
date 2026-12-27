#pragma once
#include "core/bitboards.hpp"
using namespace syz;
inline int col(int s){return (s^(s>>3))&1;}
inline uint64_t fix_legal(int p,int w,int b,int a,uint64_t legal){const auto&bb=BB();if((bb.pawn_att[WHITE][p]&bit(b))&&bb.is_diag(a,b)&&bb.aligned(a,b,p)&&!(bb.between[a][b]&(bit(p)|bit(w))))return legal&bb.between[a][b];return legal;}
// Capture pawn now, after which a white win in KBvKB requires the black king in a corner.
// Excluding corner cases makes this rule independent of any lower-table probe.
inline bool corner(int s){return (s&7)%7==0&&(s>>3)%7==0;}
inline bool ba(int s,int t,uint64_t occ){const auto&bb=BB();return bb.is_diag(s,t)&&!(bb.between[s][t]&occ);}
inline uint64_t pawn_capture_certificate(int p,int w,int b,int a){const auto&bb=BB();uint64_t W=bit(w),B=bit(b),A=bit(a),P=bit(p),o=W|B|A|P;uint64_t result=0;
// King captures pawn: must not step into white king or bishop attack with pawn removed.
if((bb.king[b]&P)&&!(bb.king[w]&P)&&!ba(a,p,W)&&!corner(p))result=~0ULL; // beware black bishop blocks attack: conservative
// Bishop captures pawn: no remaining white check on king after moving the bishop to pawn.
if(!corner(b)&&!ba(a,b,W|P))result|=bb.bishop_attacks(p,o);return result;}
inline uint64_t safe_capture_mask(int p,int w,int b,int a){return pawn_capture_certificate(p,w,b,a);}
// Empirically verified non-loss rules, on SDK locally legal BTM domain only.
// A protected king on the pawn file ahead, inaccessible to the attacker bishop.
// Black bishop is not presently attacked by king, pawn or bishop.
inline uint64_t king_block_mask(int p,int w,int b,int a){const auto&bb=BB();int prom=56+(p&7);bool rook=(p&7)==0&&col(a)!=col(prom)&&bb.chebyshev[b][prom]<=1;bool block=(b&7)==(p&7)&&b>p&&col(a)!=col(b);if(!rook&&!block)return 0;uint64_t occ=bit(w)|bit(b)|bit(a)|bit(p);return ~(bb.king[w]|bb.bishop_attacks(a,occ)|bb.pawn_att[WHITE][p]);}
// The defender bishop has an unblocked diagonal to the next pawn square,
// is not king-capturable, and has a safe waiting move along that diagonal.
// Check-free requirement: opposite bishop colors, so d cannot interpose on WB's ray.
inline uint64_t diagonal_shuffle_mask(int p,int w,int b,int a){const auto&bb=BB();int t=p+8;if(col(a)==col(t))return 0;uint64_t o=bit(w)|bit(b)|bit(a)|bit(p);if((bb.pawn_att[WHITE][p]&bit(b))||ba(a,b,o))return 0;uint64_t ray=bb.bishop_attacks(t,o)&~bb.king[w];uint64_t safe=ray&~(o|bb.pawn_att[WHITE][p]);uint64_t result=0;uint64_t x=safe;while(x){int d=pop_lsb(x);if(bb.bishop_attacks(d,o|bit(d))&safe&~bit(t))result|=bit(d);}return result;}
inline uint64_t certificate(int p,int w,int b,int a){return pawn_capture_certificate(p,w,b,a)|king_block_mask(p,w,b,a)|diagonal_shuffle_mask(p,w,b,a);}
// Runtime scalar equivalent. Check only when completed mask would predict loss.
inline bool certified(int p,int w,int b,int a,int d){
 const auto&bb=BB();uint64_t W=bit(w),B=bit(b),A=bit(a),P=bit(p),D=bit(d),o=W|B|A|P;
 if((bb.king[b]&P)&&!(bb.king[w]&P)&&!ba(a,p,W))return true;
 if(!corner(b)&&ba(d,p,o)&&!ba(a,b,W|P))return true;
 int prom=56+(p&7);bool rook=(p&7)==0&&col(a)!=col(prom)&&bb.chebyshev[b][prom]<=1;
 bool block=(b&7)==(p&7)&&b>p&&col(a)!=col(b);
 if((rook||block)&&!(bb.king[w]&D)&&!(bb.pawn_att[WHITE][p]&D)&&!ba(a,d,o))return true;
 int t=p+8;if(col(a)==col(t)||col(d)!=col(t)||(bb.king[w]&D)||!ba(d,t,o))return false;
 if((bb.pawn_att[WHITE][p]&B)||ba(a,b,o))return false;
 uint64_t safe=bb.bishop_attacks(t,o)&~(o|bb.king[w]|bb.pawn_att[WHITE][p]);
 return (bb.bishop_attacks(d,o|D)&safe&~bit(t))!=0;
}
// R2: first future square of the defender's bishop color (one or two advances).
// Safe ray vertices have a second reachable vertex, and for a reach certificate
// the actual destination is at Chebyshev distance >=3 from the attacking king.
// On advanced targets exclude pawn-discovered WB checks and pawn-push checks.
inline uint64_t reachable_diagonal_mask(int p,int w,int b,int a){
 const auto&bb=BB();uint64_t P=bit(p),W=bit(w),B=bit(b),o=P|W|B|bit(a);int t=p+8;if(col(a)==col(t))t+=8;if(t>=64)return 0;
 if((bb.pawn_att[WHITE][p]&B)||ba(a,b,o))return 0;
 uint64_t ray=bb.bishop_attacks(t,o)&~(o|bb.king[w]|bb.pawn_att[WHITE][p]);uint64_t result=0,x=ray;
 bool discover=bb.is_diag(a,b)&&(bb.between[a][b]&P)&&!(bb.between[a][b]&W);
 bool pushcheck=bb.pawn_att[WHITE][p+8]&B;
 bool can_reach=t<48||(!discover&&!pushcheck);
 bool second_hold=t==p+16&&(p<40||w/8<=p/8||bb.chebyshev[w][t]>=3);
 while(x){int z=pop_lsb(x);uint64_t moves=bb.bishop_attacks(z,o);if(!(moves&ray))continue;
  if(second_hold)result|=bit(z);
  if(can_reach&&bb.chebyshev[w][z]>=3)result|=moves;
 }
 return result;
}
inline bool reachable_diagonal(int p,int w,int b,int a,int d){
 const auto&bb=BB();int t=p+8;if(col(a)==col(t))t+=8;if(t>=64||col(d)!=col(t))return false;
 uint64_t P=bit(p),W=bit(w),B=bit(b),D=bit(d),o=P|W|B|bit(a);
 if((bb.pawn_att[WHITE][p]&B)||ba(a,b,o))return false;
 uint64_t ray=bb.bishop_attacks(t,o)&~(o|bb.king[w]|bb.pawn_att[WHITE][p]);
 bool second_hold=t==p+16&&(p<40||w/8<=p/8||bb.chebyshev[w][t]>=3);
 if(second_hold&&(ray&D)&&(bb.bishop_attacks(d,o)&ray))return true;
 if(t>=48){if((bb.is_diag(a,b)&&(bb.between[a][b]&P)&&!(bb.between[a][b]&W))||(bb.pawn_att[WHITE][p+8]&B))return false;}
 uint64_t x=bb.bishop_attacks(d,o)&ray;
 while(x){int z=pop_lsb(x);if(bb.chebyshev[w][z]>=3&&(bb.bishop_attacks(z,o)&ray))return true;}
 return false;
}
// Optional independent additional king-block certificate: bishop has a safe escape.
inline uint64_t block_escape_mask(int p,int w,int b,int a,uint64_t legal){const auto&bb=BB();int prom=56+(p&7);bool block=(b&7)==(p&7)&&b>p&&col(a)!=col(b);bool rook=(p&7)==0&&col(a)!=col(prom)&&bb.chebyshev[b][prom]<=1;if(!block&&!rook)return 0;uint64_t o=bit(w)|bit(b)|bit(a)|bit(p);if((bb.pawn_att[WHITE][p]&bit(b))||ba(a,b,o))return 0;uint64_t safe=~(o|bb.king[w]|bb.bishop_attacks(a,o)|bb.pawn_att[WHITE][p]);uint64_t out=0;while(legal){int d=pop_lsb(legal);if(bb.bishop_attacks(d,o)&safe)out|=bit(d);}return out;}
inline bool block_escape(int p,int w,int b,int a,int d){const auto&bb=BB();int prom=56+(p&7);bool block=(b&7)==(p&7)&&b>p&&col(a)!=col(b);bool rook=(p&7)==0&&col(a)!=col(prom)&&bb.chebyshev[b][prom]<=1;if(!block&&!rook)return false;uint64_t o=bit(w)|bit(b)|bit(a)|bit(p);if((bb.pawn_att[WHITE][p]&bit(b))||ba(a,b,o))return false;return (bb.bishop_attacks(d,o)&~(o|bb.king[w]|bb.bishop_attacks(a,o)|bb.pawn_att[WHITE][p]))!=0;}
// Rank-seven forced-promotion loss certificate (verified on the full domain).
// A defender bishop of the pawn's color cannot stop promotion by controlling
// its opposite-colored destination. Eliminate pawn capture, king occupation /
// capture of the destination, and checking/pinning moves against White's king.
inline uint64_t promotion_loss_mask(int p,int w,int b,int a){
 if(p<48)return 0;const auto&bb=BB();int t=p+8;if(w==t||b==t||a==t)return 0;
 uint64_t P=bit(p),T=bit(t),W=bit(w),B=bit(b),A=bit(a),o=P|W|B|A;
 uint64_t m=(col(p)?LIGHT_SQ_BB:DARK_SQ_BB)&~bb.bishop_attacks(p,o),out=0;
 bool pawn_safe=bb.chebyshev[b][p]>=2||(bb.king[w]&P);
 bool promo_safe=bb.chebyshev[b][t]>=3||(bb.king[w]&T);
 if(col(w)!=col(p)){
  if(pawn_safe&&promo_safe)out|=m;
  if(bb.chebyshev[b][p]>=2&&bb.chebyshev[b][t]>=2&&bb.chebyshev[b][a]>1&&ba(a,t,o))out|=m&~bb.bishop_attacks(a,o);
 }else if(!corner(w)&&bb.chebyshev[b][p]>=3&&bb.chebyshev[b][t]>=3){
  uint64_t pinray=bb.bishop_attacks(w,o&~P),disc=bb.bishop_attacks(w,o&~(P|B));uint64_t x=m&~disc&~o;
  while(x){int d=pop_lsb(x);if(!(bb.bishop_attacks(d,o)&~(W|B|P)&pinray))out|=bit(d);}
 }
 return out&~T;
}
inline bool promotion_loss(int p,int w,int b,int a,int d){
 if(p<48||col(p)!=col(d))return false;const auto&bb=BB();int t=p+8;if(w==t||b==t||a==t||d==t)return false;
 uint64_t P=bit(p),T=bit(t),W=bit(w),B=bit(b),A=bit(a),D=bit(d),o=P|W|B|A;
 if(ba(d,p,o))return false;
 if(col(w)!=col(p)){
  if((bb.chebyshev[b][p]>=2||(bb.king[w]&P))&&(bb.chebyshev[b][t]>=3||(bb.king[w]&T)))return true;
  return bb.chebyshev[b][p]>=2&&bb.chebyshev[b][t]>=2&&bb.chebyshev[b][a]>1&&ba(a,t,o)&&!ba(d,a,o);
 }
 if(corner(w)||bb.chebyshev[b][p]<3||bb.chebyshev[b][t]<3)return false;
 if(bb.bishop_attacks(w,o&~(P|B))&D)return false;
 return !(bb.bishop_attacks(d,o)&~(W|B|P)&bb.bishop_attacks(w,o&~P));
}

#pragma once
#include "rules.hpp"
// Candidate: move the defending king onto a square inaccessible to white bishop.
// The defending bishop must remain outside all immediate capture rays.
inline uint64_t king_reach_block_mask(int p,int w,int b,int a){
 const auto&bb=BB();uint64_t W=bit(w),B=bit(b),A=bit(a),P=bit(p),o=W|B|A|P;
 int prom=56+(p&7);uint64_t targets=bb.king[b]&~(W|A|P|bb.king[w]|bb.pawn_att[WHITE][p]);uint64_t out=0;
 while(targets){int z=pop_lsb(targets);bool block=(z&7)==(p&7)&&z>p&&col(z)!=col(a);bool rook=(p&7)==0&&col(a)!=col(prom)&&bb.chebyshev[z][prom]<=1;if(!block&&!rook)continue;
  uint64_t Z=bit(z),occ=W|Z|A|P;if(ba(a,z,W|P))continue;
  out|=~(occ|bb.king[w]|bb.bishop_attacks(a,occ)|bb.pawn_att[WHITE][p]);
 }return out&~(0xff818181818181ffULL & (col(a)?LIGHT_SQ_BB:DARK_SQ_BB));
}
inline bool king_reach_block(int p,int w,int b,int a,int d){
 if(col(a)==col(d)&&((d&7)==0||(d&7)==7||d<8||d>=56))return false;
 const auto&bb=BB();uint64_t W=bit(w),A=bit(a),P=bit(p),D=bit(d);
 if((bb.king[w]|bb.pawn_att[WHITE][p])&D)return false;
 int prom=56+(p&7);uint64_t targets=bb.king[b]&~(W|A|P|D|bb.king[w]|bb.pawn_att[WHITE][p]);
 while(targets){int z=pop_lsb(targets);bool block=(z&7)==(p&7)&&z>p&&col(z)!=col(a);bool rook=(p&7)==0&&col(a)!=col(prom)&&bb.chebyshev[z][prom]<=1;if(!block&&!rook)continue;
  if(!ba(a,z,W|P)&&!ba(a,d,W|P|bit(z)))return true;
 }return false;
}

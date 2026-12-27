#pragma once
#include "rules.hpp"
// White-to-move KPvKB after Black has captured the white bishop.
inline Position after_bishop_capture(int p,int w,int b,int d){Position s{};s.n_pieces=4;s.white_to_move=true;s.sq[0]=w;s.sq[1]=b;s.sq[2]=p;s.sq[3]=d;s.piece[0]=6;s.piece[1]=14;s.piece[2]=1;s.piece[3]=11;return s;}
inline uint64_t bishop_capture_nonloss_mask(int p,int w,int b,int a,const uint64_t* lower){const auto&bb=BB();uint64_t P=bit(p),W=bit(w),B=bit(b),A=bit(a),o=P|W|B|A,out=0;
 if(!(bb.pawn_att[WHITE][p]&B)&&(lower[w*64+b]&A))out|=bb.bishop_attacks(a,P|W|B);
 if((bb.king[b]&A)&&!((bb.king[w]|bb.pawn_att[WHITE][p])&A))out|=lower[w*64+a];
 return out;}
template<class Lower>inline bool bishop_capture_nonloss(int p,int w,int b,int a,int d,Lower&& lower){const auto&bb=BB();uint64_t P=bit(p),W=bit(w),B=bit(b),A=bit(a);if(col(a)==col(d)&&!(bb.pawn_att[WHITE][p]&B)&&ba(d,a,P|W|B)&&lower(after_bishop_capture(p,w,b,a))!=WDL_WIN)return true;
 if((bb.king[b]&A)&&!((bb.king[w]|bb.pawn_att[WHITE][p])&A)&&lower(after_bishop_capture(p,w,a,d))!=WDL_WIN)return true;return false;}

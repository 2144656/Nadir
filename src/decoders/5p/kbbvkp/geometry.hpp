#pragma once
#include "core/bitboards.hpp"
#include <algorithm>
namespace syz { namespace kbbvkp_geometry {
inline unsigned color(unsigned s){return (s^(s>>3))&1;}
inline unsigned square(unsigned i,unsigned c){return 2*i+(c^((i>>2)&1));}
// Cyclic coordinate alignment for *storage only*, not chess symmetry.
inline unsigned align(unsigned s,unsigned p,bool vertical=false){
 return ((vertical?(s&56)-(p&56):s&56)&56)|(((s&7)-(p&7))&7);
}
inline unsigned unalign(unsigned s,unsigned p,bool vertical=false){
 return ((vertical?(s&56)+(p&56):s&56)&56)|(((s&7)+(p&7))&7);
}
inline unsigned pair_index(unsigned a,unsigned b){if(a>b)std::swap(a,b);return a*(127-a)/2+b-a-1;}
inline unsigned pawn_index(unsigned p){return ((p>>3)-1)*4+(p&3);}
// Absolute color ordering for the original loss row index.
inline unsigned loss_index(int p,int w,int a,int b){unsigned ca=color(a),cb=color(b),type=ca==cb?1+ca:0;if(type?a>b:ca)std::swap(a,b);return (pawn_index(p)*3+type)*65536+w*1024+(a>>1)*32+(b>>1);}
// Opposite-colour role order: a = pawn-colour bishop, b = promotion-colour bishop.
inline void roles(int p,int&a,int&b){if(color(a)!=color(p))std::swap(a,b);}
// Opposite bishops. Independent pawn/bishop + king/other-bishop threat,
// or pawn check with no legal king step that protects the threatened bishop.
// The mask is a geometric forced-conversion certificate; nonwin is audited
// after the exact capture-win and loss layers are excluded.
inline uint64_t force_mask(int w,int a,int b,int p){
 const auto&bb=BB();uint64_t pa=bb.pawn_att[BLACK][p],wb=bit(w),ab=bit(a),bs=bit(b),occ=wb|ab|bs|bit(p),m=0;
 if((pa&ab)&&!(bb.king[w]&bs))m|=bb.king[b];
 if((pa&bs)&&!(bb.king[w]&ab))m|=bb.king[a];
 if(pa&wb){for(int s:{a,b}){uint64_t bad=bb.king[s],d=bb.king[w]&bb.king[s]&~(occ|pa);while(d&&bad){int t=pop_lsb(d);bad&=bb.king[t]|bit(t);}m|=bad;}}
 return m;
}
// 15 exact-row candidate functions. The leaf selects one only after an
// exhaustive cared-cell match. No function is presumed to decide WDL globally.
static constexpr unsigned nfeatures=15;
inline bool feature(unsigned t,int w,int k,int s,int f,int p,bool lower_loss){
 const auto&bb=BB();uint64_t wb=bit(w),kb=bit(k),sb=bit(s),fb=bit(f),pb=bit(p),occ=wb|kb|sb|fb|pb;
 uint64_t protect=bb.king[w],threat=bb.king[k]&~protect,pa=bb.pawn_att[BLACK][p];
 switch(t){
 case 0:return threat&sb;
 case 1:return protect&sb;
 case 2:return pa&sb;
 case 3:return bb.chebyshev[k][s]<=2;
 case 4:return bb.chebyshev[w][s]<=2;
 case 5:return bb.bishop_attacks(p,occ^sb)&sb;
 case 6:return bb.bishop_attacks(p-8,occ^sb)&sb;
 case 11:return s<8||s>=56||(s&7)==0||(s&7)==7;
 case 12:return lower_loss;
 case 13:return (threat|pa)&sb;
 case 14:return bb.chebyshev[p][s]<=2;
 default:break;
 }
 uint64_t moves=bb.bishop_attacks(s,occ)&~(wb|kb|fb|pb),safe=moves&~(threat|pa),base=occ^sb;
 if(t==7||t==8){uint64_t check=bb.bishop_attacks(k,base)&~base;return (t==7?moves:safe)&check;}
 if(t==9)return safe&(bb.bishop_attacks(p,base)&~base);
 return safe&((bb.bishop_attacks(p-8,base)&~base)|bit(p-8));
}
// All same-colour BTM mate states have one of these two corner geometries.
// For these geometries WK covers the opposite-colour exit and the pawn
// occupies the other exit; a checking bishop covers the remaining exit.
inline bool same_mate(int w,int k,int a,int b,int p){
 if(!((p==8&&k==0)||(p==48&&k==56)))return false;
 int wm=w^k;if(wm!=2&&wm!=10)return false;
 return BB().bishop_attacks(k,0)&(bit(a)|bit(b));
}
// Translated pawn-checkmate family plus two exceptional rank-four losses.
inline uint64_t late_loss(int p,int w,int a,int b){
 if(a>b)std::swap(a,b);
 if((p&7)==1&&w==p-9&&a==w-8&&b==w+8)return bit(w+2);
 if(p==24&&w==14){if(a==5&&b==7)return bit(27);if(a==7&&b==23)return bit(36);}
 return 0;
}
inline bool same_support(int p,int k,int a){return (p==8&&k==0&&color(a)==0)||(p==48&&(k==56||k==57)&&color(a)==1);}
// Rank-2 missed lower-projection losses all have WK in this support set.
// The sparse exact list still decides membership.
static constexpr uint64_t fn_wk=(1ULL<<0)|(1ULL<<1)|(1ULL<<2)|(1ULL<<3)|(1ULL<<4)|(1ULL<<14)|(1ULL<<15)|(1ULL<<21)|(1ULL<<22)|(1ULL<<30)|(1ULL<<31)|(1ULL<<39)|(1ULL<<43)|(1ULL<<51);
}}

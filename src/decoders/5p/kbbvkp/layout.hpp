#pragma once
#include "geometry.hpp"
namespace syz { namespace kbbvkp_geometry {
// A row is indexed by (pawn file, stationary coordinates). All cyclic
// shifts are storage permutations only. Axes W,K,A,B use relative pawn
// coordinates, A/B in pawn/promotion colour role order. In same-colour
// classes, A/B are sorted *after* cyclic alignment.
inline unsigned draw_index(unsigned pi,int w,int k,int a,int b,int which){
 const bool late=which==3;unsigned wt=align(w,(pi/4+1)*8+pi%4,late),kt=align(k,(pi/4+1)*8+pi%4,late),at=align(a,(pi/4+1)*8+pi%4,late)>>1,bt=align(b,(pi/4+1)*8+pi%4,late)>>1;
 if(which==0)return ((pi*32+(kt>>1))*32+bt)*64+wt;
 if(which==1)return ((pi*32+at)*32+(kt>>1))*64+wt;
 return (((pi-(late?8:4))*64+kt)*32+at)*64+wt;
}
inline unsigned draw_var(int p,int a,int b,int which){return align(which==0?a:b,p,which==3)>>1;}
inline uint64_t unalign_file_mask(uint64_t x,unsigned p){unsigned f=p&7;if(!f)return x;uint64_t low=0x0101010101010101ULL*((1u<<(8-f))-1);return ((x&low)<<f)|((x&~low)>>(8-f));}
inline unsigned loss_role(int p,int a,int b){return color(a)!=color(b)?0:color(a)==color(p)?1:2;}
inline void loss_coords(int p,int w,int k,int a,int b,unsigned &wt,unsigned &kt,unsigned &at,unsigned &bt){if(color(a)!=color(b))roles(p,a,b);wt=align(w,p);kt=align(k,p);at=align(a,p)>>1;bt=align(b,p)>>1;if(color(a)==color(b)&&at>bt)std::swap(at,bt);}
inline uint64_t rank3_opp_loss(int p,int w,int a,int b){if(a>b)std::swap(a,b);return p==17&&w==49&&a==31&&b==56?bit(37):0;}
// rank-3 same-colour pawn-colour bishops: the a3 cases have two adjacent
// intersections with the a1-h8 promotion diagonal, both controlled by BK.
// WK support sets were exhaustively audited; the two b3 cases are separate.
inline uint64_t rank3_same_pawn_loss(int p,int w,int a,int b){if(a>b)std::swap(a,b);if(p==16){
 if(a==6&&b==15){const uint64_t m=bit(4)|bit(5)|bit(7)|bit(13)|bit(32)|bit(40)|bit(48)|bit(56);if(m&bit(w))return bit(28)|bit(35);}
 if(a==48&&b==57){const uint64_t m=bit(4)|bit(5)|bit(6)|bit(7)|bit(32)|bit(40)|bit(41)|bit(48)|bit(56);if(m&bit(w))return bit(28)|bit(35);}
 if((a==22&&b==31&&w==13)||(a==50&&b==59&&w==41))return bit(37)|bit(44);
 }else if(p==17&&w==49){if(a==40&&b==56)return bit(27);if(a==56&&b==58)return bit(36);}return 0;}
}}

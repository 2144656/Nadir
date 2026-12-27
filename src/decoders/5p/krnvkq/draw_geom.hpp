#pragma once
#include "geom.hpp"
namespace syz { namespace krnvkq_detail {
// Black-to-move masks: the queen's square is the varying coordinate.
struct DrawGeometry {
 uint64_t care, r,n,v,h;
 DrawGeometry(int w,int b,int wr,int wn){const auto&bb=BB();uint64_t occ=bit(w)|bit(b)|bit(wr)|bit(wn);care=~occ&~bb.queen_attacks(w,occ);r=bb.queen_attacks(wr,occ);n=bb.queen_attacks(wn,occ);v=bb.rook_attacks(wr,occ)|bb.knight[wn]|(bb.king[w]&~bb.king[b]);h=(bb.knight[wn]&bit(b))?~0ULL:((bb.rook_attacks(wr,occ)&bit(b))?~bb.between[wr][b]:0);}
 uint64_t base(unsigned id,uint64_t t,uint64_t t2)const{uint64_t x=0;switch(id&15){case 1:x=~0ULL;break;case 2:x=r;break;case 3:x=n;break;case 4:x=~r;break;case 5:x=~n;break;case 6:x=~(r|n);break;case 7:x=v;break;case 8:x=h;break;case 9:x=t;break;case 10:x=t2;break;case 11:x=t|h;break;case 12:x=t&~h;break;case 13:x=t&~r;break;case 14:x=t&~n;break;case 15:x=t|v;break;}return x&care;}
};
}}
namespace syz { namespace krnvkq_detail {
constexpr auto near_masks(){std::array<std::array<uint64_t,64>,4> a{};for(int d=1;d<=3;d++)for(int s=0;s<64;s++)for(int z=0;z<64;z++){int x=(s&7)-(z&7),y=(s>>3)-(z>>3);if(x>=-d&&x<=d&&y>=-d&&y<=d)a[d][s]|=1ULL<<z;}return a;}
inline constexpr auto NEAR=near_masks();
struct KingGeometry{
 uint64_t care,far2,far3,far4,fw,fr,fn,h;
 KingGeometry(int w,int q,int r,int n){const auto&bb=BB();uint64_t occ=bit(w)|bit(q)|bit(r)|bit(n);care=~occ&~bb.king[w];if(bb.queen_attacks(q,occ)&bit(w))care&=bb.between[q][w];if((w&7)==(w>>3)&&(r&7)==(r>>3)&&(n&7)==(n>>3))care&=0x80c0e0f0f8fcfeffULL; // replaced below with canonical half
 far2=~(NEAR[1][w]|NEAR[1][r]|NEAR[1][n]);far3=~(NEAR[2][w]|NEAR[2][r]|NEAR[2][n]);far4=~(NEAR[3][w]|NEAR[3][r]|NEAR[3][n]);fw=~NEAR[2][w];fr=~NEAR[2][r];fn=~NEAR[2][n];h=bb.rook_attacks(r,occ)|bb.knight[n];}
 uint64_t base(unsigned id,uint64_t t,uint64_t t2)const{uint64_t x=0;switch(id&15){case 1:x=~0ULL;break;case 2:x=far3;break;case 3:x=far4;break;case 4:x=fw;break;case 5:x=fr;break;case 6:x=fn;break;case 7:x=far2;break;case 8:x=h;break;case 9:x=t;break;case 10:x=t2;break;case 11:x=t|far3;break;case 12:x=t&far2;break;case 13:x=t&~h;break;case 14:x=t|h;break;case 15:x=t&far4;break;}return x&care;}
};
}}

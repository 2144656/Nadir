#pragma once
#include "core/bitboards.hpp"
#include <array>
namespace geo {
using namespace syz;using U=uint64_t;
constexpr U marker=0xffffffffffff0000ULL;
// Board regions defined by the four stationary pieces. A code denotes a
// Boolean formula over these regions, not a literal rook-placement mask.
// Directional, distance, and tactical regions. All 100 primitives are
// deterministic functions of the four stationary squares; no learned tables.
constexpr unsigned N=100,S=2*N;
inline U spread(U x){U h=x|((x&~FILE_A_BB)>>1)|((x&~FILE_H_BB)<<1);return h|(h<<8)|(h>>8);}
inline U knight_union(U x){U y=0;while(x)y|=BB().knight[pop_lsb(x)];return y;}
inline U fork_region(int n,int t,U allow){return knight_union(BB().knight[n]&BB().knight[t]&allow);}
inline U primitive(unsigned c,int p,int k,int n,int w){
 const auto&b=BB();U occ=bit(p)|bit(k)|bit(n)|bit(w);auto rank=[](int s){return 255ULL<<(s&56);};auto file=[](int s){return FILE_A_BB<<(s&7);};U front=~(bit((p&56)+7)-1|bit((p&56)+7));
 if(c>=40&&c<56){int q[4]={p,k,n,w};int a=q[(c-40)/4],d=(c-40)%4;U m=0;switch(d){case 0:for(int j=(a&7)+1;j<8;j++)m|=FILE_A_BB<<j;return m;case 1:for(int j=0;j<(a&7);j++)m|=FILE_A_BB<<j;return m;case 2:return ~((bit((a&56)+7)-1)|bit((a&56)+7));case 3:return bit(a&56)-1;} }
 if(c>=56&&c<72){int q[4]={p,k,n,w};int a=q[(c-56)/4],d=(c-56)%4;if(d==3)return knight_union(b.knight[a]);U x=bit(a);for(int j=0;j<d+2;j++)x=spread(x);return x;}
 if(c>=72&&c<88){int q[4]={p,k,n,w};int a=q[(c-72)/4];constexpr RayDir ds[4]={RAY_NE,RAY_NW,RAY_SE,RAY_SW};return b.ray[ds[(c-72)%4]][a];}
 U allow=~(occ|b.king[w]|b.pawn_att[WHITE][p]);
 if(c>=88){switch(c){case 88:return fork_region(n,p,~U(0));case 89:return fork_region(n,p,allow);case 90:return fork_region(n,w,~U(0));case 91:return fork_region(n,w,allow);case 92:return fork_region(n,p+8,~U(0));case 93:return fork_region(n,p+8,allow);case 94:return fork_region(n,56+(p&7),~U(0));case 95:return fork_region(n,56+(p&7),allow);case 96:return b.rook_attacks(p,occ)|b.pawn_att[WHITE][p];case 97:return b.king[p]|b.pawn_att[WHITE][p]|bit(p+8);case 98:return b.knight[n]|knight_union(b.knight[n]&allow);case 99:return (b.same_sq_color(n,0)?DARK_SQ_BB:LIGHT_SQ_BB);default:return 0;}}
 switch(c){
 case 0:return ~U(0);case 1:return b.knight[n];case 2:return b.king[k];case 3:return b.king[w];case 4:return b.rook_attacks(n,occ);case 5:return b.rook_attacks(p,occ);case 6:return b.rook_attacks(w,occ);case 7:return file(p);case 8:return rank(p);case 9:return file(k);case 10:return rank(k);case 11:return file(n);case 12:return rank(n);case 13:return file(w);case 14:return rank(w);case 15:return front;case 16:return file(p)&front;case 17:return file(p)&~(front|rank(p));case 18:return b.knight[n]|b.king[k];case 19:return b.knight[n]|b.king[k]|b.king[w];case 20:return b.rook_attacks(n,occ)|b.rook_attacks(p,occ);case 21:return b.rook_attacks(n,occ)|b.rook_attacks(w,occ);case 22:return file(p)|rank(p);case 23:return file(k)|rank(k);case 24:return file(n)|rank(n);case 25:return file(w)|rank(w);case 26:return b.king[p];case 27:return b.king[n];case 28:return b.pawn_att[WHITE][p];case 29:return FILE_A_BB|FILE_H_BB|RANK_1_BB|RANK_8_BB;case 30:return b.rook_attacks(k,occ);case 31:return b.between[p][k];case 32:return b.between[p][n];case 33:return b.between[k][n];case 34:return b.between[w][p];case 35:return b.between[w][n];case 36:return b.ray[RAY_N][p];case 37:return b.ray[RAY_S][p];case 38:return b.ray[RAY_N][n];case 39:return b.ray[RAY_S][n];default:return 0;}}
inline U mask(unsigned c,int p,int k,int n,int w){auto a=[&](unsigned x){return primitive(x/2,p,k,n,w)^(x&1?~U(0):0);};if(c<S)return a(c);c-=S;return a(c/S)&a(c%S);}
inline int match(U one,U zero,int p,int k,int n,int w){U a[S];for(unsigned i=0;i<N;i++){a[2*i]=primitive(i,p,k,n,w);a[2*i+1]=~a[2*i];}unsigned good[S],ng=0;for(unsigned i=0;i<S;i++)if(!(one&~a[i])){if(!(zero&a[i]))return i;good[ng++]=i;}for(unsigned i=0;i<ng;i++)for(unsigned j=i+1;j<ng;j++)if(!(zero&a[good[i]]&a[good[j]]))return S+good[i]*S+good[j];return -1;}
}

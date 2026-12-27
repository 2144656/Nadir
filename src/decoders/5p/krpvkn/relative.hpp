#pragma once
#include "core/bitboards.hpp"
namespace relative {
using namespace syz;using U=uint64_t;
// Relative toroidal coordinates are a bijection of the 64 rook-square labels,
// not a claimed symmetry of the chess game. Reflections orient the anchor
// toward a second stationary piece before reducing each coordinate modulo 8.
struct Map {int anchor,fx,fy,trans;};
inline Map make(int mode,int p,int k,int n,int w){int a=0,b=0;if(mode==0)return {0,0,0,0};switch(mode){case 1:a=n;break;case 2:a=p;break;case 3:a=k;break;case 4:a=w;break;case 5:a=n;b=k;break;case 6:a=n;b=p;break;case 7:a=p;b=n;break;case 8:a=k;b=n;break;default:a=n;break;}if(mode<=4)return {a,0,0,0};int dx=(b&7)-(a&7),dy=(b>>3)-(a>>3);return {a,dx<0,dy<0,abs(dx)<abs(dy)};}
inline int square(Map m,int r){int x=((r&7)-(m.anchor&7))&7,y=((r>>3)-(m.anchor>>3))&7;if(m.fx)x=(-x)&7;if(m.fy)y=(-y)&7;if(m.trans)std::swap(x,y);return x+8*y;}
inline U transform(Map m,U x){U y=0;while(x)y|=bit(square(m,pop_lsb(x)));return y;}
}

#pragma once
#include "pawn_net.hpp"
namespace syz::kbn_net {
// From the exact KBvKP/KNvKP providers: White WTM wins require normalized BK
// in {a1,a2,a8}. This is a finite lower-table theorem, not a general assertion
// that a lone minor cannot mate against a pawn.
inline bool lower_nonwin(int w,int k,int m,int p,bool bishop,const DecoderSpec* bl,const DecoderSpec* nl){
 int ck=k^((p&4)?7:0);if(ck!=0&&ck!=8&&ck!=56)return true;
 Position s;s.n_pieces=4;s.white_to_move=true;s.piece[0]=6;s.piece[1]=14;s.piece[2]=bishop?3:2;s.piece[3]=9;s.sq[0]=w;s.sq[1]=k;s.sq[2]=m;s.sq[3]=p;
 return (bishop?bl:nl)->eval(nullptr,&s)!=2;
}
inline bool dual_after(const Geo&g,const DecoderSpec* bl,const DecoderSpec* nl){
 const auto&t=BB();int w=g.w,k=g.k,b=g.b,n=g.n,p=g.p;U wk=bit(w),bk=bit(k),wb=bit(b),wn=bit(n),pp=bit(p),occ=wk|bk|wb|wn|pp;
 U na=t.knight[n],ba=t.bishop_attacks(b,occ^bk),pa=t.pawn_att[BLACK][p];
 U km=t.king[k]&~(t.king[w]|wk|pp|na|ba);
 if((km&wb)&&lower_nonwin(w,b,n,p,false,bl,nl))return true;
 if((km&wn)&&lower_nonwin(w,n,b,p,true,bl,nl))return true;
 if(p>=16){
  if((pa&wb)&&!(na&bk)&&lower_nonwin(w,k,n,b,false,bl,nl))return true;
  if((pa&wn)&&!(t.bishop_attacks(b,occ^pp)&bk)&&lower_nonwin(w,k,b,n,true,bl,nl))return true;
 }
 // Stalemate can prove nonwin even without capture. If there is any legal
 // king move, or a pawn move, it is not stalemate.
 if(km||((na|ba)&bk))return false;
 if(!(occ&bit(p-8)))return false; // outside check a push is legal
 return !(pa&(wb|wn));
}
inline bool dual(const Geo&g,const DecoderSpec* lower,const DecoderSpec* bl,const DecoderSpec* nl){
 const auto&t=BB();int w=g.w,k=g.k,b=g.b,n=g.n,p=g.p;U wk=bit(w),bk=bit(k),wb=bit(b),wn=bit(n),pp=bit(p),occ=wk|bk|wb|wn|pp;
 U pa=t.pawn_att[BLACK][p],ka=t.king[w],na=t.knight[n],ba=t.bishop_attacks(b,occ);
 // Cheap gate: attack proximity in initial geometry, plus remote corner traps.
 if(!((t.king[k]|pa)&(wb|wn)) && !(t.chebyshev[k][n]<=2 && t.chebyshev[k][b]<=2) && !(t.king[k]&bit(p)))return false;
 if(cap(g,true,lower))return false;
 U km=ka&~(occ|t.king[k]|pa),nm=na&~occ,bm=ba&~occ;
 // Try to refute using escape of an attacked minor first.
 if((t.king[k]|pa)&wn){while(nm){int d=pop_lsb(nm);if(!dual_after({w,k,b,d,p},bl,nl))return false;}}
 if((t.king[k]|pa)&wb){while(bm){int d=pop_lsb(bm);if(!dual_after({w,k,d,n,p},bl,nl))return false;}}
 while(km){int d=pop_lsb(km);if(!dual_after({d,k,b,n,p},bl,nl))return false;}
 while(nm){int d=pop_lsb(nm);if(!dual_after({w,k,b,d,p},bl,nl))return false;}
 while(bm){int d=pop_lsb(bm);if(!dual_after({w,k,d,n,p},bl,nl))return false;}
 return true;
}
}

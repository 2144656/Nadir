#pragma once
#include "pawn_net.hpp"
namespace syz::kbn_net {
// After a quiet White move, does the geometrically safe Q promotion fail?
inline bool promo_escape(const Geo&g){
 const auto&t=BB();int w=g.w,k=g.k,b=g.b,n=g.n,p=g.p,q=p-8;U wk=bit(w),bk=bit(k),wb=bit(b),wn=bit(n),qq=bit(q),occ=wk|bk|wb|wn;
 if((occ&qq)||(t.knight[n]&bk))return true;
 U ba=t.bishop_attacks(b,occ|qq);
 return (ba&(bk|qq))||(t.knight[n]&qq)||((t.king[w]&qq)&&!(t.king[k]&qq));
}
// Prediction only: every legal White move admits an immediately noncapturable queen promotion.
// This is not itself a WDL proof; residual mismatches must be encoded.
inline bool promotion_loss(const Geo&g){
 const auto&t=BB();int w=g.w,k=g.k,b=g.b,n=g.n,p=g.p,q=p-8;U wk=bit(w),bk=bit(k),wb=bit(b),wn=bit(n),pp=bit(p),qq=bit(q),occ=wk|bk|wb|wn|pp;
 U ka=t.king[w],na=t.knight[n],ba=t.bishop_attacks(b,occ);
 if(((ka&~t.king[k])|na|ba)&pp)return false;
 // Current queen occupancy/control/check that can be preserved by a quiet move.
 U km=ka&~(occ|t.king[k]|t.pawn_att[BLACK][p]),nm=na&~occ,bm=ba&~occ;
 if(!(km|nm|bm))return false;
 // Quick reject when promotion square is occupied by BK, or current stationary piece attacks Q.
 if(q==k)return false;
 // Restrict to geometric preimage of escape when stationary pieces don't suffice.
 // Bishop can reveal attacks by king or knight moving off the diagonal.
 U occq=(occ^pp)|qq;
 U bq=t.bishop_attacks(b,occq);
 if(!(na&(bk|qq))&&!(bq&(bk|qq))&&q!=b&&q!=n){
  km&=qq|(t.king[q]&~t.king[k])|t.between[b][q]|t.between[b][k];
 }
 if(!(bq&(bk|qq))&&!((ka&qq)&&!(t.king[k]&qq))&&q!=w&&q!=b){
  nm&=qq|t.knight[k]|t.knight[q]|t.between[b][q]|t.between[b][k];
 }
 if(!(na&(bk|qq))&&!((ka&qq)&&!(t.king[k]&qq))&&q!=w&&q!=n){
  bm&=qq|t.bishop_attacks(k,0)|t.bishop_attacks(q,0);
 }
 while(km){int d=pop_lsb(km);if(promo_escape({d,k,b,n,p}))return false;}
 while(nm){int d=pop_lsb(nm);if(promo_escape({w,k,b,d,p}))return false;}
 while(bm){int d=pop_lsb(bm);if(promo_escape({w,k,d,n,p}))return false;}
 return true;
}
}

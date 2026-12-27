#pragma once
#include "pawn_net.hpp"
namespace syz::kbn_net {
struct EscapeMoves {U k,n,b;};
// For each moving white piece, compute the exact preimage of "push to q
// unavailable or immediate recapture possible" among quiet destinations.
// q is rank one, p rank two. This is a theorem about local geometry, not WDL.
inline EscapeMoves promotion_pullback(const Geo&g,U km,U nm,U bm){
 const auto&t=BB();int w=g.w,k=g.k,b=g.b,n=g.n,q=g.p-8;
 U wk=bit(w),bk=bit(k),wb=bit(b),wn=bit(n),qq=bit(q);
 if(k==q)return {km,nm,bm};
 U na=t.knight[n],kc=(t.king[k]&qq)?0:t.king[q];bool ns=bool(na&(bk|qq)),ks=bool(kc&wk);
 // Removing the moving blocker makes a bishop ray possible; its destination
 // must not re-enter that ray's strictly intermediate squares.
 U bq=t.between[b][q],bkpath=t.between[b][k];
 bool qdiag=t.is_diag(b,q),kdiag=t.is_diag(b,k);
 U ke=qq|kc,ne=qq|t.knight[q]|t.knight[k];
 if(ns||q==b||q==n)ke=~U(0);
 else {if(qdiag&&!(bq&(bk|wn)))ke|=~bq;if(kdiag&&!(bkpath&(wn|qq)))ke|=~bkpath;}
 if(ks||q==b||q==w)ne=~U(0);
 else {if(qdiag&&!(bq&(bk|wk)))ne|=~bq;if(kdiag&&!(bkpath&(wk|qq)))ne|=~bkpath;}
 U be=(ns||ks||q==w||q==n)?~U(0):qq|t.bishop_attacks(q,wk|wn|bk)|t.bishop_attacks(k,wk|wn|qq);
 return {km&ke,nm&ne,bm&be};
}
// Exact for the geometric safe-promotion predicate, not chess WDL.
inline bool pullback_loss(const Geo&g){
 const auto&t=BB();int w=g.w,k=g.k,b=g.b,n=g.n,p=g.p;
 U pp=bit(p),occ=bit(w)|bit(k)|bit(b)|bit(n)|pp;
 U ka=t.king[w],na=t.knight[n],ba=t.bishop_attacks(b,occ);
 if(((ka&~t.king[k])|na|ba)&pp)return false;
 U km=ka&~(occ|t.king[k]|t.pawn_att[BLACK][p]),nm=na&~occ,bm=ba&~occ;
 if(!(km|nm|bm))return false;
 auto e=promotion_pullback(g,km,nm,bm);return !(e.k|e.n|e.b);
}
// Reverse quantification over the whole legal black-king destination set.
// The result contains precisely the candidates satisfying pullback_loss.
inline U delay_loss_kings(const Geo&g,U K){
 const auto&t=BB();int w=g.w,b=g.b,n=g.n,p=g.p,q=p-8;
 U wk=bit(w),wb=bit(b),wn=bit(n),pp=bit(p),qq=bit(q),fixed=wk|wb|wn|pp;
 K&=~qq;if(!K)return 0;
 U na=t.knight[n],ba=t.bishop_attacks(b,fixed);
 // A legal black king cannot interpose on an unobstructed bishop ray.
 if((na|ba)&pp)return 0;
 if(t.king[w]&pp)K&=t.king[p];
 if(!K)return 0;
 U nm=na&~fixed,bm=ba&~fixed,km=t.king[w]&~(fixed|t.pawn_att[BLACK][p]);
 U seen=0;auto examine=[&](int W,int B,int N,U blocked){
  U legal=K&~blocked;if(!legal)return;
  seen|=legal;U bad=0;U a=t.knight[N];
  if(W==q||B==q||N==q||(a&qq))bad=legal;
  else {
   U ray=t.bishop_attacks(B,bit(W)|bit(N)|qq);
   if(ray&qq)bad=legal;
   else {bad=legal&(a|ray);if(t.king[W]&qq)bad|=legal&~t.king[q];}
  }
  K&=~bad;
 };
 // Stationary queen control is best tested by moving the other minor.
 while(nm&&K){int d=pop_lsb(nm);examine(w,b,d,bit(d));}
 while(bm&&K){int d=pop_lsb(bm);examine(w,d,n,t.between[b][d]|bit(d));}
 while(km&&K){int d=pop_lsb(km);examine(d,b,n,t.king[d]|bit(d));}
 return K&seen;
}
}

#pragma once
#include "race3.hpp"
#include "promotion_pullback.hpp"
namespace syz::kbn_net {
// Fast approximate terminal-game evaluation. Promotions to Q are evaluated
// by their immediate recapture payoff (exact KBNvK when recaptured), not
// their full KBNvKQ value. A surviving Q is predicted to win. This is an
// empirical predictor, NOT a WDL bound; all residual errors are stored.
struct FastTerminal {
 const DecoderSpec *lower,*bl,*nl;
 inline uint8_t cap_value(const Geo&g,int target)const{
  const auto&t=BB();int w=g.w,k=g.k,b=g.b,n=g.n;U qq=bit(target),occ=bit(w)|bit(k)|bit(b)|bit(n)|qq;
  bool kw=(t.king[w]&qq)&&!(t.king[k]&qq),kn=t.knight[n]&qq,bi=t.is_diag(b,target)&&!(t.between[b][target]&occ);
  if(!(kw||kn||bi))return 0;
  Position s;s.n_pieces=4;s.white_to_move=false;s.piece[0]=6;s.piece[1]=14;s.piece[2]=3;s.piece[3]=2;s.sq[0]=w;s.sq[1]=k;s.sq[2]=b;s.sq[3]=n;
  if(kw){s.sq[0]=target;if(lower->eval(nullptr,&s)==0)return 2;s.sq[0]=w;}
  if(kn){s.sq[3]=target;if(lower->eval(nullptr,&s)==0)return 2;s.sq[3]=n;}
  if(bi){s.sq[2]=target;if(lower->eval(nullptr,&s)==0)return 2;}
  return 1;
 }
 inline uint8_t lone(int w,int k,int m,int p,bool bishop)const{
  Position s;s.n_pieces=4;s.white_to_move=true;s.piece[0]=6;s.piece[1]=14;s.piece[2]=bishop?3:2;s.piece[3]=9;s.sq[0]=w;s.sq[1]=k;s.sq[2]=m;s.sq[3]=p;
  return (bishop?bl:nl)->eval(nullptr,&s);
 }
 inline uint8_t reply(const Geo&g,int mode)const{
  const auto&t=BB();int w=g.w,k=g.k,b=g.b,n=g.n,p=g.p,q=p-8;
  U wk=bit(w),bk=bit(k),wb=bit(b),wn=bit(n),pp=bit(p),qq=bit(q),occ=wk|bk|wb|wn|pp;
  U na=t.knight[n],ba=t.bishop_attacks(b,occ^bk),pa=t.pawn_att[BLACK][p];
  U km=t.king[k]&~(t.king[w]|wk|pp|na|ba);bool check=(na|ba)&bk;
  uint8_t best=2;
  // First look at a legal pawn push. An immediate queen recapture has
  // the exact KBNvK payoff; otherwise predict loss, with corrections.
  if(!(na&bk)&&!(occ&qq)&&!(t.bishop_attacks(b,(occ^pp)|qq)&bk)){
   if(p<16){best=cap_value(g,q);if(!best)return 0;}
   else if(mode){if(!(t.pawn_att[BLACK][q]&wk)){
     if(mode==1){if(promotion_loss({w,k,b,n,q}))return 0;}
     else {best=bound({w,k,b,n,q},0);if(!best)return 0;}
   }}
  }
  // King captures lead to exact pawnful 4-piece providers.
  if(km&wb){best=std::min(best,lone(w,b,n,p,false));if(!best)return 0;}
  if(km&wn){best=std::min(best,lone(w,n,b,p,true));if(!best)return 0;}
  U pc=pa&(wb|wn);
  while(pc){int d=pop_lsb(pc);bool cb=d==b;if(cb?(na&bk):(t.bishop_attacks(b,occ^pp)&bk))continue;
   if(p>=16)best=std::min(best,lone(w,k,cb?n:b,d,!cb));
   else { // Capture-promotion leaves a lone minor; a Q recapture draws.
    U a=(t.king[w]&~t.king[k])|(cb?t.knight[n]:t.bishop_attacks(b,occ^pp^wn));
    best=std::min(best,uint8_t((a&bit(d))?1:0));
   }
   if(!best)return 0;
  }
  if(!check&&!km&&(occ&qq)&&!(pa&(wb|wn)))return 1;
  return best;
 }
 inline uint8_t bound(const Geo&g,int mode=0)const{
  const auto&t=BB();int w=g.w,k=g.k,b=g.b,n=g.n,p=g.p,q=p-8;
  U occ=bit(w)|bit(k)|bit(b)|bit(n)|bit(p),pp=bit(p);
  U ka=t.king[w],na=t.knight[n],ba=t.bishop_attacks(b,occ);
  uint8_t best=cap_value(g,p);if(best==2)return 2;
  U km=ka&~(occ|t.king[k]|t.pawn_att[BLACK][p]),nm=na&~occ,bm=ba&~occ;
  if(!(km|nm|bm)&&!best)return 1;
  if(p<16){auto e=promotion_pullback(g,km,nm,bm);km=e.k;nm=e.n;bm=e.b;if(!(km|nm|bm))return best;}
  U ks=km&(t.king[q]|bit(q)|t.between[b][q]|t.between[b][k]);
  U ns=nm&(t.knight[q]|bit(q)|t.knight[k]|t.between[b][q]|t.between[b][k]);
  U bs=bm&(t.bishop_attacks(q,0)|t.bishop_attacks(k,0)|bit(q));
  km^=ks;nm^=ns;bm^=bs;
  while(ks){int d=pop_lsb(ks);best=std::max(best,reply({d,k,b,n,p},mode));if(best==2)return 2;}
  while(ns){int d=pop_lsb(ns);best=std::max(best,reply({w,k,b,d,p},mode));if(best==2)return 2;}
  while(bs){int d=pop_lsb(bs);best=std::max(best,reply({w,k,d,n,p},mode));if(best==2)return 2;}
  while(km){int d=pop_lsb(km);best=std::max(best,reply({d,k,b,n,p},mode));if(best==2)return 2;}
  while(nm){int d=pop_lsb(nm);best=std::max(best,reply({w,k,b,d,p},mode));if(best==2)return 2;}
  while(bm){int d=pop_lsb(bm);best=std::max(best,reply({w,k,d,n,p},mode));if(best==2)return 2;}
  return best;
 }
};
}

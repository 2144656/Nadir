#pragma once
#include "fast_terminal.hpp"
namespace syz::kbn_net {
// Predictor: Black may delay the promotion by a single legal king move.
// The following White position is scored by the closed-form promotion
// pullback, not by recursive table probing. It is a surrogate, not WDL proof.
inline uint8_t delayed_reply(const Geo&g,const FastTerminal&f,int mode){
 auto v=f.reply(g,0);if(!v)return 0;
 const auto&t=BB();int w=g.w,k=g.k,b=g.b,n=g.n,p=g.p,q=p-8;
 U wk=bit(w),bk=bit(k),wb=bit(b),wn=bit(n),pp=bit(p),occ=wk|bk|wb|wn|pp;
 U km=t.king[k]&~(t.king[w]|occ|t.knight[n]|t.bishop_attacks(b,occ^bk));
 // Ignore remote king retreats. Only a move exerting influence on the
 // pawn, its promotion square, or an actual white minor is sampled.
 U critical=t.king[p]|t.king[q]|t.king[b]|t.king[n];
 if(mode==0||mode==2||mode==4)km&=critical;
 if(mode>=2){if(delay_loss_kings(g,km))return 0;
  if(mode>=4&&v==2){ // Only pursue an additional draw if no loss was found.
   while(km){int d=pop_lsb(km);auto r=f.bound({w,d,b,n,p});if(r<2)return r;}
  }
  return v;
 }
 while(km){int d=pop_lsb(km);Geo h{w,d,b,n,p};if(pullback_loss(h))return 0;}
 return v;
}
inline uint8_t second_wave(const Geo&g,const FastTerminal&f,int mode=0){
 const auto&t=BB();int w=g.w,k=g.k,b=g.b,n=g.n,p=g.p,q=p-8;
 U occ=bit(w)|bit(k)|bit(b)|bit(n)|bit(p);
 uint8_t best=f.cap_value(g,p);if(best==2)return 2;
 U km=t.king[w]&~(occ|t.king[k]|t.pawn_att[BLACK][p]),nm=t.knight[n]&~occ,bm=t.bishop_attacks(b,occ)&~occ;
 if(!(km|nm|bm)&&!best)return 1;
 auto e=promotion_pullback(g,km,nm,bm);km=e.k;nm=e.n;bm=e.b;
 // Every excluded destination already has an immediate safe promotion.
 // Evaluate escapes with a useful capture threat before other escapes.
 U ks=km&(t.king[p]|bit(q)),ns=nm&(t.knight[p]|bit(q)|t.knight[k]),bs=bm&(t.bishop_attacks(p,0)|bit(q)|t.bishop_attacks(k,0));
 km^=ks;nm^=ns;bm^=bs;
 while(ks){int d=pop_lsb(ks);best=std::max(best,delayed_reply({d,k,b,n,p},f,mode));if(best==2)return 2;}
 while(ns){int d=pop_lsb(ns);best=std::max(best,delayed_reply({w,k,b,d,p},f,mode));if(best==2)return 2;}
 while(bs){int d=pop_lsb(bs);best=std::max(best,delayed_reply({w,k,d,n,p},f,mode));if(best==2)return 2;}
 while(km){int d=pop_lsb(km);best=std::max(best,delayed_reply({d,k,b,n,p},f,mode));if(best==2)return 2;}
 while(nm){int d=pop_lsb(nm);best=std::max(best,delayed_reply({w,k,b,d,p},f,mode));if(best==2)return 2;}
 while(bm){int d=pop_lsb(bm);best=std::max(best,delayed_reply({w,k,d,n,p},f,mode));if(best==2)return 2;}
 return best;
}
}

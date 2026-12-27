#pragma once
#include "promotion.hpp"
namespace syz::kbn_net {
// Geometric nonwin prediction, not a WDL proof.
inline bool capture_threat(const Geo& g){
 const auto&t=BB(); int w=g.w,k=g.k,b=g.b,n=g.n,p=g.p;
 U wk=bit(w),bk=bit(k),wb=bit(b),wn=bit(n),pp=bit(p),occ=wk|bk|wb|wn|pp;
 U na=t.knight[n],ba=t.bishop_attacks(b,occ^bk);
 U km=t.king[k]&~(t.king[w]|wk|pp|na|ba);
 if(km&(wb|wn))return true;
 U pa=t.pawn_att[BLACK][p];
 if((pa&wb)&&!(na&bk))return true;
 if((pa&wn)&&!(t.bishop_attacks(b,occ^pp)&bk))return true;
 return false;
}
inline bool race_reply(const Geo&g, bool captures){
 if(captures&&capture_threat(g))return true;
 if(g.p<16)return !promo_escape(g);
 const auto&t=BB();int w=g.w,k=g.k,b=g.b,n=g.n,p=g.p,q=p-8;
 U occ=bit(w)|bit(k)|bit(b)|bit(n),qq=bit(q),bk=bit(k);
 if((occ&qq)||(t.knight[n]&bk)||(t.bishop_attacks(b,occ|qq)&bk))return false;
 if(t.pawn_att[BLACK][q]&bit(w))return false;
 return promotion_loss({w,k,b,n,q});
}
inline bool race_nonwin(const Geo&g,bool captures=true){
 const auto&t=BB();int w=g.w,k=g.k,b=g.b,n=g.n,p=g.p;
 U occ=bit(w)|bit(k)|bit(b)|bit(n)|bit(p),pp=bit(p);
 U ka=t.king[w],na=t.knight[n],ba=t.bishop_attacks(b,occ);
 if(((ka&~t.king[k])|na|ba)&pp)return false;
 U km=ka&~(occ|t.king[k]|t.pawn_att[BLACK][p]),nm=na&~occ,bm=ba&~occ;
 if(!(km|nm|bm))return false;
 int q=p-8;
 U ks=km&(t.king[q]|bit(q)|t.between[b][q]|t.between[b][k]);
 U ns=nm&(t.knight[q]|bit(q)|t.knight[k]|t.between[b][q]|t.between[b][k]);
 U bs=bm&(t.bishop_attacks(q,0)|t.bishop_attacks(k,0)|bit(q));
 km^=ks;nm^=ns;bm^=bs;
 while(ks){int d=pop_lsb(ks);if(!race_reply({d,k,b,n,p},captures))return false;}
 while(ns){int d=pop_lsb(ns);if(!race_reply({w,k,b,d,p},captures))return false;}
 while(bs){int d=pop_lsb(bs);if(!race_reply({w,k,d,n,p},captures))return false;}
 while(km){int d=pop_lsb(km);if(!race_reply({d,k,b,n,p},captures))return false;}
 while(nm){int d=pop_lsb(nm);if(!race_reply({w,k,b,d,p},captures))return false;}
 while(bm){int d=pop_lsb(bm);if(!race_reply({w,k,d,n,p},captures))return false;}
 return true;
}
}

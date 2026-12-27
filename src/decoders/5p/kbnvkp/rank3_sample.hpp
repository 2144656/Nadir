#pragma once
#include "fast_terminal.hpp"
#include "geo_patterns.hpp"
namespace syz::kbn_net {
// Rank-three pawn race predictor. Every candidate quiet White move is
// considered for geometric escape from the terminal response. Among the
// remaining candidates, query actual rank-two WDL only at the most promising
// interception geometries. This truncated max/min is a predictor, not proof.
// K controls the number of rank-two children consulted.
template<class Lookup> inline uint8_t rank3_sample(const Geo&g,const FastTerminal& f,Lookup lookup,int K){
 const auto&t=BB();int w=g.w,k=g.k,b=g.b,n=g.n,p=g.p,q=p-8,r=p-16;
 U pp=bit(p),wk=bit(w),bk=bit(k),wb=bit(b),wn=bit(n),occ=wk|bk|wb|wn|pp;
 U ka=t.king[w],na=t.knight[n],ba=t.bishop_attacks(b,occ);
 uint8_t bestval=f.cap_value(g,p);if(bestval==2)return 2;
 U km=ka&~(occ|t.king[k]|t.pawn_att[BLACK][p]),nm=na&~occ,bm=ba&~occ;
 struct Candidate{Geo h;int score;};Candidate best[6];int count=0;if(!(km|nm|bm)&&!bestval)return 1;
 auto examine=[&](Geo h){
  // A legal capture into a nonwinning lower table covers this White move.
  uint8_t v=f.reply(h,0);if(v<2){bestval=std::max(bestval,v);return true;}
  U ow=bit(h.w),ob=bit(h.b),on=bit(h.n),o=ow|ob|on|bk|bit(q);
  if(h.w==q||h.b==q||h.n==q||k==q)return false;
  if((t.knight[h.n]&bk)||(t.bishop_attacks(h.b,o)&bk))return false;
  // Checked rank-two positions are not used in this predictor.
  if(t.pawn_att[BLACK][q]&ow)return false;
  h.p=q;
  uint8_t capture=f.cap_value(h,q);if(capture==2)return false;
  U a=t.bishop_attacks(h.b,o),kn=t.knight[h.n],kw=t.king[h.w];
  // Prefer a move that creates an immediate recapture/draw, attacks or
  // occupies the promotion square, or moves the king into the race cone.
  int score=64*(capture==1)+32*((a|kn|(kw&~t.king[k]))&bit(r)?1:0)
      +32*(h.w==r||h.b==r||h.n==r)+12*(t.chebyshev[h.w][q]<=2)
      +8*(t.knight[h.n]&t.knight[q]?1:0)+8*(t.knight[h.n]&t.knight[r]?1:0)
      +6*(t.is_diag(h.b,q)||t.is_diag(h.b,r))-2*t.chebyshev[h.w][q]
      -3*(t.chebyshev[k][h.b]<=2)-3*(t.chebyshev[k][h.n]<=2);
  int i=count;while(i>0&&score>best[i-1].score){if(i<K)best[i]=best[i-1];--i;}if(i<K)best[i]={h,score};if(count<K)count++;
  return true;
 };
 // Check or blockade moves are tried first, then all remaining moves.
 U ks=km&(t.king[q]|bit(q)|t.between[b][q]|t.between[b][k]);
 U ns=nm&(t.knight[q]|bit(q)|t.knight[k]|t.between[b][q]|t.between[b][k]);
 U bs=bm&(t.bishop_attacks(q,0)|t.bishop_attacks(k,0)|bit(q));
 km^=ks;nm^=ns;bm^=bs;
 while(ks){int d=pop_lsb(ks);if(!examine({d,k,b,n,p}))return 2;}
 while(ns){int d=pop_lsb(ns);if(!examine({w,k,b,d,p}))return 2;}
 while(bs){int d=pop_lsb(bs);if(!examine({w,k,d,n,p}))return 2;}
 while(km){int d=pop_lsb(km);if(!examine({d,k,b,n,p}))return 2;}
 while(nm){int d=pop_lsb(nm);if(!examine({w,k,b,d,p}))return 2;}
 while(bm){int d=pop_lsb(bm);if(!examine({w,k,d,n,p}))return 2;}
 for(int i=0;i<count;i++){bestval=std::max(bestval,lookup(best[i].h));if(bestval==2)return 2;}
 return bestval;
}
}

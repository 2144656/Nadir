#pragma once
#include "race3.hpp"
#include "core/lookahead.hpp"
namespace syz::kbn_net {
struct Terminal {
 const EndgameRegistry* reg;
 const EndgameRegistry::Entry *lower,*bl,*nl,*prom[4],*self;
 explicit Terminal(const EndgameRegistry& r):reg(&r),lower(r.find("KBNvK")),bl(r.find("KBvKP")),nl(r.find("KNvKP")),prom{r.find("KBNvKQ"),r.find("KBNvKR"),r.find("KBNvKB"),r.find("KBNvKN")},self(r.find("KBNvKP")){}
 static Position pos(const Geo&g,bool turn){Position s;s.n_pieces=5;s.white_to_move=turn;s.piece[0]=6;s.piece[1]=14;s.piece[2]=3;s.piece[3]=2;s.piece[4]=9;s.sq[0]=g.w;s.sq[1]=g.k;s.sq[2]=g.b;s.sq[3]=g.n;s.sq[4]=g.p;return s;}
 // Upper bound on White WDL, after a quiet White move. We permit a
 // Black move into a prior material, or a rank-3 push into rank 2.
 // A value of 2 means no useful upper bound, NOT a White win.
 inline uint8_t reply(const Geo&g,bool use_push,bool* moved=nullptr)const{
  const auto&t=BB();int w=g.w,k=g.k,b=g.b,n=g.n,p=g.p;
  U wk=bit(w),bk=bit(k),wb=bit(b),wn=bit(n),pp=bit(p),occ=wk|bk|wb|wn|pp;
  U na=t.knight[n],ba=t.bishop_attacks(b,occ^bk),pa=t.pawn_att[BLACK][p];
  U km=t.king[k]&~(t.king[w]|wk|pp|na|ba);bool check=(na|ba)&bk;
  uint8_t best=2;
  auto s=pos(g,true);
  if(!(na&bk)&&!(occ&bit(p-8))&&!(t.bishop_attacks(b,(occ^pp)|bit(p-8))&bk)){
   if(p<16){if(moved)*moved=true;s.sq[4]=p-8;for(int i=0;i<4;i++){s.piece[4]=13-i;uint8_t v=EndgameRegistry::eval_direct(*prom[i],s);best=std::min(best,v);if(!best)return 0;}s.sq[4]=p;s.piece[4]=9;}
   else if(use_push){if(moved)*moved=true;s.sq[4]=p-8;best=EndgameRegistry::eval_direct(*self,s);if(!best)return 0;s.sq[4]=p;}
  }
  if(km&wb){if(moved)*moved=true;Position c=s;c.n_pieces=4;c.sq[1]=b;c.sq[2]=n;c.sq[3]=p;c.piece[2]=2;c.piece[3]=9;best=std::min(best,EndgameRegistry::eval_direct(*nl,c));if(!best)return 0;}
  if(km&wn){if(moved)*moved=true;Position c=s;c.n_pieces=4;c.sq[1]=n;c.sq[3]=p;c.piece[3]=9;best=std::min(best,EndgameRegistry::eval_direct(*bl,c));if(!best)return 0;}
  U pc=pa&(wb|wn);
  while(pc){int d=pop_lsb(pc);bool cb=d==b;if(cb?(na&bk):(t.bishop_attacks(b,occ^pp)&bk))continue;
   if(moved)*moved=true;Position c=s;c.n_pieces=4;c.sq[2]=cb?n:b;c.piece[2]=cb?2:3;c.sq[3]=d;c.piece[3]=9;
   if(p>=16)best=std::min(best,EndgameRegistry::eval_direct(cb?*nl:*bl,c));
   else for(int i=0;i<4;i++){c.piece[3]=13-i;best=std::min(best,reg->eval_subposition(c));if(!best)return 0;}
   if(!best)return 0;
  }
  if(!moved&&!check&&!km&&(occ&bit(p-8))&&!(pa&(wb|wn)))return 1;
  return best;
 }
 inline uint8_t bound(const Geo&g,bool use_push)const{
  const auto&t=BB();int w=g.w,k=g.k,b=g.b,n=g.n,p=g.p;
  U occ=bit(w)|bit(k)|bit(b)|bit(n)|bit(p),pp=bit(p);
  U ka=t.king[w],na=t.knight[n],ba=t.bishop_attacks(b,occ);
  uint8_t best=0;
  auto s=pos(g,false);s.n_pieces=4;
  if((ka&~t.king[k])&pp){s.sq[0]=p;best=2-EndgameRegistry::eval_direct(*lower,s);if(best==2)return 2;s.sq[0]=w;}
  if(na&pp){s.sq[3]=p;best=std::max(best,uint8_t(2-EndgameRegistry::eval_direct(*lower,s)));if(best==2)return 2;s.sq[3]=n;}
  if(ba&pp){s.sq[2]=p;best=std::max(best,uint8_t(2-EndgameRegistry::eval_direct(*lower,s)));if(best==2)return 2;}
  U km=ka&~(occ|t.king[k]|t.pawn_att[BLACK][p]),nm=na&~occ,bm=ba&~occ;
  if(!(km|nm|bm)&&!best)return 1; // White stalemate in quiet state
  // Refuting the strategy quickly: attack the advance square or give check first.
  int q=p-8;U ks=km&(t.king[q]|bit(q)|t.between[b][q]|t.between[b][k]);
  U ns=nm&(t.knight[q]|bit(q)|t.knight[k]|t.between[b][q]|t.between[b][k]);
  U bs=bm&(t.bishop_attacks(q,0)|t.bishop_attacks(k,0)|bit(q));
  km^=ks;nm^=ns;bm^=bs;
  while(ks){int d=pop_lsb(ks);best=std::max(best,reply({d,k,b,n,p},use_push));if(best==2)return 2;}
  while(ns){int d=pop_lsb(ns);best=std::max(best,reply({w,k,b,d,p},use_push));if(best==2)return 2;}
  while(bs){int d=pop_lsb(bs);best=std::max(best,reply({w,k,d,n,p},use_push));if(best==2)return 2;}
  while(km){int d=pop_lsb(km);best=std::max(best,reply({d,k,b,n,p},use_push));if(best==2)return 2;}
  while(nm){int d=pop_lsb(nm);best=std::max(best,reply({w,k,b,d,p},use_push));if(best==2)return 2;}
  while(bm){int d=pop_lsb(bm);best=std::max(best,reply({w,k,d,n,p},use_push));if(best==2)return 2;}
  return best;
 }
};
}

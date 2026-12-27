#pragma once
#include "cert.hpp"
namespace knpq {
// Exact black move geometry: the only White attacks are static leapers and pawn.
// A Black king move is legal iff its destination is outside those attack masks;
// after capture, remove the captured attack source (it cannot attack itself).
// Queen moves are legal only when Black is not checked, or when capturing the
// sole checker. No interposition can stop a knight or pawn check.
template<class Sub> int black_upper_fast(const Position&s,const Sub&sub){
 const auto&a=BB();int w=s.sq[0],b=s.sq[1],n=s.sq[2],p=s.sq[3],q=s.sq[4];uint64_t wb=bit(w),bb=bit(b),nb=bit(n),pb=bit(p),qb=bit(q),occ=wb|bb|nb|pb|qb;uint64_t att=a.king[w]|a.knight[n]|a.pawn_att[WHITE][p];bool ck=att&bb;
 // For a nonpromotion pawn, a quiet king evasion that leaves Q unattacked
 // immediately refutes the boundary certificate, without probing a subtable.
 uint64_t km=a.king[b]&~(att|qb|wb);uint64_t quiet=km&~(nb|pb);
 if(p<48&&!(att&qb)&&quiet)return 2;
 Position c=s;c.white_to_move=true;int mn=2,count=0;
 auto emit=[&](int slot,int t){count++;c=s;c.white_to_move=true;c.sq[slot]=t;int v;if(t==n||t==p){int cap=t==n?2:3;for(int i=cap;i+1<c.n_pieces;i++){c.sq[i]=c.sq[i+1];c.piece[i]=c.piece[i+1];}--c.n_pieces;normalize_piece_order(c);v=sub(c);}else v=white_boundary(c,sub);if(v<mn)mn=v;return mn!=0;};
 // Captures are the likely refutations. Capturing a checker also ends check.
 uint64_t qm=a.queen_attacks(q,occ)&~(bb|wb);if(ck){uint64_t ch=0;if(a.knight[n]&bb)ch|=nb;if(a.pawn_att[WHITE][p]&bb)ch|=pb;qm&=ch;}
 uint64_t caps=qm&(nb|pb);while(caps){int t=pop_lsb(caps);qm^=bit(t);if(!emit(4,t))return 2;}
 caps=km&(nb|pb);while(caps){int t=pop_lsb(caps);if(!emit(1,t))return 2;}
 // Try checking queen moves before quiet ones; a check prevents ordinary promotion.
 uint64_t checks=qm&a.queen_attacks(w,occ^qb);while(checks){int t=pop_lsb(checks);qm^=bit(t);if(!emit(4,t))return 2;}
 while(quiet)if(!emit(1,pop_lsb(quiet)))return 2;
 while(qm)if(!emit(4,pop_lsb(qm)))return 2;
 return count?2-mn:ck?0:1;
}
}

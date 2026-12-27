#pragma once
#include "kppvkq_capture.hpp"
namespace syz::kppq_r3 {
// Given a fixed WK, BK and two pawns, the set of queen locations at which
// White has a legal immediate capture of the queen or quiet promotion.
// Queen rays are computed with the queen deleted. Each candidate queen square
// is then attacked iff it lies on a ray. This simultaneously checks every
// possible destination of a quiet queen move, with no per-destination search.
inline uint64_t reply_support(int w,int k,int a,int b){
 const auto& bb=BB();uint64_t occ=bit(w)|bit(k)|bit(a)|bit(b);
 uint64_t u=(bb.king[w]&~bb.king[k])|bb.pawn_att[WHITE][a]|bb.pawn_att[WHITE][b];
 for(int s:{a,b})if(s>=48){int t=s+8;if(!(occ&bit(t)))u|=~(bb.queen_attacks(w,(occ^bit(s))|bit(t))|bit(t));}
 return u;
}
// Sufficient white nonloss, using only legal captures of the opposing queen
// or exact queen promotions (no underpromotion, no ordinary moves).
inline bool white_nonloss(int w,int k,int a,int b,int q,const kppq_r2::CheckProviders& d,const EndgameRegistry::Entry& queen){
 const auto& bb=BB();uint64_t occ=bit(w)|bit(k)|bit(a)|bit(b)|bit(q);
 if(((bb.king[w]&~bb.king[k])|bb.pawn_att[WHITE][a]|bb.pawn_att[WHITE][b])&bit(q))if(d.capture_queen(w,k,a,b,q)>=1)return true;
 Position c{};c.n_pieces=5;c.white_to_move=false;c.sq[0]=w;c.sq[1]=k;c.sq[4]=q;c.piece[0]=6;c.piece[1]=14;c.piece[2]=5;c.piece[3]=1;c.piece[4]=13;
 for(int s:{a,b})if(s>=48){int t=s+8;if(occ&bit(t))continue;if(bb.queen_attacks(w,(occ^bit(s))|bit(t))&bit(q))continue;c.sq[2]=t;c.sq[3]=s==a?b:a;if(EndgameRegistry::eval_direct(queen,c)<=1)return true;}
 return false;
}
// If a pawn capture draws, Black has a lower bound DRAW. If every quiet
// black reply admits a white nonloss certificate, the upper bound is DRAW.
// All black captures are already <= DRAW, by the exact capture bound.
inline bool king_gate(const Position& p){
 const auto& bb=BB();int a=p.sq[2],b=p.sq[3],w=p.sq[0],k=p.sq[1];
 if(std::max(a,b)<48)return false;
 const auto m=bb.king[k]&~bb.king[w];
 return ((m&bit(a))&&!(bb.pawn_att[WHITE][b]&bit(a)))||((m&bit(b))&&!(bb.pawn_att[WHITE][a]&bit(b)));
}
inline bool drawing_escape(const Position& p,const kppq_r2::CheckProviders& d,const EndgameRegistry::Entry& queen){
 const auto& bb=BB();int w=p.sq[0],k=p.sq[1],a=p.sq[2],b=p.sq[3],q=p.sq[4];
 if(!king_gate(p))return false;
 uint64_t pa=bb.pawn_att[WHITE][a]|bb.pawn_att[WHITE][b],occ=bit(w)|bit(k)|bit(a)|bit(b)|bit(q);
 uint64_t km=bb.king[k]&~(occ|bb.king[w]|pa),qm=(pa&bit(k))?0:bb.queen_attacks(q,occ)&~occ;
 // Fast simultaneous geometric necessity, prior to any provider probes.
 if(qm&~reply_support(w,k,a,b))return false;
 auto tmp=km;while(tmp){int x=pop_lsb(tmp);if(!(reply_support(w,x,a,b)&bit(q)))return false;}
 // Exact drawing capture is required. A winning capture defeats the proof.
 if(capture_bound(p,d)!=1)return false;
 while(km){int x=pop_lsb(km);if(!white_nonloss(w,x,a,b,q,d,queen))return false;}
 // Check candidates closest to a direct checking ray first.
 auto checks=qm&bb.queen_attacks(w,occ^bit(q));
 while(checks){int x=pop_lsb(checks);qm&=~bit(x);if(!white_nonloss(w,k,a,b,x,d,queen))return false;}
 while(qm){int x=pop_lsb(qm);if(!white_nonloss(w,k,a,b,x,d,queen))return false;}
 return true;
}
}

#pragma once
#include "krpvkq_rules.hpp"
namespace syz::krpvkq_detail {
// Enumerate exactly the legal evasions of a checked white king. The
// predicate consumes the resulting Black-to-move position.  If no move
// exists, checkmate vacuously proves the universal predicate.
template<class F> inline bool all_white_evasions(const Position& p,F&& accept){
 const auto& bb=BB();int w=p.sq[0],k=p.sq[1],r=p.sq[2],a=p.sq[3],q=p.sq[4];
 uint64_t wb=bit(w),kb=bit(k),rb=bit(r),ab=bit(a),qb=bit(q),occ=wb|kb|rb|ab|qb;
 uint64_t qa=bb.queen_attacks(q,occ^wb);if(!(qa&wb))return false;
 uint64_t b=bb.between[q][w]|qb;
 uint64_t km=bb.king[w]&~(kb|rb|ab|bb.king[k])&(~qa|qb);
 uint64_t rm=bb.rook_attacks(r,occ)&~(wb|kb|ab)&b;
 uint64_t pm=bb.pawn_att[WHITE][a]&qb;
 if(!(occ&bit(a+8))){pm|=bit(a+8);if(a<16&&!(occ&bit(a+16)))pm|=bit(a+16);}pm&=b;
 Position c=p;c.white_to_move=false;
 for(int i:{0,2,3}){uint64_t m=i==0?km:i==2?rm:pm;while(m){int d=pop_lsb(m);c.sq[i]=d;c.n_pieces=d==q?4:5;
  if(i==3&&a>=48){for(auto pt:{PT_QUEEN,PT_ROOK,PT_BISHOP,PT_KNIGHT}){Position t=c;t.piece[3]=pt;normalize_piece_order(t);if(!accept(t,true))return false;}}
  else if(!accept(c,d==q))return false;
  c.sq[i]=p.sq[i];c.n_pieces=5;
 }}return true;
}
// New: universal conversion after any legal check evasion, including
// rook/pawn interpositions and promotions. Exact conversion leaves.
template<unsigned Need,class Eval> inline bool check_conversion(const Position& p,Eval&& leaf){
 return all_white_evasions(p,[&](const Position& c,bool conversion){if(conversion){if constexpr(Need==WDL_WIN){if(c.n_pieces==4)return false;}return leaf(c)>=Need;}return black_capture_bound(c,leaf)>=Need;});
}
inline uint64_t checking_destinations(const Position& p){
 const auto&bb=BB();int w=p.sq[0],k=p.sq[1],r=p.sq[2],a=p.sq[3],q=p.sq[4];uint64_t occ=bit(w)|bit(k)|bit(r)|bit(a);
 if(bb.pawn_att[WHITE][a]&bit(k))return 0;
 uint64_t d=bb.queen_attacks(w,occ)&bb.queen_attacks(q,occ)&~occ;
 if(bb.rook_attacks(r,occ)&bit(k))d&=bb.between[r][k];
 return d;
}
template<unsigned Need,class Eval> inline bool black_check_conversion(const Position& p,Eval&& leaf){
 uint64_t d=checking_destinations(p);Position t=p;t.white_to_move=true;
 while(d){t.sq[4]=pop_lsb(d);if(check_conversion<Need>(t,leaf))return true;}return false;
}
// New: exact two-check recurrence. Return to the *entire* root position,
// or take a conversion known not to lose. Every legal evasion is covered.
template<class Eval> inline bool cycle_from_check(const Position& root,const Position& check,Eval&& leaf){
 const auto&bb=BB();int w=root.sq[0],q=root.sq[4];
 return all_white_evasions(check,[&](const Position& c,bool conv){
  if(conv)return leaf(c)>=WDL_DRAW;
  if(black_capture_bound(c,leaf)>=WDL_DRAW)return true;
  if(c.sq[2]!=root.sq[2]||c.sq[3]!=root.sq[3])return false;
  if(!(checking_destinations(c)&bit(q)))return false;
  Position back=c;back.sq[4]=q;back.white_to_move=true;
  return all_white_evasions(back,[&](const Position& t,bool conversion){if(conversion)return leaf(t)>=WDL_DRAW;if(t.sq[0]==w&&t.sq[2]==root.sq[2]&&t.sq[3]==root.sq[3])return true;return black_capture_bound(t,leaf)>=WDL_DRAW;});
 });
}
template<class Eval> inline bool black_cycle(const Position& p,Eval&& leaf){
 uint64_t d=checking_destinations(p);Position t=p;t.white_to_move=true;
 while(d){t.sq[4]=pop_lsb(d);if(cycle_from_check(p,t,leaf))return true;}return false;
}
}

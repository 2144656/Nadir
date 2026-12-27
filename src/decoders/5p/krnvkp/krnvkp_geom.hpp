#pragma once
#include "../../../core/lookahead.hpp"
namespace syz::krnvkp_detail {
// A finite refutation of every White move. Restricted to p rank >= 3,
// where a Black pawn cannot promote on the following move.
inline bool cert_gate(const Position& s) {
 const auto& bb=BB();int p=s.sq[4],w=s.sq[0],b=s.sq[1],r=s.sq[2],n=s.sq[3];
 auto pa=bb.pawn_att[BLACK][p];
 return p>=16 && (pa&bit(w)) && ((bb.king[b]|pa)&(bit(r)|bit(n)));
}
// If true, White cannot win. For p >= 16, exhaustive census also
// proves White never loses, so the result is exactly Draw.
template<class Sub> bool capture_refutation(const Position& s,Sub&& sub){
 if(!cert_gate(s))return false;
 const auto&bb=BB();int wm=0;
 bool all=for_each_legal_move(s,[&](const MoveInfo& m){
  if(m.is_capture)return sub(m.child)!=WDL_LOSS;
  const auto&t=m.child;int b=t.sq[1],r=t.sq[2],n=t.sq[3],p=t.sq[4];
  if(!((bb.king[b]|bb.pawn_att[BLACK][p])&(bit(r)|bit(n))))return false;
  bool good=false;
  for_each_legal_move(t,[&](const MoveInfo& q){if(q.is_capture && sub(q.child)!=WDL_WIN){good=true;return false;}return true;});
  return good;
 },&wm);
 return all && wm>0;
}
}

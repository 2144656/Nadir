#pragma once
#include "../../../core/lookahead.hpp"
namespace syz { namespace bnresearch {
// Only capture moves, using the same post-move king-safety test as the SDK.
template<class F> bool captures(const Position& p,F&& cb){
 const auto& bb=BB(); const Color side=p.white_to_move?WHITE:BLACK;
 uint64_t occ=0,enemy=0;
 for(int i=0;i<5;i++){occ|=bit(p.sq[i]);if(i>=2&&piece_color(p.piece[i])!=side)enemy|=bit(p.sq[i]);}
 for(int i=0;i<5;i++)if(piece_color(p.piece[i])==side){
  uint64_t m=bb.piece_attacks(p.piece[i],p.sq[i],occ)&enemy;
  while(m){int dst=pop_lsb(m);int j=2;while(p.sq[j]!=dst)++j;
   Position q=p;q.sq[i]=dst;for(int k=j+1;k<5;k++){q.sq[k-1]=q.sq[k];q.piece[k-1]=q.piece[k];}--q.n_pieces;q.white_to_move=!p.white_to_move;
   if(detail::king_safe_after_move(q,side,occ^bit(p.sq[i]))&&!cb(q))return false;
  }
 }return true;
}
template<class Eval> bool cap_win(const Position& p,Eval&& eval){
 return !captures(p,[&](const Position& q){return eval(q)!=WDL_LOSS;});
}
// All legal replies allow a winning conversion on the next turn, or themselves convert to a loss.
// Mate is accepted; stalemate is excluded. Exact sufficient condition for a loss.
template<class Eval> bool loss2(const Position& p,Eval&& eval){
 int count=0;bool all=for_each_legal_move<true>(p,[&](const MoveInfo& m){return m.is_capture?eval(m.child)==WDL_WIN:cap_win(m.child,eval);},&count);
 return all&&(count||BB().in_check(p,p.white_to_move?WHITE:BLACK));
}
// Empirically complete gate for this particular depth-two certificate, not for losses generally.
inline bool tactical_gate(const Position& p){
 const auto& bb=BB();int w=p.sq[0],k=p.sq[1],b=p.sq[2],n=p.sq[3],r=p.sq[4];
 uint64_t occ=bit(w)|bit(k)|bit(b)|bit(n)|bit(r);
 if(p.white_to_move)return (bb.rook_attacks(r,occ)&(bit(w)|bit(b)|bit(n)))||(bb.king[k]&(bit(b)|bit(n)));
 return ((bb.knight[n]|bb.bishop_attacks(b,occ))&(bit(k)|bit(r)))||(bb.king[w]&bit(r));
}
}}

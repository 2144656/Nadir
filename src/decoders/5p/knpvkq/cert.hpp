#pragma once
#include "core/lookahead.hpp"
namespace knpq {
using namespace syz;
// Lower bound for White: only material-changing moves, no target table access.
template<class Sub> int white_boundary(const Position& s, const Sub& sub,bool* hasmove=nullptr){
 const auto &a=BB();int w=s.sq[0],b=s.sq[1],n=s.sq[2],p=s.sq[3],q=s.sq[4];
 int best=0;uint64_t qb=bit(q); bool promo=(p>>3)==6;
 auto emit=[&](Position c){if(hasmove)*hasmove=true;c.white_to_move=false;normalize_piece_order(c);int v=2-sub(c);if(v>best)best=v;return best==2;};
 if((a.king[w]&qb)&&!(a.king[b]&qb)){Position c=s;c.n_pieces=4;c.sq[0]=q;if(emit(c))return 2;}
 if(a.knight[n]&qb){Position c=s;c.n_pieces=4;c.sq[2]=q;if(emit(c))return 2;}
 if(a.pawn_att[WHITE][p]&qb){Position c=s;c.n_pieces=4;c.sq[3]=q;if(!promo){if(emit(c))return 2;}else for(int pt=5;pt>=2;--pt){c.piece[3]=make_piece(WHITE,(PieceType)pt);if(emit(c))return 2;}}
 if(promo){int t=p+8;uint64_t occ=bit(w)|bit(b)|bit(n)|qb;if(!(occ&bit(t))&&!(a.queen_attacks(q,occ|bit(t))&bit(w))){Position c=s;c.sq[3]=t;for(int pt=5;pt>=2;--pt){c.piece[3]=make_piece(WHITE,(PieceType)pt);if(emit(c))return 2;}}}
 return best;
}
// Return upper bound on Black WDL. 0 exact loss; 1 nonwin; 2 unknown.
template<class Sub> int black_upper(const Position&s,const Sub&sub){
 int min=2,count=0;
 for_each_legal_move<false>(s,[&](const MoveInfo& m){int v=m.is_capture?sub(m.child):white_boundary(m.child,sub);if(v<min)min=v;return min!=0;},&count);
 if(!count)return BB().in_check(s,BLACK,BB().occupancy(s))?0:1;
 return 2-min;
}
inline bool gate(const Position&s){const auto&a=BB();return ((a.knight[s.sq[2]]|a.pawn_att[WHITE][s.sq[3]])&bit(s.sq[1])) || s.sq[3]>=48;}
}

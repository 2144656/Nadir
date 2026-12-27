#pragma once
#include "../../../core/lookahead.hpp"
namespace r2 {
using namespace syz;
// Exact capture-only max, specialized to a quiet-promoted five-man position.
// No EP is possible. All victims are non-kings. Check legality after removal.
template<class Sub> inline uint8_t capture_bound(const Position& p,Sub&& sub){
 const auto& b=BB();Color side=p.white_to_move?WHITE:BLACK;uint64_t occ=b.occupancy(p);uint8_t best=0;
 int first=p.white_to_move?4:2,last=p.white_to_move?5:4;
 for(int victim=first;victim<last;victim++){
  uint64_t target=bit(p.sq[victim]);
  for(int i=0;i<5;i++){
   if(piece_color(p.piece[i])!=side||!(b.piece_attacks(p.piece[i],p.sq[i],occ)&target))continue;
   Position c=p;c.sq[i]=p.sq[victim];c.white_to_move=!p.white_to_move;c.ep_sq=NO_EP;
   for(int j=victim;j<4;j++){c.sq[j]=c.sq[j+1];c.piece[j]=c.piece[j+1];}c.n_pieces=4;
   if(!detail::king_safe_after_move(c,side,occ^bit(p.sq[i])))continue;
   if(piece_type(p.piece[i])==PT_PAWN && (p.sq[victim]>=56||p.sq[victim]<8)){
    for(auto pt:{PT_QUEEN,PT_ROOK,PT_BISHOP,PT_KNIGHT}){Position d=c;d.piece[i-(i>victim)]=make_piece(side,pt);normalize_piece_order(d);best=std::max(best,uint8_t(2-sub(d)));if(best==2)return best;}
   }else {best=std::max(best,uint8_t(2-sub(c)));if(best==2)return best;}
  }
 }
 return best;
}

// After a checking queen promotion, all white replies must permit a nonlosing capture.
// A reply that itself leaves <=4 pieces is evaluated directly.
template<class Sub> inline uint8_t check_capture(const Position& p,Sub&& sub,uint8_t threshold=1){
 const auto& b=BB();Position c=p;c.white_to_move=true;c.ep_sq=NO_EP;c.sq[4]-=8;c.piece[4]=make_piece(BLACK,PT_QUEEN);
 uint64_t attack=b.queen_attacks(c.sq[4],b.occupancy(c)); bool check=attack&bit(c.sq[0]);
 if(!(attack&(bit(c.sq[0])|bit(c.sq[2])|bit(c.sq[3]))))return 0;
 uint8_t worst=2;int count=0;
 for_each_legal_move<false>(c,[&](const MoveInfo& wm){const auto& d=wm.child;uint8_t best=0;
 if(d.n_pieces<5)best=sub(d);
 else if(wm.is_promotion)best=0;
 else best=capture_bound(d,sub);
 worst=std::min(worst,best);return worst>=threshold;},&count);
 return count?worst:(check?2:1);
}
}
namespace r2 {
using namespace syz;
// Candidate check must attack the promotion square and be protected by WK or WP.
// Then independently prove a winning continuation after every reply, for every promotion type.
template<class Sub> inline bool fork_win(const Position& p,Sub&& sub){
 const auto& b=BB();int dest=p.sq[4]-8,wk=p.sq[0],bk=p.sq[1],q=p.sq[2],wp=p.sq[3];
 uint64_t fixed=bit(wk)|bit(bk)|bit(wp)|bit(dest);uint64_t squares=b.queen_attacks(bk,fixed)&b.queen_attacks(dest,fixed)&(b.king[wk]|b.pawn_att[WHITE][wp])&~fixed&b.queen_attacks(q,fixed);
 // A skewer checks through BK toward the promoted piece. The king must lie strictly between.
 uint64_t skewer=0;
 if((b.queen_attacks(dest,bit(bk))&bit(bk))){int df=(bk%8>dest%8)-(bk%8<dest%8),dr=(bk/8>dest/8)-(bk/8<dest/8);int f=bk%8+df,r=bk/8+dr;while(f>=0&&f<8&&r>=0&&r<8){int s=r*8+f;if(fixed&bit(s))break;skewer|=bit(s);f+=df;r+=dr;}}
 squares|=skewer&b.queen_attacks(q,fixed);
 if(!squares)return false;
 for(auto pt:{PT_QUEEN,PT_KNIGHT,PT_ROOK,PT_BISHOP}){
  Position c=p;c.white_to_move=false;c.ep_sq=NO_EP;c.sq[4]=dest;c.piece[4]=make_piece(BLACK,pt);bool won=false;uint64_t moves=squares;
  while(moves&&!won){c.sq[2]=pop_lsb(moves);uint64_t occ=fixed|bit(c.sq[2]);if(b.is_attacked_by(c,wk,BLACK,occ))continue; // legal white move
   if(!(b.queen_attacks(c.sq[2],occ)&bit(bk)))continue;
   bool all=true;int count=0;
   for_each_legal_move<false>(c,[&](const MoveInfo& bm){const Position& d=bm.child;bool good=false;
    if(d.n_pieces<5)good=sub(d)==WDL_WIN;
    else good=capture_bound(d,sub)==WDL_WIN;
    all=good;return good;},&count);
   if(all)won=true;
  }
  if(!won)return false;
 }
 return true;
}
}

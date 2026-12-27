#pragma once
#include "rules.hpp"
#include "capture.hpp"
#include "reach_block.hpp"
#include "format.hpp"
#include "core/lookahead.hpp"
#include <algorithm>
namespace kbp {
struct Decoder {
 Data data;
 void load(const char*path){data.load(path);}
 void load_mem(const uint8_t*ptr,size_t len){data.load_mem(ptr,len);}
 static inline void reflect(int&p,int&w,int&b,int&a,int&d){if(p&4){p^=7;w^=7;b^=7;a^=7;d^=7;}}
 static inline int plane(int p){return ((p>>3)-1)*4+(p&3);}
 template<class Lower>bool not_vetoed(int p,int w,int b,int a,int d,Lower&& lower)const{
  return !certified(p,w,b,a,d)&&(!data.h.mode||(!reachable_diagonal(p,w,b,a,d)&&!block_escape(p,w,b,a,d)))&&(data.h.mode<2||!bishop_capture_nonloss(p,w,b,a,d,lower))&&(data.h.mode<3||!king_reach_block(p,w,b,a,d));

 }
 template<class Lower>bool loss_canonical(int p,int w,int b,int a,int d,Lower&& lower)const{if(!data.prediction(plane(p),w,b,a,d))return promotion_loss(p,w,b,a,d);return not_vetoed(p,w,b,a,d,lower);}
 template<class Lower>bool black_loss(int p,int w,int b,int a,int d,Lower&& lower)const{reflect(p,w,b,a,d);return loss_canonical(p,w,b,a,d,lower);}
 bool black_win(int p,int w,int b,int a,int d)const{
  const auto&bb=BB();if((w&7)!=0&&(w&7)!=7&&(w>>3)!=0&&(w>>3)!=7)return false;
  if(col(w)!=col(d)||(!(bb.king[w]&bit(p))&&!(bb.king[w]&bit(a))))return false;
  reflect(p,w,b,a,d);uint32_t key=(plane(p)<<18)|(w<<12)|(b<<6)|a;
  auto it=std::lower_bound(data.win_keys.begin(),data.win_keys.end(),key);
  if(it==data.win_keys.end()||*it!=key)return false;
  return (data.win_masks[data.win_ids[it-data.win_keys.begin()]]>>d)&1;
 }
 template<class Lower>uint8_t black(const Position&pos,Lower&& lower)const{int p=pos.sq[3],w=pos.sq[0],b=pos.sq[1],a=pos.sq[2],d=pos.sq[4];if(black_loss(p,w,b,a,d,lower))return WDL_LOSS;return black_win(p,w,b,a,d)?WDL_WIN:WDL_DRAW;}
 template<class Boundary>uint8_t eval(const Position&pos,Boundary&& lower)const{
  if(!pos.white_to_move)return black(pos,lower);
  int p=pos.sq[3],w=pos.sq[0],b=pos.sq[1],a=pos.sq[2],d=pos.sq[4];reflect(p,w,b,a,d);
  const auto&bb=BB();uint64_t W=bit(w),B=bit(b),A=bit(a),P=bit(p),D=bit(d),o=W|B|A|P|D;
  uint8_t best=WDL_LOSS;int count=0;
  auto quiet=[&](int pp,int ww,int aa){++count;if(loss_canonical(pp,ww,b,aa,d,lower)){best=WDL_WIN;return true;}if(best==WDL_LOSS&&!black_win(pp,ww,b,aa,d))best=WDL_DRAW;return false;};
  auto boundary=[&](int slot,int dest,bool cap,bool promo){Position s=pos;s.sq[0]=w;s.sq[1]=b;s.sq[2]=a;s.sq[3]=p;s.sq[4]=d;s.white_to_move=false;s.ep_sq=NO_EP;s.sq[slot]=dest;if(cap)s.n_pieces=4;if(promo){for(auto pt:{PT_QUEEN,PT_ROOK,PT_BISHOP,PT_KNIGHT}){Position c=s;c.piece[3]=make_piece(WHITE,pt);normalize_piece_order(c);++count;auto v=lower(c);if(2-v>best)best=2-v;if(best==WDL_WIN)return true;}return false;}++count;auto v=lower(s);if(2-v>best)best=2-v;return best==WDL_WIN;};
  // Capturing the only defender bishop removes every possible bishop check.
  if((bb.king[w]&D)&&!(bb.king[b]&D)&&boundary(0,d,true,false))return WDL_WIN;
  if(ba(a,d,o)&&boundary(2,d,true,false))return WDL_WIN;
  if((bb.pawn_att[WHITE][p]&D)&&boundary(3,d,true,p>=48))return WDL_WIN;
  // A quiet pawn push may expose the king to a diagonal, or interpose on one.
  int t=p+8;if(!(o&bit(t))){uint64_t pin=ba(d,w,B|A)?bb.between[d][w]:~0ULL;if(bit(t)&pin){if(p>=48){if(boundary(3,t,false,true))return WDL_WIN;}else if(quiet(t,w,a))return WDL_WIN;}if(p<16&&!(o&bit(t+8))&&(bit(t+8)&pin)&&quiet(t+8,w,a))return WDL_WIN;}
  uint64_t km=bb.king[w]&~(o|bb.king[b]|bb.bishop_attacks(d,B|A|P));
  uint64_t am=bb.bishop_attacks(a,o)&~o;if(ba(d,w,B|P))am&=bb.between[d][w];
  if(p<48){
   auto batch=[&](int axis,uint64_t moves){if(!moves)return false;count+=popcount64(moves);uint64_t cand=data.candidates(plane(p),w,b,a,d,axis,moves);while(cand){int z=pop_lsb(cand);if(not_vetoed(p,axis==0?z:w,b,axis==2?z:a,d,lower))return true;}
    if(best==WDL_LOSS){while(moves){int z=pop_lsb(moves);if(!black_win(p,axis==0?z:w,b,axis==2?z:a,d)){best=WDL_DRAW;break;}}}return false;};
   if(batch(0,km)||batch(2,am))return WDL_WIN;
  }else{while(km){int z=pop_lsb(km);if(quiet(p,z,a))return WDL_WIN;}while(am){int z=pop_lsb(am);if(quiet(p,w,z))return WDL_WIN;}}
  if(!count)return ba(d,w,B|A|P)?WDL_LOSS:WDL_DRAW;
  return best;
 }
};
}

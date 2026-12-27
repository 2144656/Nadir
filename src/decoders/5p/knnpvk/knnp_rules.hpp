#pragma once
#include "../../../core/bitboards.hpp"
#include "../../../core/registry.hpp"
#ifdef KNNP_USE_GATES
#include "knnp_data.hpp"
#endif
namespace syz::knnp_detail {
using U=uint64_t;
struct Ctx {const EndgameRegistry::Entry *nn,*np;};
inline bool subdraw(const EndgameRegistry::Entry* e,int w,int b,int n,int m,bool pawn){
 Position t{};t.n_pieces=4;t.white_to_move=true;t.ep_sq=NO_EP;
 t.sq[0]=w;t.sq[1]=b;t.sq[2]=n;t.sq[3]=m;
 t.piece[0]=make_piece(WHITE,PT_KING);t.piece[1]=make_piece(BLACK,PT_KING);
 t.piece[2]=make_piece(WHITE,PT_KNIGHT);t.piece[3]=make_piece(WHITE,pawn?PT_PAWN:PT_KNIGHT);
 return EndgameRegistry::eval_direct(*e,t)==WDL_DRAW;
}
inline bool nn_draw(const Ctx& c,int w,int b,int n,int m){
 // In KNNvK only edge kings and near opposition can win (SDK KNNvK lemma).
 const auto& a=BB(); if(a.chebyshev[w][b]>2 || ((b&7)!=0&&(b&7)!=7&&b>=8&&b<56))return true;
 return subdraw(c.nn,w,b,n,m,false);
}
inline bool np_draw(const Ctx& c,int w,int b,int n,int p){return subdraw(c.np,w,b,n,p,true);}
inline U attacks(int w,int n,int m,int p){const auto& a=BB();return a.king[w]|a.knight[n]|a.knight[m]|a.pawn_att[WHITE][p];}
// Sufficient drawing certificate: for every legal White move, Black has a drawing
// capture, a stalemate, or a quiet reply certified at one fewer remaining pair.
// The optional learned gates only reject branches; they never certify a draw.
inline bool cert(const Ctx& c,int d,int w,int b,int n,int m,int p);
inline bool response(const Ctx& c,int d,int w,int b,int n,int m,int p){
 const auto& a=BB(); U at=attacks(w,n,m,p), moves=a.king[b]&~at;
 if(!moves)return !(at&bit(b));
 if((moves&bit(p))&&nn_draw(c,w,p,n,m))return true;
 if((moves&bit(n))&&np_draw(c,w,n,m,p))return true;
 if((moves&bit(m))&&np_draw(c,w,m,n,p))return true;
 if(d<=0)return false;
 moves&=~(bit(n)|bit(m)|bit(p));
 while(moves){int s=pop_lsb(moves);if(cert(c,d,w,s,n,m,p))return true;}
 return false;
}
#ifdef KNNP_USE_GATES
// Each byte holds the two minimum Chebyshev distances for one depth.
// The guard bits prevent cross-nibble borrows; a high threshold of 8
// disables a depth. Both guard bits survive iff both distances qualify.
inline uint32_t gate_depths(int w,int p,int b){
 int pi=(p/8-1)*4+(p&3);U mask=bk_gate[pi],bb=bit(b);
 if(!(mask&bb))return 0;
 uint32_t shape=gate_shapes[gate_ids[base[pi]+popcount64(mask&(bb-1))]];
 const auto& a=BB();
 uint32_t q=(0x88U|(uint32_t(a.chebyshev[w][b])<<4)|a.chebyshev[w][p])*0x01010101U;
 uint32_t delta=q-shape;
 return delta&(delta<<4)&0x80808080U;
}
#endif
inline bool cert(const Ctx& c,int d,int w,int b,int n,int m,int p){
#ifdef KNNP_USE_GATES
 uint32_t depths=gate_depths(w,p,b);
 if(!depths||ctz64(depths)>=8*d)return false;
#endif
 // Conservative geometric search restriction (not a standalone WDL theorem).
 // Black replies may move in any legal direction.
 const auto& a=BB();if(a.chebyshev[b][p]>d+1)return false;
 U occ=bit(w)|bit(b)|bit(n)|bit(m);int s=p+8;
 if(!(occ&bit(s))){
  if(s>=56){ // All four promotions can be answered by immediate capture, or abstain.
   if(!(a.king[b]&bit(s))||((a.king[w]|a.knight[n]|a.knight[m])&bit(s))||!nn_draw(c,w,s,n,m))return false;
  }else if(!response(c,d-1,w,b,n,m,s))return false;
  if(p<16&&!(occ&bit(s+8))&&!response(c,d-1,w,b,n,m,s+8))return false;
 }
 U moves=a.king[w]&~(a.king[b]|bit(b)|bit(n)|bit(m)|bit(p));
 while(moves){int s=pop_lsb(moves);if(!response(c,d-1,s,b,n,m,p))return false;}
 moves=a.knight[n]&~(bit(w)|bit(b)|bit(m)|bit(p));
 while(moves){int s=pop_lsb(moves);if(!response(c,d-1,w,b,s,m,p))return false;}
 moves=a.knight[m]&~(bit(w)|bit(b)|bit(n)|bit(p));
 while(moves){int s=pop_lsb(moves);if(!response(c,d-1,w,b,n,s,p))return false;}
 return true;
}
}

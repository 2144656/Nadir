#pragma once
#include "../../../core/bitboards.hpp"
#include "../../../core/canonical.hpp"
namespace syz { namespace krnvkq_detail {
struct Geometry {
 uint64_t support, care, a,b,c;
 Geometry(int w,int k,int r,int n) {
  const auto& bb=BB();uint64_t occ=bit(w)|bit(k)|bit(r)|bit(n);
  a=bb.queen_attacks(w,occ); b=bb.queen_attacks(r,occ); c=bb.queen_attacks(n,occ);
  care=~occ;
  if(bb.knight[n]&bit(k))care=0;
  else if(bb.rook_attacks(r,occ)&bit(k))care &=bb.between[r][k];
  support=care & ~(bb.rook_attacks(r,occ)|bb.knight[n]|(bb.king[w]&~bb.king[k]));
 }
 uint64_t base(unsigned id) const {
  uint64_t x=0;
  switch(id&7){case 1:x=a;break;case 2:x=b;break;case 3:x=c;break;case 4:x=a|b;break;case 5:x=a|c;break;case 6:x=b|c;break;case 7:x=a|b|c;break;}
  return support & ((id&8)?~x:x);
 }
};
}}
namespace syz { namespace krnvkq_detail {
constexpr unsigned TRIPLES=10*4096;
inline uint64_t transpose_mask(uint64_t x){uint64_t t=(x^(x>>7))&0x00AA00AA00AA00AAULL;x^=t^(t<<7);t=(x^(x>>14))&0x0000CCCC0000CCCCULL;x^=t^(t<<14);t=(x^(x>>28))&0x00000000F0F0F0F0ULL;x^=t^(t<<28);return x;}
struct Triple{unsigned idx;bool tr;};
inline Triple triple(int w,int r,int n){const auto&d=SYM().d8[4];bool tr=d[w]==w&&(d[r]<r||(d[r]==r&&d[n]<n));if(tr){r=d[r];n=d[n];}int y=w>>3,x=w&7;return {unsigned((x+3*y-y*(y-1)/2)*4096+r*64+n),tr};}
inline uint64_t template_base(const Geometry&g,unsigned id,uint64_t t){if(id<16)return g.base(id);uint64_t x=0;switch(id){case 16:x=t;break;case 17:x=t|g.a;break;case 18:x=t&g.a;break;case 19:x=t|g.b;break;case 20:x=t&~g.b;break;case 21:x=t|g.c;break;case 22:x=t&~g.c;break;case 23:x=t&~g.a;break;case 24:x=~t;break;case 25:x=t|g.b|g.c;break;case 26:x=t|(g.a&g.b);break;case 27:x=t|(g.a&g.c);break;case 28:x=g.a&(g.b|g.c);break;case 29:x=g.a&g.b;break;case 30:x=g.a&g.c;break;case 31:x=g.b&g.c;break;}return g.support&x;}
}}
namespace syz { namespace krnvkq_detail {
// All origins from which Q captures the same victim have the same child.
// A nonlosing conversion therefore vetoes an entire ray set from Black's loss support.
template<class Eval> inline uint64_t conversion_veto(int w,int b,int r,int n,const Geometry&g,uint64_t support,Eval&&eval){const auto&bb=BB();uint64_t veto=0;Position p{};p.n_pieces=4;p.white_to_move=true;p.sq[0]=w;p.sq[1]=b;p.piece[0]=make_piece(WHITE,PT_KING);p.piece[1]=make_piece(BLACK,PT_KING);p.piece[3]=make_piece(BLACK,PT_QUEEN);
 if((support&g.b)&&!(bb.knight[n]&bit(b))){p.piece[2]=make_piece(WHITE,PT_KNIGHT);p.sq[2]=n;p.sq[3]=r;if(eval(p)!=WDL_WIN)veto|=g.b;}
 if((support&g.c)&&!(bb.rook_attacks(r,bit(w)|bit(b)|bit(r)|bit(n))&bit(b))){p.piece[2]=make_piece(WHITE,PT_ROOK);p.sq[2]=r;p.sq[3]=n;if(eval(p)!=WDL_WIN)veto|=g.c;}
 return veto;
}
}}

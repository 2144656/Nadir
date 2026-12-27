#pragma once
#include "../../../core/bitboards.hpp"
namespace syz::krpvkq_detail {
struct Geometry {
 unsigned w,k,r,a; uint64_t occ;
 explicit Geometry(unsigned row):w((row>>12)&63),k(row&63),r((row>>6)&63),a(((row>>18)/4+1)*8+((row>>18)&3)),occ(bit(w)|bit(k)|bit(r)|bit(a)){}
 unsigned anchor(unsigned i) const {switch(i){case 0:return w;case 1:return k;case 2:return r;case 3:return a;case 4:return a+8;case 5:return 56+(a&7);case 6:return (r&7)|(w&56);default:return (w&7)|(r&56);}}
 uint64_t mask(unsigned i) const {
  const auto& b=BB();if(i<64)return b.queen_attacks(i,occ);
  unsigned s=anchor((i-64)>>3);switch(i&7){case 0:return b.rook_attacks(s,occ);case 1:return b.bishop_attacks(s,occ);case 2:return b.king[s];case 3:return b.knight[s];case 4:return uint64_t(255)<<(s&56);case 5:return FILE_A_BB<<(s&7);case 6:{uint64_t m=bit(s)|b.king[s],t=m;while(t)m|=b.king[pop_lsb(t)];return m;}default:return ~uint64_t(0)<<(s&56);}
 }
 bool test(unsigned i,unsigned q) const {
  bool inv=i&128;i&=127;const auto& b=BB();bool v;
  if(i<64)v=q!=i&&b.line[q][i]&&!(b.between[q][i]&occ);
  else {unsigned s=anchor((i-64)>>3);switch(i&7){case 0:v=b.is_orth(q,s)&&!(b.between[q][s]&occ);break;case 1:v=b.is_diag(q,s)&&!(b.between[q][s]&occ);break;case 2:v=(b.king[s]&bit(q))!=0;break;case 3:v=(b.knight[s]&bit(q))!=0;break;case 4:v=(q>>3)==(s>>3);break;case 5:v=(q&7)==(s&7);break;case 6:v=b.chebyshev[s][q]<=2;break;default:v=(q>>3)>=(s>>3);}}
  return v!=inv;
 }
};
// Legacy witness codes <16384. Single, AND, NAND, mixed AND/OR.
inline bool geometry_test(const Geometry& g,unsigned q,unsigned code,const uint8_t* top){
 if(code<32768)return g.test(code-16384,q);
 if(code<163840){unsigned v=code-32768;bool inv=v>=65536;v&=65535;return (g.test(v>>8,q)&&g.test(v&255,q))!=inv;}
 unsigned v=code-163840;bool a=(load_u64_le(top+8*((v>>8)&127))&bit(q))!=0;bool b=g.test(v&255,q);return v&32768?a||b:a&&b;
}
}

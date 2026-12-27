// Exact symbolic WDL decoder for KQQvKR (unbounded).
#include "../../../core/registry.hpp"
#include "../../../core/bitboards.hpp"
#include "../../../core/canonical.hpp"
#include <algorithm>
#include <cstdint>
#include <iterator>

namespace syz { namespace kqqvkr_detail {
using U = uint64_t;
struct Ctx { const EndgameRegistry* reg; };
static bool init(void** p,const char*,const EndgameRegistry* r){*p=new Ctx{r};return true;}
static void destroy(void* p){delete static_cast<Ctx*>(p);}
static inline bool checked(const Position& p){const auto& b=BB();int w=p.sq[0],r=p.sq[4];return b.is_orth(w,r)&& !(b.between[w][r] & (bit(p.sq[1])|bit(p.sq[2])|bit(p.sq[3])));}
static uint8_t white(const Ctx&,const Position&);
static uint8_t white_base(const Ctx&,const Position&);
// Black quiet checking moves are ignored in Base mode, providing a lower bound.
static uint8_t black(const Ctx& c,const Position& p,int mode){
 const auto& bb=BB();const int w=p.sq[0],b=p.sq[1],x=p.sq[2],y=p.sq[3],r=p.sq[4];
 const U wb=bit(w),kb=bit(b),xb=bit(x),yb=bit(y),rb=bit(r),qs=xb|yb;
 const U occ=wb|kb|qs|rb;
 const U qa=bb.queen_attacks(x,occ^kb)|bb.queen_attacks(y,occ^kb);
 const U km=bb.king[b]&~(bb.king[w]|wb|rb|qa);
 U rm=bb.rook_attacks(r,occ)&~(wb|kb);
 if(bb.line[b][x] && !(bb.between[b][x]&(wb|yb)))rm &= bb.between[b][x]|xb;
 if(bb.line[b][y] && !(bb.between[b][y]&(wb|xb)))rm &= bb.between[b][y]|yb;
 if(!(km|rm))return (qa&kb)?0:1;
 // Quiet moves need true check. Captures may instead leave an absolutely pinned
 // queen in KQvKR; its exact exception gate is the rook cross ignoring the queen.
 U kr=km&qs,rr=rm&qs;
 if(mode!=1){
   if(bb.is_orth(w,r)&&(bb.between[w][r]&(kb|qs))==kb)kr|=km&~bb.between[w][r];
   rr|=rm&bb.rook_attacks(w,kb|qs);
 }
 uint8_t best=0;
 while(kr||rr){
   const bool king=kr!=0;const int t=king?pop_lsb(kr):pop_lsb(rr);
   Position q=p;q.white_to_move=true;q.sq[king?1:4]=static_cast<uint8_t>(t);
   uint8_t v;
   if(bit(t)&qs){
     const int nr=q.sq[4],nb=q.sq[1];
     if(!bb.is_orth(w,nr)||(bb.between[w][nr]&bit(nb)))continue;
     if(t==x) { q.sq[2]=q.sq[3]; }
     q.sq[3]=q.sq[4]; q.n_pieces=4; q.piece[3]=q.piece[4];
     v=c.reg->eval_subposition(q);
   }
   else {
     v=white(c,q);
   }
   best=std::max(best,static_cast<uint8_t>(2-v));if(best==2)return best;
 }
 return best;
}
// All callers have already established actual rook check.
static uint8_t white_base(const Ctx& c,const Position& p){
 const auto& bb=BB();const int w=p.sq[0],b=p.sq[1],x=p.sq[2],y=p.sq[3],r=p.sq[4];
 const U wb=bit(w),kb=bit(b),qs=bit(x)|bit(y),rb=bit(r),occ=wb|kb|qs|rb;
 U km=bb.king[w]&~(bb.king[b]|kb|qs|bb.rook_attacks(r,kb|qs));
 const U evasions=bb.between[w][r]|rb;
 // A king or queen capture of the rook is still subject to KQQvK stalemate.
 uint8_t best=0;
 for(int i: {0,2,3}){
   U moves=(i==0?km:(bb.queen_attacks(p.sq[i],occ)&evasions));
   while(moves){int t=pop_lsb(moves);Position q=p;q.sq[i]=static_cast<uint8_t>(t);q.white_to_move=false;
     uint8_t v;if(t==r){q.n_pieces=4;v=c.reg->eval_subposition(q);}else v=black(c,q,1);
     best=std::max(best,static_cast<uint8_t>(2-v));if(best==2)return best;
   }
 }
 return best;
}
// Canonical key: (BK, unordered queens, WK, rook). A cage is the high 18 bits.
static uint32_t cage_key(const Position& p){
 const auto& s=SYM();uint32_t best=~uint32_t(0);
 for(int t=0;t<8;++t){const auto* m=s.d8[t];uint32_t k=uint32_t(m[p.sq[1]])<<24;
  if(k>(best&0x3f000000u))continue;
  unsigned x=m[p.sq[2]],y=m[p.sq[3]];if(x>y)std::swap(x,y);
  k|=(x<<18)|(y<<12);if(k>(best&0x3ffff000u))continue;
  k|=(uint32_t(m[p.sq[0]])<<6)|m[p.sq[4]];best=std::min(k,best);
 }
 return best;
}
static constexpr uint8_t cage_end[] = {
    0x2b, 0x38, 0x49, 0x69, 0x69, 0x69, 0x69, 0x69, 0x69, 0x69, 0x78, 0x79,
    0x79, 0x79, 0x79, 0x79, 0x79, 0x79, 0x80, 0x81
};
static constexpr uint16_t cages[] = {
    0x82c, 0x98d, 0xb16, 0xcb6, 0xe74, 0x1258, 0x16ad, 0x16f6, 0x1916, 0x1b96, 0x1e36, 0x20f6,
    0x26d7, 0x29ef, 0x308d, 0x3116, 0x3416, 0x37b6, 0x3b76, 0x4356, 0x4770, 0x4bb6, 0x548d, 0x5936,
    0x5df6, 0x67d6, 0x6cf1, 0x7236, 0x7796, 0x82b6, 0x8876, 0x9455, 0x9a72, 0xa0b6, 0xa716, 0xad96,
    0xbaf6, 0xc8d6, 0xcff3, 0xd736, 0xde96, 0xe616, 0xedb6, 0x106a, 0x152a, 0x248a, 0x24ca, 0x2aaa,
    0x404a, 0x482a, 0x63ca, 0x6daa, 0x8f4a, 0x9b2a, 0xc2ca, 0xd0aa, 0x120a, 0x128a, 0x166a, 0x178a,
    0x27aa, 0x27ea, 0x288b, 0x2e0a, 0x402a, 0x446a, 0x4c8a, 0x68ea, 0x730a, 0x956a, 0xa18a, 0xc9ea,
    0xd80a, 0xaee, 0x142a, 0x144a, 0x14c8, 0x18e8, 0x1967, 0x1987, 0x19a7, 0x19c2, 0x1a08, 0x2aea,
    0x2b28, 0x2bcb, 0x3188, 0x31c7, 0x3643, 0x414b, 0x444a, 0x48a8, 0x5108, 0x55c7, 0x5b63, 0x63ca,
    0x6e28, 0x7888, 0x83e7, 0x8aa3, 0x9ba8, 0xa808, 0xbc27, 0xd128, 0xdf88, 0x1cc0, 0x2e60, 0x3560,
    0x38e0, 0x4c60, 0x4ce0, 0x5a80, 0x5f20, 0x72e0, 0x7360, 0x89c0, 0xa160, 0xa1e0, 0xd7e0, 0xd860,
    0x46c7, 0x2fa5, 0x3321, 0x36c4, 0x3a84, 0x4266, 0x4de0, 0x6809, 0x46a7
};
static constexpr uint8_t track_end[] = {
    0x3, 0x7, 0x9, 0xb, 0xf, 0x12, 0x14, 0x15, 0x16, 0x19, 0x1a, 0x1c,
    0x1f, 0x21, 0x22, 0x24, 0x27, 0x2b, 0x30, 0x38, 0x3a, 0x3b, 0x3c, 0x3d
};
static constexpr uint8_t rectangles[] = {
    0x39, 0x1, 0x3, 0x3a, 0x1, 0x2, 0x40, 0x1, 0x2, 0x39, 0x3, 0x1,
    0x40, 0x2, 0x1, 0x40, 0x1, 0x3, 0x48, 0x1, 0x1, 0x39, 0x3, 0x1,
    0x40, 0x1, 0x2, 0x40, 0x3, 0x3, 0x48, 0x1, 0x3, 0x39, 0x2, 0x1,
    0x40, 0x2, 0x1, 0x40, 0x1, 0x3, 0x48, 0x1, 0x1, 0x39, 0x2, 0x1,
    0x40, 0x3, 0x1, 0x48, 0x1, 0x1, 0x40, 0x3, 0x1, 0x48, 0x1, 0x1,
    0x40, 0x1, 0x3, 0x40, 0x1, 0xe3, 0x39, 0x1, 0x2, 0x40, 0x2, 0x1,
    0x48, 0x2, 0x1, 0x40, 0x1, 0xf8, 0x40, 0x3, 0xf0, 0x48, 0x1, 0xf0,
    0x37, 0xff, 0x80, 0x39, 0xfc, 0x1, 0x40, 0x1, 0xf0, 0x37, 0xff, 0x80,
    0x39, 0xfc, 0x1, 0x40, 0x2, 0x1, 0x39, 0xfc, 0x1, 0x40, 0x4, 0x2,
    0x39, 0xfc, 0x1, 0x40, 0x8, 0x3, 0x48, 0x4, 0x2, 0x39, 0xfc, 0x1,
    0x40, 0x10, 0x3, 0x48, 0x8, 0x3, 0x50, 0x4, 0x2, 0x39, 0xfc, 0x1,
    0x40, 0x20, 0x3, 0x48, 0x10, 0x3, 0x50, 0x8, 0x3, 0x58, 0x4, 0x2,
    0x30, 0x80, 0x3, 0x37, 0x80, 0x2, 0x39, 0xfc, 0x1, 0x40, 0x40, 0x3,
    0x48, 0x20, 0x3, 0x50, 0x10, 0x3, 0x58, 0x8, 0x3, 0x60, 0x4, 0x2,
    0x37, 0xfc, 0x80, 0x39, 0xfc, 0x1, 0x39, 0x3c, 0x1, 0x39, 0xfc, 0x1,
    0x39, 0xf0, 0x1
};
static constexpr uint16_t corner_rows[] = {
    0x0, 0x0, 0x0, 0x6f0, 0x3ee0, 0x7ed0, 0xfeb0, 0xfe70, 0x0, 0x0, 0x4f0, 0x3de8,
    0x1dd8, 0xfdb8, 0xfd78, 0x18, 0x1a10, 0x3be8, 0x1bd8, 0x3bb8, 0xfb78, 0x410, 0x34ec, 0x14d0,
    0x34b0, 0xf470, 0x820, 0x6cd8, 0x2ca0, 0xec60, 0x1040, 0xdcb0, 0xdc70, 0x2080, 0xbc60, 0x7c00
};
static bool residual_draw(const Position& p){
 const uint32_t k=cage_key(p);const unsigned b=k>>24;
 if(b>=std::size(cage_end))return false;
 const unsigned lo=b?cage_end[b-1]:0,hi=cage_end[b];if(lo==hi)return false;
 const unsigned x=(k>>18)&63,y=(k>>12)&63,w=(k>>6)&63,r=k&63;
 const unsigned q=(y*(y-1)/2+x)<<5;
 const auto* it=std::lower_bound(cages+lo,cages+hi,q);
 if(it==cages+hi||(*it&~31u)!=q)return false;
 const unsigned id=*it&31u, wf=w&7,wr=w>>3;
 if(id==std::size(track_end)){
   const unsigned rc=wr==(r>>3)?r&7:8+(r>>3);
   return (corner_rows[wr*(15-wr)/2+wf]>>rc)&1;
 }
 const unsigned d=r+56-w, fm=1u<<wf,rm=1u<<wr;
 const unsigned a=id?track_end[id-1]:0,z=track_end[id];
 for(unsigned i=3*a;i<3*z;i+=3)
   if(rectangles[i]==d && (rectangles[i+1]&rm) && (rectangles[i+2]&fm))return true;
 return false;
}
static uint8_t white(const Ctx& c,const Position& p){
 if(!checked(p))return 2;
 // Only patch the base's overestimates: every stored position is a draw.
 if(residual_draw(p))return 1;
 return white_base(c,p);
}
static uint8_t eval(const void* v,const Position* p){const auto& c=*static_cast<const Ctx*>(v);return p->white_to_move?white(c,*p):black(c,*p,0);}
}}
namespace syz {const DecoderSpec* decoder_kqqvkr(){static const DecoderSpec s={"KQQvKR",WdlMode::UNBOUNDED,kqqvkr_detail::init,kqqvkr_detail::destroy,kqqvkr_detail::eval,nullptr};return &s;}}

// Independent stationary-cage fixed point. Enabled only for offline research.

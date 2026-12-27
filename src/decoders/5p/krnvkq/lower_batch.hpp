#pragma once
#include "lower_batch_data.hpp"
#include "../../../core/bitboards.hpp"
namespace syz::krnvkq_detail {
struct LowerFrame {int w,q,r,b;unsigned flip;bool tr;};
static inline int transpose(int s){return ((s&7)<<3)|(s>>3);}
static inline LowerFrame lower_frame(int w,int q,int r,int b){unsigned m=((w&4)?7:0)|((w&32)?56:0);w^=m;q^=m;r^=m;b^=m;bool tr=(w>>3)>(w&7);if(tr){w=transpose(w);q=transpose(q);r=transpose(r);b=transpose(b);}return {w,q,r,b,m,tr};}
static inline uint64_t lower_residual(const LowerFrame&k,bool knight){unsigned x=k.w&7,y=k.w>>3,g=(x*(x+1)/2+y)*64+k.q;uint64_t bits=(knight?lb1_pres:lb0_pres)[g],t=bit(k.r);if(!(bits&t))return 0;unsigned i=(knight?lb1_pre:lb0_pre)[g]+popcount64(bits&(t-1));return (knight?lb1_mask:lb0_mask)[(knight?lb1_ids:lb0_ids)[i]];}
static inline uint64_t lb_transpose_mask(uint64_t x){uint64_t t=(x^(x>>7))&0x00aa00aa00aa00aaULL;x^=t^(t<<7);t=(x^(x>>14))&0x0000cccc0000ccccULL;x^=t^(t<<14);t=(x^(x>>28))&0x00000000f0f0f0f0ULL;x^=t^(t<<28);return x;}
static inline uint64_t file_flip(uint64_t x){x=((x>>1)&0x5555555555555555ULL)|((x&0x5555555555555555ULL)<<1);x=((x>>2)&0x3333333333333333ULL)|((x&0x3333333333333333ULL)<<2);return ((x>>4)&0x0f0f0f0f0f0f0f0fULL)|((x&0x0f0f0f0f0f0f0f0fULL)<<4);}
// BTM lower nonloss, varying the queen-side king; only locally legal
// lower-material squares are cared. Immediate captures are reconstructed.
static inline uint64_t lower_nonloss_mask(int w,int q,int r,bool knight){const auto&bb=BB();auto k=lower_frame(w,q,r,0);uint64_t z=lower_residual(k,knight);if(k.tr)z=lb_transpose_mask(z);if(k.flip&7)z=file_flip(z);if(k.flip&56)z=__builtin_bswap64(z);if(bb.king[w]&bit(q))z|=~bb.king[q];if(knight){if(bb.knight[r]&bit(q))return ~0ULL;}else if(bb.is_orth(r,q)&&!(bb.between[r][q]&bit(w)))z|=~bb.between[r][q];return z;}
static inline bool lower_nonloss_point(int w,int b,int q,int r,bool knight){const auto&bb=BB();if((bb.king[w]&bit(q))&&!(bb.king[b]&bit(q)))return true;if(knight?(bb.knight[r]&bit(q)):(bb.is_orth(r,q)&&!(bb.between[r][q]&(bit(w)|bit(b)))))return true;auto k=lower_frame(w,q,r,b);return lower_residual(k,knight)&bit(k.b);}
}

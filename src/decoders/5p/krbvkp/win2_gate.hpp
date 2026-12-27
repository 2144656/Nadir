#pragma once
#include "../../../core/bitboards.hpp"
namespace syz { namespace krb_win2 {
// Existential one-step king preimage of a set, no center square included.
inline uint64_t neighbors(uint64_t x){uint64_t h=((x&~FILE_A_BB)>>1)|((x&~FILE_H_BB)<<1);uint64_t t=x|h;return h|(t<<8)|(t>>8);}
inline uint64_t attacks(int a,int r,int b,uint64_t occ){const auto&bb=BB();return bb.king[a]|bb.rook_attacks(r,occ)|bb.bishop_attacks(b,occ);}
// Exact BTM losing set after removing the last non-king black piece.
inline uint64_t bare_loss(int a,int r,int b){const auto&bb=BB();uint64_t att=attacks(a,r,b,bit(a)|bit(r)|bit(b));return (att|neighbors(~att))&~((att&bit(r))?0ULL:bb.king[r]);}
// K positions for which taking target with at least one white piece wins.
// Only queried where K does not overlap the fixed pieces and is not checked.
inline uint64_t capture_set(int p,int a,int r,int b){const auto&bb=BB();uint64_t bp=bit(p),occ=bp|bit(a)|bit(r)|bit(b),v=0;
 if(bb.king[a]&bp)v|=bare_loss(p,r,b)&~bb.king[p];
 if(bb.is_orth(r,p)&&(bb.rook_attacks(r,occ)&bp))v|=bare_loss(a,p,b);
 if(bb.is_diag(b,p)&&(bb.bishop_attacks(b,occ)&bp))v|=bare_loss(a,r,p);
 return v;
}
// Sufficient loss certificate for Black to move with P on rank 2.
// Every quiet king reply must allow a winning pawn capture. Every legal
// straight promotion must allow a winning capture of the promoted piece.
// Reject pawn capture-promotions conservatively and all safe king captures.
inline uint64_t after_move(int p,int a,int r,int b,uint64_t cand){const auto&bb=BB();uint64_t fixed=bit(p)|bit(a)|bit(r)|bit(b),att=attacks(a,r,b,fixed);
 if(bb.pawn_att[BLACK][p]&(bit(a)|bit(r)|bit(b)))return 0;
 cand&=~(fixed|bb.king[a]);
 if(!(att&bit(r)))cand&=~bb.king[r];if(!(att&bit(b)))cand&=~bb.king[b];if(!cand)return 0;
 uint64_t quiet=~(fixed|att),good=capture_set(p,a,r,b);cand&=~neighbors(quiet&~good);if(!cand)return 0;
 uint64_t promo=0;int q=p-8;if(!(fixed&bit(q))){uint64_t po=(fixed^bit(p))|bit(q);promo=~(attacks(a,r,b,po)|bit(q));
  if(cand&promo)cand&=~(promo&~capture_set(q,a,r,b));
 }
 // No legal moves => mate only if checked. (All captures rejected.)
 return cand&(att|neighbors(quiet)|promo);
}
// Union over legal quiet white moves. A legal WTM K cannot block any
// reachable slider ray, so generation with K removed is exact for sliders.
// King moves have the extra per-K separation condition in after_move.
inline uint64_t win_set(int p,int a,int r,int b,uint64_t cand){const auto&bb=BB();uint64_t fixed=bit(p)|bit(a)|bit(r)|bit(b),out=0;if(p>=16||(bb.pawn_att[BLACK][p]&bit(a)))return 0;
 // Quiet moves that attack P via at least one piece, or give mate in the
 // next position, suffice. No need to call lower-material providers.
 uint64_t moves=bb.rook_attacks(r,fixed)&~fixed;while(moves&&cand){int t=pop_lsb(moves);uint64_t w=after_move(p,a,t,b,cand);out|=w;cand&=~w;}
 moves=bb.bishop_attacks(b,fixed)&~fixed;while(moves&&cand){int t=pop_lsb(moves);uint64_t w=after_move(p,a,r,t,cand);out|=w;cand&=~w;}
 moves=bb.king[a]&~(fixed|bb.pawn_att[BLACK][p]);while(moves&&cand){int t=pop_lsb(moves);uint64_t w=after_move(p,t,r,b,cand);out|=w;cand&=~w;}
 return out;
}
}}

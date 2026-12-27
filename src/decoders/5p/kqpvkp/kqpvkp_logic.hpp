#pragma once
#include "../../../core/lookahead.hpp"
#include <algorithm>
namespace kqp {
using namespace syz;
inline uint32_t key(const Position& p) {return ((((p.sq[3]/8-1)*4+(p.sq[3]&3))*48u+p.sq[4]-8)*64u+p.sq[0])*4096u+p.sq[1]*64u+p.sq[2];}
inline Position canonical(Position p){if(p.sq[3]&4){for(int i=0;i<5;i++)p.sq[i]^=7;if(p.ep_sq>=0)p.ep_sq^=7;}return p;}
inline uint8_t rare(const uint32_t* a,size_t n,uint32_t k,uint8_t def){const auto* e=std::lower_bound(a,a+n,k<<2);return e!=a+n&&(*e>>2)==k?*e&3:def;}
inline uint8_t white(const Position& p,const uint32_t* a,size_t n){if(p.ep_sq>=0 && has_legal_ep_capture(p,BB().occupancy(p)))return WDL_WIN;if(p.sq[4]>=16 && !(BB().pawn_att[BLACK][p.sq[4]]&bit(p.sq[0])))return WDL_WIN;return rare(a,n,key(p),WDL_WIN);}
inline bool quiet_gate(const Position& p){int bp=p.sq[4];if(bp<24)return true;auto &b=BB();uint64_t k=bit(p.sq[0]);return (b.pawn_att[BLACK][bp-8]&k)||(bp>=48&&(b.pawn_att[BLACK][bp-16]&k));}
inline bool quiet_promo(const Position& p,uint64_t occ){int bp=p.sq[4],bk=p.sq[1],q=p.sq[2];if(bp>=16 || (occ&bit(bp-8)))return false;const auto& b=BB();if(b.pawn_att[WHITE][p.sq[3]]&bit(bk))return false;return !(b.queen_attacks(q,(occ^bit(bp))|bit(bp-8))&bit(bk));}
// A common capture of every possible promoted piece proves all four promotions lose.
template<class Sub> inline bool promo_loses(const Position& p,uint64_t occ,Sub&& sub){const auto& b=BB();int dest=p.sq[4]-8;Position c=p;c.n_pieces=4;c.white_to_move=false;c.ep_sq=NO_EP;uint64_t after=occ^bit(p.sq[4]);if((b.king[p.sq[0]]&bit(dest)) && !(b.king[p.sq[1]]&bit(dest))){c.sq[0]=dest;if(sub(c)==WDL_LOSS)return true;c.sq[0]=p.sq[0];}if(b.queen_attacks(p.sq[2],after)&bit(dest)){c.sq[2]=dest;if(sub(c)==WDL_LOSS)return true;}return false;}
template<class Sub> inline uint8_t base_given_quiet(const Position& p,uint8_t best,Sub&& sub){const auto& b=BB();int wk=p.sq[0],bk=p.sq[1],q=p.sq[2],wp=p.sq[3],bp=p.sq[4];uint64_t occ=b.occupancy(p);uint64_t att=b.king[wk]|b.pawn_att[WHITE][wp]|b.queen_attacks(q,occ^bit(bk));uint64_t legal=b.king[bk]&~att&~bit(bp);if(best==WDL_WIN)return best;bool caps=(legal&(bit(q)|bit(wp)))||(b.pawn_att[BLACK][bp]&(bit(q)|bit(wp)))||p.ep_sq>=0;if(legal&&!caps)return best;int count=0;for_each_legal_move<false>(p,[&](const MoveInfo& mi){if(mi.is_capture)best=std::max(best,uint8_t(2-sub(mi.child)));return best!=WDL_WIN;},&count);if(!count)return (att&bit(bk))?WDL_LOSS:WDL_DRAW;return best;}
template<class Sub> inline uint8_t base(const Position& p,const uint32_t* a,size_t n,Sub&& sub){return base_given_quiet(p,quiet_gate(p)?rare(a,n,key(p),WDL_LOSS):WDL_LOSS,sub);}
// White exceptions grouped by all squares except BK. Low 6 key bits are BK.
inline uint32_t grouped_key(const Position& p){return (key(p)&~4095u)|(uint32_t(p.sq[2])<<6)|p.sq[1];}
inline unsigned pawn_group(const Position& p){return ((p.sq[3]/8-1)*4+(p.sq[3]&3))*48u+p.sq[4]-8;}
inline uint32_t grouped_local(const Position& p){return (uint32_t(p.sq[0])<<12)|(uint32_t(p.sq[2])<<6)|p.sq[1];}
inline uint32_t packed_rec(const uint8_t* a,unsigned i){return load_u32_le(a+3u*i)&0xffffffu;}
inline unsigned packed_lower(const uint8_t* a,unsigned lo,unsigned hi,uint32_t k){while(lo<hi){unsigned mid=(lo+hi)>>1;if(packed_rec(a,mid)<k)lo=mid+1;else hi=mid;}return lo;}
inline uint8_t packed_white_lookup(const Position& p,const uint8_t* a,const uint16_t* off){unsigned g=pawn_group(p),hi=off[g+1];uint32_t k=grouped_local(p);unsigned i=packed_lower(a,off[g],hi,k<<2);return i<hi&&(packed_rec(a,i)>>2)==k?packed_rec(a,i)&3:WDL_WIN;}
inline uint8_t grouped_white(const Position& p,const uint8_t* a,const uint16_t* off){if(p.ep_sq>=0&&has_legal_ep_capture(p,BB().occupancy(p)))return WDL_WIN;if(p.sq[4]>=16&&!(BB().pawn_att[BLACK][p.sq[4]]&bit(p.sq[0])))return WDL_WIN;return packed_white_lookup(p,a,off);}
// King moves preserve WP,BP,WK,Q, so the exact nonloss predecessor set is
// the king-neighborhood dilation of the White nonwin fiber. Pawn moves
// alter only BP; their legality follows from child legality + path occupancy.
inline uint8_t quiet_reconstructed(const Position& p,const uint8_t* a,const uint16_t* off){
 const auto& b=BB();int bp=p.sq[4];uint8_t best=WDL_LOSS;
 if(bp<16){unsigned g=pawn_group(p),hi=off[g+1];uint32_t lo=(grouped_local(p)&~63u)<<2;unsigned i=packed_lower(a,off[g],hi,lo);uint64_t moves=b.king[p.sq[1]];while(i<hi){uint32_t r=packed_rec(a,i++);if((r&~255u)!=lo)break;if(moves&bit((r>>2)&63))best=std::max(best,uint8_t(2-(r&3)));}return best;}
 if(!quiet_gate(p))return best;
 Position c=p;c.white_to_move=true;c.ep_sq=NO_EP;c.sq[4]=bp-8;
 if(bp<24||(b.pawn_att[BLACK][c.sq[4]]&bit(p.sq[0])))best=2-packed_white_lookup(c,a,off);
 if(best==WDL_WIN||bp<48)return best;
 c.sq[4]=bp-16;
 if(!(b.pawn_att[BLACK][c.sq[4]]&bit(p.sq[0])))return best;
 if(BB().occupancy(p)&bit(bp-8))return best;
 uint8_t value=packed_white_lookup(c,a,off);if(value==WDL_WIN)return best;
 c.ep_sq=bp-8;if(has_legal_ep_capture(c,BB().occupancy(c)))return best;
 return std::max(best,uint8_t(2-value));
}
inline uint32_t rid(const Position& p){return (((p.sq[3]/8-1)*4+(p.sq[3]&3))*8u+p.sq[4]-8)*4096u+p.sq[0]*64u+p.sq[1];}
}

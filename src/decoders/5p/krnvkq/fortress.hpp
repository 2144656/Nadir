#pragma once
#include "geom.hpp"
namespace syz { namespace krnvkq_detail {
// An exhaustively audited stationary BTM non-win region (not an independent
// proof of the formation's global safety). All origins of Q are covered.
inline bool safe_formation(int w,int b,int r,int n){const auto&bb=BB();bool in=(w&7)>0&&(w&7)<7&&w>=8&&w<56;int d=std::min({bb.chebyshev[w][b],bb.chebyshev[r][b],bb.chebyshev[n][b]});if(d<3||!(bb.king[w]&bit(n)))return false;return ((bb.knight[n]&bit(r))&&(in||d>=4))||(in&&d>=4&&(bb.king[w]&bit(r)));}
// Union of legal White quiet-move preimages of this non-win region.
inline uint64_t fortress_veto(int w,int b,int r,int n,uint64_t support){const auto&bb=BB();uint64_t occ=bit(w)|bit(b)|bit(r)|bit(n),veto=0;bool kr=bb.king[w]&bit(r),kn=bb.king[w]&bit(n),nr=bb.knight[n]&bit(r);
 auto add=[&](int w2,int r2,int n2,uint64_t allowed){if(!safe_formation(w2,b,r2,n2))return;uint64_t o=bit(w2)|bit(b)|bit(r2)|bit(n2);veto|=support&allowed&~o&~bb.queen_attacks(w2,o);};
 uint64_t km=bb.king[w]&~occ&~bb.king[b]&bb.king[n]&(bb.king[r]|(nr?~0ULL:0ULL));while(km){int d=pop_lsb(km);add(d,r,n,~0ULL);}
 if(kn){uint64_t rm=bb.rook_attacks(r,occ)&~occ&(bb.king[w]|bb.knight[n]);while(rm){int d=pop_lsb(rm);add(w,d,n,~bb.between[r][d]);}}
 uint64_t nm=bb.knight[n]&~occ&bb.king[w]&(kr?~0ULL:bb.knight[r]);while(nm){int d=pop_lsb(nm);add(w,r,d,~0ULL);}return veto;
}
}}

#pragma once
#include "kppvkq_check.hpp"
namespace syz::kppq_r3 {
// Exact lower bound on Black WDL from any immediate pawn capture.
inline uint8_t capture_bound(const Position& p,const kppq_r2::CheckProviders& d){
 const auto& bb=BB();int w=p.sq[0],k=p.sq[1],a=p.sq[2],b=p.sq[3],q=p.sq[4];
 uint64_t aa=bb.pawn_att[WHITE][a],ba=bb.pawn_att[WHITE][b],km=bb.king[k]&~bb.king[w],occ=bit(w)|bit(k)|bit(a)|bit(b)|bit(q);
 uint64_t qm=bb.queen_attacks(q,occ)&(bit(a)|bit(b));uint8_t v=0;
 if((km&bit(a))&&!(ba&bit(a))){v=2-d.capture_pawn(w,a,b,q);if(v==2)return v;}
 if((km&bit(b))&&!(aa&bit(b))){v=std::max(v,uint8_t(2-d.capture_pawn(w,b,a,q)));if(v==2)return v;}
 if((qm&bit(a))&&!(ba&bit(k))){v=std::max(v,uint8_t(2-d.capture_pawn(w,k,b,a)));if(v==2)return v;}
 if((qm&bit(b))&&!(aa&bit(k)))v=std::max(v,uint8_t(2-d.capture_pawn(w,k,a,b)));
 return v;
}
}

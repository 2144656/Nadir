#pragma once
#include "capture_gate.hpp"
namespace syz::knnvkq_detail {
// White is to move after a checking queen relocation. A queen capture is a
// nonlosing exit for White; a quiet move must permit a winning Black capture.
inline bool forced_capture_after_check(const EndgameRegistry::Entry& lower,int w,int b,int n,int m,int q){
    const auto& bb=BB();uint64_t W=bit(w),B=bit(b),N=bit(n),M=bit(m),Q=bit(q),occ=W|B|N|M|Q;
    if((bb.knight[n]|bb.knight[m]|(bb.king[w]&~bb.king[b]))&Q)return false;
    uint64_t km=bb.king[w]&~(occ|bb.king[b]|bb.queen_attacks(q,occ^W));
    while(km){if(!winning_capture(lower,pop_lsb(km),b,n,m,q))return false;}
    // A queen check has no other blockers. Only knight interpositions are legal.
    uint64_t seg=bb.between[q][w];
    uint64_t nm=bb.knight[n]&seg&~occ;
    while(nm){if(!winning_capture(lower,w,b,pop_lsb(nm),m,q))return false;}
    nm=bb.knight[m]&seg&~occ;
    while(nm){if(!winning_capture(lower,w,b,n,pop_lsb(nm),q))return false;}
    return true; // includes checkmate
}
inline bool checking_fork_win(const EndgameRegistry::Entry& lower,int w,int b,int n,int m,int q){
    const auto& bb=BB();uint64_t W=bit(w),B=bit(b),N=bit(n),M=bit(m),Q=bit(q),occ=W|B|N|M|Q;
    if((bb.knight[n]|bb.knight[m])&B)return false;
    uint64_t targets=bb.queen_attacks(q,occ)&~occ&bb.queen_attacks(w,occ^Q);
    targets&=~(bb.knight[n]|bb.knight[m]|(bb.king[w]&~bb.king[b]));
    while(targets){int s=pop_lsb(targets);if(!(bb.queen_attacks(s,occ^Q)&(N|M)))continue;if(forced_capture_after_check(lower,w,b,n,m,s))return true;}
    return false;
}
}

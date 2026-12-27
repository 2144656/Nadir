#pragma once
#include "fork_gate.hpp"
namespace syz::knnvkq_detail {
// Exact universal reply test, including quiet positions and stalemate.
inline bool forced_capture_after_move(const EndgameRegistry::Entry& lower,int w,int b,int n,int m,int q){
    const auto& bb=BB();uint64_t W=bit(w),B=bit(b),N=bit(n),M=bit(m),Q=bit(q),occ=W|B|N|M|Q;
    if((bb.knight[n]|bb.knight[m]|(bb.king[w]&~bb.king[b]))&Q)return false;
    bool legal=false;
    uint64_t seg=bb.between[q][w],blockers=seg&occ;
    bool aligned=bb.line[q][w]!=0;
    uint64_t nm=bb.knight[n]&~occ;
    if(aligned&&!(blockers&~N))nm&=seg;
    uint64_t checks=nm&bb.knight[b];nm^=checks;
    while(checks){legal=true;if(!winning_capture(lower,w,b,pop_lsb(checks),m,q))return false;}
    uint64_t mm=bb.knight[m]&~occ;
    if(aligned&&!(blockers&~M))mm&=seg;
    checks=mm&bb.knight[b];mm^=checks;
    while(checks){legal=true;if(!winning_capture(lower,w,b,n,pop_lsb(checks),q))return false;}
    while(nm){legal=true;if(!winning_capture(lower,w,b,pop_lsb(nm),m,q))return false;}
    while(mm){legal=true;if(!winning_capture(lower,w,b,n,pop_lsb(mm),q))return false;}
    uint64_t km=bb.king[w]&~(occ|bb.king[b]|bb.queen_attacks(q,occ^W));
    while(km){legal=true;if(!winning_capture(lower,pop_lsb(km),b,n,m,q))return false;}
    return legal||(aligned&&!blockers);
}
// Quiet queen relocations, or king moves. Null-move capture is a search filter.
inline unsigned quiet_win_kind(const EndgameRegistry::Entry& lower,int w,int b,int n,int m,int q){
    const auto& bb=BB();uint64_t W=bit(w),B=bit(b),N=bit(n),M=bit(m),Q=bit(q),occ=W|B|N|M|Q,na=bb.knight[n]|bb.knight[m];
    if(!(na&B)){
        uint64_t targets=bb.queen_attacks(q,occ)&~occ&~(na|(bb.king[w]&~bb.king[b]));
        targets&=~bb.queen_attacks(w,occ^Q);
        while(targets){int s=pop_lsb(targets);uint64_t a=bb.queen_attacks(s,occ^Q)&(N|M);
            if(!a && !(bb.king[b]&(N|M)))continue;
            if(!winning_capture(lower,w,b,n,m,s))continue;
            if(forced_capture_after_move(lower,w,b,n,m,s))return a==(N|M)?1:2;
        }
    }
    uint64_t km=bb.king[b]&~(occ|bb.king[w]|na);
    while(km){int s=pop_lsb(km);if(!winning_capture(lower,w,s,n,m,q))continue;if(forced_capture_after_move(lower,w,s,n,m,q))return 3;}
    return 0;
}
inline bool quiet_threat_win(const EndgameRegistry::Entry& lower,int w,int b,int n,int m,int q){return quiet_win_kind(lower,w,b,n,m,q)!=0;}
}

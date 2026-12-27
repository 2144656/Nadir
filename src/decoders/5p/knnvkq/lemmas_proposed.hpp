#pragma once
#include "../../../core/bitboards.hpp"
namespace syz::knnvkq_detail {
// A white capture of the queen is legal if made by a knight, or by the
// king onto a square not defended by BK. After it only BK can attack WK.
inline bool queen_capturable(int w,int b,int n,int m,int q) noexcept {
    const auto& bb=BB();
    return ((bb.knight[n]|bb.knight[m]|(bb.king[w]&~bb.king[b]))&bit(q))!=0;
}
// Universal one-move escape certificate: after every black legal move,
// White can capture Q (thus Black cannot force a win). Vacuous at terminal.
inline bool all_moves_queen_capturable(int w,int b,int n,int m,int q) noexcept {
    const auto& bb=BB();
    const uint64_t N=bb.knight[n]|bb.knight[m], W=bb.king[w], B=bb.king[b];
    const uint64_t occ=bit(w)|bit(b)|bit(n)|bit(m)|bit(q);
    const uint64_t A=N|(W&~B);
    uint64_t qm=0;
    if(N&bit(b)){
        // In knight check the only legal queen move captures the checker.
        if((bb.knight[n]&bit(b))&&bb.line[q][n]&&!(bb.between[q][n]&occ))qm|=bit(n);
        if((bb.knight[m]&bit(b))&&bb.line[q][m]&&!(bb.between[q][m]&occ))qm|=bit(m);
    }else qm=bb.queen_attacks(q,occ)&~(bit(w)|bit(b));
    if(qm&~A) return false;
    uint64_t km=B&~(W|N|bit(q)|bit(w));
    // Capturing a knight removes its attack on Q, even though the square
    // itself was never defended by that knight.
    if(km&bit(n)) {
        if(!((bb.knight[m]&bit(q))||((W&bit(q))&&!(bb.king[q]&bit(n))))) return false;
        km&=~bit(n);
    }
    if(km&bit(m)) {
        if(!((bb.knight[n]&bit(q))||((W&bit(q))&&!(bb.king[q]&bit(m))))) return false;
        km&=~bit(m);
    }
    if(N&bit(q)) return true;
    return (W&bit(q)) ? !(km&bb.king[q]) : km==0;
}
}

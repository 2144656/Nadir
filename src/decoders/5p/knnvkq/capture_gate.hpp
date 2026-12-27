#pragma once
#include "../../../core/registry.hpp"
#include "../../../core/bitboards.hpp"
namespace syz::knnvkq_detail {
// A legal capture that reaches a losing K+N position for the defender
// proves a queen-side win in unbounded chess.
inline bool lower_loss(const EndgameRegistry::Entry& lower,int w,int b,int q,int n) {
    Position p{};p.n_pieces=4;p.white_to_move=false;
    p.sq[0]=b;p.sq[1]=w;p.sq[2]=q;p.sq[3]=n;
    p.piece[0]=make_piece(WHITE,PT_KING);p.piece[1]=make_piece(BLACK,PT_KING);
    p.piece[2]=make_piece(WHITE,PT_QUEEN);p.piece[3]=make_piece(BLACK,PT_KNIGHT);
    return EndgameRegistry::eval_direct(lower,p)==WDL_LOSS;
}
inline bool winning_capture(const EndgameRegistry::Entry& lower,int w,int b,int n,int m,int q) {
    const auto& bb=BB();
    uint64_t W=bit(w),B=bit(b),N=bit(n),M=bit(m),Q=bit(q),occ=W|B|N|M|Q;
    bool cn=bb.knight[n]&B,cm=bb.knight[m]&B;
    if(!cm&&bb.line[q][n]&&!(bb.between[q][n]&occ)&&lower_loss(lower,w,b,n,m))return true;
    if(!cn&&bb.line[q][m]&&!(bb.between[q][m]&occ)&&lower_loss(lower,w,b,m,n))return true;
    uint64_t km=bb.king[b]&~bb.king[w];
    if((km&N)&&!(bb.knight[m]&N)&&lower_loss(lower,w,n,q,m))return true;
    if((km&M)&&!(bb.knight[n]&M)&&lower_loss(lower,w,m,q,n))return true;
    return false;
}
}

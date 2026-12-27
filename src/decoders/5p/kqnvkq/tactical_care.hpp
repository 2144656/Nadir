#pragma once
namespace qnq {
// Removing the checking queen by a legal capture leaves the defender at
// least a draw. A safe king capture of White's queen also refutes a Black
// loss in the knight-check plane (KQvKN is never won by the knight side).
inline uint64_t tactical_care(int i,int k,int x,int y){
    const auto& bb=BB();int w=SYM().kp_wk[k],b=SYM().kp_bk[k];
    uint64_t o=bit(w)|bit(b)|bit(x)|bit(y);
    uint64_t m=checked_row_care(i,k,x,y);
    if(i==0)return m&~(queen_fast(bb,x,o)|bb.knight[y]|(bb.king[w]&~bb.king[b]));
    if(i==2)return m&~(queen_fast(bb,x,o)|(bb.king[b]&~(bb.king[w]|bb.knight[y])));
    return m;
}
// Knight-check plane rotated: x=checking WN, y=BQ, variable WQ.
inline uint64_t knight_queen_care(int k,int n,int z){
    const auto& bb=BB();int w=SYM().kp_wk[k],b=SYM().kp_bk[k];
    uint64_t o=bit(w)|bit(b)|bit(n)|bit(z);
    if(popcount64(o)!=4||!(bb.knight[b]&bit(n)))return 0;
    uint64_t m=~o&~(bb.king[b]&~(bb.king[w]|bb.knight[n]));
    if(ray_check(w,z,o))m&=bb.between[w][z];
    return m;
}
}

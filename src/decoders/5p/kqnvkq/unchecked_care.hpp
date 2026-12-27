#pragma once
namespace qnq {
// Unchecked losses: same legal capture veto as checked losses, but the
// variable queen must NOT attack the side-to-move king.
inline uint64_t unchecked_care(int t,int k,int x,int y){
    const auto& bb=BB();int w=SYM().kp_wk[k],b=SYM().kp_bk[k];
    uint64_t o=bit(w)|bit(b)|bit(x)|bit(y);
    if(popcount64(o)!=4)return 0;
    if(t){ // variable BQ, x=WQ,y=WN, White to move
        if(bb.knight[y]&bit(b))return 0;
        uint64_t m=~(o|queen_fast(bb,w,o)|queen_fast(bb,x,o)|bb.knight[y]|(bb.king[w]&~bb.king[b]));
        if(ray_check(b,x,o))m&=bb.between[b][x];
        return m;
    }
    // variable WQ, x=WN,y=BQ, Black to move
    if(bb.knight[x]&bit(b))return 0;
    uint64_t m=~(o|queen_fast(bb,b,o)|queen_fast(bb,y,o)|(bb.king[b]&~(bb.king[w]|bb.knight[x])));
    if(ray_check(w,y,o))m&=bb.between[w][y];
    return m;
}
}

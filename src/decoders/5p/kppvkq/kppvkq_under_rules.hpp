#pragma once
#include "../../../core/bitboards.hpp"
#include "../../../core/registry.hpp"
namespace syz::kppq_r2 {
struct UnderProviders {
    const EndgameRegistry::Entry *rook,*bishop,*knight,*queenpawn,*queenknight;
    uint8_t probe(const EndgameRegistry::Entry* e,const Position& p)const {return EndgameRegistry::eval_direct(*e,p);}
    uint8_t bare(int w,int k,int t,int s,unsigned type)const {
        Position c{};c.n_pieces=4;c.white_to_move=false;c.sq[0]=w;c.sq[1]=k;c.sq[2]=t;c.sq[3]=s;c.piece[0]=6;c.piece[1]=14;c.piece[2]=type;c.piece[3]=1;
        return 2-probe(type==2?knight:type==3?bishop:rook,c);
    }
    uint8_t after_black_capture(int w,int k,int t,int q,unsigned type)const {
        Position c{};c.n_pieces=4;c.white_to_move=false;c.sq[0]=k^56;c.sq[1]=w^56;c.sq[2]=q^56;c.sq[3]=t^56;c.piece[0]=6;c.piece[1]=14;c.piece[2]=5;c.piece[3]=8+type;
        return probe(type==1?queenpawn:queenknight,c);
    }
};
// Lower bound on the pawn side's WDL after a quiet knight promotion
// that attacks both BK and Q. Every legal black reply is either a king
// move or a queen capture of the checking knight. After a quiet king
// move, N captures Q; use the exact KNPvK result as a lower bound.
inline uint8_t knight_fork(int w,int k,int t,int s,int q,const UnderProviders& d){
    const auto& bb=BB();uint64_t occ=bit(w)|bit(k)|bit(t)|bit(s)|bit(q),pa=bb.pawn_att[WHITE][s],na=bb.knight[t];
    uint8_t best=2;
    if((bb.queen_attacks(q,occ)&bit(t))&&!(pa&bit(k))){best=std::min(best,d.after_black_capture(w,k,s,t,1));if(!best)return best;}
    auto km=bb.king[k]&~(bb.king[w]|bit(w)|bit(q));
    if((km&bit(t))&&!(pa&bit(t))){best=std::min(best,d.after_black_capture(w,t,s,q,1));if(!best)return best;}
    if((km&bit(s))&&!(na&bit(s))){best=std::min(best,d.after_black_capture(w,s,t,q,2));if(!best)return best;}
    km&=~(bit(t)|bit(s)|pa|na);
    while(km){int x=pop_lsb(km);best=std::min(best,d.bare(w,x,q,s,2));if(!best)return best;}
    // No replies means checkmate (the knight checks BK).
    return best;
}
inline uint8_t under_bound(const Position& p,uint8_t best,const UnderProviders& d){
    if(best==2)return best;const auto& bb=BB();int w=p.sq[0],k=p.sq[1],q=p.sq[4];uint64_t occ=bb.occupancy(p);
    for(int i=2;i<=3;i++){
        int s=p.sq[i],other=p.sq[5-i];if(s<48)continue;
        // Capture promotion eliminates the opposing queen: exact 4p transition.
        if(bb.pawn_att[WHITE][s]&bit(q))for(unsigned type=4;type>=2;type--){best=std::max(best,d.bare(w,k,q,other,type));if(best==2)return best;}
        int t=s+8;auto n=bb.knight[t];if(!(n&bit(k))||!(n&bit(q))||(occ&bit(t)))continue;
        if(bb.queen_attacks(w,(occ^bit(s))|bit(t))&bit(q))continue;
        best=std::max(best,knight_fork(w,k,t,other,q,d));if(best==2)return best;
    }
    return best;
}
}

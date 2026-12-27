#pragma once
#include "../../../core/bitboards.hpp"
#include "../../../core/registry.hpp"
namespace syz::kppvkq_detail {
// White minimax over non-promotions. The promotion boundary is evaluated separately.
// Inputs use the SDK's KPPvKQ ordering; identical pawns need not be sorted.
// Quiet children have Black to move; the only nonpromotion capture is Q.
// If promotion exists but no nonpromotion exists, baseline is LOSS, not stalemate.
template<class Quiet,class Capture>
inline uint8_t white_baseline(const Position& p,Quiet quiet,Capture capture,bool& promo,uint8_t threshold=2) {
    const auto& bb=BB(); int w=p.sq[0],k=p.sq[1],a=p.sq[2],b=p.sq[3],q=p.sq[4];
    uint64_t pawns=bit(a)|bit(b),occ=pawns|bit(w)|bit(k)|bit(q);
    auto safe=[&](int wk,uint64_t o){return !(bb.queen_attacks(wk,o)&bit(q));};
    bool any=false; uint8_t best=WDL_LOSS; promo=false;
    Position c=p;c.white_to_move=false;c.ep_sq=NO_EP;
    uint64_t moves=bb.king[w]&~(pawns|bb.king[k]|bit(k));
    // Prioritize capture of the queen; after capture there are only two white pawns.
    if(moves&bit(q)) {any=true;c.sq[0]=q;c.n_pieces=4;best=2-capture(c);c.n_pieces=5;if(best>=threshold)return best;}
    moves &= ~bit(q);
    while(moves){int t=pop_lsb(moves);if(!safe(t,(occ^bit(w))|bit(t)))continue;any=true;c.sq[0]=t;auto v=uint8_t(2-quiet(c));if(v>best)best=v;if(best>=threshold)return best;}
    c.sq[0]=w;
    for(int i=2;i<=3;i++){
        int s=p.sq[i],t=s+8; c.sq[i]=s;
        if(bb.pawn_att[WHITE][s]&bit(q)){
            if(s>=48) {promo=true;}
            else {any=true;c.sq[i]=q;c.n_pieces=4;auto v=uint8_t(2-capture(c));c.n_pieces=5;c.sq[i]=s;if(v>best)best=v;if(best>=threshold)return best;}
        }
        if(occ&bit(t))continue;
        if(safe(w,(occ^bit(s))|bit(t))){
            if(s>=48)promo=true;
            else {any=true;c.sq[i]=t;auto v=uint8_t(2-quiet(c));c.sq[i]=s;if(v>best)best=v;if(best>=threshold)return best;}
        }
        if(s<16 && !(occ&bit(t+8)) && safe(w,(occ^bit(s))|bit(t+8))){any=true;c.sq[i]=t+8;auto v=uint8_t(2-quiet(c));c.sq[i]=s;if(v>best)best=v;if(best>=threshold)return best;}
    }
    if(!any&&!promo)return safe(w,occ)?WDL_DRAW:WDL_LOSS;
    return best;
}
}
namespace syz::kppvkq_detail {
// Projection is a predictor, NOT a theorem: removing the spare pawn changes the game.
// It is used only when the projected position is locally legal. The residual fixes
// every disagreement, including underpromotions and spare-pawn tactics.
template<class Equal,class Bare>
inline uint8_t promotion_prediction(const Position& p,uint8_t base,Equal equal,Bare bare) {
    const auto& bb=BB();int w=p.sq[0],k=p.sq[1],q=p.sq[4];
    uint64_t occ=bb.occupancy(p);uint8_t best=base;
    for(int i=2;i<=3;i++) {
        int s=p.sq[i],other=p.sq[5-i];if(s<48)continue;
        // Queen capture on the promotion move is a genuine four-piece transition.
        if(bb.pawn_att[WHITE][s]&bit(q)) {
            Position c{};c.n_pieces=4;c.white_to_move=false;
            c.sq[0]=w;c.sq[1]=k;c.sq[2]=q;c.sq[3]=other;
            c.piece[0]=6;c.piece[1]=14;c.piece[2]=5;c.piece[3]=1;
            uint8_t v=2-bare(c);if(v>best)best=v;if(best==2)return best;
        }
        int t=s+8;if(occ&bit(t))continue;
        uint64_t o=(occ^bit(s))|bit(t);
        if(bb.queen_attacks(w,o)&bit(q))continue;
        // The remaining pawn may shield WK; if deletion makes the projection illegal,
        // use DRAW as a neutral prediction and let the residual correct it.
        uint8_t v=WDL_DRAW;
        if(!(bb.queen_attacks(w,o^bit(other))&bit(q))) {
            Position c{};c.n_pieces=4;c.white_to_move=false;
            c.sq[0]=w;c.sq[1]=k;c.sq[2]=t;c.sq[3]=q;
            c.piece[0]=6;c.piece[1]=14;c.piece[2]=5;c.piece[3]=13;
            v=2-equal(c);
        }
        if(v>best)best=v;if(best==2)return best;
    }
    return best;
}
}

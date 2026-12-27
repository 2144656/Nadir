#pragma once
#include "../../../core/bitboards.hpp"
#include "../../../core/registry.hpp"
namespace syz::kppq_r2 {
struct CheckProviders {
    const EndgameRegistry::Entry *two,*one,*promo;
    uint8_t probe(const EndgameRegistry::Entry* e,const Position& p)const {return EndgameRegistry::eval_direct(*e,p);}
    uint8_t capture_pawn(int w,int k,int p,int q)const {
        Position c{};c.n_pieces=4;c.white_to_move=false;c.sq[0]=k^56;c.sq[1]=w^56;c.sq[2]=q^56;c.sq[3]=p^56;c.piece[0]=6;c.piece[1]=14;c.piece[2]=5;c.piece[3]=9;return probe(one,c);
    }
    uint8_t capture_queen(int w,int k,int a,int b,int q)const {
        const auto& bb=BB();uint8_t best=0;
        Position c{};c.n_pieces=4;c.white_to_move=false;c.sq[0]=w;c.sq[1]=k;c.piece[0]=6;c.piece[1]=14;c.piece[2]=c.piece[3]=1;
        if((bb.king[w]&bit(q))&&!(bb.king[k]&bit(q))){c.sq[0]=q;c.sq[2]=a;c.sq[3]=b;best=2-probe(two,c);if(best==2)return best;c.sq[0]=w;}
        for(int i=0;i<2;i++){int s=i?b:a,o=i?a:b;if(!(bb.pawn_att[WHITE][s]&bit(q)))continue;
            c.sq[2]=q;c.sq[3]=o;c.piece[2]=s>=48?5:1;uint8_t v=2-probe(s>=48?promo:two,c);best=std::max(best,v);if(best==2)return best;
        }
        return best;
    }
};
// Exact interval over Black evasions. The lower bound on white quiet children
// is their best immediate queen capture, the upper bound is WIN. On captures
// of a pawn both endpoints are exact. The interval collapses iff certified.
inline uint8_t check_cert(const Position& p,const CheckProviders& d){
    const auto& bb=BB();int w=p.sq[0],k=p.sq[1],a=p.sq[2],b=p.sq[3],q=p.sq[4];
    uint64_t aa=bb.pawn_att[WHITE][a],ba=bb.pawn_att[WHITE][b],pa=aa|ba;
    if(!(pa&bit(k))||!((pa|bb.king[w])&bit(q)))return WDL_ABSTAIN;
    int checker=(aa&bit(k))?a:b,other=checker==a?b:a;uint64_t occ=bit(w)|bit(k)|bit(a)|bit(b)|bit(q);
    uint8_t lo=2,hi=2;
    auto exact=[&](int wk,int bk,int s,int queen){auto v=d.capture_pawn(wk,bk,s,queen);lo=std::min(lo,v);hi=std::min(hi,v);};
    // A queen can evade a pawn check only by capturing the checking pawn.
    if(bb.queen_attacks(q,occ)&bit(checker)){exact(w,k,other,checker);if(!hi)return WDL_WIN;}
    auto km=bb.king[k]&~(bb.king[w]|bit(w)|bit(q));
    if((km&bit(a))&&!(ba&bit(a))){exact(w,a,b,q);if(!hi)return WDL_WIN;}
    if((km&bit(b))&&!(aa&bit(b))){exact(w,b,a,q);if(!hi)return WDL_WIN;}
    km&=~(pa|bit(a)|bit(b));
    while(km){int x=pop_lsb(km);auto v=d.capture_queen(w,x,a,b,q);lo=std::min(lo,v);if(lo<hi && lo==0)return WDL_ABSTAIN;}
    return lo==hi?uint8_t(2-hi):WDL_ABSTAIN;
}
}

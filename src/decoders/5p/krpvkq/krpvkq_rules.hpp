#pragma once
#include "../../../core/lookahead.hpp"
namespace syz::krpvkq_detail {
// Only invoke Eval on actual legal material conversions. Eval returns child STM WDL.
template<class Eval> inline uint8_t black_capture_bound(const Position& p, Eval&& eval) {
    uint8_t lower=WDL_LOSS;
    const auto& bb=BB(); int w=p.sq[0],k=p.sq[1],r=p.sq[2],a=p.sq[3],q=p.sq[4];
    uint64_t occ=bit(w)|bit(k)|bit(r)|bit(a)|bit(q);
    uint64_t ka=bb.king[k];
    for(int i:{2,3}) {
        int d=p.sq[i],j=5-i;
        for(int m:{4,1}) {
            if(m==4?(!bb.line[q][d]||(bb.between[q][d]&occ)):!(ka&bit(d)))continue;
            int nk=m==1?d:k;
            uint64_t oc=occ^bit(p.sq[m]);
            if(bb.chebyshev[w][nk]<=1)continue;
            if(j==3?(bb.pawn_att[WHITE][a]&bit(nk)):(bb.is_orth(r,nk)&&!(bb.between[r][nk]&oc)))continue;
            Position c=p;c.sq[m]=d;
            for(int l=i;l<4;++l){c.sq[l]=c.sq[l+1];c.piece[l]=c.piece[l+1];}
            c.n_pieces=4;c.white_to_move=true;
            lower=std::max<uint8_t>(lower,2-eval(c));if(lower==WDL_WIN)return lower;
        }
    }
    return lower;
}
template<class Eval> inline bool black_capture_win(const Position& p, Eval&& eval){return black_capture_bound(p,eval)==WDL_WIN;}
// Lower bound on White's WDL through immediate conversions. An unavailable
// conversion contributes LOSS (no claim about the actual five-piece WDL).
template<class Eval> inline uint8_t white_conversion_bound(const Position& p,Eval&& eval){
    const auto& bb=BB();int w=p.sq[0],k=p.sq[1],r=p.sq[2],a=p.sq[3],q=p.sq[4];
    uint64_t occ=bit(w)|bit(k)|bit(r)|bit(a)|bit(q),qb=bit(q);
    uint8_t best=WDL_LOSS;
    auto cap=[&](int i){Position c=p;c.sq[i]=q;c.n_pieces=4;c.white_to_move=false;best=std::max<uint8_t>(best,2-eval(c));return best==WDL_WIN;};
    if((bb.king[w]&qb)&&bb.chebyshev[k][q]>1&&cap(0))return best;
    if(bb.is_orth(r,q)&&!(bb.between[r][q]&occ)&&cap(2))return best;
    if(a<48){if(bb.pawn_att[WHITE][a]&qb)cap(3);return best;}
    auto promo=[&](int d,bool capture){
        Position c=p;c.sq[3]=d;c.white_to_move=false;if(capture)c.n_pieces=4;
        for(auto pt:{PT_QUEEN,PT_ROOK,PT_BISHOP,PT_KNIGHT}){Position t=c;t.piece[3]=pt;normalize_piece_order(t);best=std::max<uint8_t>(best,2-eval(t));if(best==WDL_WIN)return true;}
        return false;
    };
    if((bb.pawn_att[WHITE][a]&qb)&&promo(q,true))return best;
    if(!(occ&bit(a+8))&&(!bb.line[q][w]||(bb.between[q][w]&((occ^bit(a))|bit(a+8)))))promo(a+8,false);
    return best;
}
// Upper bound on Black WDL. LOSS proves exact loss; DRAW proves nonwin.
// WIN is abstention. All legal replies are included in the minimax bound.
// Specialized exact checked-evasion geometry. The caller guarantees check.
// OnlyLoss=true is a zero/nonzero predicate, NOT a numerical upper bound
// when it stops at DRAW. Use the default for the three-valued upper bound.
template<bool OnlyLoss=false,class Eval> inline uint8_t conversion_upper(const Position& p,Eval&& eval){
    const auto& bb=BB();int w=p.sq[0],k=p.sq[1],r=p.sq[2],a=p.sq[3],q=p.sq[4];
    uint64_t wb=bit(w),kb=bit(k),rb=bit(r),ab=bit(a),qb=bit(q),occ=wb|kb|rb|ab|qb;
    uint64_t paw=bb.pawn_att[WHITE][a],rook=bb.rook_attacks(r,occ^kb);
    uint64_t km=bb.king[k]&~(wb|qb|bb.king[w]|rook|paw);
    bool pcheck=paw&kb,rcheck=rook&kb;
    uint64_t qm=0;
    // Only a capture of a checker or an interposition can answer check.
    if(pcheck){if(!rcheck&&bb.line[q][a]&&!(bb.between[q][a]&occ)&&(!bb.is_orth(r,k)||(bb.between[r][k]&(occ^qb))))qm=ab;}
    else if(rcheck)qm=bb.queen_attacks(q,occ)&(bb.between[r][k]|rb);
    uint8_t upper=WDL_LOSS;
    Position c=p;c.white_to_move=true;
    auto capture=[&](int i,int j){
        Position t=c;t.sq[i]=p.sq[j];for(int z=j;z<4;z++){t.sq[z]=t.sq[z+1];t.piece[z]=t.piece[z+1];}t.n_pieces=4;
        upper=std::max<uint8_t>(upper,2-eval(t));return OnlyLoss?upper!=WDL_LOSS:upper==WDL_WIN;
    };
    if((km&rb)&&capture(1,2))return upper;
    if((km&ab)&&capture(1,3))return upper;
    if((qm&rb)&&capture(4,2))return upper;
    if((qm&ab)&&capture(4,3))return upper;
    km&=~(rb|ab);qm&=~(rb|ab);
    // The queen is fixed after a king escape. Its rook/pawn capture
    // availability is independent of legal BK destinations (BK cannot
    // interpose on an attacked rook ray). For the rest, promotion needs
    // an empty target and a shield on the Q-WK line after the pawn moves.
    if(km&&!(paw&qb)&&!(bb.is_orth(r,q)&&!(bb.between[r][q]&(occ^kb)))){
        uint64_t need=(bb.king[w]&qb)?km&bb.king[q]:km;
        if(need){
            uint64_t t=a>=48?bit(a+8):0;
            if(!t||(t&(occ^kb))||(need&t))return WDL_WIN;
            uint64_t b=bb.between[q][w];
            if(bb.line[q][w]&&!(b&((occ^kb^ab)|t))&&(need&~b))return WDL_WIN;
        }
    }
    while(km){c.sq[1]=pop_lsb(km);upper=std::max<uint8_t>(upper,2-white_conversion_bound(c,eval));if(OnlyLoss?upper!=WDL_LOSS:upper==WDL_WIN)return upper;}
    c.sq[1]=k;
    while(qm){c.sq[4]=pop_lsb(qm);upper=std::max<uint8_t>(upper,2-white_conversion_bound(c,eval));if(OnlyLoss?upper!=WDL_LOSS:upper==WDL_WIN)return upper;}
    return upper;
}
}

namespace syz::krpvkq_detail {
// A checking queen fork with only king replies, all allowing winning captures.
template<class Eval> inline bool check_fork_loss(const Position& p,Eval&& leaf){
    const auto& bb=BB();int w=p.sq[0],k=p.sq[1],r=p.sq[2],a=p.sq[3],q=p.sq[4];
    uint64_t wb=bit(w),kb=bit(k),rb=bit(r),ab=bit(a),qb=bit(q),occ=wb|kb|rb|ab|qb;
    uint64_t qa=bb.queen_attacks(q,occ^wb),rk=bb.rook_attacks(r,occ);
    if(!(qa&wb)||!(qa&(rb|ab)))return false;
    uint64_t b=bb.between[q][w]|qb;
    if(rk&b)return false;
    if(bb.pawn_att[WHITE][a]&qb)return false;
    if(!(occ&bit(a+8))){if(b&bit(a+8))return false;if(a<16&&!(occ&bit(a+16))&&(b&bit(a+16)))return false;}
    if((bb.king[w]&qb)&&!(bb.king[k]&qb))return false;
    uint64_t km=bb.king[w]&~(kb|rb|ab|bb.king[k]|qa|qb);
    Position t=p;t.white_to_move=false;
    while(km){t.sq[0]=pop_lsb(km);if(!black_capture_win(t,leaf))return false;}
    return true;
}
inline uint64_t quiet_queen_sources(const Position& p){
    const auto& bb=BB();int w=p.sq[0],k=p.sq[1],r=p.sq[2],a=p.sq[3],q=p.sq[4];
    uint64_t occ=bit(w)|bit(k)|bit(r)|bit(a);
    if((bb.pawn_att[WHITE][a]&bit(k))||(bb.rook_attacks(r,occ|bit(q))&bit(k)))return 0;
    return bb.queen_attacks(q,occ)&~occ;
}
template<class Eval> inline bool black_fork_win(const Position& p,Eval&& leaf){
    const auto& bb=BB();int w=p.sq[0],k=p.sq[1],r=p.sq[2],a=p.sq[3],q=p.sq[4];
    uint64_t wb=bit(w),kb=bit(k),rb=bit(r),ab=bit(a),occ=wb|kb|rb|ab;
    if(bb.pawn_att[WHITE][a]&kb)return false;
    uint64_t d=bb.queen_attacks(w,occ)&bb.queen_attacks(q,occ)&~occ;
    if((bb.rook_attacks(r,occ)&kb))d&=bb.between[r][k];
    d&=bb.queen_attacks(r,occ)|bb.queen_attacks(a,occ);
    d&=~(bb.rook_attacks(r,occ)|bb.pawn_att[WHITE][a]);
    Position t=p;t.white_to_move=true;
    while(d){t.sq[4]=pop_lsb(d);if(check_fork_loss(t,leaf))return true;}
    return false;
}
}

namespace syz::krpvkq_detail {
// Fast necessary gate: Q is currently capturable by at least one White
// piece, geometrically (legality and resulting WDL checked later).
// This deliberately omits some valid promotion-based proofs.
inline bool unchecked_gate(const Position& p){
    const auto& bb=BB();int w=p.sq[0],k=p.sq[1],r=p.sq[2],a=p.sq[3],q=p.sq[4];
    if((bb.pawn_att[WHITE][a]&bit(q))||((bb.king[w]&bit(q))&&bb.chebyshev[k][q]>1))return true;
    return bb.is_orth(r,q)&&!(bb.between[r][q]&(bit(w)|bit(k)|bit(a)));
}
// Legal unchecked move sets and pressure filter, then exact conversions.
// A root with no legal moves is stalemate, not loss.
template<bool OnlyLoss=false,class Eval> inline uint8_t unchecked_upper(const Position& p,Eval&& eval){
    const auto&bb=BB();int w=p.sq[0],k=p.sq[1],r=p.sq[2],a=p.sq[3],q=p.sq[4];
    uint64_t wb=bit(w),kb=bit(k),rb=bit(r),ab=bit(a),qb=bit(q),fixed=wb|kb|rb|ab,occ=fixed|qb;
    uint64_t paw=bb.pawn_att[WHITE][a],rook=bb.rook_attacks(r,occ^kb);
    uint64_t km=bb.king[k]&~(wb|qb|bb.king[w]|rook|paw);
    uint64_t qm=bb.queen_attacks(q,fixed)&~(wb|kb);
    // If the queen shields BK from WR, only on-ray moves or R capture.
    uint64_t ray=bb.rook_attacks(r,fixed);
    if(ray&kb)qm&=bb.between[r][k]|rb;
    if(!(km|qm))return WDL_DRAW;
    uint64_t qquiet=qm&~(rb|ab),kquiet=km&~(rb|ab);
    uint64_t take=ray|paw|(bb.king[w]&~bb.king[k]);
    uint64_t promo=0;
    if(a>=48&&!(fixed&bit(a+8)))promo=~(bit(a+8)|bb.queen_attacks(w,(fixed^ab)|bit(a+8)));
    // If Q can move to a square without immediate capture or legal
    // forward promotion, the all-replies conversion bound cannot prove nonwin.
    if(qquiet&~(take|promo))return WDL_WIN;
    if(kquiet&&!(paw&qb)&&!(rook&qb)){
        uint64_t need=(bb.king[w]&qb)?kquiet&bb.king[q]:kquiet;
        if(need){uint64_t t=a>=48?bit(a+8):0;if(!t||(t&(occ^kb))||(need&t))return WDL_WIN;
            uint64_t b=bb.between[q][w];if(bb.line[q][w]&&!(b&((occ^kb^ab)|t))&&(need&~b))return WDL_WIN;
        }
    }
    uint8_t upper=WDL_LOSS;Position c=p;c.white_to_move=true;
    auto cap=[&](int i,int j){Position t=c;t.sq[i]=p.sq[j];for(int z=j;z<4;z++){t.sq[z]=t.sq[z+1];t.piece[z]=t.piece[z+1];}t.n_pieces=4;upper=std::max<uint8_t>(upper,2-eval(t));return OnlyLoss?upper!=WDL_LOSS:upper==WDL_WIN;};
    if((km&rb)&&cap(1,2))return upper;if((km&ab)&&cap(1,3))return upper;
    if((qm&rb)&&cap(4,2))return upper;if((qm&ab)&&cap(4,3))return upper;
    while(kquiet){c.sq[1]=pop_lsb(kquiet);upper=std::max<uint8_t>(upper,2-white_conversion_bound(c,eval));if(OnlyLoss?upper!=WDL_LOSS:upper==WDL_WIN)return upper;}
    c.sq[1]=k;while(qquiet){c.sq[4]=pop_lsb(qquiet);upper=std::max<uint8_t>(upper,2-white_conversion_bound(c,eval));if(OnlyLoss?upper!=WDL_LOSS:upper==WDL_WIN)return upper;}
    return upper;
}
}

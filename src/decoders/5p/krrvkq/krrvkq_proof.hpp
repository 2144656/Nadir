#pragma once
#include "../../../core/lookahead.hpp"
namespace syz::krrvkq_detail {
// Exact capture boundary. Evaluate only the small set of geometrically possible captures.
// The supplied lower() returns side-to-move WDL on the smaller material.
template<class Lower> inline bool winning_capture(const Position& p,const Lower& lower){
    const auto& bb=BB(); const uint64_t occ=bb.occupancy(p);
    const Color stm=p.white_to_move?WHITE:BLACK, opp=p.white_to_move?BLACK:WHITE;
    const int king=stm==WHITE?0:1;
    for(int i=0;i<p.n_pieces;i++) if(piece_color(p.piece[i])==stm){
        uint64_t att=bb.piece_attacks(p.piece[i],p.sq[i],occ);
        for(int j=2;j<p.n_pieces;j++) if(piece_color(p.piece[j])==opp && (att&bit(p.sq[j]))){
            Position c=p;c.white_to_move=!p.white_to_move;c.sq[i]=p.sq[j];
            for(int a=j+1;a<c.n_pieces;a++){c.sq[a-1]=c.sq[a];c.piece[a-1]=c.piece[a];}
            --c.n_pieces;
            if(!bb.is_attacked_by(c,c.sq[king],opp,occ^bit(p.sq[i]))){
                normalize_piece_order(c); if(lower(c)==WDL_LOSS)return true;
            }
        }
    }
    return false;
}
// Capture enumeration for this fixed material. Return false on early exit.
// The same code serves winning-capture recognition and universal loss proofs.
template<class Callback> inline bool each_capture(const Position& p,const Callback& cb){
    const auto& bb=BB();int w=p.sq[0],b=p.sq[1],r=p.sq[2],s=p.sq[3],q=p.sq[4];
    uint64_t occ=bit(w)|bit(b)|bit(r)|bit(s)|bit(q);
    Position c=p;c.n_pieces=4;c.white_to_move=!p.white_to_move;c.sq[4]=NO_SQUARE;c.piece[4]=0;
    if(p.white_to_move){
        if((bb.king[w]&bit(q))&&!(bb.king[b]&bit(q))){c.sq[0]=q;if(!cb(c))return false;c.sq[0]=w;}
        if(bb.is_orth(r,q)&&!(bb.between[r][q]&occ)){c.sq[2]=q;c.sq[3]=s;if(c.sq[2]>c.sq[3])std::swap(c.sq[2],c.sq[3]);if(!cb(c))return false;}
        if(bb.is_orth(s,q)&&!(bb.between[s][q]&occ)){c.sq[2]=r;c.sq[3]=q;if(c.sq[2]>c.sq[3])std::swap(c.sq[2],c.sq[3]);if(!cb(c))return false;}
        return true;
    }
    c.piece[3]=make_piece(BLACK,PT_QUEEN);
    for(int i=0;i<2;i++){int target=i?s:r,other=i?r:s;c.sq[2]=other;c.sq[3]=q;
        if((bb.king[b]&bit(target))&&!(bb.king[w]&bit(target))&&!(bb.is_orth(other,target)&&!(bb.between[other][target]&(occ^bit(b))))){c.sq[1]=target;if(!cb(c))return false;c.sq[1]=b;}
        if((bb.is_orth(q,target)||bb.is_diag(q,target))&&!(bb.between[q][target]&occ)&&!(bb.is_orth(other,b)&&!(bb.between[other][b]&(occ^bit(q))))){c.sq[3]=target;if(!cb(c))return false;}
    }
    return true;
}
inline bool white_capture_win(const Position& p);
template<class Lower> inline bool fast_capture(const Position& p,const Lower& lower){if(p.white_to_move)return white_capture_win(p);return !each_capture(p,[&](const Position& c){return lower(c)!=WDL_LOSS;});}
// Exact quiet destinations after deleting the moving piece. For checked/pinned
// positions only interposition squares survive. For CheckOnly, the additional
// preimage intersects the opponent's checking rays (including discoveries).
template<bool CheckOnly=false,class Callback> inline bool each_quiet(const Position& p,const Callback& cb){
    const auto& bb=BB();int w=p.sq[0],b=p.sq[1],r=p.sq[2],s=p.sq[3],q=p.sq[4];
    uint64_t occ=bit(w)|bit(b)|bit(r)|bit(s)|bit(q);Position c=p;c.white_to_move=!p.white_to_move;
    if(p.white_to_move){
        uint64_t fixed=occ^bit(w),d=bb.king[w]&~occ&~bb.king[b]&~bb.queen_attacks(q,fixed);
        if constexpr(CheckOnly){uint64_t v=bb.rook_attacks(b,fixed)&(bit(r)|bit(s)),check=0;while(v)check|=~bb.between[b][pop_lsb(v)];d&=check;}
        while(d){c.sq[0]=pop_lsb(d);if(!cb(c))return false;}c.sq[0]=w;
        for(int i=0;i<2;i++){int a=i?s:r,other=i?r:s;fixed=occ^bit(a);
            uint64_t permitted=~occ;if((bb.is_orth(w,q)||bb.is_diag(w,q))&&!(bb.between[w][q]&fixed))permitted&=bb.between[w][q];if(!permitted)continue;
            d=bb.rook_attacks(a,occ)&permitted;
            if constexpr(CheckOnly){uint64_t ray=bb.rook_attacks(b,fixed),check=ray;if(ray&bit(other))check|=~bb.between[b][other];d&=check;}
            while(d){c.sq[2+i]=pop_lsb(d);if(!cb(c))return false;}c.sq[2+i]=a;
        }
    }else{
        uint64_t fixed=occ^bit(b),d=bb.king[b]&~occ&~bb.king[w]&~(bb.rook_attacks(r,fixed)|bb.rook_attacks(s,fixed));
        if constexpr(CheckOnly){if((bb.is_orth(w,q)||bb.is_diag(w,q))&&!(bb.between[w][q]&fixed))d&=~bb.between[w][q];else d=0;}
        while(d){c.sq[1]=pop_lsb(d);if(!cb(c))return false;}c.sq[1]=b;
        fixed=occ^bit(q);uint64_t permitted=~occ,check=bb.rook_attacks(b,fixed)&(bit(r)|bit(s));while(check)permitted&=bb.between[b][pop_lsb(check)];if(!permitted)return true;
        d=bb.queen_attacks(q,occ)&permitted;if constexpr(CheckOnly)d&=bb.queen_attacks(w,fixed);
        while(d){c.sq[4]=pop_lsb(d);if(!cb(c))return false;}
    }
    return true;
}
// L2: terminal mate, or EVERY legal move is a losing capture boundary or
// gives the opponent an immediate winning capture. No cycles, no heuristics.
// Precondition: checked five-piece root. Nonchecked roots intentionally not certified.
template<class Lower> inline bool loss_certificate(const Position& p,const Lower& lower){
    return for_each_legal_move<true>(p,[&](const MoveInfo& m){
        return m.is_capture?lower(m.child)==WDL_WIN:winning_capture(m.child,lower);
    });
}
template<class Lower> inline bool fast_loss_certificate(const Position& p,const Lower& lower){
    return each_quiet(p,[&](const Position& c){return fast_capture(c,lower);})&&each_capture(p,[&](const Position& c){return lower(c)==WDL_WIN;});
}
// For any fixed KRRvK configuration, the only drawn black-to-move
// positions are stalemates. Compute all non-stalemating black king squares.
inline uint64_t king_neighborhood(uint64_t x){
    uint64_t h=((x&~FILE_H_BB)<<1)|((x&~FILE_A_BB)>>1);
    return h|((x|h)<<8)|((x|h)>>8);
}
inline uint64_t bare_king_loss_mask(int w,int r,int s){
    const auto& bb=BB();uint64_t o=bit(w)|bit(r)|bit(s);
    uint64_t a=bb.king[w]|bb.rook_attacks(r,o)|bb.rook_attacks(s,o);
    return a|king_neighborhood(~a);
}
inline bool bare_king_loses_at(int w,int b,int r,int s){
    const auto& bb=BB();uint64_t fixed=bit(w)|bit(r)|bit(s);
    if((bb.is_orth(r,b)&&!(bb.between[r][b]&fixed))||(bb.is_orth(s,b)&&!(bb.between[s][b]&fixed)))return true;
    return (bb.king[b]&~(bb.king[w]|bb.rook_attacks(r,fixed)|bb.rook_attacks(s,fixed)))!=0;
}
inline bool white_capture_win(const Position& p){
    const auto& bb=BB();int w=p.sq[0],b=p.sq[1],r=p.sq[2],s=p.sq[3],q=p.sq[4];
    if((bb.king[w]&bit(q))&&!(bb.king[b]&bit(q))&&bare_king_loses_at(q,b,r,s))return true;
    uint64_t fixed=bit(w)|bit(b)|bit(r)|bit(s);
    if(bb.is_orth(r,q)&&!(bb.between[r][q]&fixed)&&bare_king_loses_at(w,b,q,s))return true;
    if(bb.is_orth(s,q)&&!(bb.between[s][q]&fixed)&&bare_king_loses_at(w,b,r,q))return true;
    return false;
}
// All positions of the black king, after a quiet black king evasion,
// where White can capture Q into a winning KRRvK boundary.
inline uint64_t queen_capture_win_mask(int w,int r,int s,int q,uint64_t need){
    const auto& bb=BB();uint64_t fixed=bit(w)|bit(r)|bit(s)|bit(q),out=0;
    if(bb.is_orth(r,q)&&!(bb.between[r][q]&fixed)){
        out|=need&~bb.between[r][q]&bare_king_loss_mask(w,q,s);if(out==need)return out;
    }
    if(bb.is_orth(s,q)&&!(bb.between[s][q]&fixed)){
        out|=need&~bb.between[s][q]&bare_king_loss_mask(w,r,q);if(out==need)return out;
    }
    if(bb.king[w]&bit(q))out|=need&~bb.king[q]&bare_king_loss_mask(q,r,s);
    return out;
}
// Domain: W checked, or B checked / queen absolutely pinned.
// On a checked/pinned B root, every legal quiet queen move ends strictly
// between a checking/pinning rook and BK. R x Q then checks BK, so wins.
// Only black captures and quiet king moves can refute the L2 certificate.
template<class Lower> inline bool batched_loss(const Position& p,const Lower& lower){
    if(p.white_to_move){
        if(!each_capture(p,[](const Position&){return false;}))return false;
        return each_quiet(p,[&](const Position& c){return fast_capture(c,lower);});
    }
    const auto& bb=BB();int w=p.sq[0],b=p.sq[1],r=p.sq[2],s=p.sq[3],q=p.sq[4];
    uint64_t fixed=bit(w)|bit(r)|bit(s)|bit(q);
    uint64_t d=bb.king[b]&~fixed&~bb.king[w]&~(bb.rook_attacks(r,fixed)|bb.rook_attacks(s,fixed));
    if(d&&queen_capture_win_mask(w,r,s,q,d)!=d)return false;
    return each_capture(p,[&](const Position& c){return lower(c)==WDL_WIN;});
}
// Stronger optional proof; B queen evasions are removed analytically,
// not searched. Hard king evasions are evaluated as a bitboard difference.
#ifndef KRRQ_HARD
#define KRRQ_HARD 0
#endif
template<class Lower> inline bool proof_loss(const Position& p,const Lower& lower){
    if constexpr(KRRQ_HARD==0)return batched_loss(p,lower);
    const auto& bb=BB();
    if(p.white_to_move){
        if(!each_capture(p,[](const Position&){return false;}))return false;
        Position hard[32];int n=0;
        if(!each_quiet(p,[&](const Position& c){if(fast_capture(c,lower))return true;if(n>=KRRQ_HARD||n>=32)return false;hard[n++]=c;return true;}))return false;
        for(int i=0;i<n;i++)if(each_quiet<true>(hard[i],[&](const Position& z){return !batched_loss(z,lower);}))return false;
        return true;
    }
    int w=p.sq[0],b=p.sq[1],r=p.sq[2],s=p.sq[3],q=p.sq[4];uint64_t fixed=bit(w)|bit(r)|bit(s)|bit(q);
    uint64_t d=bb.king[b]&~fixed&~bb.king[w]&~(bb.rook_attacks(r,fixed)|bb.rook_attacks(s,fixed));
    uint64_t hard=d?d&~queen_capture_win_mask(w,r,s,q,d):0;
    if(hard){uint64_t occ=fixed|bit(b);if(!(bb.rook_attacks(b,occ)&(bit(r)|bit(s)))||popcount64(hard)>KRRQ_HARD)return false;}
    if(!each_capture(p,[&](const Position& c){return lower(c)==WDL_WIN;}))return false;
    Position c=p;c.white_to_move=true;
    while(hard){c.sq[1]=pop_lsb(hard);if(each_quiet<true>(c,[&](const Position& z){return !batched_loss(z,lower);}))return false;}
    return true;
}
}

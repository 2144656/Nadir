#pragma once
#include "../../../core/bitboards.hpp"
#include "../../../core/canonical.hpp"
#include "../../../core/lookahead.hpp"
namespace qnq {
using namespace syz;
// Edge sentinels make empty rays branchless: all positive rays from h8
// and all negative rays from a1 are empty.
inline __attribute__((noinline,optimize("O3"))) uint64_t queen_fast(const Bitboards& bb,int sq,uint64_t occ) noexcept {
    uint64_t a=0;
    for(int d=0;d<4;++d){uint64_t r=bb.ray[d][sq];a|=r^bb.ray[d][ctz64((r&occ)|bit(63))];}
    for(int d=4;d<8;++d){uint64_t r=bb.ray[d][sq];a|=r^bb.ray[d][msb64((r&occ)|1)];}
    return a;
}
struct Frame {int k,w,b,q,n,z;};
inline int transpose(int s){return ((s&7)<<3)|(s>>3);}
inline Frame frame(int w,int b,int q,int n,int z){
    int x=(w&7)>3?7:0; if((w>>3)>3)x^=56;
    w^=x;b^=x;q^=x;n^=x;z^=x;
    if((w&7)<(w>>3)||((w&7)==(w>>3)&&transpose(b)<b)){
        w=transpose(w);b=transpose(b);q=transpose(q);n=transpose(n);z=transpose(z);
    }
    return {SYM().kp_lut[w][b],w,b,q,n,z};
}
inline Frame frame(const Position& p){return frame(p.sq[0],p.sq[1],p.sq[2],p.sq[3],p.sq[4]);}
inline uint32_t key(const Frame& f){return ((f.k*64+f.q)*64+f.z)*64+f.n;}
inline unsigned row(int k,int a,int b){return (k*64+a)*64+b;}
inline uint64_t occ(const Frame& f){return bit(f.w)|bit(f.b)|bit(f.q)|bit(f.n)|bit(f.z);}
inline bool ray_check(int k,int q,uint64_t o){const auto& bb=BB();return bb.line[k][q]&&!(bb.between[k][q]&o);}
inline bool discovered(int k,int q,int blocker,uint64_t o){const auto& bb=BB();return (bb.between[k][q]&o)==bit(blocker);}
inline uint64_t queen_evasions(const Bitboards& bb,int b,int q,int n,int z,uint64_t o,bool nc){
    if(nc)return ray_check(z,n,o)?bit(n):0;
    uint64_t block=bb.between[b][q];
    return (ray_check(z,q,o)?bit(q):0)|(block?(queen_fast(bb,z,o)&block):0);
}

// planes: 0 white-to-move loss, variable black queen; 1 black-to-move loss, knight checker, variable knight; 2 black-to-move loss, queen-only checker, variable white queen.
template<class Planes> inline bool checked_loss(const Planes& p,const Frame& f,bool white){
    if(f.k<0)return false;
    if(white)return p.mask(0,row(f.k,f.q,f.n),f.w)&bit(f.z);
    if(BB().knight[f.b]&bit(f.n))return p.mask(1,row(f.k,f.q,f.z),f.b)&bit(f.n);
    return p.mask(2,row(f.k,f.z,f.n),f.b)&bit(f.q);
}
template<class Planes> inline bool checked_win(const Planes& p,const Frame& f,bool white){
    const auto& bb=BB();uint64_t o=occ(f);
    if(white){
        uint64_t qdest=queen_fast(bb,f.q,o)&~o;
        if(qdest&p.mask(2,row(f.k,f.z,f.n),f.b))return true;
        uint64_t ndest=bb.knight[f.n]&~o;
        if(ndest&p.mask(1,row(f.k,f.q,f.z),f.b))return true;
        if(discovered(f.b,f.q,f.n,o))while(ndest){int n=pop_lsb(ndest);if(p.mask(2,row(f.k,f.z,n),f.b)&bit(f.q))return true;}
        if(discovered(f.b,f.q,f.w,o)){
            uint64_t d=bb.king[f.w]&~(o|bb.king[f.b]);
            while(d){int w=pop_lsb(d);if(checked_loss(p,frame(w,f.b,f.q,f.n,f.z),false))return true;}
        }
    }else{
        if((queen_fast(bb,f.z,o)&~o)&p.mask(0,row(f.k,f.q,f.n),f.w))return true;
        if(discovered(f.w,f.z,f.b,o)){
            uint64_t d=bb.king[f.b]&~(o|bb.king[f.w]);
            while(d){int b=pop_lsb(d);if(checked_loss(p,frame(f.w,b,f.q,f.n,f.z),true))return true;}
        }
    }
    return false;
}
inline Position position(int k,int q,int z,int n,bool white){Position p{};p.n_pieces=5;p.white_to_move=white;p.sq[0]=SYM().kp_wk[k];p.sq[1]=SYM().kp_bk[k];p.sq[2]=q;p.sq[3]=n;p.sq[4]=z;p.piece[0]=make_piece(WHITE,PT_KING);p.piece[1]=make_piece(BLACK,PT_KING);p.piece[2]=make_piece(WHITE,PT_QUEEN);p.piece[3]=make_piece(WHITE,PT_KNIGHT);p.piece[4]=make_piece(BLACK,PT_QUEEN);return p;}
inline Position from_key(uint32_t x,bool white){return position(x>>18,(x>>12)&63,(x>>6)&63,x&63,white);}
// Capture-only exact search. The geometric targets include pseudo-legal captures;
// removing the captured piece and testing the mover king makes them legal.
template<class Probe> inline bool capture_win(const Position& p,Probe probe){
    const auto& bb=BB();uint64_t o=bb.occupancy(p);bool white=p.white_to_move;
    const int movers[2][3]={{1,4,-1},{0,2,3}};const int victims[2][2]={{2,3},{4,-1}};
    for(int i:movers[white]){if(i<0)break;uint64_t d=bb.piece_attacks(p.piece[i],p.sq[i],o);
        for(int j:victims[white]){if(j<0)break;int to=p.sq[j];if(!(d&bit(to)))continue;
            Position c=p;c.sq[i]=to;for(int h=j+1;h<5;h++){c.sq[h-1]=c.sq[h];c.piece[h-1]=c.piece[h];}--c.n_pieces;c.white_to_move=!white;
            if(detail::king_safe_after_move(c,white?WHITE:BLACK,o^bit(p.sq[i]))){normalize_piece_order(c);if(probe(c)==WDL_LOSS)return true;}
        }
    }return false;
}
}
namespace qnq {
// Finite two-ply fork certificate, with all Black king replies quantified.
// Returns subset of real, locally legal BTM losses, including any fork mate.
inline uint64_t knight_forks(int w,int b,int q,int z,uint64_t candidates){
    const auto& bb=BB();uint64_t fixed=bit(w)|bit(b)|bit(q)|bit(z);
    if(w==q||b==q||w==z||b==z||q==z)return 0;
    candidates &= bb.knight[b]&bb.knight[z]&~fixed;
    if(!candidates)return 0;
    // After N captures BQ, the attack set is independent of Black's king.
    uint64_t a=bb.king[w]|queen_fast(bb,q,bit(w)|bit(q)|bit(z))|bb.knight[z];
    uint64_t good=0;
    while(candidates){int n=pop_lsb(candidates);uint64_t o=fixed|bit(n);
        if(ray_check(w,z,o))continue; // nonmoving White king must be safe
        uint64_t attacked=bb.king[w]|queen_fast(bb,q,o^bit(b))|bb.knight[n];
        uint64_t replies=bb.king[b]&~(attacked|bit(z));
        if(replies&bit(q))continue; // no White queen after this capture
        bool ok=true;
        while(replies){int d=pop_lsb(replies);uint64_t moves=bb.king[d]&~a;
            if((moves&bit(q))||(!moves&&!(a&bit(d)))){ok=false;break;}
        }
        if(ok)good|=bit(n);
    }return good;
}
}
#include "../../../core/lemmas.hpp"
namespace qnq {
// Exact conversion to KQNvK, with the bare king removed from occupancy.
inline bool bare_qn_loss(int w,int b,int q,int n){const auto& bb=BB();uint64_t a=bb.king[w]|queen_fast(bb,q,bit(w)|bit(q)|bit(n))|bb.knight[n];return lemmas::eval_bare_king_two_attackers_btm(b,a,bit(q))==WDL_LOSS;}
// The white king and queen must both remain. n == -1 means the knight was captured.
inline bool white_queen_conversion(int w,int b,int q,int n,int z){
    const auto& bb=BB();uint64_t o=bit(w)|bit(b)|(n>=0?bit(n):0);
    if(n>=0&&(bb.knight[n]&bit(z))&&bare_qn_loss(w,b,q,z))return true;
    if(ray_check(q,z,o)&&(n>=0?bare_qn_loss(w,b,z,n):lemmas::kqvk_bare_king_loses(w,b,z)))return true;
    if((bb.king[w]&bit(z))&&!(bb.king[b]&bit(z))&&(n>=0?bare_qn_loss(z,b,q,n):lemmas::kqvk_bare_king_loses(z,b,q)))return true;
    return false;
}
// Finite two-ply proof: every Black reply either is impossible or allows White
// to win by capturing BQ into an exact lower material. Includes checkmate.
inline bool white_conversion_certificate(int w,int b,int q,int n,int z){
    const auto& bb=BB();uint64_t o=bit(w)|bit(b)|bit(q)|bit(n)|bit(z);
    if(popcount64(o)!=5||bb.chebyshev[w][b]<=1||ray_check(w,z,o))return false;
    bool nc=(bb.knight[n]&bit(b))!=0,qc=ray_check(b,q,o);
    if(!nc&&!qc)return false;
    // Resolve queen evasions first. A knight check can only be answered by
    // BQxN or king moves. A queen check can only be blocked or its source captured.
    uint64_t d=queen_evasions(bb,b,q,n,z,o,nc);
    while(d){int s=pop_lsb(d);if(s==q)return false; // conversion cannot win after WQ is taken
        if(nc&&ray_check(b,q,(o^bit(z))|bit(s)))continue;
        if(!white_queen_conversion(w,b,q,s==n?-1:n,s))return false;
    }
    uint64_t a=bb.king[w]|queen_fast(bb,q,o^bit(b))|bb.knight[n];
    uint64_t km=bb.king[b]&~(a|bit(z));
    if(km&bit(q))return false;
    // Every quiet king move preserves a geometric threat to the black queen,
    // unless the pre-existing line from Q to BQ was obstructed by BK alone.
    if((km&~bit(n))&&!(bb.knight[n]&bit(z))&&!(bb.king[w]&bit(z))&&!ray_check(q,z,bit(w)|bit(n)))return false;
    while(km){int s=pop_lsb(km);if(!white_queen_conversion(w,s,q,s==n?-1:n,z))return false;}
    return true;
}
}
namespace qnq {
// Lower material WDL after Black has captured the white queen or knight.
// With pawnless pieces, swapping colors without flipping ranks is the SDK
// color-dual followed by rank reflection, and therefore preserves WDL.
template<class Lower> inline bool black_conversion(int w,int b,int q,int n,int z,Lower lower){
    const auto& bb=BB();uint64_t o=bit(w)|bit(b)|bit(q)|bit(n)|bit(z);
    uint64_t kd=bb.king[b]&~bb.king[w];
    // Capture white queen into KQvKN, or knight into KQvKQ.
    if(!(bb.knight[n]&bit(b))&&ray_check(z,q,o)&&lower(b,w,q,n,false))return true;
    if((kd&bit(q))&&!(bb.knight[n]&bit(q))&&lower(q,w,z,n,false))return true;
    if(ray_check(z,n,o)&&!ray_check(b,q,o^bit(z))&&lower(b,w,n,q,true))return true;
    if((kd&bit(n))&&!ray_check(n,q,o^bit(b))&&lower(n,w,z,q,true))return true;
    return false;
}
// Every legal White check evasion is either absent or allows an immediate
// Black winning capture into exact lower material. White captures of BQ
// never lose (KQNvK is loss/draw for the bare king), so veto them outright.
template<class Lower> inline bool black_conversion_certificate(int w,int b,int q,int n,int z,Lower lower){
    const auto& bb=BB();uint64_t o=bit(w)|bit(b)|bit(q)|bit(n)|bit(z);
    if(popcount64(o)!=5||bb.chebyshev[w][b]<=1||!ray_check(w,z,o)||ray_check(b,q,o)||(bb.knight[n]&bit(b)))return false;
    const uint64_t Z=bit(z),block=bb.between[w][z];
    if((bb.king[w]&Z)&&!(bb.king[b]&Z))return false;
    if(ray_check(q,z,o)||(bb.knight[n]&Z))return false;
    uint64_t qd=block?(queen_fast(bb,q,o)&block):0,nd=bb.knight[n]&block;
    if((qd|nd)&Z)return false;
    uint64_t km=bb.king[w]&~(bb.king[b]|o|queen_fast(bb,z,o^bit(w)));
    // If both pieces could not be captured even ignoring the movable WK,
    // every king evasion precludes this conversion proof.
    if(km&&!(bb.king[b]&(bit(q)|bit(n)))&&!ray_check(z,q,bit(b)|bit(n))&&!ray_check(z,n,bit(b)|bit(q)))return false;
    while(km){int s=pop_lsb(km);if(!black_conversion(s,b,q,n,z,lower))return false;}
    while(qd){int s=pop_lsb(qd);if(!black_conversion(w,b,s,n,z,lower))return false;}
    while(nd){int s=pop_lsb(nd);if(!black_conversion(w,b,q,s,z,lower))return false;}
    return true;
}
}
namespace qnq {
// Exact geometric care domain of a checked loss row. Its variable piece is
// the checker: BQ (0), WN (1), WQ (2). All other pieces are stationary.
// A checking queen lies on the first-blocker rays of the checked king;
// a checking knight lies on its knight neighborhood. If the other queen
// would attack the nonmoving king with the variable piece removed, the
// variable piece must occupy the corresponding interposition segment.
inline uint64_t checked_row_care(int i,int k,int x,int y){
    const auto& bb=BB();int w=SYM().kp_wk[k],b=SYM().kp_bk[k];
    uint64_t o=bit(w)|bit(b)|bit(x)|bit(y);
    if(popcount64(o)!=4)return 0;
    if(i==0){ // x=WQ,y=WN
        if(bb.knight[y]&bit(b))return 0;
        uint64_t m=queen_fast(bb,w,o)&~o;
        if(ray_check(b,x,o))m&=bb.between[b][x];
        return m;
    }
    if(i==1){ // x=WQ,y=BQ
        uint64_t m=bb.knight[b]&~o;
        if(ray_check(w,y,o))m&=bb.between[w][y];
        return m;
    }
    // x=BQ,y=WN
    if(bb.knight[y]&bit(b))return 0;
    uint64_t m=queen_fast(bb,b,o)&~o;
    if(ray_check(w,x,o))m&=bb.between[w][x];
    return m;
}
}

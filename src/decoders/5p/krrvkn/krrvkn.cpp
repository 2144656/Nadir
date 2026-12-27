// Exact symbolic WDL decoder for KRRvKN (unbounded).
#include "../../../core/bitboards.hpp"
#include "../../../core/canonical.hpp"
#include "../../../core/registry.hpp"
#include <algorithm>
#include <cstdint>

namespace syz {
namespace krrvkn_detail {
using U = uint64_t;
using Ctx=EndgameRegistry;
struct Board {
    int w,b,q,r,n;
    explicit Board(const Position& p):w(p.sq[0]),b(p.sq[1]),q(p.sq[2]),r(p.sq[3]),n(p.sq[4]) {}
    U occ() const {return bit(w)|bit(b)|bit(q)|bit(r)|bit(n);}

};
// A single oriented motif covers the ten unchecked draws.
// Local axes u,v are perpendicular cardinal unit vectors. Coordinates
// x,y are the distances from the low edges in those oriented axes.
struct Cage { U kings=0; int knight=0; };
static Cage cage(Board p) {
    int a=p.q, r=p.r;
    for(int j=0;j<2;++j,std::swap(a,r)) {
        int d=a-p.w;
        if(d!=4 && d!=-4 && d!=32 && d!=-32)continue;
        int u=d/4, t=r-p.w+u;
        int z=(u==1||u==-1)?8:1;
        if(t!=2*z && t!=-2*z)continue;
        int v=t/2;
        int f=p.w&7, rank=p.w>>3;
        int x=u==1?f:u==-1?7-f:u==8?rank:7-rank;
        int y=v==1?f:v==-1?7-f:v==8?rank:7-rank;
        if(x<1||x>3||y>2)continue;
        U b=0;
        if(x<3||y==2)b|=bit(p.w+3*u+v);
        if((x==1&&y<2)||(x==2&&y==1))b|=bit(p.w+5*u+v);
        if(b)return {b,p.w+u+3*v};
    }
    return {};
}
static uint8_t capture_black(const Ctx& c, Board p, int to, bool king) {
    Position x{}; x.n_pieces=4; x.white_to_move=true; x.ep_sq=NO_EP;
    x.sq[0]=p.w; x.sq[1]=king?to:p.b; x.sq[2]=to==p.q?p.r:p.q; x.sq[3]=king?p.n:to;
    x.piece[0]=make_piece(WHITE,PT_KING); x.piece[1]=make_piece(BLACK,PT_KING);
    x.piece[2]=make_piece(WHITE,PT_ROOK); x.piece[3]=make_piece(BLACK,PT_KNIGHT);
    return 2-c.eval_subposition(x);
}
// In checked WTM, only a rook can capture the knight. A remaining
// rook and the capturing rook win against the bare king unless stalemated.
static uint8_t capture_white(Board p, int mover) {
    int r=mover==p.q?p.r:p.q;
    const auto& bb=BB(); const U o=bit(p.w)|bit(r)|bit(p.n);
    const U a=bb.king[p.w]|bb.rook_attacks(r,o)|bb.rook_attacks(p.n,o);
    return ((bb.king[p.b]&~a)||(a&bit(p.b)))?WDL_WIN:WDL_DRAW;
}
// kings is fully legal only when needed for captures/terminal detection.
// knights is always legal. Never use kings as a general move generator.
struct BlackMoves {U kings, knights; bool check;};
static BlackMoves black_moves(Board p) {
    const auto& bb=BB(); const U rooks=bit(p.q)|bit(p.r), w=bit(p.w), n=bit(p.n), b=bit(p.b);
    U m=bb.knight[p.n]&~(b|w);
    U rr=rooks;while(rr){int r=pop_lsb(rr);if((((p.b^r)&7)==0||((p.b^r)&56)==0)&&!(bb.between[p.b][r]&(w|rooks)))m&=bb.between[p.b][r]|bit(r);}
    U k=bb.king[p.b]&~(bb.king[p.w]|n|w),a=0;
    if(!m||(k&rooks)){a=bb.rook_attacks(p.q,w|n|rooks)|bb.rook_attacks(p.r,w|n|rooks);k&=~a;}
    return {k,m,(a&b)!=0};
}
static uint8_t boundary(const Ctx& c, Board p, BlackMoves m, uint8_t cutoff) {
    if(!(m.kings|m.knights))return m.check?WDL_LOSS:WDL_DRAW;
    uint8_t best=WDL_LOSS;
    for(int king=1;king>=0;--king){U cap=(king?m.kings:m.knights)&(bit(p.q)|bit(p.r));
      while(cap){best=std::max(best,capture_black(c,p,pop_lsb(cap),king));if(best>=cutoff)return best;}}
    return best;
}
static uint8_t white_predict(const Ctx& c, Board p, int depth);
static uint8_t black_predict(const Ctx& c, Board p, int depth) {
    // M1: inner nodes need only nonloss. M3: root wins lie in the edge gate.
    const uint8_t cutoff=1+(depth==2 && (bit(p.w)&(FILE_A_BB|FILE_H_BB|RANK_1_BB|RANK_8_BB)) && (std::abs(p.w-p.b)==2||std::abs(p.w-p.b)==16));
    auto m=black_moves(p);uint8_t best=boundary(c,p,m,cutoff);
    if(depth && best<cutoff) {
        U checks=m.knights&BB().knight[p.w]&~(bit(p.q)|bit(p.r));
        while(checks){Board x=p;x.n=pop_lsb(checks);best=std::max<uint8_t>(best,2-white_predict(c,x,depth-1));if(best>=cutoff)break;}
    }
    if(depth==2 && best==WDL_LOSS) {
        // The guarded target is legal; pseudo-attacks suffice for its preimage.
        const Cage g=cage(p);
        if(g.kings && ((p.n==g.knight && (BB().king[p.b]&g.kings)) ||
                      ((g.kings&bit(p.b)) && (BB().knight[p.n]&bit(g.knight)))))return WDL_DRAW;
    }
    return best;
}
static uint8_t white_predict(const Ctx& c, Board p, int depth) {
    const auto& bb=BB();if(!(bb.knight[p.n]&bit(p.w))){Cage g=cage(p);return (g.kings&bit(p.b))&&g.knight==p.n?WDL_DRAW:WDL_WIN;}
    U o=p.occ(); uint8_t best=WDL_LOSS;
    U attackers=bb.rook_attacks(p.n,o)&(bit(p.q)|bit(p.r));
    while(attackers){int r=pop_lsb(attackers);best=std::max(best,capture_white(p,r));if(best==WDL_WIN)return best;}
    U k=bb.king[p.w]&~(bb.king[p.b]|bb.knight[p.n]|bit(p.q)|bit(p.r));
    // M1: if any legal evasion exists, White cannot lose.
    if(k)best=WDL_DRAW;
    while(k){Board x=p;x.w=pop_lsb(k);if(black_predict(c,x,depth)==WDL_LOSS)return WDL_WIN;}
    return best;
}
// Checked W1 is exact; outer B2 adds the quiet-motif preimage.
// Borrow the owning registry; no decoder-local heap allocation.
static bool init(void** out,const char*,const EndgameRegistry* reg) {
    *out=const_cast<Ctx*>(reg); return reg!=nullptr;
}

static uint8_t eval(const void* raw,const Position* p){
    const auto& c=*static_cast<const Ctx*>(raw);Board x(*p);
    return p->white_to_move?white_predict(c,x,1):black_predict(c,x,2);
}
} // namespace krrvkn_detail
const DecoderSpec* decoder_krrvkn(){
    using namespace krrvkn_detail;
    static const DecoderSpec s={"KRRvKN",WdlMode::UNBOUNDED,init,nullptr,eval,nullptr};
    return &s;
}
} // namespace syz

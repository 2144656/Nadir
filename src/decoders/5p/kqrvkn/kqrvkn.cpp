// Exact symbolic WDL decoder for KQRvKN (unbounded).
#include "../../../core/bitboards.hpp"
#include "../../../core/canonical.hpp"
#include "../../../core/registry.hpp"
#include <algorithm>
#include <cstdint>

namespace syz {
namespace kqrvkn_detail {
using U = uint64_t;
struct Ctx { const EndgameRegistry* reg; };
struct Board {
    int w,b,q,r,n;
    explicit Board(const Position& p):w(p.sq[0]),b(p.sq[1]),q(p.sq[2]),r(p.sq[3]),n(p.sq[4]) {}
    U occ() const {return bit(w)|bit(b)|bit(q)|bit(r)|bit(n);}
    Position pos(bool white) const {
        Position p{}; p.n_pieces=5; p.white_to_move=white; p.ep_sq=NO_EP;
        p.sq[0]=w;p.sq[1]=b;p.sq[2]=q;p.sq[3]=r;p.sq[4]=n;
        p.piece[0]=make_piece(WHITE,PT_KING);p.piece[1]=make_piece(BLACK,PT_KING);
        p.piece[2]=make_piece(WHITE,PT_QUEEN);p.piece[3]=make_piece(WHITE,PT_ROOK);p.piece[4]=make_piece(BLACK,PT_KNIGHT);return p;
    }
};
static uint8_t capture_black(const Ctx& c, Board p, int to, bool king) {
    const bool queen=to==p.q;
    if (king) p.b=to; else p.n=to;
    Position x=p.pos(true); x.n_pieces=4;
    if(queen) {x.sq[2]=x.sq[3];x.piece[2]=x.piece[3];}
    x.sq[3]=x.sq[4];x.piece[3]=x.piece[4];
    x.sq[4]=NO_SQUARE;x.piece[4]=0;
    return 2-c.reg->eval_subposition(x);
}
// A queen/rook capture of N is a win except for a resulting stalemate.
static uint8_t capture_white(Board p, int mover) {
    if(mover==0)p.w=p.n; else if(mover==2)p.q=p.n; else p.r=p.n;
    const auto& bb=BB(); const U o=bit(p.w)|bit(p.q)|bit(p.r);
    const U a=bb.king[p.w]|bb.queen_attacks(p.q,o)|bb.rook_attacks(p.r,o);
    return ((bb.king[p.b]&~a)||(a&bit(p.b)))?WDL_WIN:WDL_DRAW;
}
struct BlackMoves {U kings, knights; bool check;};
static BlackMoves black_moves(Board p) {
    const auto& bb=BB(); const U o=p.occ(), no_b=o^bit(p.b), no_n=o^bit(p.n);
    const U a=bb.king[p.w]|bb.queen_attacks(p.q,no_b)|bb.rook_attacks(p.r,no_b);
    U m=bb.knight[p.n]&~(bit(p.b)|bit(p.w));
    // Removing N reveals each slider's possible check. Each must be blocked or captured.
    if(bb.queen_attacks(p.q,no_n)&bit(p.b))m&=bb.between[p.q][p.b]|bit(p.q);
    if(bb.rook_attacks(p.r,no_n)&bit(p.b))m&=bb.between[p.r][p.b]|bit(p.r);
    return {bb.king[p.b]&~(a|bit(p.n)|bit(p.w)),m,(a&bit(p.b))!=0};
}
static uint8_t boundary(const Ctx& c, Board p, BlackMoves m) {
    if(!(m.kings|m.knights))return m.check?WDL_LOSS:WDL_DRAW;
    U k=m.kings&(bit(p.q)|bit(p.r)),n=m.knights&(bit(p.q)|bit(p.r));
    uint8_t best=WDL_LOSS;
    while(k){best=std::max(best,capture_black(c,p,pop_lsb(k),true));if(best==WDL_WIN)return best;}
    while(n){best=std::max(best,capture_black(c,p,pop_lsb(n),false));if(best==WDL_WIN)return best;}
    return best;
}
static uint8_t white_predict(const Ctx& c, Board p, int depth);
static uint8_t black_predict(const Ctx& c, Board p, int depth) {
    auto m=black_moves(p); uint8_t best=boundary(c,p,m);
    if(depth && best!=WDL_WIN) {
        U checks=m.knights&BB().knight[p.w]&~(bit(p.q)|bit(p.r));
        while(checks){Board x=p;x.n=pop_lsb(checks);best=std::max<uint8_t>(best,2-white_predict(c,x,depth-1));if(best==WDL_WIN)break;}
    }
    return best;
}
static uint8_t white_predict(const Ctx& c, Board p, int depth) {
    const auto& bb=BB();if(!(bb.knight[p.n]&bit(p.w)))return WDL_WIN;
    U o=p.occ(); uint8_t best=WDL_LOSS;
    if(bb.queen_attacks(p.q,o)&bit(p.n)){best=capture_white(p,2);if(best==WDL_WIN)return best;}
    if(bb.rook_attacks(p.r,o)&bit(p.n)){best=std::max(best,capture_white(p,3));if(best==WDL_WIN)return best;}
    U k=bb.king[p.w]&~(bb.king[p.b]|bb.knight[p.n]|bit(p.q)|bit(p.r));
    while(k){Board x=p;int s=pop_lsb(k);if(s==p.n)best=std::max(best,capture_white(p,0));else{x.w=s;best=std::max<uint8_t>(best,2-black_predict(c,x,depth));}if(best==WDL_WIN)return best;}
    return best;
}
// A two-round horizon suffices: White's checked value is exact at depth 1,
// hence Black's unrestricted value is exact at depth 2.
static bool init(void** out,const char*,const EndgameRegistry* reg) {
    if(!reg)return false;
    *out=new Ctx{reg}; return true;
}
static void destroy(void* raw){delete static_cast<Ctx*>(raw);}
static uint8_t eval(const void* raw,const Position* p){
    const auto& c=*static_cast<const Ctx*>(raw);Board x(*p);
    return p->white_to_move?white_predict(c,x,1):black_predict(c,x,2);
}
} // namespace kqrvkn_detail
const DecoderSpec* decoder_kqrvkn(){
    using namespace kqrvkn_detail;
    static const DecoderSpec s={"KQRvKN",WdlMode::UNBOUNDED,init,destroy,eval,nullptr};
    return &s;
}
} // namespace syz

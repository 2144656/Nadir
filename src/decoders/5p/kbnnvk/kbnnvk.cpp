// KBNNvK: zero-data finite draw certificate (unbounded WDL).
#include "../../../core/bitboards.hpp"
#include "../../../core/registry.hpp"

namespace syz {
namespace kbnn_detail {
using U = uint64_t;
struct S { int w,k,b,n,m; };
using C = EndgameRegistry;
static constexpr U EDGE = FILE_A_BB | FILE_H_BB | RANK_1_BB | RANK_8_BB;
inline U occ(S s) noexcept { return bit(s.w)|bit(s.b)|bit(s.n)|bit(s.m); }
// Black king is transparent for attacks on its destinations.
inline U attack(S s) noexcept {
    const auto& a=BB();
    return a.king[s.w]|a.knight[s.n]|a.knight[s.m]|a.bishop_attacks(s.b,occ(s));
}
inline bool b0(const C& reg,S s,U att,U l) {
    if (!l) return !(att&bit(s.k)); // stalemate, not checkmate
    U caps=l&occ(s);
    while(caps) {
        int t=pop_lsb(caps);
        Position p{}; p.n_pieces=4;
        p.sq[0]=s.w; p.sq[1]=t; p.white_to_move=true;
        p.piece[0]=make_piece(WHITE,PT_KING); p.piece[1]=make_piece(BLACK,PT_KING);
        p.piece[3]=make_piece(WHITE,PT_KNIGHT);
        if(t==s.b) {
            p.sq[2]=s.n; p.sq[3]=s.m; p.piece[2]=p.piece[3];
        } else {
            p.sq[2]=s.b; p.sq[3]=(t==s.n?s.m:s.n); p.piece[2]=make_piece(WHITE,PT_BISHOP);
        }
        if(reg.eval_subposition(p)==WDL_DRAW) return true;
    }
    return false;
}
inline bool b0(const C& reg,S s) { const U a=attack(s); return b0(reg,s,a,BB().king[s.k]&~a); }
// A bare king cannot check White. Every non-king pseudo-quiet move is legal.
template<class F> bool all_white(S s,F f) {
    const auto& a=BB(); const U o=occ(s)|bit(s.k);
    U l=a.bishop_attacks(s.b,o)&~o;
    while(l){ S t=s;t.b=pop_lsb(l); if(!f(t))return false; }
    l=a.knight[s.n]&~o;
    while(l){ S t=s;t.n=pop_lsb(l); if(!f(t))return false; }
    l=a.knight[s.m]&~o;
    while(l){ S t=s;t.m=pop_lsb(l); if(!f(t))return false; }
    l=a.king[s.w]&~(o|a.king[s.k]);
    while(l){ S t=s;t.w=pop_lsb(l); if(!f(t))return false; }
    return true;
}
// Exhaustively audited necessary conditions for D_W: BK on edge and virtual
// Black-to-move D0. These are pruning filters, NOT sufficient draw conditions.
inline bool white_draw(const C& reg,S s,U att) {
    if (!(EDGE&bit(s.k))) return false;
    if (!b0(reg,s,att,BB().king[s.k]&~att)) return false;
    return all_white(s,[&](S t){return b0(reg,t);});
}
static bool init(void** ctx,const char*,const EndgameRegistry* reg) {
    if(!reg || !reg->find("KBNvK") || !reg->find("KNNvK")) return false;
    *ctx=const_cast<EndgameRegistry*>(reg); return true;
}
static uint8_t eval(const void* ctx,const Position* p) {
    const C& reg=*static_cast<const C*>(ctx);
    S s{p->sq[0],p->sq[1],p->sq[2],p->sq[3],p->sq[4]};
    if(p->white_to_move) {
        if(!(EDGE&bit(s.k))) return WDL_WIN;
        return white_draw(reg,s,attack(s)) ? WDL_DRAW : WDL_WIN;
    }
    const U att=attack(s), l=BB().king[s.k]&~att;
    if(b0(reg,s,att,l)) return WDL_DRAW;
    // Quiet king moves preserve all white attacks (the black king is transparent).
    U q=l&EDGE&~occ(s);
    while(q){ S t=s;t.k=pop_lsb(q); if(white_draw(reg,t,att)) return WDL_DRAW; }
    return WDL_LOSS;
}
} // namespace kbnn_detail
const DecoderSpec* decoder_kbnnvk() {
    static const DecoderSpec spec={"KBNNvK",WdlMode::UNBOUNDED,kbnn_detail::init,nullptr,kbnn_detail::eval,nullptr};
    return &spec;
}
} // namespace syz

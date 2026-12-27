// Exact symbolic WDL decoder for KQQvKN (unbounded).
#include "../../../core/bitboards.hpp"
#include "../../../core/registry.hpp"
#include <cstdint>

namespace syz {
namespace {
using U = uint64_t;

// Orient the adjacent edge pair to a1,c1, without a canonicalization search.
// c is the corner, e the king two squares along the edge. Map the other
// squares to the coordinate system (u along the edge, v inward).
inline int local(int s, int c, bool vertical) noexcept {
    s ^= c; // corner is 0, 7, 56 or 63; reflect each coordinate as needed
    return vertical ? ((s & 7) * 8 + (s >> 3)) : s;
}
inline bool corner(int s) noexcept { return (bit(s) & 0x8100000000000081ULL) != 0; }
inline bool white_draw(int w, int b, int q, int r, int n) noexcept {
    if (!(BB().knight[n] & bit(w))) return false;
    const bool wc = corner(w);
    const int c = wc ? w : b, e = wc ? b : w;
    if (!corner(c)) return false;
    const int delta = c ^ e;
    // XOR displacement from a high-side corner is still 2 (or 16).
    if (delta != 2 && delta != 16) return false;
    const bool v = delta == 16;
    q = local(q,c,v); r = local(r,c,v); n = local(n,c,v);
    if (q > r) { int t=q; q=r; r=t; }
    if (!wc) return n == 17 && q == 3 && r == 10;
    if (n == 10) return q == 25 && (r == 35 || r == 40);
    if (n != 17 || q != 8) return false;
    // After Qa2xb3, the only potential black escape is d2. The
    // remaining queen must cover d2; neither a1 nor b3 can block its ray.
    return BB().line[r][11] != 0;
}

// Knight moves that leave the black king safe. If removing the knight
// reveals a queen ray (or the king is already in check), the knight must
// interpose on that ray or capture its source. Intersect both constraints.
inline U knight_legal(int w,int b,int q,int r,int n) noexcept {
    const auto& bb = BB();
    U m = bb.knight[n] & ~(bit(w)|bit(b));
    const U qline = bb.between[q][b];
    const U rline = bb.between[r][b];
    if (bb.line[q][b] && !(qline & (bit(w)|bit(r)))) m &= qline|bit(q);
    if (bb.line[r][b] && !(rline & (bit(w)|bit(q)))) m &= rline|bit(r);
    return m;
}
struct Ctx { const EndgameRegistry* reg; };
static bool init(void** out,const char*,const EndgameRegistry* reg) { *out = new Ctx{reg}; return true; }
static void destroy(void* p) { delete static_cast<Ctx*>(p); }
static bool capture_draw(const Ctx* ctx,const Position* p,int n,int remaining) {
    Position child = *p;
    child.n_pieces = 4;
    child.white_to_move = true;
    child.sq[2] = remaining;
    child.sq[3] = n;
    child.piece[3] = p->piece[4];
    return ctx->reg->eval_subposition(child) == WDL_DRAW;
}
static uint8_t eval(const void* raw,const Position* p) {
    const int w=p->sq[0], b=p->sq[1], q=p->sq[2], r=p->sq[3], n=p->sq[4];
    if (p->white_to_move) return white_draw(w,b,q,r,n) ? WDL_DRAW : WDL_WIN;
    const auto& bb = BB();
    const U moves = knight_legal(w,b,q,r,n);
    U checks = moves & bb.knight[w];
    while (checks) {
        int s = pop_lsb(checks);
        if (s == q || s == r) {
            if (capture_draw(static_cast<const Ctx*>(raw),p,s,s==q?r:q)) return WDL_DRAW;
        } else if (white_draw(w,b,q,r,s)) return WDL_DRAW;
    }
    if (moves) return WDL_LOSS;
    // No knight moves. Remove BK when computing attacks on king destinations.
    const U occ = bit(w)|bit(q)|bit(r)|bit(n);
    const U attacked = bb.king[w]|bb.queen_attacks(q,occ)|bb.queen_attacks(r,occ);
    if (attacked & bit(b)) return WDL_LOSS; // checkmate or all king moves lose
    return (bb.king[b] & ~(attacked|bit(n))) ? WDL_LOSS : WDL_DRAW;
}
} // namespace
const DecoderSpec* decoder_kqqvkn() {
    static const DecoderSpec spec = {"KQQvKN", WdlMode::UNBOUNDED, init, destroy, eval, nullptr};
    return &spec;
}
} // namespace syz


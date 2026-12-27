// KQvKN: table-free, zero-BSS symbolic decoder (ported from old v1 onto v2 shared bitboards,
// eliminating both v2r1's 272-byte exception table and old v1's 1,536-byte private BSS).
#include "../../../core/bitboards.hpp"
#include "../../../core/bits.hpp"
#include "../../../core/lemmas.hpp"
#include "../../../core/registry.hpp"
#include <cstdint>

namespace syz {
namespace decoders_4p {
namespace kqvkn_detail {

using U = uint64_t;

inline bool q_attack(int q, int s, U occ) noexcept {
    const auto& bb = BB();
    return (bb.is_orth(q, s) || bb.is_diag(q, s)) && (bb.between[q][s] & occ) == 0ULL;
}

inline bool capture_win(int w, int b, int q, int n) noexcept {
    return q_attack(q, n, bit(w) | bit(b)) &&
           lemmas::kqvk_bare_king_loses(static_cast<unsigned>(w),
                                        static_cast<unsigned>(b),
                                        static_cast<unsigned>(n));
}

inline bool immediate_draw(int w, int b, int q, int n) noexcept {
    const auto& bb = BB();
    if ((bb.knight[n] & bit(q)) || ((bb.king[b] & bit(q)) && !(bb.king[w] & bit(q)))) {
        return true;
    }
    // Stalemate requires a pinned knight; otherwise a knight move exists.
    if (!q_attack(q, b, bit(w)) || !(bb.between[q][b] & bit(n))) return false;
    U m = bb.king[b] & ~(bb.king[w] | bit(w) | bit(n) | bit(q));
    while (m) {
        if (!q_attack(q, pop_lsb(m), bit(w) | bit(n))) return false;
    }
    return true;
}

// All legal knight checks, intersected with any interposition requirement.
inline U knight_checks(int w, int b, int q, int n) noexcept {
    const auto& bb = BB();
    U m = bb.knight[w] & bb.knight[n] & ~(bit(b) | bit(q));
    if (q_attack(q, b, bit(w))) m &= bb.between[q][b];
    return m;
}

inline bool black_fork_draw(int w, int b, int q, int n) noexcept {
    U m = knight_checks(w, b, q, n) & BB().knight[q];
    while (m) {
        if (!capture_win(w, b, q, pop_lsb(m))) return true;
    }
    return false;
}

// Coinductive two-state corner checking cycle (zero stored exceptions).
// u runs along the edge, v points inward; Q = c + 2u, B = c + u + 2v.
inline bool cycle(int w, int b, int q, int n) noexcept {
    const int x = q & 7, y = q >> 3;
    int u, v;
    if ((x == 0 || x == 7) && (y == 2 || y == 5)) {
        u = (y == 2) ? 8 : -8;
        v = (x == 0) ? 1 : -1;
    } else if ((y == 0 || y == 7) && (x == 2 || x == 5)) {
        u = (x == 2) ? 1 : -1;
        v = (y == 0) ? 8 : -8;
    } else {
        return false;
    }
    const int c = q - 2 * u;
    return b == c + u + 2 * v &&
           ((w == c && n == c + 2 * u + v) || (w == c + u && n == c + 2 * v));
}

inline bool white_draw(int w, int b, int q, int n) noexcept {
    const auto& bb = BB();
    if (!(bb.knight[n] & bit(w))) return false;
    if (bb.knight[n] & bit(q)) return !capture_win(w, b, q, n);
    if (!lemmas::is_edge_sq(static_cast<unsigned>(w)) || bb.chebyshev[w][b] != 2) return false;
    if (capture_win(w, b, q, n)) return false;
    if (cycle(w, b, q, n)) return true;
    U m = bb.king[w] & ~(bb.king[b] | bb.knight[n] | bit(b) | bit(q) | bit(n));
    while (m) {
        const int s = pop_lsb(m);
        if (!immediate_draw(s, b, q, n) && !black_fork_draw(s, b, q, n)) return false;
    }
    return true;
}

uint8_t eval_fn(const void*, const Position* p) {
    const int w = p->sq[0], b = p->sq[1], q = p->sq[2], n = p->sq[3];
    if (p->white_to_move) return white_draw(w, b, q, n) ? WDL_DRAW : WDL_WIN;
    if (immediate_draw(w, b, q, n)) return WDL_DRAW;
    U m = knight_checks(w, b, q, n);
    while (m) {
        if (white_draw(w, b, q, pop_lsb(m))) return WDL_DRAW;
    }
    return WDL_LOSS;
}

}  // namespace kqvkn_detail
}  // namespace decoders_4p

const DecoderSpec* decoder_kqvkn() {
    static const DecoderSpec spec = {
        "KQvKN", WdlMode::UNBOUNDED, nullptr, nullptr, decoders_4p::kqvkn_detail::eval_fn, nullptr
    };
    return &spec;
}

}  // namespace syz

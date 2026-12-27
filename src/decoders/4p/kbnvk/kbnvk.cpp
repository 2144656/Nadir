// KBNvK: zero-table, zero-BSS symbolic decoder (combining old v1 shallow alternating
// draw certificates with v2 shared bitboards).
#include "../../../core/bitboards.hpp"
#include "../../../core/bits.hpp"
#include "../../../core/registry.hpp"
#include <cstdint>
#include <cstdlib>

namespace syz {
namespace decoders_4p {
namespace kbnvk_detail {

using U = uint64_t;

inline bool b_attack(int q, int s, U occ) noexcept {
    const auto& bb = BB();
    return bb.is_diag(q, s) && (bb.between[q][s] & occ) == 0ULL;
}

inline bool checked(int w, int b, int q, int n) noexcept {
    const auto& bb = BB();
    return ((bb.knight[n] & bit(b)) != 0ULL) || b_attack(q, b, bit(w) | bit(n));
}

inline bool capture_draw(int w, int b, int q, int n) noexcept {
    const auto& bb = BB();
    const U m = bb.king[b] & ~bb.king[w];
    return (((m & bit(q)) != 0ULL) && ((bb.knight[n] & bit(q)) == 0ULL)) ||
           (((m & bit(n)) != 0ULL) && !b_attack(q, n, bit(w)));
}

inline U king_candidates(int w, int b, int q, int n) noexcept {
    const auto& bb = BB();
    return bb.king[b] & ~(bb.king[w] | bb.knight[n] | bit(q) | bit(n));
}

inline U quiet_black(int w, int b, int q, int n) noexcept {
    const auto& bb = BB();
    const U b_att = bb.bishop_attacks(q, bit(w) | bit(n));
    return king_candidates(w, b, q, n) & ~b_att;
}

inline bool black0(int w, int b, int q, int n) noexcept {
    if (capture_draw(w, b, q, n)) return true;
    const auto& bb = BB();
    const U b_att = bb.bishop_attacks(q, bit(w) | bit(n));
    if ((king_candidates(w, b, q, n) & ~b_att) != 0ULL) return false;
    return !checked(w, b, q, n);
}

template <class F>
inline bool any_white(int w, int b, int q, int n, F&& f) noexcept {
    const auto& bb = BB();
    U m = bb.king[w] & ~(bb.king[b] | bit(q) | bit(n));
    while (m) {
        if (f(pop_lsb(m), b, q, n)) return true;
    }
    m = bb.knight[n] & ~(bit(w) | bit(b) | bit(q));
    while (m) {
        if (f(w, b, q, pop_lsb(m))) return true;
    }
    const U occ = bit(w) | bit(b) | bit(n);
    m = bb.bishop_attacks(q, occ) & ~occ;
    while (m) {
        if (f(w, b, pop_lsb(m), n)) return true;
    }
    return false;
}

// Necessary geometric filter for minimal deeper White draws (exhaustively audited).
inline bool remote_threat(int b, int q, int n) noexcept {
    const auto& bb = BB();
    if ((bb.king[b] & bit(n)) && (bb.king[n] & bit(q)) && bb.chebyshev[b][q] == 2) return true;
    const int x = n & 7, y = n >> 3;
    return (x == 0 || x == 7) && (y == 0 || y == 7) &&
           std::abs((b & 7) - x) == 2 && std::abs((b >> 3) - y) == 2;
}

inline bool white1(int w, int b, int q, int n) noexcept {
    return black0(w, b, q, n) &&
           !any_white(w, b, q, n, [](int nw, int nb, int nq, int nn) {
               return !black0(nw, nb, nq, nn);
           });
}

inline bool black1(int w, int b, int q, int n) noexcept {
    if (black0(w, b, q, n)) return true;
    U m = quiet_black(w, b, q, n);
    while (m) {
        if (white1(w, pop_lsb(m), q, n)) return true;
    }
    return false;
}

// Unique canonical depth-5 corner draw family (parametric, zero stored tuples).
inline bool corner_exception(int w, int b, int q, int n) noexcept {
    const int x = n & 7, y = n >> 3;
    if ((x != 0 && x != 7) || (y != 0 && y != 7)) return false;
    const int u = (x == 0) ? 1 : -1;
    const int v = (y == 0) ? 8 : -8;
    return (w == n + 2 * u && b == n + v && q == n + 3 * v) ||
           (w == n + 2 * v && b == n + u && q == n + 3 * u);
}

inline bool white_draw(int w, int b, int q, int n) noexcept {
    if (!black0(w, b, q, n) && !remote_threat(b, q, n)) return false;
    if (corner_exception(w, b, q, n)) return true;
    return !any_white(w, b, q, n, [](int nw, int nb, int nq, int nn) {
        return !black1(nw, nb, nq, nn);
    });
}

inline bool black_draw(int w, int b, int q, int n) noexcept {
    if (black0(w, b, q, n)) return true;
    U m = quiet_black(w, b, q, n);
    while (m) {
        if (white_draw(w, pop_lsb(m), q, n)) return true;
    }
    return false;
}

uint8_t eval_fn(const void*, const Position* p) {
    const int w = p->sq[0], b = p->sq[1], q = p->sq[2], n = p->sq[3];
    if (p->white_to_move) return white_draw(w, b, q, n) ? WDL_DRAW : WDL_WIN;
    return black_draw(w, b, q, n) ? WDL_DRAW : WDL_LOSS;
}

}  // namespace kbnvk_detail
}  // namespace decoders_4p

const DecoderSpec* decoder_kbnvk() {
    static const DecoderSpec spec = {
        "KBNvK", WdlMode::UNBOUNDED, nullptr, nullptr, decoders_4p::kbnvk_detail::eval_fn, nullptr
    };
    return &spec;
}

}  // namespace syz

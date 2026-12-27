// KQvKR: zero-stored-WDL-label symbolic decoder (ported from old v1 Round 2 onto v2 shared
// bitboards & 3p lemmas, eliminating v2r1's 8,795-byte table and old v1's 4,864-byte geometry BSS).
#include "../../../core/bitboards.hpp"
#include "../../../core/bits.hpp"
#include "../../../core/lemmas.hpp"
#include "../../../core/registry.hpp"
#include <algorithm>
#include <cstdint>
#include <cstdlib>

namespace syz {
namespace decoders_4p {
namespace kqvkr_detail {

using U = uint64_t;

inline int dist(int a, int b) noexcept { return BB().chebyshev[a][b]; }

inline bool r_attack(int a, int b, U blockers) noexcept {
    const auto& bb = BB();
    return bb.is_orth(a, b) && (bb.between[a][b] & blockers) == 0ULL;
}

inline bool q_attack(int a, int b, U blockers) noexcept {
    const auto& bb = BB();
    return (bb.is_orth(a, b) || bb.is_diag(a, b)) && (bb.between[a][b] & blockers) == 0ULL;
}

inline int capture_q(int own, int opp, int q) noexcept {
    return lemmas::kqvk_bare_king_loses(static_cast<unsigned>(own),
                                        static_cast<unsigned>(opp),
                                        static_cast<unsigned>(q)) ? 2 : 1;
}

inline int capture_r(int own, int opp, int r) noexcept {
    return lemmas::krvk_bare_king_loses(static_cast<unsigned>(own),
                                        static_cast<unsigned>(opp),
                                        static_cast<unsigned>(r)) ? 2 : 1;
}

// Direct, data-free classification of the two tactical check families.
inline int check_tactic(int w, int b, int q, int r) noexcept {
    const auto& bb = BB();
    const U wb = bit(w) | bit(b);
    if (r_attack(r, q, wb)) {
        int best = capture_q(w, b, r);
        if (best == 1 && (bb.king[w] & bit(r)) && !(bb.king[b] & bit(r))) {
            best = std::max(best, capture_q(r, b, q));
        }
        return best;
    }
    if (r_attack(r, q, bit(b))) {
        // Skewer: queen behind white king; only king moves are legal.
        int best = 0;
        U km = bb.king[w] & ~(bb.king[b] | bit(b) | bit(q));
        while (km) {
            const int s = pop_lsb(km);
            if (s == r) {
                best = std::max(best, capture_q(s, b, q));
                if (best == 2) return 2;
            } else if (!r_attack(r, s, bit(b) | bit(q)) && capture_r(b, s, q) == 1) {
                best = std::max(best, 1);
            }
        }
        return best;
    }
    return -1;
}

// No legal king evasion: queen must capture or interpose on the check ray.
inline int forced_interposition(int w, int b, int q, int r) noexcept {
    const auto& bb = BB();
    const U km = bb.king[w] & ~(bb.king[b] | bit(b) | bit(q));
    if (km & ~bb.rook_attacks(r, bit(b) | bit(q))) return -1;
    const U qs = bb.queen_attacks(q, bit(w) | bit(b) | bit(r)) & ~(bit(w) | bit(b));
    if (qs & bit(r)) {
        return (capture_q(w, b, r) == 2) ? 2 : 1;
    }
    U inter = qs & bb.king[w] & ~bb.king[b];
    while (inter) {
        if (!r_attack(r, w, bit(b) | bit(pop_lsb(inter)))) return 1;
    }
    return 0;
}

// Stalemate cage: knight-offset queen against a cornered king.
inline bool cage(int w, int b, int q, int r) noexcept {
    if (!lemmas::is_corner_sq(static_cast<unsigned>(b)) || dist(w, q) <= 1) return false;
    const int dx = std::abs((b & 7) - (q & 7));
    const int dy = std::abs((b >> 3) - (q >> 3));
    if (dx == 2 && dy == 1) return std::abs((b & 7) - (r & 7)) == 1 || std::abs((b >> 3) - (r >> 3)) == 7;
    if (dx == 1 && dy == 2) return std::abs((b >> 3) - (r >> 3)) == 1 || std::abs((b & 7) - (r & 7)) == 7;
    return false;
}

// Preimage of White's exception locus: rook must lie on the White king's cross.
template <class WhiteEval>
inline int black_core(int w, int b, int q, int r, WhiteEval&& eval) noexcept {
    const auto& bb = BB();
    int best = 0;
    const U wb = bit(w) | bit(b);
    if (r_attack(r, q, wb)) {
        best = capture_r(b, w, q);
        if (best == 2) return 2;
    }
    if ((bb.king[b] & bit(q)) && !(bb.king[w] & bit(q))) {
        best = std::max(best, capture_r(q, w, r));
        if (best == 2) return 2;
    }
    const U cross = bb.rook_attacks(w, bit(b)) & ~wb;
    U reach = 0ULL;
    if (!bb.is_orth(r, w)) {
        const int a = (r & 7) | (w & 56);
        const int c = (w & 7) | (r & 56);
        if ((cross & bit(a)) && a != q && r_attack(r, a, wb | bit(q))) reach |= bit(a);
        if ((cross & bit(c)) && c != q && r_attack(r, c, wb | bit(q))) reach |= bit(c);
    } else {
        reach = bb.rook_attacks(r, wb | bit(q)) & cross & ~bit(q);
    }
    while (reach) {
        const int s = pop_lsb(reach);
        if (!q_attack(q, b, bit(w) | bit(s))) {
            best = std::max(best, 2 - eval(w, b, q, s));
            if (best == 2) return 2;
        }
    }
    if (bb.is_orth(r, w)) {
        U km = bb.king[b] & ~(bb.king[w] | bit(w) | bit(r) | bit(q));
        while (km) {
            const int s = pop_lsb(km);
            if (!q_attack(q, s, bit(w) | bit(r))) {
                best = std::max(best, 2 - eval(w, s, q, r));
                if (best == 2) return 2;
            }
        }
    }
    return best;
}

[[gnu::noinline]] static int simple_upper(int w, int b, int q, int r) noexcept {
    if (!r_attack(r, w, bit(b))) return 2;
    if (!r_attack(r, w, bit(b) | bit(q))) return capture_q(w, b, r);
    int v = check_tactic(w, b, q, r);
    if (v >= 0) return v;
    v = forced_interposition(w, b, q, r);
    return (v < 0) ? (cage(w, b, q, r) ? 1 : 2) : v;
}

[[gnu::noinline]] static int threat(int w, int b, int q, int r) noexcept {
    return black_core(w, b, q, r, simple_upper);
}

[[gnu::noinline]] static int evasion_upper(int w, int b, int q, int r) noexcept {
    const auto& bb = BB();
    int best = 0;
    U km = bb.king[w] & ~(bb.king[b] | bit(b) | bit(q));
    while (km) {
        const int s = pop_lsb(km);
        if (s == r) best = std::max(best, capture_q(s, b, q));
        else if (!r_attack(r, s, bit(b) | bit(q))) best = std::max(best, 2 - threat(s, b, q, r));
        if (best == 2) return 2;
    }
    U qs = bb.queen_attacks(q, bit(w) | bit(b) | bit(r)) & ~(bit(w) | bit(b));
    while (qs) {
        const int s = pop_lsb(qs);
        if (s == r) best = std::max(best, capture_q(w, b, r));
        else if (!r_attack(r, w, bit(b) | bit(s))) best = std::max(best, 2 - threat(w, b, s, r));
        if (best == 2) return 2;
    }
    return best;
}

inline int follow_square(int w, int r, bool vertical) noexcept {
    return vertical ? ((w & 56) | (r & 7)) : ((w & 7) | (r & 56));
}

inline bool follow_legal(int s, int b, int q, int r, int rr) noexcept {
    return rr != s && rr != q && rr != b && rr != r &&
           r_attack(r, rr, bit(s) | bit(b) | bit(q)) &&
           !q_attack(q, b, bit(s) | bit(rr)) &&
           r_attack(rr, s, bit(b) | bit(q));
}

// Fixed-track checking invariant (64-bit graph over White king squares).
[[gnu::noinline]] static bool sweep(int w, int b, int q, int r) noexcept {
    const auto& bb = BB();
    const bool vertical = (w >> 3) == (r >> 3);
    U pending = bit(w), seen = 0ULL;
    while (pending) {
        const int a = pop_lsb(pending);
        if (seen & bit(a)) continue;
        seen |= bit(a);
        const int rr = follow_square(a, r, vertical);
        if (simple_upper(a, b, q, rr) <= 1) continue;
        U km = bb.king[a] & ~(bb.king[b] | bit(b) | bit(q));
        while (km) {
            const int s = pop_lsb(km);
            if (s == rr) {
                if (capture_q(s, b, q) == 2) return false;
                continue;
            }
            if (r_attack(rr, s, bit(b) | bit(q))) continue;
            if (threat(s, b, q, rr) >= 1) continue;
            const int z = follow_square(s, rr, vertical);
            if (!follow_legal(s, b, q, rr, z)) return false;
            pending |= bit(s) & ~seen;
        }
        U qs = bb.queen_attacks(q, bit(a) | bit(b) | bit(rr)) & ~(bit(a) | bit(b));
        while (qs) {
            const int s = pop_lsb(qs);
            if (s == rr) {
                if (capture_q(a, b, rr) == 2) return false;
            } else if (!r_attack(rr, a, bit(b) | bit(s)) && threat(a, b, s, rr) < 1) {
                return false;
            }
        }
    }
    return true;
}

// Switchable-track greatest fixed point for the two final (b, q) configurations.
static void flexible_set(int b, int q, U (&live)[64]) noexcept {
    const auto& bb = BB();
    for (int a = 0; a < 64; ++a) live[a] = 0ULL;
    for (int a = 0; a < 64; ++a) {
        if (a != q && a != b && dist(a, b) > 1) {
            U rs = bb.rook_attacks(a, bit(b) | bit(q)) & ~(bit(b) | bit(q));
            while (rs) {
                const int rr = pop_lsb(rs);
                if (!q_attack(q, b, bit(a) | bit(rr))) live[a] |= bit(rr);
            }
        }
    }
    bool changed;
    do {
        changed = false;
        for (int a = 0; a < 64; ++a) {
            U rs = live[a];
            while (rs) {
                const int rr = pop_lsb(rs);
                if (simple_upper(a, b, q, rr) <= 1) continue;
                bool ok = true;
                U km = bb.king[a] & ~(bb.king[b] | bit(b) | bit(q));
                while (km && ok) {
                    const int s = pop_lsb(km);
                    if (s == rr) { ok = capture_q(s, b, q) < 2; continue; }
                    if (r_attack(rr, s, bit(b) | bit(q))) continue;
                    if (threat(s, b, q, rr) >= 1) continue;
                    U reach = bb.rook_attacks(rr, bit(s) | bit(b) | bit(q)) & live[s];
                    bool success = false;
                    while (reach) {
                        if (!q_attack(q, b, bit(s) | bit(pop_lsb(reach)))) {
                            success = true;
                            break;
                        }
                    }
                    ok = success;
                }
                U qs = bb.queen_attacks(q, bit(a) | bit(b) | bit(rr)) & ~(bit(a) | bit(b));
                while (qs && ok) {
                    const int s = pop_lsb(qs);
                    if (s == rr) ok = capture_q(a, b, rr) < 2;
                    else if (!r_attack(rr, a, bit(b) | bit(s))) ok = threat(a, b, s, rr) >= 1;
                }
                if (!ok) {
                    live[a] &= ~bit(rr);
                    changed = true;
                }
            }
        }
    } while (changed);
}

static U proof_masks[2][64];

inline bool cached_flexible(int w, int b, int q, int r) noexcept {
    const int m = ((b & 4) ? 7 : 0) | ((b & 32) ? 56 : 0);
    w ^= m; b ^= m; q ^= m; r ^= m;
    if ((b & 7) < (b >> 3) || ((b & 7) == (b >> 3) && (q & 7) < (q >> 3))) {
        w = static_cast<int>(lemmas::transpose_sq(static_cast<unsigned>(w)));
        b = static_cast<int>(lemmas::transpose_sq(static_cast<unsigned>(b)));
        q = static_cast<int>(lemmas::transpose_sq(static_cast<unsigned>(q)));
        r = static_cast<int>(lemmas::transpose_sq(static_cast<unsigned>(r)));
    }
    if (b == 0 && q == 10) return (proof_masks[0][w] & bit(r)) != 0ULL;
    if (b == 2 && q == 19) return (proof_masks[1][w] & bit(r)) != 0ULL;
    return false;
}

inline bool sweep_gate(int b, int q) noexcept {
    const int dx = std::abs((b & 7) - (q & 7));
    const int dy = std::abs((b >> 3) - (q >> 3));
    const int edge = std::min({b & 7, 7 - (b & 7), b >> 3, 7 - (b >> 3)});
    return edge <= 1 && std::min(dx, dy) == 1 && std::max(dx, dy) >= 2 && std::max(dx, dy) != 3;
}

inline bool flex_gate(int b, int q) noexcept {
    const int dx = std::abs((b & 7) - (q & 7));
    const int dy = std::abs((b >> 3) - (q >> 3));
    return lemmas::is_edge_sq(static_cast<unsigned>(b)) &&
           std::min(dx, dy) == 1 && std::max(dx, dy) == 2;
}

static int white2(int w, int b, int q, int r) noexcept {
    const auto& bb = BB();
    if (!r_attack(r, w, bit(b))) return 2;
    if (!r_attack(r, w, bit(b) | bit(q))) return capture_q(w, b, r);
    int a = check_tactic(w, b, q, r);
    if (a >= 0) return a;
    a = forced_interposition(w, b, q, r);
    if (a >= 0) return a;
    if (cage(w, b, q, r)) return 1;
    if (q_attack(q, r, bit(w) | bit(b)) && capture_q(w, b, r) == 2) return 2;
    if ((bb.king[w] & bit(r)) && !(bb.king[b] & bit(r)) && capture_q(r, b, q) == 2) return 2;
    const bool horizontal = (w >> 3) == (r >> 3);
    const int wp = horizontal ? (w >> 3) : (w & 7);
    const int qp = horizontal ? (q >> 3) : (q & 7);
    const int d = std::abs(wp - qp);
    if (d > 1 && dist(b, q) > 2) {
        if (d != 2 || (wp != 0 && wp != 7) || dist(b, r) != 1) return 2;
    }
    a = evasion_upper(w, b, q, r);
    if (a < 2) return a;
    if (sweep_gate(b, q) && sweep(w, b, q, r)) return 1;
    if (flex_gate(b, q) && cached_flexible(w, b, q, r)) return 1;
    return 2;
}

static bool init_fn(void** ctx, const char*, const EndgameRegistry*) {
    flexible_set(0, 10, proof_masks[0]);
    flexible_set(2, 19, proof_masks[1]);
    *ctx = nullptr;
    return true;
}

static uint8_t eval_fn(const void*, const Position* p) {
    const int w = p->sq[0], b = p->sq[1], q = p->sq[2], r = p->sq[3];
    return static_cast<uint8_t>(p->white_to_move ? white2(w, b, q, r)
                                                 : black_core(w, b, q, r, white2));
}

}  // namespace kqvkr_detail
}  // namespace decoders_4p

const DecoderSpec* decoder_kqvkr() {
    static const DecoderSpec spec = {
        "KQvKR", WdlMode::UNBOUNDED, decoders_4p::kqvkr_detail::init_fn, nullptr,
        decoders_4p::kqvkr_detail::eval_fn, nullptr
    };
    return &spec;
}

}  // namespace syz

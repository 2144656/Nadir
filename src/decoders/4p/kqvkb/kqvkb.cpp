// KQvKB: table-free, zero-BSS symbolic decoder using v2 shared bitboards & 3p KQvK lemma.
#include "../../../core/bitboards.hpp"
#include "../../../core/bits.hpp"
#include "../../../core/lemmas.hpp"
#include "../../../core/registry.hpp"
#include <cstdint>

namespace syz {
namespace decoders_4p {
namespace kqvkb_detail {

using U = uint64_t;

inline bool qaligned(int a, int b) noexcept {
    const auto& bb = BB();
    return bb.is_orth(a, b) || bb.is_diag(a, b);
}

inline bool qhits(int q, int k, U occ) noexcept {
    return qaligned(q, k) && (BB().between[q][k] & occ) == 0ULL;
}

inline bool bhits(int b, int a, U occ) noexcept {
    return BB().is_diag(b, a) && (BB().between[b][a] & occ) == 0ULL;
}

inline bool capture_q(int a, int k, int q, int b) noexcept {
    const auto& bb = BB();
    return (((bb.king[k] & bit(q)) != 0ULL) && ((bb.king[a] & bit(q)) == 0ULL)) ||
           bhits(b, q, bit(a) | bit(k));
}

// Black to move: capture into dead KBvK, or stalemate. Checkmate is not a draw.
inline bool base(int a, int k, int q, int b) noexcept {
    if (capture_q(a, k, q, b)) return true;
    if (qhits(q, k, bit(a) | bit(b))) return false;
    const auto& bb = BB();
    const U b_diag_adj = bb.king[b] & bb.bishop_attacks(b, 0ULL) & ~(bit(a) | bit(k) | bit(q));
    if (b_diag_adj) {
        // Non-pinned bishop has at least one legal adjacent diagonal move.
        if (!qaligned(q, k) || !(bb.between[q][k] & bit(b)) || (bb.between[q][k] & bit(a))) {
            return false;
        }
        U m = b_diag_adj;
        while (m) {
            if (!qhits(q, k, bit(a) | bit(pop_lsb(m)))) return false;
        }
    }
    U m = bb.king[k] & ~(bb.king[a] | bit(a) | bit(b) | bit(q));
    while (m) {
        if (!qhits(q, pop_lsb(m), bit(a) | bit(b))) return false;
    }
    return true;
}

inline bool capture_b_draw(int a, int k, int q) noexcept {
    return !lemmas::kqvk_bare_king_loses(static_cast<unsigned>(a),
                                         static_cast<unsigned>(k),
                                         static_cast<unsigned>(q));
}

// Necessary condition for a White draw: bishop and WK share an unobstructed diagonal
// (ignoring a possibly pinned White queen).
inline bool white_draw1(int a, int k, int q, int b) noexcept {
    const auto& bb = BB();
    if (!bb.is_diag(b, a) || (bb.between[b][a] & bit(k)) != 0ULL) return false;
    U m = bb.king[a] & ~(bb.king[k] | bit(k) | bit(q));
    while (m) {
        int d = pop_lsb(m);
        if (d == b) {
            if (!capture_b_draw(d, k, q)) return false;
        } else if (!bhits(b, d, bit(k) | bit(q)) && !base(d, k, q, b)) {
            return false;
        }
    }
    m = (bb.between[a][b] | bit(b)) & ~bit(q);
    while (m) {
        int d = pop_lsb(m);
        if (!qaligned(q, d) || (bb.between[q][d] & (bit(a) | bit(k) | bit(b))) != 0ULL) continue;
        if (d == b) {
            if (!capture_b_draw(a, k, d)) return false;
        } else if (!base(a, k, d, b)) {
            return false;
        }
    }
    return true;
}

inline bool black_draw2(int a, int k, int q, int b) noexcept {
    if (base(a, k, q, b)) return true;
    const auto& bb = BB();
    const U da = bb.bishop_attacks(a, 0ULL);
    const U db = bb.bishop_attacks(b, 0ULL);
    if (da & bit(b)) {
        U m = bb.king[k] & ~(bb.king[a] | bit(a) | bit(b) | bit(q) | bb.between[a][b]);
        while (m) {
            int d = pop_lsb(m);
            if (!qhits(q, d, bit(a) | bit(b)) && white_draw1(a, d, q, b)) return true;
        }
    }
    U m = da & db & ~(bit(a) | bit(k) | bit(q) | bit(b));
    while (m) {
        int d = pop_lsb(m);
        if ((bb.between[b][d] & (bit(a) | bit(k) | bit(q))) != 0ULL) continue;
        if ((bb.between[a][d] & bit(k)) != 0ULL) continue;
        if (!qhits(q, k, bit(a) | bit(d)) && white_draw1(a, k, q, d)) return true;
    }
    return false;
}

uint8_t eval_fn(const void*, const Position* p) {
    const int a = p->sq[0], k = p->sq[1], q = p->sq[2], b = p->sq[3];
    if (p->white_to_move) return white_draw1(a, k, q, b) ? WDL_DRAW : WDL_WIN;
    return black_draw2(a, k, q, b) ? WDL_DRAW : WDL_LOSS;
}

}  // namespace kqvkb_detail
}  // namespace decoders_4p

const DecoderSpec* decoder_kqvkb() {
    static const DecoderSpec spec = {
        "KQvKB", WdlMode::UNBOUNDED, nullptr, nullptr, decoders_4p::kqvkb_detail::eval_fn, nullptr
    };
    return &spec;
}

}  // namespace syz

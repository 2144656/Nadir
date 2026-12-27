// KNPvK: Old v1 Round 3 depth-2 bounded closure + sparse residual (~7 KB, >12x smaller than .rtbw)
// wrapped cleanly onto v2 shared bitboards & EndgameRegistry (KPvK).
#include "../../../core/bitboards.hpp"
#include "../../../core/bits.hpp"
#include "../../../core/registry.hpp"
#include <cstdint>

namespace syz {
namespace decoders_4p {
namespace knpvk_detail {

using U = uint64_t;
#include "knpvk_rows.hpp"

static inline U pawn_attack(int p) noexcept { return BB().pawn_att[WHITE][p]; }
static inline unsigned popcount(U x) noexcept { return static_cast<unsigned>(popcount64(x)); }
static inline int pindex(int p) noexcept { return ((p >> 3) - 1) * 4 + (p & 3); }

// Thread-safe borrowed registry pointer set per call via TLS/param? Even simpler:
// reg is passed in init_fn; store const EndgameRegistry* in a static (registry is singleton per process)
// OR pass via a tiny thread-local/param. Using a static pointer set by init_fn is zero-overhead and matches
// v2's init-before-query contract.
static const EndgameRegistry* g_reg = nullptr;

static inline bool kp(int w, int b, int p) noexcept {
    Position child{};
    child.n_pieces = 3;
    child.sq[0] = static_cast<uint8_t>(w);
    child.sq[1] = static_cast<uint8_t>(b);
    child.sq[2] = static_cast<uint8_t>(p);
    child.piece[0] = make_piece(WHITE, PT_KING);
    child.piece[1] = make_piece(BLACK, PT_KING);
    child.piece[2] = make_piece(WHITE, PT_PAWN);
    child.white_to_move = true;
    child.ep_sq = NO_EP;
    return g_reg->eval_subposition(child) == WDL_DRAW;
}

#define A (BB())
#include "knpvk_forced_pawn.hpp"
#include "knpvk_fortress.hpp"
#include "knpvk_gates.hpp"
#include "knpvk_recursive.hpp"
#undef A

static inline bool wd(int pi, int w, int b, int n) noexcept {
    const int p = (pi / 4 + 1) * 8 + pi % 4;
    if (cert(MAX_DEPTH, w, b, n, p)) return true;
    const U bm = bit(b), pm = pawn_mask[pi];
    if (!(pm & bm)) return false;
    const unsigned g = pawn_base[pi] + popcount(pm & (bm - 1ULL));
    for (unsigned i = group_base[g], end = group_base[g + 1]; i < end; ++i) {
        const unsigned v = row_pairs[i], s = v >> 10;
        if (s > static_cast<unsigned>(n)) return false;
        if (s == static_cast<unsigned>(n)) {
            const unsigned id = v & 1023u;
            return ((row_words[row_word_ids[id * 4 + (w >> 4)]] >> (w & 15)) & 1u) != 0u;
        }
    }
    return false;
}

static bool init_fn(void** ctx, const char*, const EndgameRegistry* reg) {
    if (!reg || !reg->has_material("KPvK")) return false;
    g_reg = reg;
    *ctx = nullptr;
    return true;
}

static uint8_t eval_fn(const void*, const Position* pos) {
    int w = pos->sq[0], b = pos->sq[1], n = pos->sq[2], p = pos->sq[3];
    if (p & 4) { w ^= 7; b ^= 7; n ^= 7; p ^= 7; }
    const int pi = pindex(p);
    if (pos->white_to_move) return wd(pi, w, b, n) ? WDL_DRAW : WDL_WIN;
    const auto& bb = BB();
    const U na = bb.knight[n], pa = pawn_attack(p);
    U m = bb.king[b] & ~(bb.king[w] | bit(w) | na | pa);
    if (m & bit(p)) return WDL_DRAW;
    if ((m & bit(n)) && kp(w, n, p)) return WDL_DRAW;
    if (!m) return ((na | pa) & bit(b)) ? WDL_LOSS : WDL_DRAW;
    m &= (pawn_mask[pi] | GU.m[MAX_DEPTH][pi]) & ~bit(n);
    while (m) {
        const int s = pop_lsb(m);
        if (wd(pi, w, s, n)) return WDL_DRAW;
    }
    return WDL_LOSS;
}

}  // namespace knpvk_detail
}  // namespace decoders_4p

const DecoderSpec* decoder_knpvk() {
    static const DecoderSpec spec = {
        "KNPvK", WdlMode::UNBOUNDED,
        decoders_4p::knpvk_detail::init_fn, nullptr,
        decoders_4p::knpvk_detail::eval_fn, nullptr
    };
    return &spec;
}

}  // namespace syz

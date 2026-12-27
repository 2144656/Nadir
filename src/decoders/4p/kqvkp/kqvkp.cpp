// KQvKP: Old v1 Round 2 v5 decoder (~5.8 KB, 10x smaller than .rtbw) wrapped cleanly onto
// v2 shared bitboards, 3p bare-king lemmas, and EndgameRegistry (KPvK + KQvKQ).
#include "../../../core/bitboards.hpp"
#include "../../../core/bits.hpp"
#include "../../../core/lemmas.hpp"
#include "../../../core/registry.hpp"
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <iterator>

namespace syz {
namespace decoders_4p {
namespace kqvkp_detail {

#include "kqvkp_data.hpp"

using U = uint64_t;

static inline bool near(int a, int b) noexcept { return BB().chebyshev[a][b] <= 1u; }
static inline bool pa(int p, int s) noexcept { return (BB().pawn_att[BLACK][p] & bit(s)) != 0ULL; }

static inline bool q_attack(int q, int s, U occ) noexcept {
    const auto& bb = BB();
    return (bb.is_orth(q, s) || bb.is_diag(q, s)) && (bb.between[q][s] & occ) == 0ULL;
}

static inline bool pawnwins(const EndgameRegistry& reg, int b, int w, int p) noexcept {
    // Black king `b` + Black pawn `p` vs White king `w`, White to move -> Black wins iff White loses.
    Position child{};
    child.n_pieces = 3;
    child.sq[0] = static_cast<uint8_t>(w);
    child.sq[1] = static_cast<uint8_t>(b);
    child.sq[2] = static_cast<uint8_t>(p);
    child.piece[0] = make_piece(WHITE, PT_KING);
    child.piece[1] = make_piece(BLACK, PT_KING);
    child.piece[2] = make_piece(BLACK, PT_PAWN);
    child.white_to_move = true;
    child.ep_sq = NO_EP;
    return reg.eval_subposition(child) == WDL_LOSS;
}

static inline int probe_kqvkq(const EndgameRegistry& reg, int w, int b, int q, int bq) noexcept {
    Position child{};
    child.n_pieces = 4;
    child.sq[0] = static_cast<uint8_t>(w);
    child.sq[1] = static_cast<uint8_t>(b);
    child.sq[2] = static_cast<uint8_t>(q);
    child.sq[3] = static_cast<uint8_t>(bq);
    child.piece[0] = make_piece(WHITE, PT_KING);
    child.piece[1] = make_piece(BLACK, PT_KING);
    child.piece[2] = make_piece(WHITE, PT_QUEEN);
    child.piece[3] = make_piece(BLACK, PT_QUEEN);
    child.white_to_move = true;
    child.ep_sq = NO_EP;
    return reg.eval_subposition(child);
}

static inline unsigned pack_idx(int w, int b, int q, int p, int t) noexcept {
    return static_cast<unsigned>((((((p / 8 - 1) * 4 + p % 8) * 64 + w) * 64 + b) * 64 + q) * 2 + t);
}

static inline int sparse_lookup(int w, int b, int q, int p, int t) noexcept {
    const unsigned key = pack_idx(w, b, q, p, t) << 2;
    auto it = std::lower_bound(std::begin(data::sparse), std::end(data::sparse), key);
    return (it != std::end(data::sparse) && (*it >> 2) == (key >> 2)) ? static_cast<int>(*it & 3u) : 0;
}

static inline bool white_nonwin(int w, int b, int q, int p) noexcept {
    const unsigned f = static_cast<unsigned>(p & 7);
    const U gm = data::white_groups[f], ws = bit(w);
    if (!(gm & ws)) return false;
    const unsigned g = data::white_group_base[f] + static_cast<unsigned>(popcount64(gm & (ws - 1ULL)));
    const U m = data::white_rows[g], s = bit(b);
    if (!(m & s)) return false;
    const unsigned i = data::white_base[g] + static_cast<unsigned>(popcount64(m & (s - 1ULL)));
    return (data::white_dict[data::white_ids[i]] & bit(q)) != 0ULL;
}

static inline int white(int w, int b, int q, int p) noexcept {
    if (p < 16) {
        if (!white_nonwin(w, b, q, p)) return 2;
        return (p == 9 && w == 0 &&
                ((b == 2 && (0x0101010001000000ULL & bit(q))) ||
                 (b == 10 && (0x391989c1e0000000ULL & bit(q))))) ? 0 : 1;
    }
    return 2 ^ (p >= 32 && p < 48 ? 0 : sparse_lookup(w, b, q, p, 0));
}

static bool init_fn(void** ctx, const char*, const EndgameRegistry* reg) {
    if (!reg || !reg->has_material("KPvK") || !reg->has_material("KQvKQ")) return false;
    *ctx = const_cast<EndgameRegistry*>(reg);
    return true;
}

static uint8_t eval_fn(const void* raw, const Position* pos) {
    const auto& reg = *static_cast<const EndgameRegistry*>(raw);
    int w = pos->sq[0], b = pos->sq[1], q = pos->sq[2], p = pos->sq[3];
    if (p & 4) { w ^= 7; b ^= 7; q ^= 7; p ^= 7; }
    if (pos->white_to_move) return static_cast<uint8_t>(white(w, b, q, p));

    int cap = -1;
    if (near(b, q) && !near(w, q)) {
        cap = pawnwins(reg, q, w, p) ? 2 : 1;
        if (cap == 2) return WDL_WIN;
    }
    if (pa(p, q)) {
        const int x = (q < 8)
            ? ((lemmas::kqvk_bare_king_loses(static_cast<unsigned>(b), static_cast<unsigned>(w), static_cast<unsigned>(q)) ||
                lemmas::krvk_bare_king_loses(static_cast<unsigned>(b), static_cast<unsigned>(w), static_cast<unsigned>(q))) ? 2 : 1)
            : (pawnwins(reg, b, w, q) ? 2 : 1);
        if (x > cap) cap = x;
    }
    if (cap >= 0) return static_cast<uint8_t>(cap);

    const int x = p - 8;
    int pred = 0;
    const bool push = (x != w && x != b && x != q && !q_attack(q, b, bit(w) | bit(x)));
    if (push) {
        pred = (x >= 8) ? (2 - white(w, b, q, x)) : (2 - probe_kqvkq(reg, w, b, q, x));
    }
    const auto& bb = BB();
    if (!pred && (p < 16 || (p == 18 && w >= 31 && b < 24))) {
        U km = bb.king[b] & ~(bb.king[w] | bit(w) | bit(p) | bit(q));
        while (km) {
            const int s = pop_lsb(km);
            if (!q_attack(q, s, bit(w) | bit(p))) {
                pred = std::max(pred, 2 - white(w, s, q, p));
                if (pred == 2) break;
            }
        }
    }
    if (!pred && !push && !q_attack(q, b, bit(w) | bit(p))) {
        U km = bb.king[b] & ~(bb.king[w] | bit(w) | bit(p) | bit(q));
        bool any = false;
        while (km) {
            if (!q_attack(q, pop_lsb(km), bit(w) | bit(p))) { any = true; break; }
        }
        if (!any) pred = 1;
    }
    // Checking knight fork on promotion: if queen cannot safely capture the knight, draw.
    if (!pred && p < 16 && push &&
        (bb.knight[x] & bit(w)) && (bb.knight[x] & bit(q))) {
        if (!q_attack(q, x, bit(w) | bit(b)) ||
            !lemmas::kqvk_bare_king_loses(static_cast<unsigned>(w), static_cast<unsigned>(b), static_cast<unsigned>(x))) {
            pred = 1;
        }
    }
    return static_cast<uint8_t>(pred);
}

}  // namespace kqvkp_detail
}  // namespace decoders_4p

const DecoderSpec* decoder_kqvkp() {
    static const DecoderSpec spec = {
        "KQvKP", WdlMode::UNBOUNDED,
        decoders_4p::kqvkp_detail::init_fn, nullptr,
        decoders_4p::kqvkp_detail::eval_fn, nullptr
    };
    return &spec;
}

}  // namespace syz

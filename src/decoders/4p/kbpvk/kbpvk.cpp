// KBPvK: Old v1 Round 4 sparse-index symbolic+residual decoder (~6.1 KB, 13.2x smaller than .rtbw)
// wrapped cleanly onto v2 shared bitboards & EndgameRegistry (KPvK).
#include "../../../core/bitboards.hpp"
#include "../../../core/bits.hpp"
#include "../../../core/registry.hpp"
#include <algorithm>
#include <cstdint>
#include <cstdlib>

namespace syz {
namespace decoders_4p {
namespace kbpvk_detail {

#include "kbpvk_residual.hpp"

inline int dist(int a, int b) noexcept { return BB().chebyshev[a][b]; }
inline int sq_color(int s) noexcept { return (s ^ (s >> 3)) & 1; }
inline bool pawnatt(int p, int x) noexcept { return (BB().pawn_att[WHITE][p] & bit(x)) != 0ULL; }

inline bool bishopatt(int q, int x, int w, int p) noexcept {
    const auto& bb = BB();
    return bb.is_diag(q, x) && (bb.between[q][x] & (bit(w) | bit(p))) == 0ULL;
}

inline bool kpk_win(const EndgameRegistry& reg, int w, int b, int p) noexcept {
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
    return reg.eval_subposition(child) == WDL_WIN;
}

inline bool fortress(int b, int q, int p) noexcept {
    return (p & 7) == 0 && sq_color(q) != sq_color(56) && dist(b, 56) <= 1;
}

inline bool bishop_can_defend(int w, int b, int q, int p) noexcept {
    if (sq_color(p) != sq_color(q)) return false;
    const auto& bb = BB();
    const uint64_t occ = bit(w) | bit(b) | bit(p);
    if (bb.is_diag(q, p)) return true; // conservative if currently obstructed
    uint64_t inter = bb.bishop_attacks(q, occ) & bb.bishop_attacks(p, bit(w)) & ~(occ | bit(q));
    return inter != 0ULL;
}

inline bool king_can_defend(int w, int b, int q, int p) noexcept {
    const auto& bb = BB();
    const int d = dist(w, p);
    if (d <= 1) return true;
    if (d > 2) return false;
    return (bb.king[w] & bb.king[p] & ~(bb.king[b] | bit(b) | bit(q))) != 0ULL;
}

inline bool forced_pawn_loss(int w, int b, int q, int p) noexcept {
    if (dist(b, p) != 1 || king_can_defend(w, b, q, p) || bishop_can_defend(w, b, q, p)) return false;
    int s = p + 8;
    if (s == b || s == q || s == w) return true;
    if (dist(b, s) != 1 || dist(w, s) <= 1 || bishopatt(q, s, w, s)) return false;
    if (p >= 16) return true;
    s += 8;
    return s == b || s == q || s == w || (dist(b, s) == 1 && dist(w, s) > 1 && !bishopatt(q, s, w, s));
}

inline bool whitewin(int w, int b, int q, int p) noexcept {
    if (fortress(b, q, p) || forced_pawn_loss(w, b, q, p)) return false;
    const unsigned pi = static_cast<unsigned>(((p >> 3) - 1) * 4 + (p & 3));
    const uint64_t block = pawn_blocks[pi];
    const uint64_t bbit = bit(b);
    if (!(block & bbit)) return true;
    const unsigned j = pawn_ids[pawn_offsets[pi] + static_cast<unsigned>(popcount64(block & (bbit - 1ULL)))];
    const unsigned d = unsigned(descriptors[3 * j]) |
                       (unsigned(descriptors[3 * j + 1]) << 8) |
                       (unsigned(descriptors[3 * j + 2]) << 16);
    const unsigned h = (d & 255u) * 4u;
    const uint64_t m = uint64_t(blocks_chunks[blocks_ids[h]]) |
                       (uint64_t(blocks_chunks[blocks_ids[h + 1]]) << 16) |
                       (uint64_t(blocks_chunks[blocks_ids[h + 2]]) << 32) |
                       (uint64_t(blocks_chunks[blocks_ids[h + 3]]) << 48);
    const uint64_t qbit = bit(q);
    unsigned id = 255u;
    if (m & qbit) id = packed_ids[((d >> 8) & 2047u) + static_cast<unsigned>(popcount64(m & (qbit - 1ULL)))];
    else if (sq_color(q) == 0) id = default_ids[d >> 19];
    if (id == 255u) return true;
    if (id < 64u) return id != static_cast<unsigned>(w);
    const unsigned mk = ((id - 64u) * 4u + static_cast<unsigned>(w >> 4)) * mask_chunk_bits;
    const unsigned mi = ((unsigned(masks_ids[mk >> 3]) | (unsigned(masks_ids[(mk >> 3) + 1]) << 8)) >> (mk & 7u)) &
                        ((1u << mask_chunk_bits) - 1u);
    return ((masks_chunks[mi] >> (w & 15)) & 1u) == 0u;
}

inline bool blackwin(const EndgameRegistry& reg, int w, int b, int q, int p) noexcept {
    if (fortress(b, q, p)) return false;
    if (dist(b, p) == 1 && dist(w, p) > 1 && !bishopatt(q, p, w, p)) return false;
    bool any = (dist(b, q) == 1 && dist(w, q) > 1 && !pawnatt(p, q));
    if (any && !kpk_win(reg, w, q, p)) return false;
    const auto& bb = BB();
    uint64_t moves = bb.king[b] & ~(bb.king[w] | bit(w) | bit(q) | bit(p));
    while (moves) {
        const int s = pop_lsb(moves);
        if (!pawnatt(p, s) && !bishopatt(q, s, w, p)) {
            any = true;
            if (!whitewin(w, s, q, p)) return false;
        }
    }
    return any || pawnatt(p, b) || bishopatt(q, b, w, p);
}

static bool init_fn(void** ctx, const char*, const EndgameRegistry* reg) {
    if (!reg || !reg->has_material("KPvK")) return false;
    *ctx = const_cast<EndgameRegistry*>(reg);
    return true;
}

static uint8_t eval_fn(const void* raw, const Position* pos) {
    const auto& reg = *static_cast<const EndgameRegistry*>(raw);
    int w = pos->sq[0], b = pos->sq[1], q = pos->sq[2], p = pos->sq[3];
    if (p & 4) { w ^= 7; b ^= 7; q ^= 7; p ^= 7; }
    if (pos->white_to_move) return whitewin(w, b, q, p) ? WDL_WIN : WDL_DRAW;
    return blackwin(reg, w, b, q, p) ? WDL_LOSS : WDL_DRAW;
}

}  // namespace kbpvk_detail
}  // namespace decoders_4p

const DecoderSpec* decoder_kbpvk() {
    static const DecoderSpec spec = {
        "KBPvK", WdlMode::UNBOUNDED,
        decoders_4p::kbpvk_detail::init_fn, nullptr,
        decoders_4p::kbpvk_detail::eval_fn, nullptr
    };
    return &spec;
}

}  // namespace syz

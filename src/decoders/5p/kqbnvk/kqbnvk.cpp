#include "../../../core/bitboards.hpp"
#include "../../../core/bits.hpp"
#include "../../../core/lemmas.hpp"
#include "../../../core/registry.hpp"
#include <cstdint>

namespace syz {
namespace decoders_5p {
namespace {

static inline unsigned tsq(unsigned s) noexcept {
    return ((s & 7u) << 3) | (s >> 3);
}

// Single D8 orbit where every legal White move stalemates BK on corner a1:
// 8/8/8/8/8/2N5/2KQ4/kB6 w - - 0 1 (WK=c2(10), BK=a1(0), Q=d2(11), B=b1(1), N=c3(18))
static inline bool is_kqbn_wtm_draw(unsigned wk, unsigned bk, unsigned q,
                                    unsigned b, unsigned n) noexcept {
    if (!lemmas::is_corner_sq(static_cast<int>(bk))) return false;
    const unsigned flip = ((bk & 7u) ? 7u : 0u) | ((bk & 56u) ? 56u : 0u);
    wk ^= flip; q ^= flip; b ^= flip; n ^= flip;
    if (b == 8u) { wk = tsq(wk); q = tsq(q); b = 1u; n = tsq(n); }
    return b == 1u && wk == 10u && q == 11u && n == 18u;
}

static bool kqbn_init(void** ctx, const char*, const EndgameRegistry* reg) {
    if (!reg) return false;
    const auto* e = reg->find("KBNvK");
    if (!e) return false;
    *ctx = const_cast<EndgameRegistry::Entry*>(e);
    return true;
}

static uint8_t kqbn_eval(const void* raw, const Position* p) {
    const unsigned wk = p->sq[0], bk = p->sq[1];
    const unsigned q = p->sq[2], b = p->sq[3], n = p->sq[4];
    if (p->white_to_move) {
        return is_kqbn_wtm_draw(wk, bk, q, b, n) ? WDL_DRAW : WDL_WIN;
    }
    const auto& bb = BB();
    const uint64_t qb = bit(static_cast<int>(q));
    const uint64_t occ = bit(static_cast<int>(wk)) | qb |
                         bit(static_cast<int>(b)) | bit(static_cast<int>(n));
    const uint64_t att = bb.king[wk] |
                         bb.queen_attacks(static_cast<int>(q), occ) |
                         bb.bishop_attacks(static_cast<int>(b), occ) |
                         bb.knight[n];
    const uint64_t legal = bb.king[bk] & ~att;
    if (legal == 0ULL) {
        return (att & bit(static_cast<int>(bk))) ? WDL_LOSS : WDL_DRAW;
    }
    // Capturing B leaves KQNvK (100% WTM win); capturing N leaves KQBvK (100% WTM win).
    // Only capturing Q leaves KBNvK which can be drawn.
    if (legal & qb) {
        const auto* kbn = static_cast<const EndgameRegistry::Entry*>(raw);
        Position child{};
        child.n_pieces = 4;
        child.sq[0] = static_cast<uint8_t>(wk);
        child.sq[1] = static_cast<uint8_t>(q);
        child.sq[2] = static_cast<uint8_t>(b);
        child.sq[3] = static_cast<uint8_t>(n);
        child.piece[0] = make_piece(WHITE, PT_KING);
        child.piece[1] = make_piece(BLACK, PT_KING);
        child.piece[2] = make_piece(WHITE, PT_BISHOP);
        child.piece[3] = make_piece(WHITE, PT_KNIGHT);
        child.white_to_move = true;
        child.ep_sq = NO_EP;
        if (EndgameRegistry::eval_direct(*kbn, child) != WDL_WIN) return WDL_DRAW;
    }
    // Single BTM preimage: 8/8/8/8/8/2N5/k1KQ4/1B6 b - - 0 1 (Black chooses Ka2-a1 into WTM draw).
    // A king is adjacent to at most one corner square, so corner_dest has <= 1 bit.
    const uint64_t corner_dest = legal & 0x8100000000000081ULL;
    if (corner_dest && is_kqbn_wtm_draw(wk, static_cast<unsigned>(ctz64(corner_dest)), q, b, n)) {
        return WDL_DRAW;
    }
    return WDL_LOSS;
}

}  // namespace
}  // namespace decoders_5p

const DecoderSpec* decoder_kqbnvk() {
    static const DecoderSpec spec = {
        "KQBNvK", WdlMode::UNBOUNDED, decoders_5p::kqbn_init, nullptr, decoders_5p::kqbn_eval, nullptr
    };
    return &spec;
}

}  // namespace syz

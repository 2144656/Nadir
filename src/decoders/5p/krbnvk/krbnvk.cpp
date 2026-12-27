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

// 5 canonical D8 orbits where every legal White move stalemates BK on corner a1
// (normalized to bk=a1(0) and b=b1(1)):
//   (16,17,18): 8/8/8/8/8/2N5/B1R5/k1K5 w - - 0 1 (transposed)
//   (16,17,11): 8/8/8/8/1N6/8/B1R5/k1K5 w - - 0 1 (transposed)
//   (16,25,18): 8/8/8/8/8/2N5/B2R4/k1K5 w - - 0 1 (transposed)
//   (10,11,18): 8/8/8/8/8/2N5/2KR4/kB6 w - - 0 1
//   (10,17, 8): 8/8/8/8/8/1R6/N1K5/kB6 w - - 0 1
static inline bool is_krbn_wtm_draw(unsigned wk, unsigned bk, unsigned r,
                                    unsigned b, unsigned n) noexcept {
    if (!lemmas::is_corner_sq(static_cast<int>(bk))) return false;
    const unsigned flip = ((bk & 7u) ? 7u : 0u) | ((bk & 56u) ? 56u : 0u);
    wk ^= flip; r ^= flip; b ^= flip; n ^= flip;
    if (b == 8u) { wk = tsq(wk); r = tsq(r); b = 1u; n = tsq(n); }
    if (b != 1u) return false;
    if (wk == 16u) {
        return (r == 17u && (n == 18u || n == 11u)) || (r == 25u && n == 18u);
    }
    if (wk == 10u) {
        return (r == 11u && n == 18u) || (r == 17u && n == 8u);
    }
    return false;
}

static bool krbn_init(void** ctx, const char*, const EndgameRegistry* reg) {
    if (!reg) return false;
    const auto* e = reg->find("KBNvK");
    if (!e) return false;
    *ctx = const_cast<EndgameRegistry::Entry*>(e);
    return true;
}

static uint8_t krbn_eval(const void* raw, const Position* p) {
    const unsigned wk = p->sq[0], bk = p->sq[1];
    const unsigned r = p->sq[2], b = p->sq[3], n = p->sq[4];
    if (p->white_to_move) {
        return is_krbn_wtm_draw(wk, bk, r, b, n) ? WDL_DRAW : WDL_WIN;
    }
    const auto& bb = BB();
    const uint64_t rb = bit(static_cast<int>(r));
    const uint64_t occ = bit(static_cast<int>(wk)) | rb |
                         bit(static_cast<int>(b)) | bit(static_cast<int>(n));
    const uint64_t att = bb.king[wk] |
                         bb.rook_attacks(static_cast<int>(r), occ) |
                         bb.bishop_attacks(static_cast<int>(b), occ) |
                         bb.knight[n];
    const uint64_t legal = bb.king[bk] & ~att;
    if (legal == 0ULL) {
        return (att & bit(static_cast<int>(bk))) ? WDL_LOSS : WDL_DRAW;
    }
    // Capturing B leaves KRNvK (100% WTM win); capturing N leaves KRBvK (100% WTM win).
    // Only capturing R leaves KBNvK which can be drawn.
    if (legal & rb) {
        const auto* kbn = static_cast<const EndgameRegistry::Entry*>(raw);
        Position child{};
        child.n_pieces = 4;
        child.sq[0] = static_cast<uint8_t>(wk);
        child.sq[1] = static_cast<uint8_t>(r);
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
    // Single BTM preimage: 8/8/8/8/8/2N5/k1KR4/1B6 b - - 0 1 (Black chooses Ka2-a1 into WTM draw).
    const uint64_t corner_dest = legal & 0x8100000000000081ULL;
    if (corner_dest && is_krbn_wtm_draw(wk, static_cast<unsigned>(ctz64(corner_dest)), r, b, n)) {
        return WDL_DRAW;
    }
    return WDL_LOSS;
}

}  // namespace
}  // namespace decoders_5p

const DecoderSpec* decoder_krbnvk() {
    static const DecoderSpec spec = {
        "KRBNvK", WdlMode::UNBOUNDED, decoders_5p::krbn_init, nullptr, decoders_5p::krbn_eval, nullptr
    };
    return &spec;
}

}  // namespace syz

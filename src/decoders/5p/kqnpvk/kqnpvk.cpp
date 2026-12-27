#include "../../../core/bitboards.hpp"
#include "../../../core/bits.hpp"
#include "../../../core/registry.hpp"
#include <cstdint>

namespace syz {
namespace decoders_5p {
namespace {

// 3 mirror orbits where every legal White move stalemates BK on a8/h8:
//   k7/P7/1K6/Q1N5/8/8/8/8 w -> wk=41(b6), q=32(a5), n=34(c5), p=48(a7)
//   k7/P7/1KN5/1Q6/8/8/8/8 w -> wk=41(b6), q=33(b5), n=42(c6), p=48(a7)
//   k7/PN6/QK6/8/8/8/8/8 w   -> wk=41(b6), q=40(a6), n=49(b7), p=48(a7)
static inline bool is_kqnp_wtm_draw(unsigned wk, unsigned bk, unsigned q,
                                    unsigned n, unsigned p) noexcept {
    if (bk != 56u && bk != 63u) return false;
    const unsigned flip = (bk & 4u) ? 7u : 0u;
    if ((wk ^ flip) != 41u || (p ^ flip) != 48u) return false;
    const unsigned qf = q ^ flip, nf = n ^ flip;
    return (qf == 32u && nf == 34u) ||
           (qf == 33u && nf == 42u) ||
           (qf == 40u && nf == 49u);
}

bool kqnp_init(void** ctx, const char*, const EndgameRegistry* reg) {
    if (!reg) return false;
    const auto* e = reg->find("KNPvK");
    if (!e) return false;
    *ctx = const_cast<EndgameRegistry::Entry*>(e);
    return true;
}

uint8_t kqnp_eval(const void* raw, const Position* pos) {
    const unsigned wk = pos->sq[0], bk = pos->sq[1];
    const unsigned q = pos->sq[2], n = pos->sq[3], p = pos->sq[4];
    if (pos->white_to_move) {
        return is_kqnp_wtm_draw(wk, bk, q, n, p) ? WDL_DRAW : WDL_WIN;
    }
    const auto& bb = BB();
    const uint64_t qb = bit(static_cast<int>(q));
    const uint64_t occ = bit(static_cast<int>(wk)) | qb |
                         bit(static_cast<int>(n)) | bit(static_cast<int>(p));
    const uint64_t att = bb.king[wk] |
                         bb.queen_attacks(static_cast<int>(q), occ) |
                         bb.knight[n] |
                         bb.pawn_att[WHITE][p];
    const uint64_t legal = bb.king[bk] & ~att;
    if (legal == 0ULL) {
        return (att & bit(static_cast<int>(bk))) ? WDL_LOSS : WDL_DRAW;
    }
    // Capturing N -> KQPvK (100% WTM win); capturing P -> KQNvK (100% WTM win).
    // Only capturing Q leaves KNPvK, which can draw.
    if (legal & qb) {
        const auto* knp = static_cast<const EndgameRegistry::Entry*>(raw);
        Position child{};
        child.n_pieces = 4;
        child.sq[0] = static_cast<uint8_t>(wk);
        child.sq[1] = static_cast<uint8_t>(q);
        child.sq[2] = static_cast<uint8_t>(n);
        child.sq[3] = static_cast<uint8_t>(p);
        child.piece[0] = make_piece(WHITE, PT_KING);
        child.piece[1] = make_piece(BLACK, PT_KING);
        child.piece[2] = make_piece(WHITE, PT_KNIGHT);
        child.piece[3] = make_piece(WHITE, PT_PAWN);
        child.white_to_move = true;
        child.ep_sq = NO_EP;
        if (EndgameRegistry::eval_direct(*knp, child) != WDL_WIN) return WDL_DRAW;
    }
    const uint64_t corner8 = legal & 0x8100000000000000ULL;
    if (corner8 && is_kqnp_wtm_draw(wk, static_cast<unsigned>(ctz64(corner8)), q, n, p)) {
        return WDL_DRAW;
    }
    return WDL_LOSS;
}

}  // namespace
}  // namespace decoders_5p

const DecoderSpec* decoder_kqnpvk() {
    static const DecoderSpec spec = {
        "KQNPvK", WdlMode::UNBOUNDED, decoders_5p::kqnp_init, nullptr, decoders_5p::kqnp_eval, nullptr
    };
    return &spec;
}

}  // namespace syz

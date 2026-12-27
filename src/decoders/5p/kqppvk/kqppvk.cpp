#include "../../../core/bitboards.hpp"
#include "../../../core/bits.hpp"
#include "../../../core/registry.hpp"
#include <cstdint>

namespace syz {
namespace decoders_5p {
namespace {

static inline bool unordered_pair_eq(unsigned a, unsigned b, unsigned x, unsigned y) noexcept {
    return (a == x && b == y) || (a == y && b == x);
}

// Boxed-in queen draw: Qa8/Kb8/Pa7/Pb7 (or mirrored on h8/g8) immobilizes all White pieces
// when BK attacks both c8 and c7 (i.e. BK on d8=59 or d7=51, or mirrored e8/e7).
static inline bool is_kqpp_boxed_wtm_draw(unsigned wk, unsigned bk, unsigned q,
                                          unsigned p0, unsigned p1) noexcept {
    if ((wk == 57u && q == 56u && unordered_pair_eq(p0, p1, 48u, 49u) && (bk == 51u || bk == 59u)) ||
        (wk == 62u && q == 63u && unordered_pair_eq(p0, p1, 54u, 55u) && (bk == 52u || bk == 60u))) {
        return true;
    }
    return false;
}

static inline bool is_kqpp_corner_wtm_draw(unsigned wk, unsigned bk, unsigned q,
                                           unsigned p0, unsigned p1) noexcept {
    if (bk != 56u && bk != 63u) return false;
    const unsigned flip = (bk & 4u) ? 7u : 0u;
    return (wk ^ flip) == 41u && (q ^ flip) == 32u &&
           unordered_pair_eq(p0 ^ flip, p1 ^ flip, 48u, 42u);
}

static inline bool is_kqpp_wtm_draw(unsigned wk, unsigned bk, unsigned q,
                                    unsigned p0, unsigned p1) noexcept {
    return is_kqpp_corner_wtm_draw(wk, bk, q, p0, p1) ||
           is_kqpp_boxed_wtm_draw(wk, bk, q, p0, p1);
}

bool kqpp_init(void** ctx, const char*, const EndgameRegistry* reg) {
    if (!reg) return false;
    const auto* e = reg->find("KPPvK");
    if (!e) return false;
    *ctx = const_cast<EndgameRegistry::Entry*>(e);
    return true;
}

uint8_t kqpp_eval(const void* raw, const Position* pos) {
    const unsigned wk = pos->sq[0], bk = pos->sq[1];
    const unsigned q = pos->sq[2], p0 = pos->sq[3], p1 = pos->sq[4];
    if (pos->white_to_move) {
        return is_kqpp_wtm_draw(wk, bk, q, p0, p1) ? WDL_DRAW : WDL_WIN;
    }
    const auto& bb = BB();
    const uint64_t qb = bit(static_cast<int>(q));
    const uint64_t occ = bit(static_cast<int>(wk)) | qb |
                         bit(static_cast<int>(p0)) | bit(static_cast<int>(p1));
    const uint64_t att = bb.king[wk] |
                         bb.queen_attacks(static_cast<int>(q), occ) |
                         bb.pawn_att[WHITE][p0] |
                         bb.pawn_att[WHITE][p1];
    const uint64_t legal = bb.king[bk] & ~att;
    if (legal == 0ULL) {
        return (att & bit(static_cast<int>(bk))) ? WDL_LOSS : WDL_DRAW;
    }
    // Capturing a pawn leaves KQPvK (100% WTM win). Only capturing Q leaves KPPvK.
    if (legal & qb) {
        const auto* kpp = static_cast<const EndgameRegistry::Entry*>(raw);
        Position child{};
        child.n_pieces = 4;
        child.sq[0] = static_cast<uint8_t>(wk);
        child.sq[1] = static_cast<uint8_t>(q);
        child.sq[2] = static_cast<uint8_t>(p0 < p1 ? p0 : p1);
        child.sq[3] = static_cast<uint8_t>(p0 < p1 ? p1 : p0);
        child.piece[0] = make_piece(WHITE, PT_KING);
        child.piece[1] = make_piece(BLACK, PT_KING);
        child.piece[2] = make_piece(WHITE, PT_PAWN);
        child.piece[3] = make_piece(WHITE, PT_PAWN);
        child.white_to_move = true;
        child.ep_sq = NO_EP;
        if (EndgameRegistry::eval_direct(*kpp, child) != WDL_WIN) return WDL_DRAW;
    }
    uint64_t quiets = legal & ~(bit(static_cast<int>(p0)) | bit(static_cast<int>(p1)));
    while (quiets) {
        unsigned dest = static_cast<unsigned>(pop_lsb(quiets));
        if (is_kqpp_wtm_draw(wk, dest, q, p0, p1)) return WDL_DRAW;
    }
    return WDL_LOSS;
}

}  // namespace
}  // namespace decoders_5p

const DecoderSpec* decoder_kqppvk() {
    static const DecoderSpec spec = {
        "KQPPvK", WdlMode::UNBOUNDED, decoders_5p::kqpp_init, nullptr, decoders_5p::kqpp_eval, nullptr
    };
    return &spec;
}

}  // namespace syz

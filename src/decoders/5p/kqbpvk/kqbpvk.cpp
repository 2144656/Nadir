#include "../../../core/bitboards.hpp"
#include "../../../core/bits.hpp"
#include "../../../core/registry.hpp"
#include <cstdint>

namespace syz {
namespace decoders_5p {
namespace {

bool kqbp_init(void** ctx, const char*, const EndgameRegistry* reg) {
    if (!reg) return false;
    const auto* e = reg->find("KBPvK");
    if (!e) return false;
    *ctx = const_cast<EndgameRegistry::Entry*>(e);
    return true;
}

uint8_t kqbp_eval(const void* raw, const Position* p) {
    if (p->white_to_move) return WDL_WIN;
    const auto& bb = BB();
    const unsigned wk = p->sq[0], bk = p->sq[1];
    const unsigned q = p->sq[2], b = p->sq[3], pawn = p->sq[4];
    const uint64_t qb = bit(static_cast<int>(q));
    const uint64_t occ = bit(static_cast<int>(wk)) | qb |
                         bit(static_cast<int>(b)) | bit(static_cast<int>(pawn));
    const uint64_t att = bb.king[wk] |
                         bb.queen_attacks(static_cast<int>(q), occ) |
                         bb.bishop_attacks(static_cast<int>(b), occ) |
                         bb.pawn_att[WHITE][pawn];
    const uint64_t legal = bb.king[bk] & ~att;
    if (legal == 0ULL) {
        return (att & bit(static_cast<int>(bk))) ? WDL_LOSS : WDL_DRAW;
    }
    // Capturing B leaves KQPvK (100% WTM win); capturing P leaves KQBvK (100% WTM win).
    // Only capturing Q leaves KBPvK, which can draw.
    if (legal & qb) {
        const auto* kbp = static_cast<const EndgameRegistry::Entry*>(raw);
        Position child{};
        child.n_pieces = 4;
        child.sq[0] = static_cast<uint8_t>(wk);
        child.sq[1] = static_cast<uint8_t>(q);
        child.sq[2] = static_cast<uint8_t>(b);
        child.sq[3] = static_cast<uint8_t>(pawn);
        child.piece[0] = make_piece(WHITE, PT_KING);
        child.piece[1] = make_piece(BLACK, PT_KING);
        child.piece[2] = make_piece(WHITE, PT_BISHOP);
        child.piece[3] = make_piece(WHITE, PT_PAWN);
        child.white_to_move = true;
        child.ep_sq = NO_EP;
        if (EndgameRegistry::eval_direct(*kbp, child) != WDL_WIN) return WDL_DRAW;
    }
    return WDL_LOSS;
}

}  // namespace
}  // namespace decoders_5p

const DecoderSpec* decoder_kqbpvk() {
    static const DecoderSpec spec = {
        "KQBPvK", WdlMode::UNBOUNDED, decoders_5p::kqbp_init, nullptr, decoders_5p::kqbp_eval, nullptr
    };
    return &spec;
}

}  // namespace syz

#include "../../../core/bitboards.hpp"
#include "../../../core/registry.hpp"
#include <cstdint>

namespace syz {
namespace decoders_5p {
namespace {

static bool kqnn_init(void** ctx, const char*, const EndgameRegistry* reg) {
    if (!reg) return false;
    const auto* e = reg->find("KNNvK");
    if (!e) return false;
    *ctx = const_cast<EndgameRegistry::Entry*>(e);
    return true;
}

static uint8_t kqnn_eval(const void* raw, const Position* p) {
    if (p->white_to_move) return WDL_WIN;
    const auto& bb = BB();
    const unsigned wk = p->sq[0], bk = p->sq[1];
    const unsigned q = p->sq[2], n0 = p->sq[3], n1 = p->sq[4];
    const uint64_t qb = bit(static_cast<int>(q));
    const uint64_t occ = bit(static_cast<int>(wk)) | qb |
                         bit(static_cast<int>(n0)) | bit(static_cast<int>(n1));
    const uint64_t att = bb.king[wk] |
                         bb.queen_attacks(static_cast<int>(q), occ) |
                         bb.knight[n0] | bb.knight[n1];
    const uint64_t legal = bb.king[bk] & ~att;
    if (legal & qb) {
        // Legal capture of queen -> KNNvK (White to move); delegate directly to verified KNNvK.
        const auto* knn = static_cast<const EndgameRegistry::Entry*>(raw);
        Position child{};
        child.n_pieces = 4;
        child.sq[0] = static_cast<uint8_t>(wk);
        child.sq[1] = static_cast<uint8_t>(q);
        child.sq[2] = static_cast<uint8_t>(n0);
        child.sq[3] = static_cast<uint8_t>(n1);
        child.piece[0] = make_piece(WHITE, PT_KING);
        child.piece[1] = make_piece(BLACK, PT_KING);
        child.piece[2] = make_piece(WHITE, PT_KNIGHT);
        child.piece[3] = make_piece(WHITE, PT_KNIGHT);
        child.white_to_move = true;
        child.ep_sq = NO_EP;
        return static_cast<uint8_t>(2u - EndgameRegistry::eval_direct(*knn, child));
    }
    if (legal == 0ULL && (att & bit(static_cast<int>(bk))) == 0ULL) return WDL_DRAW;
    return WDL_LOSS;
}

}  // namespace
}  // namespace decoders_5p

const DecoderSpec* decoder_kqnnvk() {
    static const DecoderSpec spec = {
        "KQNNvK", WdlMode::UNBOUNDED, decoders_5p::kqnn_init, nullptr, decoders_5p::kqnn_eval, nullptr
    };
    return &spec;
}

}  // namespace syz

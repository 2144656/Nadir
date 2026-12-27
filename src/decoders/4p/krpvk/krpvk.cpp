#include "../../../core/bitboards.hpp"
#include "../../../core/registry.hpp"

namespace syz {
namespace decoders_4p {

static bool krpvk_init(void** ctx, const char*, const EndgameRegistry* reg) {
    if (!reg || !reg->has_material("KPvK")) return false;
    // Non-owning pointer; registry owns the dependency and outlives this decoder.
    *ctx = const_cast<EndgameRegistry*>(reg);
    return true;
}

static uint8_t krpvk_eval(const void* ctx, const Position* pos) {
    // Exhaustively audited in UNBOUNDED mode: White always wins on move.
    if (pos->white_to_move) return WDL_WIN;
    const auto& bb = BB();
    const int w = pos->sq[0], b = pos->sq[1];
    const int r = pos->sq[2], p = pos->sq[3];
    // Remove the moving king from slider occupancy (including x-ray escapes).
    const uint64_t attacked = bb.king[w] | bb.pawn_att[WHITE][p] |
        bb.rook_attacks(r, bit(w) | bit(p) | bit(r));
    const uint64_t legal = bb.king[b] & ~attacked;
    if (!legal && !(attacked & bit(b))) return WDL_DRAW;
    if (legal & bit(r)) {
        // The sole nonterminal draw boundary: KxR with White to move in KPvK.
        Position child = *pos;
        child.n_pieces = 3;
        child.sq[1] = r;
        child.sq[2] = p;
        child.piece[2] = pos->piece[3];
        child.white_to_move = true;
        child.ep_sq = NO_EP;
        return 2 - static_cast<const EndgameRegistry*>(ctx)->eval_subposition(child);
    }
    return WDL_LOSS;
}

} // namespace decoders_4p

const DecoderSpec* decoder_krpvk() {
    static const DecoderSpec spec = {"KRPvK", WdlMode::UNBOUNDED,
        decoders_4p::krpvk_init, nullptr, decoders_4p::krpvk_eval, nullptr};
    return &spec;
}
} // namespace syz

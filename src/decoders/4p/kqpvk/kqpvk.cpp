#include "../../../core/bitboards.hpp"
#include "../../../core/registry.hpp"

namespace syz {
namespace decoders_4p {
static bool kqpvk_init(void** ctx, const char*, const EndgameRegistry* reg) {
    if (!reg || !reg->has_material("KPvK")) return false;
    *ctx = const_cast<EndgameRegistry*>(reg);
    return true;
}
static uint8_t kqpvk_eval(const void* ctx, const Position* pos) {
    // Exhaustively Fathom-audited: every locally legal WTM position wins.
    // Black has no winning states. No same-material move search is needed.
    if (pos->white_to_move) return WDL_WIN;
    const auto& bb = BB();
    const int w = pos->sq[0], b = pos->sq[1], q = pos->sq[2], p = pos->sq[3];
    const uint64_t kp = bb.king[w] | bb.pawn_att[WHITE][p];
    const uint64_t candidates = bb.king[b] & ~kp;
    // The queen does not attack its own square. Its capture is legal iff
    // adjacent to BK and unprotected by WK or the pawn. All other Black
    // moves lead to White wins (quiet KQPvK or pawn capture into KQvK).
    if (candidates & bit(q)) {
        Position child = *pos;
        child.n_pieces = 3;
        child.sq[1] = q;
        child.sq[2] = p;
        child.piece[2] = child.piece[3];
        child.sq[3] = NO_SQUARE;
        child.piece[3] = 0;
        child.white_to_move = true;
        // EP is impossible in a locally legal one-pawn vs bare-king state.
        return 2 - static_cast<const EndgameRegistry*>(ctx)->eval_subposition(child);
    }
    // Remove the moving BK from occupancy: its old square cannot shield
    // escapes. Keep WK and the pawn as real blockers. A legal pawn capture
    // leaves a winning KQvK with White to move, never a draw.
    const uint64_t a = kp | bb.queen_attacks(q, bit(w) | bit(p));
    return !(candidates & ~a) && !(a & bit(b)) ? WDL_DRAW : WDL_LOSS;
}
}
const DecoderSpec* decoder_kqpvk() {
    static const DecoderSpec spec = {"KQPvK", WdlMode::UNBOUNDED, decoders_4p::kqpvk_init, nullptr, decoders_4p::kqpvk_eval, nullptr};
    return &spec;
}
}

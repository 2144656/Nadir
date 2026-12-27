#include "../../../core/bitboards.hpp"
#include "../../../core/registry.hpp"

namespace syz {
namespace decoders_5p {
namespace {

// Black-king destinations yielding a white-to-move draw, with the
// white army fixed. All seven file-reflection orbits have an edge pawn on rank 7.
static uint64_t draw_targets(unsigned w, unsigned r, unsigned p, unsigned q) noexcept {
    if (p != 48 && p != 55) { unsigned t = p; p = q; q = t; }
    if (p != 48 && p != 55) return 0;
    const unsigned flip = p ^ 48;
    w ^= flip; r ^= flip; q ^= flip;
    if (r == 56 && w == 57 && q == 49)
        return (bit(51)|bit(59)) << (flip != 0);
    if ((q == 42 && ((w == 41 && (r == 32 || r == 40)) ||
                      (w == 40 && r == 32) || (w == 58 && r == 50))) ||
        (q == 33 && w == 40 && r == 32))
        return bit(56 ^ flip);
    return 0;
}

bool krpp_init(void** ctx, const char*, const EndgameRegistry* reg) {
    if (!reg) return false;
    const auto* e = reg->find("KPPvK");
    if (!e) return false;
    *ctx = const_cast<EndgameRegistry::Entry*>(e);
    return true;
}

uint8_t krpp_eval(const void* raw, const Position* pos) {
    const unsigned w = pos->sq[0], b = pos->sq[1], r = pos->sq[2];
    const unsigned p = pos->sq[3], q = pos->sq[4];
    const uint64_t targets = draw_targets(w,r,p,q);
    if (pos->white_to_move) return (targets & bit(b)) ? WDL_DRAW : WDL_WIN;
    const auto& bb = BB();
    const uint64_t kb = bb.king[b];
    // Every square in targets is empty and already king-safe in this army.
    if (kb & targets) return WDL_DRAW;
    const uint64_t pa = bb.pawn_att[WHITE][p] | bb.pawn_att[WHITE][q];
    const uint64_t m = kb & ~(bb.king[w] | pa);
    if (m & bit(r)) {
        Position child = *pos;
        child.n_pieces = 4;
        child.sq[1] = r;
        child.sq[2] = p;
        child.sq[3] = q;
        child.sq[4] = NO_SQUARE;
        child.piece[2] = child.piece[3];
        child.piece[4] = 0;
        child.white_to_move = true;
        return 2 - EndgameRegistry::eval_direct(*static_cast<const EndgameRegistry::Entry*>(raw), child);
    }
    // Only stalemate can now draw. A pawn check or an escape outside the
    // rook's empty-board cross rules it out without tracing any rook rays.
    const uint64_t cross = (FILE_A_BB << (r & 7)) | (0xffULL << (r & 56));
    if ((pa & bit(b)) || (m & ~cross)) return WDL_LOSS;
    const uint64_t occ = bit(w)|bit(p)|bit(q);
    if ((cross & bit(b)) && !(bb.between[r][b] & occ)) return WDL_LOSS;
    uint64_t left = m;
    while (left) {
        if (bb.between[r][pop_lsb(left)] & occ) return WDL_LOSS;
    }
    return WDL_DRAW;
}

} // namespace
} // namespace decoders_5p
const DecoderSpec* decoder_krppvk() {
    static const DecoderSpec spec = {"KRPPvK", WdlMode::UNBOUNDED,
        decoders_5p::krpp_init, nullptr, decoders_5p::krpp_eval, nullptr};
    return &spec;
}
} // namespace syz

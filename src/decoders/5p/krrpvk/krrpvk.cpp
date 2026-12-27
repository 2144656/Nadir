#include "../../../core/bitboards.hpp"
#include "../../../core/registry.hpp"

namespace syz {
namespace {

// Normalize the advanced rook pawn's file.  The two rooks form an unordered set.
// The only nonterminal draws are corner cages, or their single legal predecessor.
static bool cage(const Position* pos) {
    const unsigned p = pos->sq[4];
    if (p != 48 && p != 55) return false;
    const unsigned f = p & 7;
    const unsigned bk = pos->sq[1] ^ f, wk = pos->sq[0] ^ f;
    if (bk != (pos->white_to_move ? 56u : 57u)) return false;
    const uint64_t r = bit(pos->sq[2] ^ f) | bit(pos->sq[3] ^ f);
    if (wk == 41) return (r & bit(33)) && (r & (bit(32) | bit(40)));
    if (!pos->white_to_move || wk != 58) return false;
    constexpr uint64_t a_file_below = 0x0000010101010101ULL;
    return ((r & bit(50)) && (r & (bit(42) | 0x00f8000000000000ULL))) ||
           ((r & (bit(50) | bit(51))) && (r & a_file_below));
}

// A rook reaches a square iff it is distinct, orthogonal and its open
// interval misses the two non-rook blockers.  The second rook is transparent
// for the union, not for either individual attack set.
static bool reaches(const Bitboards& bb, unsigned r, unsigned s, uint64_t occ) {
    const unsigned d = r ^ s;
    return d && (!(d & 7) || !(d & 56)) && !(bb.between[r][s] & occ);
}

static uint8_t eval(const void*, const Position* pos) {
    if (cage(pos)) return WDL_DRAW;
    if (pos->white_to_move) return WDL_WIN;
    const auto& bb = BB();
    const unsigned wk = pos->sq[0], bk = pos->sq[1];
    const unsigned r0 = pos->sq[2], r1 = pos->sq[3], p = pos->sq[4];
    const uint64_t occ = bit(wk) | bit(p);
    const uint64_t att = bb.king[wk] | bb.pawn_att[WHITE][p];
    if (att & bit(bk)) return WDL_LOSS;
    // Stalemate iff the only safe square of the closed king neighborhood
    // is the current king square. Any other coverage pattern loses.
    uint64_t candidates = (bb.king[bk] | bit(bk)) & ~att;
    while (candidates) {
        const unsigned s = pop_lsb(candidates);
        if ((reaches(bb,r0,s,occ) || reaches(bb,r1,s,occ)) == (s == bk))
            return WDL_LOSS;
    }
    return WDL_DRAW;
}
} // namespace

const DecoderSpec* decoder_krrpvk() {
    static const DecoderSpec spec = {
        "KRRPvK", WdlMode::UNBOUNDED, nullptr, nullptr, eval, nullptr
    };
    return &spec;
}
} // namespace syz

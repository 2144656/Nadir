#include "../../../core/bitboards.hpp"
#include "../../../core/bits.hpp"
#include "../../../core/canonical.hpp"
#include "../../../core/lookahead.hpp"
#include "../../../core/registry.hpp"
#include <cstdint>

namespace syz {
namespace decoders_5p {
namespace {

static inline bool krbp_wtm_guard(const Position& pos) noexcept {
    const auto& bb = BB();
    const int wk = pos.sq[0], bk = pos.sq[1], r = pos.sq[2];
    if (bb.chebyshev[bk][r] <= 1) return true;
    const uint64_t occ_nb = bit(wk) | bit(r) | bit(pos.sq[3]) | bit(pos.sq[4]);
    const uint64_t att_nb = bb.king[wk] |
                            bb.rook_attacks(r, occ_nb) |
                            bb.bishop_attacks(pos.sq[3], occ_nb) |
                            bb.pawn_att[WHITE][pos.sq[4]];
    return popcount64(bb.king[bk] & ~att_nb) <= 2;
}

static inline uint8_t eval_4v1_btm_collapse(const Position& pos, const EndgameRegistry* reg) noexcept {
    const auto& bb = BB();
    const int wk = pos.sq[0], bk = pos.sq[1];
    const uint64_t occ_nb = bit(wk) | bit(pos.sq[2]) | bit(pos.sq[3]) | bit(pos.sq[4]);
    const uint64_t att = bb.king[wk] |
                         bb.piece_attacks(pos.piece[2], pos.sq[2], occ_nb) |
                         bb.piece_attacks(pos.piece[3], pos.sq[3], occ_nb) |
                         bb.piece_attacks(pos.piece[4], pos.sq[4], occ_nb);
    const uint64_t legal = bb.king[bk] & ~att;
    if (legal == 0ULL) {
        return (att & bit(bk)) ? WDL_LOSS : WDL_DRAW;
    }
    uint64_t caps = legal & (bit(pos.sq[2]) | bit(pos.sq[3]) | bit(pos.sq[4]));
    while (caps) {
        int to_sq = pop_lsb(caps);
        Position child{};
        child.n_pieces = 4;
        child.sq[0] = static_cast<uint8_t>(wk);
        child.sq[1] = static_cast<uint8_t>(to_sq);
        child.piece[0] = pos.piece[0];
        child.piece[1] = pos.piece[1];
        int dst = 2;
        for (int k = 2; k < 5; ++k) {
            if (pos.sq[k] != to_sq) {
                child.sq[dst] = pos.sq[k];
                child.piece[dst] = pos.piece[k];
                ++dst;
            }
        }
        child.white_to_move = true;
        child.ep_sq = NO_EP;
        normalize_piece_order(child);
        if (reg->eval_subposition(child) != WDL_WIN) return WDL_DRAW;
    }
    return WDL_LOSS;
}

static inline bool is_krbp_wtm_d1_draw(const Position& pos, const EndgameRegistry* reg) noexcept {
    if (!krbp_wtm_guard(pos)) return false;
    bool all_draw = true;
    for_each_legal_move<false>(pos, [&](const MoveInfo& mi) -> bool {
        if (eval_4v1_btm_collapse(mi.child, reg) != WDL_DRAW) {
            all_draw = false;
            return false;
        }
        return true;
    });
    return all_draw;
}

bool krbp_init(void** ctx, const char*, const EndgameRegistry* reg) {
    if (!reg || !reg->has_material("KBPvK")) return false;
    *ctx = const_cast<EndgameRegistry*>(reg);
    return true;
}

uint8_t krbp_eval(const void* raw, const Position* pos) {
    const auto* reg = static_cast<const EndgameRegistry*>(raw);
    if (pos->white_to_move) {
        return is_krbp_wtm_d1_draw(*pos, reg) ? WDL_DRAW : WDL_WIN;
    }
    const uint8_t col = eval_4v1_btm_collapse(*pos, reg);
    if (col == WDL_DRAW) return WDL_DRAW;

    const auto& bb = BB();
    const int wk = pos->sq[0], bk = pos->sq[1];
    const uint64_t occ_nb = bit(wk) | bit(pos->sq[2]) | bit(pos->sq[3]) | bit(pos->sq[4]);
    const uint64_t att = bb.king[wk] |
                         bb.rook_attacks(pos->sq[2], occ_nb) |
                         bb.bishop_attacks(pos->sq[3], occ_nb) |
                         bb.pawn_att[WHITE][pos->sq[4]];
    const uint64_t pieces_bb = bit(pos->sq[2]) | bit(pos->sq[3]) | bit(pos->sq[4]);
    uint64_t quiets = bb.king[bk] & ~att & ~pieces_bb;
    Position tmp = *pos;
    tmp.white_to_move = true;
    while (quiets) {
        tmp.sq[1] = static_cast<uint8_t>(pop_lsb(quiets));
        if (is_krbp_wtm_d1_draw(tmp, reg)) return WDL_DRAW;
    }
    return WDL_LOSS;
}

}  // namespace
}  // namespace decoders_5p

const DecoderSpec* decoder_krbpvk() {
    static const DecoderSpec spec = {
        "KRBPvK", WdlMode::UNBOUNDED, decoders_5p::krbp_init, nullptr, decoders_5p::krbp_eval, nullptr
    };
    return &spec;
}

}  // namespace syz

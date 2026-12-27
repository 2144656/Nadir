// KRvKR: tactical checking/capture certificates + sparse tile-group residual, using shared KRvK lemma.
#include "../../../core/bitboards.hpp"
#include "../../../core/bits.hpp"
#include "../../../core/lemmas.hpp"
#include "../../../core/registry.hpp"
#include "krvkr_data.hpp"
#include <cstdint>
#include <initializer_list>

namespace syz {
namespace decoders_4p {
namespace krvkr_detail {

using namespace krvkr_data;

inline bool adj(unsigned a, unsigned b) noexcept {
    return BB().chebyshev[a][b] == 1u;
}

inline bool rook_attack(unsigned r, unsigned q, unsigned a, unsigned b) noexcept {
    const auto& bb = BB();
    const int ir = static_cast<int>(r), iq = static_cast<int>(q);
    return bb.is_orth(ir, iq) &&
           (bb.between[ir][iq] & (bit(static_cast<int>(a)) | bit(static_cast<int>(b)))) == 0ULL;
}

inline bool wins_capture(unsigned a, unsigned b, unsigned r, unsigned s) noexcept {
    return (rook_attack(r, s, a, b) && lemmas::krvk_bare_king_loses(a, b, s)) ||
           (adj(a, s) && !adj(b, s) && lemmas::krvk_bare_king_loses(s, b, r));
}

// Checked-only one-layer loss certificate.
static bool checked_loss(unsigned a, unsigned b, unsigned r, unsigned s) noexcept {
    if (rook_attack(r, s, a, b) || (adj(a, s) && !adj(b, s))) return false;
    const auto& bb = BB();
    uint64_t km = bb.king[a] & ~(bb.king[b] | bit(static_cast<int>(r)) | bit(static_cast<int>(b)));
    while (km) {
        const unsigned q = static_cast<unsigned>(pop_lsb(km));
        if (rook_attack(s, q, b, r)) continue;
        if (!wins_capture(b, q, s, r)) return false;
    }
    uint64_t inter = bb.between[a][s];
    while (inter) {
        const unsigned q = static_cast<unsigned>(pop_lsb(inter));
        if (rook_attack(r, q, a, b) && !wins_capture(b, a, s, q)) return false;
    }
    return true;
}

// A rook move can check from either rank/file intersection, or king discovers check.
static bool checking_win(unsigned a, unsigned b, unsigned r, unsigned s) noexcept {
    const unsigned q1 = (r & 7u) | (b & 56u);
    const unsigned q2 = (r & 56u) | (b & 7u);
    for (unsigned q : {q1, q2}) {
        if (q == a || q == b || q == s || q == r) continue;
        if (!rook_attack(r, q, a, s) || rook_attack(s, a, b, q) || !rook_attack(q, b, a, s)) continue;
        if (checked_loss(b, a, s, q)) return true;
    }
    if (rook_attack(r, b, s, s)) {
        const auto& bb = BB();
        uint64_t km = bb.king[a] & ~(bb.king[b] | bit(static_cast<int>(r)) | bit(static_cast<int>(s)));
        while (km) {
            const unsigned q = static_cast<unsigned>(pop_lsb(km));
            if (rook_attack(s, q, b, r) || !rook_attack(r, b, q, s)) continue;
            if (checked_loss(b, q, s, r)) return true;
        }
    }
    return false;
}

inline unsigned trans(unsigned s, unsigned t) noexcept {
    if (t & 4u) s = lemmas::transpose_sq(s);
    return s ^ ((t & 1u) ? 7u : 0u) ^ ((t & 2u) ? 56u : 0u);
}

inline unsigned get_bits(const uint8_t* p, unsigned i, unsigned w) noexcept {
    i *= w;
    p += i >> 3;
    const unsigned v = unsigned(p[0]) | (unsigned(p[1]) << 8) | (unsigned(p[2]) << 16);
    return (v >> (i & 7u)) & ((1u << w) - 1u);
}

inline unsigned sparse(const uint64_t* pres, const uint8_t* off, const uint8_t* ids,
                       unsigned n, unsigned bit_idx, unsigned w) noexcept {
    const unsigned group = n >> 3;
    const uint64_t m = pres[group];
    const uint64_t b = uint64_t(1) << ((n & 7u) * 8u + bit_idx);
    if (!(m & b)) return 0u;
    return 1u + get_bits(ids, off[group] + static_cast<unsigned>(popcount64(m & (b - 1ULL))), w);
}

inline bool residual_win(unsigned p, unsigned r, unsigned s) noexcept {
    const unsigned a = s >> 3, b = r >> 3;
    const uint64_t m = win_pair_pres[p >> 6];
    const uint64_t bitp = uint64_t(1) << (p & 63u);
    if (!(m & bitp)) return false;
    p = win_pair_rank[p >> 6] + static_cast<unsigned>(popcount64(m & (bitp - 1ULL)));
    const unsigned g = sparse(win_top_pres, win_top_off, win_top_id, p, a, win_top_id_bits);
    if (!g) return false;
    const unsigned t = sparse(win_mid_pres, win_mid_off, win_mid_id, g, b, win_mid_id_bits);
    if (!t) return false;
    const unsigned bit_idx = (s & 7u) * 8u + (r & 7u);
    const unsigned chunk = bit_idx / (8u * win_chunk_bytes);
    const unsigned id = get_bits(win_mask, t * (8u / win_chunk_bytes) + chunk, win_mask_bits);
    return ((win_chunk[id] >> (bit_idx % (8u * win_chunk_bytes))) & 1u) != 0u;
}

inline bool residual_loss(unsigned p, unsigned r, unsigned s) noexcept {
    const uint64_t m = loss_presence[p >> 6];
    const uint64_t b = uint64_t(1) << (p & 63u);
    if (!(m & b)) return false;
    const unsigned rank = loss_rank[p >> 6] + static_cast<unsigned>(popcount64(m & (b - 1ULL)));
    unsigned i = loss_off[rank];
    const unsigned end = loss_off[rank + 1u];
    const unsigned key = r;
    for (; i < end; ++i) {
        const unsigned q = get_bits(loss_pos, i, loss_pos_bits);
        if ((q >> 6) >= key) {
            if ((q >> 6) != key) return false;
            const unsigned id = get_bits(loss_mask, (q & 63u) * 4u + (s >> 4), loss_mask_bits);
            return ((loss_chunk[id] >> (s & 15u)) & 1u) != 0u;
        }
    }
    return false;
}

static uint8_t eval_fn(const void*, const Position* pos) {
    const unsigned side = pos->white_to_move ? 0u : 1u;
    const unsigned a = pos->sq[side];
    const unsigned b = pos->sq[side ^ 1u];
    const unsigned r = pos->sq[2u + side];
    const unsigned s = pos->sq[3u - side];
    if (wins_capture(a, b, r, s) || checking_win(a, b, r, s)) return WDL_WIN;

    const unsigned f = first[a];
    const unsigned t = f & 7u;
    const unsigned anchor = f >> 3;
    unsigned bb_sq = trans(b, t), rr = trans(r, t), ss = trans(s, t);
    if (((diag_anchors >> anchor) & 1u) && bb_sq > trans(bb_sq, 4u)) {
        bb_sq = trans(bb_sq, 4u);
        rr = trans(rr, 4u);
        ss = trans(ss, 4u);
    }
    const unsigned p = king_off[anchor] +
                       static_cast<unsigned>(popcount64(king_mask[anchor] & ((uint64_t(1) << bb_sq) - 1ULL)));
    if (residual_win(p, rr, ss)) return WDL_WIN;
    if (residual_loss(p, rr, ss)) return WDL_LOSS;
    if (rook_attack(s, a, b, r) && checked_loss(a, b, r, s)) return WDL_LOSS;
    return WDL_DRAW;
}

}  // namespace krvkr_detail
}  // namespace decoders_4p

const DecoderSpec* decoder_krvkr() {
    static const DecoderSpec spec = {
        "KRvKR", WdlMode::UNBOUNDED, nullptr, nullptr, decoders_4p::krvkr_detail::eval_fn, nullptr
    };
    return &spec;
}

}  // namespace syz

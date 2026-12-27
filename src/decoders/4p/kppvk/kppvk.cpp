// KPPvK: Old v1 Round 3 four-ply bounded draw certificate + portable pdep sparse residual
// (~3.2 KB, ~60-90 ns — beats v2r2 compact 3,951 B / 267 ns and fast 4,396 B / 130 ns on both size & speed).
#include "../../../core/bitboards.hpp"
#include "../../../core/bits.hpp"
#include "../../../core/registry.hpp"
#include <cstdint>
#include <cstring>

namespace syz {
namespace decoders_4p {
namespace kppvk_detail {

using U = uint64_t;
#include "kppvk_data.hpp"

static const EndgameRegistry::Entry* g_kpk = nullptr;

static inline bool kpk_white(int w, int b, int p) noexcept {
    Position child{};
    child.n_pieces = 3;
    child.sq[0] = static_cast<uint8_t>(w);
    child.sq[1] = static_cast<uint8_t>(b);
    child.sq[2] = static_cast<uint8_t>(p);
    child.piece[0] = make_piece(WHITE, PT_KING);
    child.piece[1] = make_piece(BLACK, PT_KING);
    child.piece[2] = make_piece(WHITE, PT_PAWN);
    child.white_to_move = true;
    child.ep_sq = NO_EP;
    return EndgameRegistry::eval_direct(*g_kpk, child) == WDL_WIN;
}

static inline U left(U x) noexcept { return (x & 0xFEFEFEFEFEFEFEFEULL) >> 1; }
static inline U right(U x) noexcept { return (x & 0x7F7F7F7F7F7F7F7FULL) << 1; }
static inline int ab(int x) noexcept { return x < 0 ? -x : x; }
static inline void sort2(int& p, int& q) noexcept { if (p > q) { int z = p; p = q; q = z; } }

static inline void canonical(int& w, int& b, int& p, int& q) noexcept {
    sort2(p, q);
    if ((p >> 3) == (q >> 3) ? (p > (q ^ 7)) : ((p & 4) != 0)) {
        p ^= 7; q ^= 7; w ^= 7; b ^= 7;
        sort2(p, q);
    }
}

static inline int pair_record(int p, int q) noexcept {
    const int f = p & 7;
    const int i = pair_offsets[((p >> 3) - 1) * 4 + f] +
                  ((p >> 3) == (q >> 3) ? (q - p - 1) : (7 - 2 * f + q - (p | 7) - 1));
    const U m = pair_presence[i >> 6], x = bit(i & 63);
    if (!(m & x)) return -1;
    return static_cast<int>(pair_rank[i >> 6]) + popcount64(m & (x - 1ULL));
}

static inline bool project_win(int w, int b, int p, int q) noexcept {
    const int df = ab((p & 7) - (q & 7));
    if (df && (q < 48 || b != q + 8)) return kpk_white(w, b, p) || kpk_white(w, b, q);
    if (!df && q < 48) return kpk_white(w, b, q);
    return kpk_white(w, b, p) && kpk_white(w, b, q);
}

static inline U record_mask(int rec, int q) noexcept {
    if (rec < 0) return 0ULL;
    U x = 0ULL;
    std::memcpy(&x, bk_shapes + SHAPE_BYTES * (records[rec] & 63u), 8);
    x = pdep_u64(x, shape_bits);
    return (x << q) | (x >> (64 - q));
}

static inline bool mask_bit(unsigned id, int w) noexcept {
    const unsigned z = static_cast<unsigned>(w >> 4) * 6u;
    const unsigned off = 3u * id + (z >> 3);
    const unsigned code = (unsigned(draw_codes[off]) | (unsigned(draw_codes[off + 1u]) << 8)) >> (z & 7u);
    return ((draw_parts[code & 63u] >> (w & 15)) & 1u) != 0u;
}

static inline bool row_draw(int rec, int w, int b, int p, int q, U mask) noexcept {
    const unsigned index = (records[rec] >> 6) + static_cast<unsigned>(popcount64(mask & (bit(b) - 1ULL)));
    const unsigned z = index * ROW_BITS;
    const unsigned off = z >> 3;
    const unsigned id = ((unsigned(row_ids[off]) | (unsigned(row_ids[off + 1u]) << 8)) >> (z & 7u)) &
                        ((1u << ROW_BITS) - 1u);
    return mask_bit(id, w) && !project_win(w, b, p, q);
}

static inline bool rook_draw(int w, int b, int p, int q) noexcept {
    return ((p | q) & 7) == 0 && ((b & 7) <= 1 || (b >> 3) >= (q >> 3) + 2) && !kpk_white(w, b, q);
}

static inline U kingmask(U x) noexcept {
    const U h = left(x) | right(x), a = x | h;
    return h | (a << 8) | (a >> 8);
}

static inline U zone(int q) noexcept {
    const U kq = BB().king[q];
    return kingmask(kq) | kq;
}

static bool white_cert(int w, int b, int p, int q, int depth) noexcept;

static bool res_draw(int w, int p, int q, U moves) noexcept {
    const int rec = pair_record(p, q);
    const U mask = record_mask(rec, q);
    U x = moves & mask;
    while (x) {
        if (row_draw(rec, w, pop_lsb(x), p, q, mask)) return true;
    }
    return false;
}

static bool black_cert(int w, int b, int p, int q, int depth) noexcept {
    const auto& bb = BB();
    const U atk = bb.pawn_att[WHITE][p] | bb.pawn_att[WHITE][q];
    U m = bb.king[b] & ~(bb.king[w] | bit(w) | atk);
    if (!m) return (atk & bit(b)) == 0ULL;
    if ((m & bit(p)) && !kpk_white(w, p, q)) return true;
    if ((m & bit(q)) && !kpk_white(w, q, p)) return true;
    if (!depth) return false;
    m &= ~(bit(p) | bit(q));
    if (depth < 0 && res_draw(w, p, q, m)) return true;
    if (((p | q) & 7) != 0) m &= zone(q);
    while (m) {
        if (white_cert(w, pop_lsb(m), p, q, depth < 0 ? 1 : 0)) return true;
    }
    return false;
}

static bool white_cert(int w, int b, int p, int q, int depth) noexcept {
    if (rook_draw(w, b, p, q)) return true;
    if (!(zone(q) & bit(b))) return false;
    if (depth && project_win(w, b, p, q)) return false;
    const auto& bb = BB();
    const U kw = bb.king[w], kb = bb.king[b];
    const U occ = bit(w) | bit(b) | bit(p) | bit(q);
    U m = kw & ~(kb | occ);
    const int p0 = p, q0 = q;
    for (int j = 0; j < 2; ++j) {
        for (int x = p + 8, n = p + (p < 16 ? 16 : 8); x <= n; x += 8) {
            const U v = bit(x);
            if (v & occ) break;
            if (x >= 56) {
                if (!(kb & v) || ((kw | bb.pawn_att[WHITE][q]) & v) || kpk_white(w, x, q)) return false;
            } else {
                int a = x, c = q;
                sort2(a, c);
                if (!black_cert(w, b, a, c, depth)) return false;
            }
        }
        const int z = p; p = q; q = z;
    }
    while (m) {
        if (!black_cert(pop_lsb(m), b, p0, q0, depth)) return false;
    }
    return true;
}

static bool init_fn(void** ctx, const char*, const EndgameRegistry* reg) {
    if (!reg) return false;
    g_kpk = reg->find("KPvK");
    if (!g_kpk) return false;
    *ctx = nullptr;
    return true;
}

static uint8_t eval_fn(const void*, const Position* pos) {
    int w = pos->sq[0], b = pos->sq[1], p = pos->sq[2], q = pos->sq[3];
    canonical(w, b, p, q);
    if (!pos->white_to_move) return black_cert(w, b, p, q, -1) ? WDL_DRAW : WDL_LOSS;
    return (res_draw(w, p, q, bit(b)) || white_cert(w, b, p, q, 1)) ? WDL_DRAW : WDL_WIN;
}

}  // namespace kppvk_detail
}  // namespace decoders_4p

const DecoderSpec* decoder_kppvk() {
    static const DecoderSpec spec = {
        "KPPvK", WdlMode::UNBOUNDED,
        decoders_4p::kppvk_detail::init_fn, nullptr,
        decoders_4p::kppvk_detail::eval_fn, nullptr
    };
    return &spec;
}

}  // namespace syz

// KNvKP: Old v1 v4 recommended decoder (~44 KB, ~45 ns — 16 KB smaller and 3x faster than v2r2)
// wrapped cleanly onto v2 shared bitboards (dropping private king/knight/ray tables).
#include "../../../core/bitboards.hpp"
#include "../../../core/bits.hpp"
#include "../../../core/registry.hpp"
#include <cstdint>
#include <cstring>

namespace syz {
namespace decoders_4p {
namespace knvkp_detail {

using U = uint64_t;
#include "knvkp_variant.hpp"
#include "knvkp_rare.hpp"
#include "knvkp_kpk.hpp"

static inline unsigned load16(const uint8_t* p) noexcept {
    return unsigned(p[0]) | (unsigned(p[1]) << 8);
}

static inline unsigned kpkindex(unsigned i) noexcept {
    const unsigned j = i * 9u;
    return (load16(kpkids + (j >> 3)) >> (j & 7u)) & 511u;
}

static inline uint64_t load64(const uint8_t* p) noexcept {
    uint64_t x;
    std::memcpy(&x, p, 8);
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    x = __builtin_bswap64(x);
#endif
    return x;
}

static inline unsigned unpack(const uint8_t* p, unsigned j, unsigned width) noexcept {
    const unsigned k = j * width;
    const uint8_t* q = p + (k >> 3);
    const unsigned v = unsigned(q[0]) | (unsigned(q[1]) << 8) | (unsigned(q[2]) << 16);
    return (v >> (k & 7u)) & ((1u << width) - 1u);
}

static inline unsigned palid(const uint8_t* q, unsigned j) noexcept {
    const unsigned u = q[0], pw = q[1], iw = q[2];
    q += 3;
    const unsigned ix = unpack(q + (u * pw + 7u) / 8u, j, iw);
    return unpack(q, ix, pw);
}

static inline U rowmask(unsigned d, unsigned j) noexcept {
    unsigned mode = d & 15u, id = d >> 4;
    if (mode) {
        const uint8_t* q = data + id;
        if (mode == 1u) id = q[j];
        else if (mode == 2u) id = unpack(q + 1, j, *q);
        else if (mode == 5u) id = palid(q, j);
        else {
            const U m = load64(q + 2), bbit = bit(static_cast<int>(j));
            if (!(m & bbit)) {
                id = load16(q);
            } else {
                const unsigned k = static_cast<unsigned>(popcount64(m & (bbit - 1ULL)));
                q += 10;
                if (mode == 3u) id = q[k];
                else if (mode == 4u) id = unpack(q + 1, k, *q);
                else id = palid(q, k);
            }
        }
    }
    const U v = load64(maskids + 5u * id);
    return (U(chunk0[(v >> 0) & 255u]) << 0) |
           (U(chunk16[(v >> 8) & 511u]) << 16) |
           (U(chunk32[(v >> 17) & 511u]) << 32) |
           (U(chunk48[(v >> 26) & 255u]) << 48);
}

static inline unsigned descriptor(unsigned i) noexcept {
    const unsigned p = i >> 6;
    const U bbit = bit(static_cast<int>(i & 63u)), m = present[p];
    if (!(m & bbit)) return 0u;
    i = prefix[p] + static_cast<unsigned>(popcount64(m & (bbit - 1ULL)));
    return (unsigned(offsets[i]) << 4) | ((modes[i >> 1] >> ((i & 1u) * 4u)) & 15u);
}

static inline U fullmask(unsigned pi, int b, int n, int p) noexcept {
    const auto& bb = BB();
    const U m = rowmask(descriptor(pi * 64u + static_cast<unsigned>(n)), static_cast<unsigned>(b));
    const U nb = bit(n);
    const U pa = bb.pawn_att[BLACK][p];
    const bool cancap = (bb.king[b] & nb) != 0ULL;
    const bool pawncap = (pa & nb) != 0ULL;
    U win = 0ULL;
    if (cancap) win |= kpkdict[kpkindex(pi * 64u + static_cast<unsigned>(n))] & ~bb.king[n];
    if (pawncap && n >= 8) {
        const unsigned flip = (n & 4) ? 7u : 0u;
        const unsigned pn = static_cast<unsigned>(n) ^ flip;
        const unsigned pnid = (pn >> 3) * 4u + (pn & 3u) - 4u;
        U z = kpkdict[kpkindex(pnid * 64u + (static_cast<unsigned>(b) ^ flip))];
        if (flip) {
            z = ((z & 0x5555555555555555ULL) << 1) | ((z >> 1) & 0x5555555555555555ULL);
            z = ((z & 0x3333333333333333ULL) << 2) | ((z >> 2) & 0x3333333333333333ULL);
            z = ((z & 0x0F0F0F0F0F0F0F0FULL) << 4) | ((z >> 4) & 0x0F0F0F0F0F0F0F0FULL);
        }
        win |= z;
    }
    return m | win;
}

static uint8_t eval_fn(const void*, const Position* pos) {
    int w = pos->sq[0], b = pos->sq[1], n = pos->sq[2], p = pos->sq[3];
    const int t = pos->white_to_move ? 0 : 1;
    if (p & 4) { w ^= 7; b ^= 7; n ^= 7; p ^= 7; }
    const unsigned pi = static_cast<unsigned>((p >> 3) * 4 + (p & 3) - 4);
    if (b == 0 || b == 8 || b == 56) {
        const unsigned key = static_cast<unsigned>(t) * 98304u + pi * 4096u +
                             static_cast<unsigned>(w) * 64u + static_cast<unsigned>(b);
        unsigned lo = 0u, hi = static_cast<unsigned>(sizeof(rarekey) / sizeof(rarekey[0]));
        while (lo < hi) {
            const unsigned mid = (lo + hi) >> 1;
            if (rarekey[mid] < key) lo = mid + 1u;
            else hi = mid;
        }
        if (lo < sizeof(rarekey) / sizeof(rarekey[0]) && rarekey[lo] == key && ((raremask[lo] >> n) & 1ULL)) {
            return t ? WDL_LOSS : WDL_WIN;
        }
    }
    if (t) return ((fullmask(pi, b, n, p) >> w) & 1ULL) ? WDL_WIN : WDL_DRAW;

    const auto& bb = BB();
    const U wb = bit(w), pb = bit(p), nb = bit(n), bbm = bit(b);
    if (((w & 7) == (p & 7) && w < p) || (bb.knight[n] & pb) || ((bb.king[w] & pb) && !(bb.king[b] & pb))) {
        return WDL_DRAW;
    }
    const U pa = bb.pawn_att[BLACK][p];
    const U km = bb.king[w] & ~(bb.king[b] | bbm | nb | pa);
    if (km & ~fullmask(pi, b, n, p)) return WDL_DRAW;
    const bool check = (pa & wb) != 0ULL;
    U nm = check ? 0ULL : (bb.knight[n] & ~(wb | bbm));
    const bool moved = (km | nm) != 0ULL;
    while (nm) {
        const int z = pop_lsb(nm);
        if (!(fullmask(pi, b, z, p) & wb)) return WDL_DRAW;
    }
    return (moved || check) ? WDL_LOSS : WDL_DRAW;
}

}  // namespace knvkp_detail
}  // namespace decoders_4p

const DecoderSpec* decoder_knvkp() {
    static const DecoderSpec spec = {
        "KNvKP", WdlMode::UNBOUNDED, nullptr, nullptr,
        decoders_4p::knvkp_detail::eval_fn, nullptr
    };
    return &spec;
}

}  // namespace syz

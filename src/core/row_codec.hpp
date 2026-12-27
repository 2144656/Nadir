#pragma once

#include "bits.hpp"
#include "canonical.hpp"
#include <cstdint>

namespace syz {

// Unified Factorized 1-Bit (and optional 2-bit / 3-state) Row Codec.
// Replaces ad-hoc dictionary + rank/select + symmetry + XOR-patch decoders across
// KRvKN, KRvKB, KRvKP, KPvKP, KBPvK, KPPvK, KPvK, etc.

// 1. Sparse 64-entry-per-word presence bitmap with uint16/uint32 prefix rank.
// Maps a sparse row_id in [0, N) to a dense active index in [0, M), or -1 if absent.
struct SparsePresence64 {
    const uint64_t* words = nullptr;
    const uint32_t* prefix = nullptr; // prefix[w] = total set bits in words[0..w-1]
    uint64_t n_rows = 0;

    inline int64_t rank_of(uint64_t row_id) const noexcept {
        if (row_id >= n_rows) return -1;
        uint64_t w = row_id >> 6;
        uint64_t b = bit(static_cast<int>(row_id & 63ULL));
        uint64_t m = words[w];
        if ((m & b) == 0ULL) return -1;
        return static_cast<int64_t>(prefix[w]) + popcount64(m & (b - 1ULL));
    }

    inline bool contains(uint64_t row_id) const noexcept {
        if (row_id >= n_rows) return false;
        return ((words[row_id >> 6] >> (row_id & 63ULL)) & 1ULL) != 0ULL;
    }
};

// 2. Transform a 64-bit square mask by a D8 symmetry `t` in 0..7.
inline uint64_t transform_mask_d8(uint64_t mask, int t) noexcept {
    if (t == 0 || mask == 0ULL) return mask;
    const auto& d8 = SYM().d8[t];
    uint64_t out = 0ULL;
    uint64_t m = mask;
    while (m) {
        int s = pop_lsb(m);
        out |= bit(d8[s]);
    }
    return out;
}

// 3. Compact 64-bit mask dictionary entry with D8/mirror symmetry + up to two 1-bit XOR patches.
// Fits into a single uint32_t:
//   bits  0..14 : dict_id (up to 32,768 unique canonical 64-bit masks)
//   bits 15..17 : sym_t (0..7 D8 transform, or 0..1 for file-mirror)
//   bits 18..23 : xor_sq0 (0..63; xor_sq0 == xor_sq1 when < 2 tweaks? No: use flag bits!)
// Better clean 32-bit layout:
//   bits  0..15 : dict_id (0..65535)
//   bits 16..18 : sym_t (0..7)
//   bit      19 : has_xor0
//   bits 20..25 : xor0 (0..63)
//   bit      26 : has_xor1
//   bits 27..32? That's 33 bits. Let's use 13 bits for dict_id (0..8191) -> 32 bits exact!
// Or provide BOTH:
//   - MaskPatch32 (dict_id 14 bits [0..16383], sym 3 bits, has_x0 1 bit, x0 6 bits, has_x1 1 bit, x1 6 bits = 31 bits!)
//   - MaskPatch48 / MaskPatch16 (direct dict_id)
struct MaskPatch32 {
    static constexpr uint32_t encode(uint16_t dict_id, uint8_t sym_t,
                                   int8_t xor_sq0 = -1, int8_t xor_sq1 = -1) noexcept {
        uint32_t v = static_cast<uint32_t>(dict_id & 0x3FFFu);
        v |= static_cast<uint32_t>(sym_t & 7u) << 14;
        if (xor_sq0 >= 0 && xor_sq0 < 64) {
            v |= (1u << 17) | (static_cast<uint32_t>(xor_sq0) << 18);
        }
        if (xor_sq1 >= 0 && xor_sq1 < 64) {
            v |= (1u << 24) | (static_cast<uint32_t>(xor_sq1) << 25);
        }
        return v;
    }

    static inline uint64_t decode_mask(const uint64_t* dict, uint32_t code) noexcept {
        uint16_t dict_id = static_cast<uint16_t>(code & 0x3FFFu);
        int sym_t = static_cast<int>((code >> 14) & 7u);
        uint64_t m = transform_mask_d8(dict[dict_id], sym_t);
        if (code & (1u << 17)) m ^= bit(static_cast<int>((code >> 18) & 63u));
        if (code & (1u << 24)) m ^= bit(static_cast<int>((code >> 25) & 63u));
        return m;
    }
};

// 4. Factorized 4 x 16-bit rank-subpattern 64-bit mask (no BMI2 required):
// Useful when each 64-bit row decomposes into 4 ranks (e.g. 2 ranks/16 bits per subpattern ID).
struct Factorized16Row64 {
    const uint16_t* subpatterns = nullptr; // 16-bit board-pair subpatterns
    const uint8_t*  packed_ids  = nullptr; // bit-packed 4 IDs per row (id_bits each)
    uint8_t id_bits = 8;                   // 1..16 bits per 16-bit subpattern ID

    inline uint32_t read_sub_id(uint64_t row_id, int q_idx) const noexcept {
        uint64_t bit_off = (row_id * 4ULL + static_cast<uint64_t>(q_idx)) * id_bits;
        size_t byte_off = static_cast<size_t>(bit_off >> 3);
        uint32_t shift = static_cast<uint32_t>(bit_off & 7ULL);
        uint32_t raw = static_cast<uint32_t>(packed_ids[byte_off]) |
                       (static_cast<uint32_t>(packed_ids[byte_off + 1]) << 8) |
                       (static_cast<uint32_t>(packed_ids[byte_off + 2]) << 16);
        return (raw >> shift) & ((1u << id_bits) - 1u);
    }

    inline uint64_t decode_mask(uint64_t row_id) const noexcept {
        uint64_t m = 0ULL;
        for (int q = 0; q < 4; ++q) {
            uint64_t pat = subpatterns[read_sub_id(row_id, q)];
            m |= pat << (q * 16);
        }
        return m;
    }

    inline bool test_bit(uint64_t row_id, int sq) const noexcept {
        int q = sq >> 4;
        uint16_t pat = subpatterns[read_sub_id(row_id, q)];
        return ((pat >> (sq & 15)) & 1u) != 0u;
    }
};

// 5. General Bit-Packed Array Reader (for arbitrary bit-widths 1..24, portable little-endian).
struct PackedBitArray {
    const uint8_t* data = nullptr;
    uint8_t width = 1;

    inline uint32_t get(uint64_t idx) const noexcept {
        uint64_t bit_off = idx * width;
        size_t byte_off = static_cast<size_t>(bit_off >> 3);
        uint32_t shift = static_cast<uint32_t>(bit_off & 7ULL);
        uint64_t raw = static_cast<uint64_t>(data[byte_off]) |
                       (static_cast<uint64_t>(data[byte_off + 1]) << 8) |
                       (static_cast<uint64_t>(data[byte_off + 2]) << 16) |
                       (static_cast<uint64_t>(data[byte_off + 3]) << 24);
        return static_cast<uint32_t>((raw >> shift) & ((1ULL << width) - 1ULL));
    }
};

// 6. Ternary / 2-Mask Row Decoder (for classes needing Win + Draw vs Loss, or Loss + Draw vs Win):
// Given a geometric predictor hook `base_mask_fn(row_id)` + two optional 1-bit residual masks
// (is_alt0_mask, is_alt1_mask) or (override_mask, override_val):
// - If `!override_mask.test(sq)`, returns `base_val(row_id, sq)`
// - Else returns `alt_val_mask.test(sq) ? alt_hi : alt_lo`
template <typename BaseValFn, typename OverrideBitFn, typename AltBitFn>
inline uint8_t eval_factorized_ternary_row(uint64_t row_id, int sq,
                                           BaseValFn&& base_val,
                                           OverrideBitFn&& is_override,
                                           AltBitFn&& alt_bit,
                                           uint8_t alt_zero_wdl,
                                           uint8_t alt_one_wdl) noexcept {
    if (!is_override(row_id, sq)) {
        return base_val(row_id, sq);
    }
    return alt_bit(row_id, sq) ? alt_one_wdl : alt_zero_wdl;
}

}  // namespace syz

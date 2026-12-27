#pragma once

#include <cstddef>
#include <cstdint>

#ifdef __cplusplus
extern "C" {
#endif

// 64-bit-safe Re-Pair + Canonical Huffman codec.
// Sequential format ('RPQ2'):
//   [4B magic "RPQ2"][u64 N][u8 base_alpha][u16 n_rules][3*n_rules 12-bit pair table]
//   [RLE canonical Huffman lengths][u64 seq_len][Huffman bitstream]
int syz_repair_compress_seq(
    const uint8_t* data, size_t n, uint8_t base_alpha,
    uint16_t max_rules, int min_freq,
    uint8_t** out_buf, size_t* out_len);

int syz_repair_compress_seq_auto(
    const uint8_t* data, size_t n, uint8_t base_alpha,
    uint8_t** out_buf, size_t* out_len);

int syz_repair_decompress_seq(
    const uint8_t* buf, size_t len,
    uint8_t** out_data, size_t* out_n);

// Fixed-block random-access Re-Pair + Canonical Huffman ('RPB2'):
//   [4B magic "RPB2"][u64 N][u8 base_alpha][u8 is_const]
//   if is_const: [u8 const_val] (or empty if N==0)
//   else: [u16 block_bytes][u16 n_rules][3*n_rules pair table][RLE Huffman lens]
//         [u64 n_blocks][uvar blk_cov_0..n_blocks-1][n_blocks * block_bytes raw blocks]
int syz_repair_compress_blk(
    const uint8_t* data, size_t n, uint8_t base_alpha,
    uint16_t max_rules, uint32_t block_bytes, uint32_t max_sym_span,
    uint8_t** out_buf, size_t* out_len);

int syz_repair_compress_blk_auto(
    const uint8_t* data, size_t n, uint8_t base_alpha,
    uint32_t block_bytes, uint32_t max_sym_span,
    uint8_t** out_buf, size_t* out_len);

int syz_repair_decompress_blk_all(
    const uint8_t* buf, size_t len,
    uint8_t** out_data, size_t* out_n);

// Zero-copy in-memory reader context for O(log B) single-element queries.
// Caller MUST keep `buf` alive (mmap or static rodata) until syz_repair_blk_close().
typedef struct SyzRepairBlkCtx SyzRepairBlkCtx;
SyzRepairBlkCtx* syz_repair_blk_open(const uint8_t* buf, size_t len);
void syz_repair_blk_close(SyzRepairBlkCtx* ctx);

// Bounds-checked lookup: returns 0xFF if ctx == NULL or idx >= count.
uint8_t syz_repair_blk_lookup(const SyzRepairBlkCtx* ctx, uint64_t idx);
uint64_t syz_repair_blk_count(const SyzRepairBlkCtx* ctx);

void syz_repair_free_buf(void* p);

#ifdef __cplusplus
}

// Inline helpers for packing/unpacking 1-bit flags (8/byte) and ternary trits (5/byte).
#include <vector>

namespace syz {

inline std::vector<uint8_t> pack_bits8(const uint8_t* bits, size_t n) {
    size_t out_n = (n + 7u) / 8u;
    std::vector<uint8_t> out(out_n, 0u);
    for (size_t i = 0; i < n; ++i) {
        if (bits[i] & 1u) out[i >> 3] |= static_cast<uint8_t>(1u << (i & 7u));
    }
    return out;
}

inline uint8_t unpack_bit8(const SyzRepairBlkCtx* ctx, uint64_t idx) noexcept {
    uint8_t byte = syz_repair_blk_lookup(ctx, idx >> 3);
    if (byte == 0xFFu) return 0xFFu;
    return static_cast<uint8_t>((byte >> (idx & 7u)) & 1u);
}

inline std::vector<uint8_t> pack_trits5(const uint8_t* trits, size_t n) {
    static constexpr uint8_t P3[5] = {1, 3, 9, 27, 81};
    size_t out_n = (n + 4u) / 5u;
    std::vector<uint8_t> out(out_n, 0u);
    for (size_t i = 0; i < n; ++i) {
        out[i / 5u] = static_cast<uint8_t>(out[i / 5u] + (trits[i] % 3u) * P3[i % 5u]);
    }
    return out;
}

inline uint8_t unpack_trit5(const SyzRepairBlkCtx* ctx, uint64_t idx) noexcept {
    static constexpr uint8_t P3[5] = {1, 3, 9, 27, 81};
    uint8_t byte = syz_repair_blk_lookup(ctx, idx / 5u);
    if (byte == 0xFFu) return 0xFFu;
    return static_cast<uint8_t>((byte / P3[idx % 5u]) % 3u);
}

}  // namespace syz
#endif

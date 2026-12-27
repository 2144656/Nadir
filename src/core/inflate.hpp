#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace syz {

namespace inflate_detail {

struct BitStream {
    const uint8_t* src;
    size_t len;
    size_t byte_pos = 0;
    uint32_t bit_buf = 0;
    int bit_cnt = 0;

    inline bool fill(int need) noexcept {
        while (bit_cnt < need) {
            if (byte_pos >= len) return false;
            bit_buf |= static_cast<uint32_t>(src[byte_pos++]) << bit_cnt;
            bit_cnt += 8;
        }
        return true;
    }

    inline bool read_bits(int n, uint32_t& out) noexcept {
        if (n == 0) {
            out = 0;
            return true;
        }
        if (!fill(n)) return false;
        out = bit_buf & ((1u << n) - 1u);
        bit_buf >>= n;
        bit_cnt -= n;
        return true;
    }

    inline void align_byte() noexcept {
        int drop = bit_cnt & 7;
        bit_buf >>= drop;
        bit_cnt -= drop;
    }

    inline bool read_aligned_bytes(uint8_t* dst, size_t n) noexcept {
        align_byte();
        // Flush any whole bytes buffered inside bit_buf first.
        while (n > 0 && bit_cnt >= 8) {
            *dst++ = static_cast<uint8_t>(bit_buf & 0xffu);
            bit_buf >>= 8;
            bit_cnt -= 8;
            --n;
        }
        if (n > len - byte_pos) return false;
        if (n > 0) {
            std::memcpy(dst, src + byte_pos, n);
            byte_pos += n;
        }
        return true;
    }
};

struct HuffTree {
    static constexpr int MAX_BITS = 15;
    int count[MAX_BITS + 1]{};
    uint16_t symbol[288]{};

    inline bool build(const uint8_t* lengths, int num) noexcept {
        for (int i = 0; i <= MAX_BITS; ++i) count[i] = 0;
        for (int i = 0; i < num; ++i) {
            if (lengths[i] > MAX_BITS) return false;
            count[lengths[i]]++;
        }
        if (count[0] == num) return true;
        int left = 1;
        for (int len = 1; len <= MAX_BITS; ++len) {
            left <<= 1;
            left -= count[len];
            if (left < 0) return false;
        }
        int offs[MAX_BITS + 1]{};
        for (int len = 1; len < MAX_BITS; ++len) offs[len + 1] = offs[len] + count[len];
        for (int sym = 0; sym < num; ++sym) {
            if (lengths[sym] != 0) symbol[offs[lengths[sym]]++] = static_cast<uint16_t>(sym);
        }
        return true;
    }

    inline int decode(BitStream& bs) const noexcept {
        int code = 0, first = 0, index = 0;
        for (int len = 1; len <= MAX_BITS; ++len) {
            if (bs.bit_cnt == 0) {
                if (bs.byte_pos >= bs.len) return -1;
                bs.bit_buf = bs.src[bs.byte_pos++];
                bs.bit_cnt = 8;
            }
            code |= static_cast<int>(bs.bit_buf & 1u);
            bs.bit_buf >>= 1;
            bs.bit_cnt -= 1;
            int cnt = count[len];
            if (code - cnt < first) return symbol[index + (code - first)];
            index += cnt;
            first += cnt;
            first <<= 1;
            code <<= 1;
        }
        return -1;
    }
};

inline bool decode_codes(BitStream& bs, const HuffTree& lit_tree, const HuffTree& dist_tree,
                         uint8_t* dst, size_t dst_len, size_t& out_pos) noexcept {
    static constexpr uint16_t LEN_BASE[29] = {
        3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
        35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
    };
    static constexpr uint8_t LEN_EXTRA[29] = {
        0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
        3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
    };
    static constexpr uint16_t DIST_BASE[30] = {
        1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
        257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577
    };
    static constexpr uint8_t DIST_EXTRA[30] = {
        0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
        7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
    };

    while (true) {
        int sym = lit_tree.decode(bs);
        if (sym < 0) return false;
        if (sym < 256) {
            if (out_pos >= dst_len) return false;
            dst[out_pos++] = static_cast<uint8_t>(sym);
        } else if (sym == 256) {
            return true;
        } else {
            int li = sym - 257;
            if (li >= 29) return false;
            uint32_t extra = 0;
            if (!bs.read_bits(LEN_EXTRA[li], extra)) return false;
            size_t match_len = LEN_BASE[li] + extra;
            int di = dist_tree.decode(bs);
            if (di < 0 || di >= 30) return false;
            if (!bs.read_bits(DIST_EXTRA[di], extra)) return false;
            size_t dist = DIST_BASE[di] + extra;
            if (dist == 0 || dist > out_pos || match_len > dst_len - out_pos) return false;
            for (size_t k = 0; k < match_len; ++k) {
                dst[out_pos + k] = dst[out_pos + k - dist];
            }
            out_pos += match_len;
        }
    }
}

}  // namespace inflate_detail

// Pure C++17 RFC 1951 raw DEFLATE decompressor (zero external library dependencies).
inline bool inflate_raw(const uint8_t* src, size_t src_len, uint8_t* dst, size_t dst_len) noexcept {
    using namespace inflate_detail;
    if (!src || (!dst && dst_len != 0)) return false;
    BitStream bs{src, src_len};
    size_t out_pos = 0;
    uint32_t bfinal = 0;
    do {
        uint32_t btype = 0;
        if (!bs.read_bits(1, bfinal) || !bs.read_bits(2, btype)) return false;
        if (btype == 0) {
            uint8_t hdr[4]{};
            if (!bs.read_aligned_bytes(hdr, 4)) return false;
            uint16_t len = static_cast<uint16_t>(hdr[0]) | (static_cast<uint16_t>(hdr[1]) << 8);
            uint16_t nlen = static_cast<uint16_t>(hdr[2]) | (static_cast<uint16_t>(hdr[3]) << 8);
            if ((len ^ nlen) != 0xffffu || len > dst_len - out_pos) return false;
            if (!bs.read_aligned_bytes(dst + out_pos, len)) return false;
            out_pos += len;
        } else if (btype == 1) {
            uint8_t lit_len[288], dist_len[32];
            for (int i = 0; i <= 143; ++i) lit_len[i] = 8;
            for (int i = 144; i <= 255; ++i) lit_len[i] = 9;
            for (int i = 256; i <= 279; ++i) lit_len[i] = 7;
            for (int i = 280; i <= 287; ++i) lit_len[i] = 8;
            for (int i = 0; i < 32; ++i) dist_len[i] = 5;
            HuffTree lt, dt;
            if (!lt.build(lit_len, 288) || !dt.build(dist_len, 32)) return false;
            if (!decode_codes(bs, lt, dt, dst, dst_len, out_pos)) return false;
        } else if (btype == 2) {
            static constexpr uint8_t ORDER[19] = {
                16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
            };
            uint32_t hlit = 0, hdist = 0, hclen = 0;
            if (!bs.read_bits(5, hlit) || !bs.read_bits(5, hdist) || !bs.read_bits(4, hclen)) return false;
            hlit += 257;
            hdist += 1;
            hclen += 4;
            if (hlit > 286 || hdist > 32) return false;
            uint8_t cl_len[19]{};
            for (uint32_t i = 0; i < hclen; ++i) {
                uint32_t v = 0;
                if (!bs.read_bits(3, v)) return false;
                cl_len[ORDER[i]] = static_cast<uint8_t>(v);
            }
            HuffTree ct;
            if (!ct.build(cl_len, 19)) return false;
            uint8_t lens[286 + 32]{};
            uint32_t total = hlit + hdist;
            uint32_t idx = 0;
            while (idx < total) {
                int sym = ct.decode(bs);
                if (sym < 0) return false;
                if (sym < 16) {
                    lens[idx++] = static_cast<uint8_t>(sym);
                } else {
                    uint32_t rep = 0, bits = 0;
                    uint8_t val = 0;
                    if (sym == 16) {
                        if (idx == 0) return false;
                        val = lens[idx - 1];
                        if (!bs.read_bits(2, bits)) return false;
                        rep = 3 + bits;
                    } else if (sym == 17) {
                        if (!bs.read_bits(3, bits)) return false;
                        rep = 3 + bits;
                    } else {
                        if (!bs.read_bits(7, bits)) return false;
                        rep = 11 + bits;
                    }
                    if (idx + rep > total) return false;
                    while (rep--) lens[idx++] = val;
                }
            }
            if (lens[256] == 0) return false;
            HuffTree lt, dt;
            if (!lt.build(lens, static_cast<int>(hlit)) ||
                !dt.build(lens + hlit, static_cast<int>(hdist))) {
                return false;
            }
            if (!decode_codes(bs, lt, dt, dst, dst_len, out_pos)) return false;
        } else {
            return false;
        }
    } while (!bfinal);
    return out_pos == dst_len;
}

}  // namespace syz

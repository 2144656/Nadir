#pragma once
// Exact 64-bit-safe bucketed sorted outlier table for binary (extra_bits=0) and 3-valued WDL (extra_bits=1).
// Supports key widths up to 48 bits (covers all 3p-5p pawnless, pawnful, EP, and both-turns keys).

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace gnn {

struct OutlierEntry {
    uint64_t key;
    uint8_t alt; // 0 for binary; for 3-valued: 0 if truth==(pred+1)%3, 1 if truth==(pred+2)%3
    bool operator<(const OutlierEntry& o) const noexcept { return key < o.key; }
};

struct OutlierTable {
    int key_bits = 32;
    int low_bits = 16;
    int extra_bits = 0; // 0 for binary, 1 for 3-valued
    bool ptr32 = false; // false = uint16_t buckets (<65536 outliers), true = uint32_t buckets
    size_t count = 0;
    std::vector<uint16_t> bkt16;
    std::vector<uint32_t> bkt32;
    std::vector<uint8_t> lows; // bit-packed (low_bits + extra_bits) per entry + 8B tail pad

    size_t total_bytes() const noexcept {
        if (count == 0) return 0;
        size_t bkt_b = ptr32 ? bkt32.size() * 4 : bkt16.size() * 2;
        return bkt_b + lows.size();
    }

    static OutlierTable build(std::vector<OutlierEntry> entries, int key_bits_, int extra_bits_) {
        OutlierTable tbl;
        tbl.key_bits = key_bits_;
        tbl.extra_bits = extra_bits_;
        std::sort(entries.begin(), entries.end());
        tbl.count = entries.size();
        if (entries.empty()) {
            tbl.low_bits = key_bits_;
            return tbl;
        }
        tbl.ptr32 = (entries.size() >= 65535);
        size_t ptr_b = tbl.ptr32 ? 4 : 2;

        // Pick bucket split minimizing total bytes (bucket array <= 1M entries)
        int bestL = key_bits_;
        size_t best_sz = ~0ULL;
        int minL = std::max(8, key_bits_ - 20);
        for (int L = minL; L <= key_bits_; ++L) {
            size_t nb = (1ULL << (key_bits_ - L)) + 1;
            if (nb > (1ULL << 20)) continue;
            size_t sz = nb * ptr_b + (entries.size() * (L + extra_bits_) + 7) / 8 + 8;
            if (sz < best_sz) { best_sz = sz; bestL = L; }
        }
        tbl.low_bits = bestL;
        size_t nb = (1ULL << (key_bits_ - bestL));
        if (tbl.ptr32) {
            tbl.bkt32.resize(nb + 1);
            for (size_t i = 0, p = 0; i <= nb; ++i) {
                while (p < entries.size() && (entries[p].key >> bestL) < i) ++p;
                tbl.bkt32[i] = static_cast<uint32_t>(p);
            }
        } else {
            tbl.bkt16.resize(nb + 1);
            for (size_t i = 0, p = 0; i <= nb; ++i) {
                while (p < entries.size() && (entries[p].key >> bestL) < i) ++p;
                tbl.bkt16[i] = static_cast<uint16_t>(p);
            }
        }

        const int stride_bits = bestL + extra_bits_;
        tbl.lows.assign((entries.size() * stride_bits + 7) / 8 + 8, 0);
        const uint64_t lmask = (bestL == 64) ? ~0ULL : ((1ULL << bestL) - 1ULL);
        for (size_t i = 0; i < entries.size(); ++i) {
            uint64_t packed = (entries[i].key & lmask);
            if (extra_bits_) packed |= (static_cast<uint64_t>(entries[i].alt & ((1u << extra_bits_) - 1u)) << bestL);
            size_t bitpos = i * stride_bits;
            size_t bytepos = bitpos >> 3;
            unsigned shift = static_cast<unsigned>(bitpos & 7);
            uint64_t cur = 0;
            __builtin_memcpy(&cur, tbl.lows.data() + bytepos, 8);
            cur |= (packed << shift);
            __builtin_memcpy(tbl.lows.data() + bytepos, &cur, 8);
        }
        return tbl;
    }

    // Lookup key: returns true if found (setting alt_out to stored alt bit if extra_bits==1), else false.
    inline bool lookup(uint64_t key, uint8_t& alt_out) const noexcept {
        if (count == 0) return false;
        const size_t h = static_cast<size_t>(key >> low_bits);
        size_t lo = ptr32 ? bkt32[h] : bkt16[h];
        size_t hi = ptr32 ? bkt32[h + 1] : bkt16[h + 1];
        const uint64_t lmask = (low_bits == 64) ? ~0ULL : ((1ULL << low_bits) - 1ULL);
        const uint64_t want = key & lmask;
        const int stride_bits = low_bits + extra_bits;
        const uint8_t* lp = lows.data();

        while (lo < hi) {
            size_t m = (lo + hi) >> 1;
            size_t bitpos = m * stride_bits;
            uint64_t w;
            __builtin_memcpy(&w, lp + (bitpos >> 3), 8);
            w >>= (bitpos & 7);
            uint64_t v = w & lmask;
            if (v == want) {
                alt_out = extra_bits ? static_cast<uint8_t>((w >> low_bits) & ((1u << extra_bits) - 1u)) : 0u;
                return true;
            }
            if (v < want) lo = m + 1;
            else hi = m;
        }
        return false;
    }

    bool write_bin(FILE* f) const {
        int32_t hdr[4] = {key_bits, low_bits, extra_bits, ptr32 ? 1 : 0};
        uint64_t cnt64 = static_cast<uint64_t>(count);
        uint64_t lows_sz = static_cast<uint64_t>(lows.size());
        uint32_t bkt_sz = static_cast<uint32_t>(ptr32 ? bkt32.size() : bkt16.size());
        if (fwrite(hdr, 4, 4, f) != 4 || fwrite(&cnt64, 8, 1, f) != 1 ||
            fwrite(&bkt_sz, 4, 1, f) != 1 || fwrite(&lows_sz, 8, 1, f) != 1) return false;
        if (bkt_sz) {
            if (ptr32 ? (fwrite(bkt32.data(), 4, bkt_sz, f) != bkt_sz) : (fwrite(bkt16.data(), 2, bkt_sz, f) != bkt_sz)) return false;
        }
        if (lows_sz && fwrite(lows.data(), 1, lows_sz, f) != lows_sz) return false;
        return true;
    }

    bool read_bin(FILE* f) {
        int32_t hdr[4]; uint64_t cnt64 = 0, lows_sz = 0; uint32_t bkt_sz = 0;
        if (fread(hdr, 4, 4, f) != 4 || fread(&cnt64, 8, 1, f) != 1 ||
            fread(&bkt_sz, 4, 1, f) != 1 || fread(&lows_sz, 8, 1, f) != 1) return false;
        key_bits = hdr[0]; low_bits = hdr[1]; extra_bits = hdr[2]; ptr32 = (hdr[3] != 0);
        count = static_cast<size_t>(cnt64);
        bkt16.clear(); bkt32.clear();
        if (bkt_sz) {
            if (ptr32) { bkt32.resize(bkt_sz); if (fread(bkt32.data(), 4, bkt_sz, f) != bkt_sz) return false; }
            else       { bkt16.resize(bkt_sz); if (fread(bkt16.data(), 2, bkt_sz, f) != bkt_sz) return false; }
        }
        lows.resize(static_cast<size_t>(lows_sz));
        if (lows_sz && fread(lows.data(), 1, lows_sz, f) != lows_sz) return false;
        return true;
    }
};

}  // namespace gnn

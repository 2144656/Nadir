#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace rib {

static inline uint64_t splitmix64(uint64_t x) noexcept {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

// 56-bit banded GF(2) Ribbon static retrieval (branchless 1-load query!).
// Supports automatic power-of-2 sharding for large N (> 64k) so overhead stays ~1.04x even at 5M+ keys.
static constexpr int RIB_W = 56;
static constexpr uint64_t RIB_MASK = (1ULL << RIB_W) - 1ULL;

// Single-shard branchless 1-bit query
static inline uint8_t query1(uint64_t key, const uint8_t* sol, uint32_t max_start, uint64_t seed) noexcept {
    uint64_t h1 = splitmix64(key ^ seed);
    uint32_t start = static_cast<uint32_t>((static_cast<__uint128_t>(h1) * max_start) >> 64);
    uint64_t coeff = (splitmix64(h1) | 1ULL) & RIB_MASK;
    uint64_t w;
    __builtin_memcpy(&w, sol + (start >> 3), 8);
    w >>= (start & 7);
    return static_cast<uint8_t>(__builtin_popcountll(w & coeff) & 1);
}

// Single-shard branchless 2-bit query
static inline uint8_t query2(uint64_t key, const uint8_t* sol0, const uint8_t* sol1,
                             uint32_t max_start, uint64_t seed) noexcept {
    uint64_t h1 = splitmix64(key ^ seed);
    uint32_t start = static_cast<uint32_t>((static_cast<__uint128_t>(h1) * max_start) >> 64);
    uint64_t coeff = (splitmix64(h1) | 1ULL) & RIB_MASK;
    uint64_t w0, w1;
    __builtin_memcpy(&w0, sol0 + (start >> 3), 8);
    __builtin_memcpy(&w1, sol1 + (start >> 3), 8);
    unsigned sh = start & 7;
    uint8_t b0 = static_cast<uint8_t>(__builtin_popcountll((w0 >> sh) & coeff) & 1);
    uint8_t b1 = static_cast<uint8_t>(__builtin_popcountll((w1 >> sh) & coeff) & 1);
    return static_cast<uint8_t>(b0 | (b1 << 1));
}

struct RibbonBuildResult {
    bool ok = false;
    uint32_t n_slots = 0;
    uint32_t max_start = 0;
    uint64_t seed = 0;
    int bits = 1;
    std::vector<uint8_t> sol0;
    std::vector<uint8_t> sol1;
    size_t total_bytes() const { return sol0.size() + sol1.size(); }
};

inline RibbonBuildResult build(const std::vector<uint64_t>& keys,
                               const std::vector<uint8_t>& vals,
                               int bits = 1) {
    RibbonBuildResult res;
    res.bits = bits;
    size_t n = keys.size();
    if (n == 0) {
        res.ok = true;
        res.n_slots = 64;
        res.max_start = 1;
        res.sol0.assign(16, 0);
        if (bits == 2) res.sol1.assign(16, 0);
        return res;
    }

    const double overheads[] = {1.03, 1.04, 1.05, 1.07, 1.10, 1.15, 1.25, 1.40};
    for (double ov : overheads) {
        uint32_t S = static_cast<uint32_t>(n * ov) + RIB_W + 8;
        if (S < static_cast<uint32_t>(RIB_W + 8)) S = RIB_W + 8;
        uint32_t max_start = S - RIB_W + 1;
        std::vector<uint64_t> ec(S);
        std::vector<uint8_t> er(S);

        for (int attempt = 0; attempt < 32; ++attempt) {
            uint64_t seed = 0x123456789abcdef0ULL ^ (static_cast<uint64_t>(attempt) * 0x9e3779b97f4a7c15ULL) ^ S;
            std::fill(ec.begin(), ec.end(), 0ULL);
            std::fill(er.begin(), er.end(), 0u);
            bool fail = false;
            for (size_t i = 0; i < n; ++i) {
                uint64_t h1 = splitmix64(keys[i] ^ seed);
                uint32_t s = static_cast<uint32_t>((static_cast<__uint128_t>(h1) * max_start) >> 64);
                uint64_t c = (splitmix64(h1) | 1ULL) & RIB_MASK;
                uint8_t v = vals[i] & ((1u << bits) - 1u);
                while (c) {
                    if (ec[s] == 0ULL) {
                        ec[s] = c;
                        er[s] = v;
                        break;
                    }
                    c ^= ec[s];
                    v ^= er[s];
                    if (!c) {
                        if (v != 0) fail = true;
                        break;
                    }
                    unsigned tz = static_cast<unsigned>(__builtin_ctzll(c));
                    s += tz;
                    c >>= tz;
                }
                if (fail) break;
            }
            if (fail) continue;

            size_t nbytes = (S + 7) / 8 + 8;
            res.sol0.assign(nbytes, 0);
            if (bits == 2) res.sol1.assign(nbytes, 0);
            uint64_t state0 = 0, state1 = 0;
            for (int s = static_cast<int>(S) - 1; s >= 0; --s) {
                state0 <<= 1;
                state1 <<= 1;
                if (ec[s]) {
                    uint64_t c = ec[s];
                    uint8_t b0 = (er[s] & 1u) ^ static_cast<uint8_t>(__builtin_popcountll(state0 & c) & 1);
                    if (b0) {
                        state0 |= 1ULL;
                        res.sol0[s >> 3] |= static_cast<uint8_t>(1u << (s & 7));
                    }
                    if (bits == 2) {
                        uint8_t b1 = ((er[s] >> 1) & 1u) ^ static_cast<uint8_t>(__builtin_popcountll(state1 & c) & 1);
                        if (b1) {
                            state1 |= 1ULL;
                            res.sol1[s >> 3] |= static_cast<uint8_t>(1u << (s & 7));
                        }
                    }
                }
            }
            bool verified = true;
            for (size_t i = 0; i < n; ++i) {
                uint8_t got = (bits == 1)
                    ? query1(keys[i], res.sol0.data(), max_start, seed)
                    : query2(keys[i], res.sol0.data(), res.sol1.data(), max_start, seed);
                if (got != (vals[i] & ((1u << bits) - 1u))) { verified = false; break; }
            }
            if (!verified) continue;
            res.ok = true;
            res.n_slots = S;
            res.max_start = max_start;
            res.seed = seed;
            return res;
        }
    }
    res.ok = false;
    return res;
}

// Sharded 56-bit Ribbon: partitions large keysets into power-of-2 shards (~32K keys/shard)
// so GF(2) band overhead stays ~1.04x (~1.05 b/key for 1b, ~2.10 b/key for 2b) even for 5M+ keys!
struct ShardedRibbon {
    bool ok = false;
    int bits = 1;
    uint32_t n_shards = 1; // power of 2
    uint32_t shard_mask = 0;
    std::vector<uint32_t> off_bytes;  // byte offset of each shard's plane0 in `blob`
    std::vector<uint32_t> max_start;
    std::vector<uint64_t> seeds;
    std::vector<uint8_t> blob;        // concatenated [shard0_p0, shard0_p1?, shard1_p0, ...]

    size_t total_bytes() const {
        if (n_shards == 1) return blob.size() + 16;
        return blob.size() + off_bytes.size() * 4 + max_start.size() * 4 + seeds.size() * 8;
    }

    inline uint8_t query(uint64_t key) const noexcept {
        uint32_t sh = (n_shards == 1) ? 0u : static_cast<uint32_t>(splitmix64(key) & shard_mask);
        const uint8_t* p0 = blob.data() + off_bytes[sh];
        if (bits == 1) return query1(key, p0, max_start[sh], seeds[sh]);
        uint32_t stride = (max_start[sh] + RIB_W - 1 + 7) / 8 + 8;
        return query2(key, p0, p0 + stride, max_start[sh], seeds[sh]);
    }

    bool write_bin(FILE* f) const {
        int32_t b32 = bits;
        uint32_t ns = n_shards;
        uint64_t bsz = static_cast<uint64_t>(blob.size());
        if (fwrite(&b32, 4, 1, f) != 1 || fwrite(&ns, 4, 1, f) != 1 || fwrite(&bsz, 8, 1, f) != 1) return false;
        if (ns && (fwrite(off_bytes.data(), 4, ns, f) != ns ||
                   fwrite(max_start.data(), 4, ns, f) != ns ||
                   fwrite(seeds.data(), 8, ns, f) != ns)) return false;
        if (bsz && fwrite(blob.data(), 1, bsz, f) != bsz) return false;
        return true;
    }

    bool read_bin(FILE* f) {
        int32_t b32 = 1; uint32_t ns = 1; uint64_t bsz = 0;
        if (fread(&b32, 4, 1, f) != 1 || fread(&ns, 4, 1, f) != 1 || fread(&bsz, 8, 1, f) != 1) return false;
        bits = b32; n_shards = ns; shard_mask = ns ? (ns - 1) : 0; ok = true;
        off_bytes.resize(ns); max_start.resize(ns); seeds.resize(ns);
        if (ns && (fread(off_bytes.data(), 4, ns, f) != ns ||
                   fread(max_start.data(), 4, ns, f) != ns ||
                   fread(seeds.data(), 8, ns, f) != ns)) return false;
        blob.resize(static_cast<size_t>(bsz));
        if (bsz && fread(blob.data(), 1, bsz, f) != bsz) return false;
        return true;
    }
};

inline ShardedRibbon build_sharded(const std::vector<uint64_t>& keys,
                                   const std::vector<uint8_t>& vals,
                                   int bits = 1) {
    ShardedRibbon sr;
    sr.bits = bits;
    size_t n = keys.size();
    uint32_t ns = 1;
    while (n / ns > 48000 && ns < 256) ns <<= 1;
    sr.n_shards = ns;
    sr.shard_mask = ns - 1;
    sr.off_bytes.resize(ns);
    sr.max_start.resize(ns);
    sr.seeds.resize(ns);

    if (ns == 1) {
        auto r = build(keys, vals, bits);
        sr.ok = r.ok;
        sr.off_bytes[0] = 0;
        sr.max_start[0] = r.max_start;
        sr.seeds[0] = r.seed;
        sr.blob = std::move(r.sol0);
        if (bits == 2) sr.blob.insert(sr.blob.end(), r.sol1.begin(), r.sol1.end());
        return sr;
    }

    std::vector<std::vector<uint64_t>> sk(ns);
    std::vector<std::vector<uint8_t>> sv(ns);
    for (size_t i = 0; i < n; ++i) {
        uint32_t sh = static_cast<uint32_t>(splitmix64(keys[i]) & sr.shard_mask);
        sk[sh].push_back(keys[i]);
        sv[sh].push_back(vals[i]);
    }
    sr.ok = true;
    for (uint32_t sh = 0; sh < ns; ++sh) {
        auto r = build(sk[sh], sv[sh], bits);
        if (!r.ok) { sr.ok = false; return sr; }
        sr.off_bytes[sh] = static_cast<uint32_t>(sr.blob.size());
        sr.max_start[sh] = r.max_start;
        sr.seeds[sh] = r.seed;
        sr.blob.insert(sr.blob.end(), r.sol0.begin(), r.sol0.end());
        if (bits == 2) sr.blob.insert(sr.blob.end(), r.sol1.begin(), r.sol1.end());
    }
    return sr;
}

}  // namespace rib

#pragma once

#include <cstdint>
#include <cstring>

#if defined(_MSC_VER)
#include <intrin.h>
#endif
#if defined(__BMI2__)
#include <immintrin.h>
#endif

namespace syz {

inline uint64_t bit(int sq) noexcept { return 1ULL << sq; }

inline int popcount64(uint64_t x) noexcept {
#if defined(_MSC_VER) && defined(_M_X64)
    return static_cast<int>(__popcnt64(x));
#elif defined(__GNUC__) || defined(__clang__)
    return __builtin_popcountll(x);
#else
    x = x - ((x >> 1) & 0x5555555555555555ULL);
    x = (x & 0x3333333333333333ULL) + ((x >> 2) & 0x3333333333333333ULL);
    return static_cast<int>((((x + (x >> 4)) & 0x0F0F0F0F0F0F0F0FULL) * 0x0101010101010101ULL) >> 56);
#endif
}

// Precondition: x != 0
inline int ctz64(uint64_t x) noexcept {
#if defined(_MSC_VER) && defined(_M_X64)
    unsigned long idx;
    _BitScanForward64(&idx, x);
    return static_cast<int>(idx);
#elif defined(__GNUC__) || defined(__clang__)
    return __builtin_ctzll(x);
#else
    int n = 0;
    while ((x & 1ULL) == 0ULL) { x >>= 1; ++n; }
    return n;
#endif
}

// Precondition: x != 0
inline int clz64(uint64_t x) noexcept {
#if defined(_MSC_VER) && defined(_M_X64)
    unsigned long idx;
    _BitScanReverse64(&idx, x);
    return 63 - static_cast<int>(idx);
#elif defined(__GNUC__) || defined(__clang__)
    return __builtin_clzll(x);
#else
    int n = 0;
    while ((x & (1ULL << 63)) == 0ULL) { x <<= 1; ++n; }
    return n;
#endif
}

// Precondition: x != 0
inline int msb64(uint64_t x) noexcept {
    return 63 - clz64(x);
}

// Pops and returns index of least-significant set bit. Precondition: x != 0.
inline int pop_lsb(uint64_t& x) noexcept {
    int s = ctz64(x);
    x &= (x - 1ULL);
    return s;
}

// Portable parallel bit deposit (BMI2 _pdep_u64 when available, exact fallback otherwise).
inline uint64_t pdep_u64(uint64_t src, uint64_t mask) noexcept {
#if defined(__BMI2__)
    return _pdep_u64(src, mask);
#else
    uint64_t res = 0;
    for (uint64_t bb = 1ULL; mask != 0ULL; bb <<= 1) {
        if (src & bb) res |= mask & (~mask + 1ULL);
        mask &= mask - 1ULL;
    }
    return res;
#endif
}

// Portable parallel bit extract (BMI2 _pext_u64 when available, exact fallback otherwise).
inline uint64_t pext_u64(uint64_t src, uint64_t mask) noexcept {
#if defined(__BMI2__)
    return _pext_u64(src, mask);
#else
    uint64_t res = 0;
    for (uint64_t bb = 1ULL; mask != 0ULL; bb <<= 1) {
        uint64_t lsb = mask & (~mask + 1ULL);
        if (src & lsb) res |= bb;
        mask &= mask - 1ULL;
    }
    return res;
#endif
}

inline uint32_t pext_u32(uint32_t src, uint32_t mask) noexcept {
    return static_cast<uint32_t>(pext_u64(src, mask));
}

inline uint16_t load_u16_le(const uint8_t* p) noexcept {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

inline uint32_t load_u32_le(const uint8_t* p) noexcept {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

inline uint64_t load_u64_le(const uint8_t* p) noexcept {
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) v |= static_cast<uint64_t>(p[i]) << (8 * i);
    return v;
}

inline void store_u16_le(uint8_t* p, uint16_t v) noexcept {
    p[0] = static_cast<uint8_t>(v & 0xFFu);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
}

inline void store_u32_le(uint8_t* p, uint32_t v) noexcept {
    for (int i = 0; i < 4; ++i) p[i] = static_cast<uint8_t>((v >> (8 * i)) & 0xFFu);
}

inline void store_u64_le(uint8_t* p, uint64_t v) noexcept {
    for (int i = 0; i < 8; ++i) p[i] = static_cast<uint8_t>((v >> (8 * i)) & 0xFFu);
}

}  // namespace syz

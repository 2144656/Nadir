#pragma once
// Unified portable C++17 + optional AVX2 bit-exact inference engine (FastFunnelIntNet).
// Supports:
//   - 4-bit quantized embeddings ([-8..+7]/8, biased +8)
//   - 3-bit quantized embeddings ([-4..+3]/4, biased +4, 2+1 split bitplane)
//   - Shrinking funnel MLP H -> W1 -> W2 -> OUT (H, W1, W2 multiples of 32 <= 256; OUT in 1..8)
//   - Bit-exact uint8 [0..255] x int8 _mm256_maddubs_epi16 dense layers (0 bit mismatches scalar vs AVX2)

#ifdef __AVX2__
#include <immintrin.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace gnn {

struct FastFunnelIntNet {
    int V = 0, K = 0, H = 0, W1 = 0, W2 = 0, OUT = 3, ebits = 4, nal = 0;
    int h16 = 0, rowbytes = 0, eshift = 0, stride = 0;

    std::vector<uint8_t> emb;      // (nal + 1) * stride + 16 pad (row 0 = biased zero)
    std::vector<uint16_t> row_lut; // runtime branchless V -> row (built from bm on load)
    std::vector<uint64_t> bm;      // compact on-disk bitmap ((V+63)/64 * 8 B)
    std::vector<uint16_t> cnt;     // compact on-disk prefix count ((V+63)/64 * 2 B)

    std::vector<int16_t> b1;       // H (scale 64)
    std::vector<int8_t> w1;        // tiled maddubs [tile][H/4][tw][32] (scale 64)
    std::vector<int32_t> b2;       // W1 (scale 4096)
    std::vector<int8_t> w2;        // tiled maddubs [tile][W1/4][tw][32] (scale 64)
    std::vector<int32_t> b3;       // W2 (scale 4096)
    std::vector<int8_t> w4;        // [OUT][W2] (scale 64)
    int32_t b4[8] = {};            // OUT <= 8 (scale 4096)

    size_t packed_bytes() const noexcept {
        return emb.size() + bm.size() * 8 + cnt.size() * 2 +
               b1.size() * 2 + w1.size() + b2.size() * 4 +
               w2.size() + b3.size() * 4 + w4.size() + static_cast<size_t>(OUT) * 4 + 64;
    }

    static inline int quant3_u(float v) noexcept {
        int q = static_cast<int>(std::llround(static_cast<double>(v) * 4.0));
        if (q < -4) q = -4;
        if (q > 3) q = 3;
        return q + 4;
    }

    static inline int quant4_u(float v) noexcept {
        int q = static_cast<int>(std::llround(static_cast<double>(v) * 8.0));
        if (q < -8) q = -8;
        if (q > 7) q = 7;
        return q + 8;
    }

    bool init_dims(int V_, int K_, int H_, int W1_, int W2_, int OUT_, int ebits_, int nal_) noexcept {
        if ((ebits_ != 3 && ebits_ != 4) || V_ <= 0 || K_ <= 0 || OUT_ < 1 || OUT_ > 8 ||
            H_ < 32 || W1_ < 32 || W2_ < 32 || H_ > 256 || W1_ > 256 || W2_ > 256 ||
            (H_ % 32) != 0 || (W1_ % 32) != 0 || (W2_ % 32) != 0) {
            return false;
        }
        V = V_; K = K_; H = H_; W1 = W1_; W2 = W2_; OUT = OUT_; ebits = ebits_; nal = nal_;
        h16 = H / 16;
        if (ebits == 4) {
            eshift = 3;
            rowbytes = 8;
        } else {
            eshift = 4;
            rowbytes = 6;
        }
        stride = h16 * rowbytes;
        return true;
    }

    bool load_from_memory(int V_, int K_, int H_, int W1_, int W2_, int OUT_, int ebits_,
                          const uint8_t* alive, const float* Q) {
        if (!alive || !Q) return false;
        int nal_count = 0;
        for (int i = 0; i < V_; ++i) {
            if (alive[i]) ++nal_count;
        }
        if (nal_count > 65535) return false;
        if (!init_dims(V_, K_, H_, W1_, W2_, OUT_, ebits_, nal_count)) return false;

        int nwords = (V + 63) / 64;
        bm.assign(static_cast<size_t>(nwords), 0ULL);
        cnt.assign(static_cast<size_t>(nwords), 0);
        row_lut.assign(static_cast<size_t>(V), 0);
        uint16_t c = 0;
        std::vector<int> alive_rows;
        alive_rows.reserve(static_cast<size_t>(nal));
        for (int w = 0; w < nwords; ++w) {
            cnt[static_cast<size_t>(w)] = c;
            uint64_t m = 0;
            for (int j = 0; j < 64 && w * 64 + j < V; ++j) {
                if (alive[w * 64 + j]) {
                    m |= (1ULL << j);
                    alive_rows.push_back(w * 64 + j);
                    row_lut[static_cast<size_t>(w * 64 + j)] = static_cast<uint16_t>(alive_rows.size());
                }
            }
            bm[static_cast<size_t>(w)] = m;
            c = static_cast<uint16_t>(c + __builtin_popcountll(m));
        }

        const float* pE = Q;
        if (ebits == 4) {
            emb.assign(static_cast<size_t>(alive_rows.size() + 1) * static_cast<size_t>(stride) + 16, 0x88);
            for (size_t idx = 0; idx < alive_rows.size(); ++idx) {
                const float* ef = pE + static_cast<size_t>(alive_rows[idx]) * static_cast<size_t>(H);
                uint8_t* dst = emb.data() + (idx + 1) * static_cast<size_t>(stride);
                for (int ch32 = 0; ch32 < h16 / 2; ++ch32) {
                    uint8_t* d = dst + ch32 * 16;
                    for (int i = 0; i < 16; ++i) {
                        int lo = quant4_u(ef[ch32 * 32 + i]);
                        int hi = quant4_u(ef[ch32 * 32 + 16 + i]);
                        d[i] = static_cast<uint8_t>((lo & 0xF) | ((hi & 0xF) << 4));
                    }
                }
            }
        } else {
            emb.assign(static_cast<size_t>(alive_rows.size() + 1) * static_cast<size_t>(stride) + 16, 0x00);
            if ((H % 128) == 0) {
                const int nblk = H / 128;
                for (int blk = 0; blk < nblk; ++blk) {
                    std::memset(emb.data() + blk * 48 + 32, 0xFF, 16);
                }
                for (size_t idx = 0; idx < alive_rows.size(); ++idx) {
                    const float* ef = pE + static_cast<size_t>(alive_rows[idx]) * static_cast<size_t>(H);
                    uint8_t* dst = emb.data() + (idx + 1) * static_cast<size_t>(stride);
                    for (int blk = 0; blk < nblk; ++blk) {
                        uint8_t* d = dst + blk * 48;
                        const int c0 = blk * 128;
                        for (int i = 0; i < 32; ++i) {
                            const int u0 = quant3_u(ef[c0 +  0 + i]);
                            const int u1 = quant3_u(ef[c0 + 32 + i]);
                            const int u2 = quant3_u(ef[c0 + 64 + i]);
                            const int u3 = quant3_u(ef[c0 + 96 + i]);
                            d[i] = static_cast<uint8_t>((u0 & 3) | ((u1 & 3) << 2) | ((u2 & 3) << 4) | ((u3 & 3) << 6));
                            const uint8_t b = static_cast<uint8_t>(1u << (i & 7));
                            const int bi = i >> 3;
                            if (u0 & 4) d[32 +  0 + bi] |= b;
                            if (u1 & 4) d[32 +  4 + bi] |= b;
                            if (u2 & 4) d[32 +  8 + bi] |= b;
                            if (u3 & 4) d[32 + 12 + bi] |= b;
                        }
                    }
                }
            } else {
                const int h32 = H / 32;
                for (int ch32 = 0; ch32 < h32; ++ch32) {
                    std::memset(emb.data() + ch32 * 12 + 8, 0xFF, 4);
                }
                for (size_t idx = 0; idx < alive_rows.size(); ++idx) {
                    const float* ef = pE + static_cast<size_t>(alive_rows[idx]) * static_cast<size_t>(H);
                    uint8_t* dst = emb.data() + (idx + 1) * static_cast<size_t>(stride);
                    for (int ch32 = 0; ch32 < h32; ++ch32) {
                        uint8_t* d = dst + ch32 * 12;
                        const int c0 = ch32 * 32;
                        for (int i = 0; i < 8; ++i) {
                            const int u0 = quant3_u(ef[c0 +  0 + i]);
                            const int u1 = quant3_u(ef[c0 +  8 + i]);
                            const int u2 = quant3_u(ef[c0 + 16 + i]);
                            const int u3 = quant3_u(ef[c0 + 24 + i]);
                            d[i] = static_cast<uint8_t>((u0 & 3) | ((u1 & 3) << 2) | ((u2 & 3) << 4) | ((u3 & 3) << 6));
                            const uint8_t b = static_cast<uint8_t>(1u << i);
                            if (u0 & 4) d[8 + 0] |= b;
                            if (u1 & 4) d[8 + 1] |= b;
                            if (u2 & 4) d[8 + 2] |= b;
                            if (u3 & 4) d[8 + 3] |= b;
                        }
                    }
                }
            }
        }

        size_t off = static_cast<size_t>(V) * static_cast<size_t>(H);
        b1.resize(static_cast<size_t>(H));
        for (int i = 0; i < H; ++i)
            b1[static_cast<size_t>(i)] = static_cast<int16_t>(std::llround(static_cast<double>(Q[off + i]) * 64.0));
        off += static_cast<size_t>(H);

        auto pack_maddubs = [](const float* src_oi, int in_dim, int out_dim, std::vector<int8_t>& dst) {
            int nq = in_dim / 4, nw8 = out_dim / 8;
            dst.resize(static_cast<size_t>(in_dim) * static_cast<size_t>(out_dim));
            size_t pos = 0;
            for (int t0 = 0; t0 < nw8; t0 += 8) {
                int tw = std::min(8, nw8 - t0);
                for (int q = 0; q < nq; ++q) {
                    for (int k = 0; k < tw; ++k) {
                        for (int o = 0; o < 8; ++o) {
                            int out_idx = 8 * (t0 + k) + o;
                            for (int r = 0; r < 4; ++r) {
                                int in_idx = 4 * q + r;
                                long long v = std::llround(
                                    static_cast<double>(src_oi[static_cast<size_t>(out_idx) * static_cast<size_t>(in_dim) + static_cast<size_t>(in_idx)]) * 64.0);
                                if (v < -128) v = -128;
                                if (v > 127) v = 127;
                                dst[pos++] = static_cast<int8_t>(v);
                            }
                        }
                    }
                }
            }
        };

        pack_maddubs(Q + off, H, W1, w1); off += static_cast<size_t>(H) * static_cast<size_t>(W1);
        b2.resize(static_cast<size_t>(W1));
        for (int i = 0; i < W1; ++i)
            b2[static_cast<size_t>(i)] = static_cast<int32_t>(std::llround(static_cast<double>(Q[off + i]) * 4096.0));
        off += static_cast<size_t>(W1);

        pack_maddubs(Q + off, W1, W2, w2); off += static_cast<size_t>(W1) * static_cast<size_t>(W2);
        b3.resize(static_cast<size_t>(W2));
        for (int i = 0; i < W2; ++i)
            b3[static_cast<size_t>(i)] = static_cast<int32_t>(std::llround(static_cast<double>(Q[off + i]) * 4096.0));
        off += static_cast<size_t>(W2);

        w4.resize(static_cast<size_t>(OUT) * static_cast<size_t>(W2));
        for (int oc = 0; oc < OUT; ++oc) {
            for (int i = 0; i < W2; ++i) {
                long long v = std::llround(static_cast<double>(Q[off + static_cast<size_t>(oc * W2 + i)]) * 64.0);
                if (v < -128) v = -128;
                if (v > 127) v = 127;
                w4[static_cast<size_t>(oc * W2 + i)] = static_cast<int8_t>(v);
            }
        }
        off += static_cast<size_t>(OUT) * static_cast<size_t>(W2);
        for (int oc = 0; oc < 8; ++oc) b4[oc] = 0;
        for (int oc = 0; oc < OUT; ++oc)
            b4[oc] = static_cast<int32_t>(std::llround(static_cast<double>(Q[off + oc]) * 4096.0));
        return true;
    }

    bool load(const std::string& prefix) {
        int V_ = 0, K_ = 0, H_ = 0, W1_ = 0, W2_ = 0, OUT_ = 0, ebits_ = 0, nal_ = 0;
        FILE* f = std::fopen((prefix + ".fmeta").c_str(), "r");
        if (!f) return false;
        if (std::fscanf(f, "%d %d %d %d %d %d %d %d", &V_, &K_, &H_, &W1_, &W2_, &OUT_, &ebits_, &nal_) != 8) {
            std::fclose(f);
            return false;
        }
        std::fclose(f);
        if ((ebits_ != 3 && ebits_ != 4) || V_ <= 0 || K_ <= 0 || OUT_ < 1 || OUT_ > 8 ||
            H_ < 32 || W1_ < 32 || W2_ < 32 || H_ > 256 || W1_ > 256 || W2_ > 256 ||
            (H_ % 32) != 0 || (W1_ % 32) != 0 || (W2_ % 32) != 0) {
            return false;
        }
        std::vector<uint8_t> alive(static_cast<size_t>(V_));
        f = std::fopen((prefix + ".alive").c_str(), "rb");
        if (!f || std::fread(alive.data(), 1, static_cast<size_t>(V_), f) != static_cast<size_t>(V_)) {
            if (f) std::fclose(f);
            return false;
        }
        std::fclose(f);

        size_t nfloats = static_cast<size_t>(V_) * static_cast<size_t>(H_) + static_cast<size_t>(H_) +
                         static_cast<size_t>(H_) * static_cast<size_t>(W1_) + static_cast<size_t>(W1_) +
                         static_cast<size_t>(W1_) * static_cast<size_t>(W2_) + static_cast<size_t>(W2_) +
                         static_cast<size_t>(OUT_) * static_cast<size_t>(W2_) + static_cast<size_t>(OUT_);
        std::vector<float> Q(nfloats);
        f = std::fopen((prefix + ".fq").c_str(), "rb");
        if (!f || std::fread(Q.data(), 4, nfloats, f) != nfloats) {
            if (f) std::fclose(f);
            return false;
        }
        std::fclose(f);
        return load_from_memory(V_, K_, H_, W1_, W2_, OUT_, ebits_, alive.data(), Q.data());
    }

    bool write_bin(FILE* f) const {
        int32_t hdr[8] = {V, K, H, W1, W2, OUT, ebits, nal};
        if (std::fwrite(hdr, 4, 8, f) != 8) return false;
        uint32_t nwords = static_cast<uint32_t>(bm.size());
        uint32_t emb_sz = static_cast<uint32_t>(emb.size());
        if (std::fwrite(&nwords, 4, 1, f) != 1 || std::fwrite(&emb_sz, 4, 1, f) != 1) return false;
        if (nwords && (std::fwrite(bm.data(), 8, nwords, f) != nwords ||
                       std::fwrite(cnt.data(), 2, nwords, f) != nwords)) return false;
        if (emb_sz && std::fwrite(emb.data(), 1, emb_sz, f) != emb_sz) return false;
        if (std::fwrite(b1.data(), 2, static_cast<size_t>(H), f) != static_cast<size_t>(H)) return false;
        if (std::fwrite(w1.data(), 1, w1.size(), f) != w1.size()) return false;
        if (std::fwrite(b2.data(), 4, static_cast<size_t>(W1), f) != static_cast<size_t>(W1)) return false;
        if (std::fwrite(w2.data(), 1, w2.size(), f) != w2.size()) return false;
        if (std::fwrite(b3.data(), 4, static_cast<size_t>(W2), f) != static_cast<size_t>(W2)) return false;
        if (std::fwrite(w4.data(), 1, w4.size(), f) != w4.size()) return false;
        if (std::fwrite(b4, 4, static_cast<size_t>(OUT), f) != static_cast<size_t>(OUT)) return false;
        return true;
    }

    bool read_bin(FILE* f) {
        int32_t hdr[8];
        if (std::fread(hdr, 4, 8, f) != 8) return false;
        if (!init_dims(hdr[0], hdr[1], hdr[2], hdr[3], hdr[4], hdr[5], hdr[6], hdr[7])) return false;
        uint32_t nwords = 0, emb_sz = 0;
        if (std::fread(&nwords, 4, 1, f) != 1 || std::fread(&emb_sz, 4, 1, f) != 1) return false;
        bm.resize(nwords); cnt.resize(nwords); emb.resize(emb_sz);
        if (nwords && (std::fread(bm.data(), 8, nwords, f) != nwords ||
                       std::fread(cnt.data(), 2, nwords, f) != nwords)) return false;
        if (emb_sz && std::fread(emb.data(), 1, emb_sz, f) != emb_sz) return false;
        row_lut.assign(static_cast<size_t>(V), 0);
        uint16_t cur = 0;
        for (uint32_t w = 0; w < nwords; ++w) {
            uint64_t m = bm[w];
            for (int j = 0; j < 64 && static_cast<int>(w * 64 + j) < V; ++j) {
                if ((m >> j) & 1ULL) row_lut[static_cast<size_t>(w * 64 + j)] = ++cur;
            }
        }
        b1.resize(static_cast<size_t>(H));
        w1.resize(static_cast<size_t>(H) * static_cast<size_t>(W1));
        b2.resize(static_cast<size_t>(W1));
        w2.resize(static_cast<size_t>(W1) * static_cast<size_t>(W2));
        b3.resize(static_cast<size_t>(W2));
        w4.resize(static_cast<size_t>(OUT) * static_cast<size_t>(W2));
        for (int oc = 0; oc < 8; ++oc) b4[oc] = 0;
        if (std::fread(b1.data(), 2, static_cast<size_t>(H), f) != static_cast<size_t>(H)) return false;
        if (std::fread(w1.data(), 1, w1.size(), f) != w1.size()) return false;
        if (std::fread(b2.data(), 4, static_cast<size_t>(W1), f) != static_cast<size_t>(W1)) return false;
        if (std::fread(w2.data(), 1, w2.size(), f) != w2.size()) return false;
        if (std::fread(b3.data(), 4, static_cast<size_t>(W2), f) != static_cast<size_t>(W2)) return false;
        if (std::fread(w4.data(), 1, w4.size(), f) != w4.size()) return false;
        if (std::fread(b4, 4, static_cast<size_t>(OUT), f) != static_cast<size_t>(OUT)) return false;
        return true;
    }

    // -------------------------------------------------------------------------
    // Portable scalar reference path (bit-identical to AVX2 path)
    // -------------------------------------------------------------------------
    static inline void dense_scalar(const int8_t* W, const int32_t* B, int in_dim, int out_dim,
                                    const uint8_t* in, uint8_t* out8, int32_t* out32) noexcept {
        const int nq = in_dim / 4;
        const int nw8 = out_dim / 8;
        size_t toff = 0;
        for (int t0 = 0; t0 < nw8; t0 += 8) {
            const int tw = (nw8 - t0 >= 8) ? 8 : (nw8 - t0);
            const int8_t* Wt = W + toff;
            toff += static_cast<size_t>(nq) * static_cast<size_t>(tw) * 32;
            int32_t z[64];
            for (int k = 0; k < tw; ++k) {
                for (int o = 0; o < 8; ++o) {
                    z[k * 8 + o] = B[8 * (t0 + k) + o];
                }
            }
            for (int q = 0; q < nq; ++q) {
                const int32_t i0 = in[4 * q + 0];
                const int32_t i1 = in[4 * q + 1];
                const int32_t i2 = in[4 * q + 2];
                const int32_t i3 = in[4 * q + 3];
                if ((i0 | i1 | i2 | i3) == 0) continue;
                const int8_t* wp = Wt + static_cast<size_t>(q) * static_cast<size_t>(tw) * 32;
                for (int k = 0; k < tw; ++k) {
                    const int8_t* wk = wp + static_cast<size_t>(k) * 32;
                    for (int o = 0; o < 8; ++o) {
                        const int8_t* wo = wk + o * 4;
                        int32_t p0 = i0 * wo[0] + i1 * wo[1];
                        if (p0 > 32767) p0 = 32767; else if (p0 < -32768) p0 = -32768;
                        int32_t p1 = i2 * wo[2] + i3 * wo[3];
                        if (p1 > 32767) p1 = 32767; else if (p1 < -32768) p1 = -32768;
                        z[k * 8 + o] += p0 + p1;
                    }
                }
            }
            if (out8) {
                for (int k = 0; k < tw; ++k) {
                    for (int o = 0; o < 8; ++o) {
                        int32_t v = z[k * 8 + o] >> 6;
                        if (v < 0) v = 0;
                        if (v > 255) v = 255;
                        out8[8 * (t0 + k) + o] = static_cast<uint8_t>(v);
                    }
                }
            } else {
                for (int k = 0; k < tw; ++k) {
                    for (int o = 0; o < 8; ++o) {
                        int32_t v = z[k * 8 + o] >> 6;
                        if (v < 0) v = 0;
                        if (v > 255) v = 255;
                        out32[8 * (t0 + k) + o] = v;
                    }
                }
            }
        }
    }

    inline void emb_layer_scalar(const uint16_t* f, uint8_t* h1) const noexcept {
        const uint16_t* lut = row_lut.data();
        const uint8_t* embp = emb.data();
        int32_t acc[256] = {};

        if (ebits == 4) {
            const int h32 = h16 / 2;
            for (int j = 0; j < K; ++j) {
                const uint8_t* rp = embp + static_cast<size_t>(lut[f[j]]) * static_cast<size_t>(stride);
                for (int ch32 = 0; ch32 < h32; ++ch32) {
                    const uint8_t* d = rp + ch32 * 16;
                    for (int i = 0; i < 16; ++i) {
                        acc[ch32 * 32 + i]      += static_cast<int32_t>(d[i] & 0x0F);
                        acc[ch32 * 32 + 16 + i] += static_cast<int32_t>((d[i] >> 4) & 0x0F);
                    }
                }
            }
            const int32_t bias_sub = 8 * K;
            for (int c = 0; c < H; ++c) {
                int32_t v = ((acc[c] - bias_sub) << 3) + b1[static_cast<size_t>(c)];
                if (v < 0) v = 0;
                if (v > 255) v = 255;
                h1[c] = static_cast<uint8_t>(v);
            }
        } else {
            if ((H % 128) == 0) {
                const int nblk = H / 128;
                for (int j = 0; j < K; ++j) {
                    const uint8_t* rp = embp + static_cast<size_t>(lut[f[j]]) * static_cast<size_t>(stride);
                    for (int blk = 0; blk < nblk; ++blk) {
                        const uint8_t* d = rp + blk * 48;
                        const int c0 = blk * 128;
                        for (int i = 0; i < 32; ++i) {
                            const int bi = i >> 3;
                            const uint8_t bm_i = static_cast<uint8_t>(1u << (i & 7));
                            const uint8_t b = d[i];
                            acc[c0 +  0 + i] += static_cast<int32_t>((b & 3u) | ((d[32 +  0 + bi] & bm_i) ? 4u : 0u));
                            acc[c0 + 32 + i] += static_cast<int32_t>(((b >> 2) & 3u) | ((d[32 +  4 + bi] & bm_i) ? 4u : 0u));
                            acc[c0 + 64 + i] += static_cast<int32_t>(((b >> 4) & 3u) | ((d[32 +  8 + bi] & bm_i) ? 4u : 0u));
                            acc[c0 + 96 + i] += static_cast<int32_t>(((b >> 6) & 3u) | ((d[32 + 12 + bi] & bm_i) ? 4u : 0u));
                        }
                    }
                }
            } else {
                const int h32 = H / 32;
                for (int j = 0; j < K; ++j) {
                    const uint8_t* rp = embp + static_cast<size_t>(lut[f[j]]) * static_cast<size_t>(stride);
                    for (int ch32 = 0; ch32 < h32; ++ch32) {
                        const uint8_t* d = rp + ch32 * 12;
                        const int c0 = ch32 * 32;
                        for (int i = 0; i < 8; ++i) {
                            const uint8_t bm_i = static_cast<uint8_t>(1u << i);
                            const uint8_t b = d[i];
                            acc[c0 +  0 + i] += static_cast<int32_t>((b & 3u) | ((d[8 + 0] & bm_i) ? 4u : 0u));
                            acc[c0 +  8 + i] += static_cast<int32_t>(((b >> 2) & 3u) | ((d[8 + 1] & bm_i) ? 4u : 0u));
                            acc[c0 + 16 + i] += static_cast<int32_t>(((b >> 4) & 3u) | ((d[8 + 2] & bm_i) ? 4u : 0u));
                            acc[c0 + 24 + i] += static_cast<int32_t>(((b >> 6) & 3u) | ((d[8 + 3] & bm_i) ? 4u : 0u));
                        }
                    }
                }
            }
            const int32_t bias_sub = 4 * K;
            for (int c = 0; c < H; ++c) {
                int32_t v = ((acc[c] - bias_sub) << 4) + b1[static_cast<size_t>(c)];
                if (v < 0) v = 0;
                if (v > 255) v = 255;
                h1[c] = static_cast<uint8_t>(v);
            }
        }
    }

    inline void forward_int_scalar(const uint16_t* f, int32_t* out_logits) const noexcept {
        uint8_t h1[256];
        emb_layer_scalar(f, h1);

        uint8_t h2[256];
        int32_t h3[256];
        dense_scalar(w1.data(), b2.data(), H, W1, h1, h2, nullptr);
        dense_scalar(w2.data(), b3.data(), W1, W2, h2, nullptr, h3);

        for (int c = 0; c < OUT; ++c) {
            const int8_t* w4c = w4.data() + static_cast<size_t>(c) * static_cast<size_t>(W2);
            int32_t sum = b4[c];
            for (int i = 0; i < W2; ++i) {
                sum += static_cast<int32_t>(w4c[i]) * h3[i];
            }
            out_logits[c] = sum;
        }
    }

#ifdef __AVX2__
    // -------------------------------------------------------------------------
    // AVX2 fast path (_mm256_maddubs_epi16 + 2+1 split-bitplane 3-bit unpacker)
    // -------------------------------------------------------------------------
    static inline void dense_maddubs(const int8_t* W, const int32_t* B, int in_dim, int out_dim,
                                     const uint8_t* in, uint8_t* out8, int32_t* out32) noexcept {
        const int nq = in_dim / 4;
        const int nw8 = out_dim / 8;
        const __m256i ones = _mm256_set1_epi16(1);
        const __m256i z32 = _mm256_setzero_si256(), c32 = _mm256_set1_epi32(255);
        size_t toff = 0;
        for (int t0 = 0; t0 < nw8; t0 += 8) {
            const int tw = (nw8 - t0 >= 8) ? 8 : (nw8 - t0);
            const int8_t* Wt = W + toff;
            toff += static_cast<size_t>(nq) * static_cast<size_t>(tw) * 32;
            __m256i z0 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(B + 8 * (t0 + 0)));
            __m256i z1 = (tw > 1) ? _mm256_loadu_si256(reinterpret_cast<const __m256i*>(B + 8 * (t0 + 1))) : z32;
            __m256i z2 = (tw > 2) ? _mm256_loadu_si256(reinterpret_cast<const __m256i*>(B + 8 * (t0 + 2))) : z32;
            __m256i z3 = (tw > 3) ? _mm256_loadu_si256(reinterpret_cast<const __m256i*>(B + 8 * (t0 + 3))) : z32;
            __m256i z4 = (tw > 4) ? _mm256_loadu_si256(reinterpret_cast<const __m256i*>(B + 8 * (t0 + 4))) : z32;
            __m256i z5 = (tw > 5) ? _mm256_loadu_si256(reinterpret_cast<const __m256i*>(B + 8 * (t0 + 5))) : z32;
            __m256i z6 = (tw > 6) ? _mm256_loadu_si256(reinterpret_cast<const __m256i*>(B + 8 * (t0 + 6))) : z32;
            __m256i z7 = (tw > 7) ? _mm256_loadu_si256(reinterpret_cast<const __m256i*>(B + 8 * (t0 + 7))) : z32;
            for (int q = 0; q < nq; ++q) {
                int32_t qv;
                __builtin_memcpy(&qv, in + 4 * q, 4);
                if (!qv) continue;
                __m256i v = _mm256_set1_epi32(qv);
                const int8_t* wp = Wt + static_cast<size_t>(q) * static_cast<size_t>(tw) * 32;
                z0 = _mm256_add_epi32(z0, _mm256_madd_epi16(_mm256_maddubs_epi16(v, _mm256_loadu_si256(reinterpret_cast<const __m256i*>(wp +   0))), ones));
                if (tw > 1) z1 = _mm256_add_epi32(z1, _mm256_madd_epi16(_mm256_maddubs_epi16(v, _mm256_loadu_si256(reinterpret_cast<const __m256i*>(wp +  32))), ones));
                if (tw > 2) z2 = _mm256_add_epi32(z2, _mm256_madd_epi16(_mm256_maddubs_epi16(v, _mm256_loadu_si256(reinterpret_cast<const __m256i*>(wp +  64))), ones));
                if (tw > 3) z3 = _mm256_add_epi32(z3, _mm256_madd_epi16(_mm256_maddubs_epi16(v, _mm256_loadu_si256(reinterpret_cast<const __m256i*>(wp +  96))), ones));
                if (tw > 4) z4 = _mm256_add_epi32(z4, _mm256_madd_epi16(_mm256_maddubs_epi16(v, _mm256_loadu_si256(reinterpret_cast<const __m256i*>(wp + 128))), ones));
                if (tw > 5) z5 = _mm256_add_epi32(z5, _mm256_madd_epi16(_mm256_maddubs_epi16(v, _mm256_loadu_si256(reinterpret_cast<const __m256i*>(wp + 160))), ones));
                if (tw > 6) z6 = _mm256_add_epi32(z6, _mm256_madd_epi16(_mm256_maddubs_epi16(v, _mm256_loadu_si256(reinterpret_cast<const __m256i*>(wp + 192))), ones));
                if (tw > 7) z7 = _mm256_add_epi32(z7, _mm256_madd_epi16(_mm256_maddubs_epi16(v, _mm256_loadu_si256(reinterpret_cast<const __m256i*>(wp + 224))), ones));
            }
            __m256i zr[8] = {z0, z1, z2, z3, z4, z5, z6, z7};
            if (out8) {
                for (int k = 0; k < tw; k += 4) {
                    __m256i a = _mm256_min_epi32(_mm256_max_epi32(_mm256_srai_epi32(zr[k + 0], 6), z32), c32);
                    __m256i b = _mm256_min_epi32(_mm256_max_epi32(_mm256_srai_epi32(zr[k + 1], 6), z32), c32);
                    __m256i c = _mm256_min_epi32(_mm256_max_epi32(_mm256_srai_epi32(zr[k + 2], 6), z32), c32);
                    __m256i d = _mm256_min_epi32(_mm256_max_epi32(_mm256_srai_epi32(zr[k + 3], 6), z32), c32);
                    __m256i ab = _mm256_permute4x64_epi64(_mm256_packs_epi32(a, b), 0xD8);
                    __m256i cd = _mm256_permute4x64_epi64(_mm256_packs_epi32(c, d), 0xD8);
                    __m256i abcd = _mm256_permute4x64_epi64(_mm256_packus_epi16(ab, cd), 0xD8);
                    _mm256_storeu_si256(reinterpret_cast<__m256i*>(out8 + 8 * (t0 + k)), abcd);
                }
            } else {
                for (int k = 0; k < tw; ++k) {
                    __m256i a = _mm256_min_epi32(_mm256_max_epi32(_mm256_srai_epi32(zr[k], 6), z32), c32);
                    _mm256_storeu_si256(reinterpret_cast<__m256i*>(out32 + 8 * (t0 + k)), a);
                }
            }
        }
    }

    static inline __m256i unpack_msb32(const uint8_t* mp, __m256i shuf_msb, __m256i bit_mask) noexcept {
        int32_t m32;
        __builtin_memcpy(&m32, mp, 4);
        __m256i s = _mm256_shuffle_epi8(_mm256_set1_epi32(m32), shuf_msb);
        return _mm256_cmpeq_epi8(_mm256_and_si256(s, bit_mask), bit_mask);
    }

    static inline void finish_3b_u8_group(int ch32, __m256i lo_v, __m256i hi_v,
                                          __m256i bias4K, __m256i z16, __m256i c16,
                                          const int16_t* b1p, uint8_t* h1) noexcept {
        __m256i lo_a = _mm256_cvtepu8_epi16(_mm256_castsi256_si128(lo_v));
        __m256i hi_a = _mm256_cvtepu8_epi16(_mm256_castsi256_si128(hi_v));
        __m256i sa   = _mm256_sub_epi16(_mm256_add_epi16(lo_a, _mm256_slli_epi16(hi_a, 2)), bias4K);
        __m256i a    = _mm256_adds_epi16(_mm256_slli_epi16(sa, 4),
                                         _mm256_loadu_si256(reinterpret_cast<const __m256i*>(b1p + ch32 * 32)));

        __m256i lo_b = _mm256_cvtepu8_epi16(_mm256_extracti128_si256(lo_v, 1));
        __m256i hi_b = _mm256_cvtepu8_epi16(_mm256_extracti128_si256(hi_v, 1));
        __m256i sb   = _mm256_sub_epi16(_mm256_add_epi16(lo_b, _mm256_slli_epi16(hi_b, 2)), bias4K);
        __m256i b    = _mm256_adds_epi16(_mm256_slli_epi16(sb, 4),
                                         _mm256_loadu_si256(reinterpret_cast<const __m256i*>(b1p + ch32 * 32 + 16)));

        a = _mm256_min_epi16(_mm256_max_epi16(a, z16), c16);
        b = _mm256_min_epi16(_mm256_max_epi16(b, z16), c16);
        __m256i ab = _mm256_permute4x64_epi64(_mm256_packus_epi16(a, b), 0xD8);
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(h1 + ch32 * 32), ab);
    }

    inline void emb_layer_4b_avx2(const uint16_t* f, uint8_t* h1) const noexcept {
        const int h32 = h16 / 2;
        const __m128i m0f = _mm_set1_epi8(0x0F);
        const uint16_t* lut = row_lut.data();
        const uint8_t* embp = emb.data();

        __m256i acc[16];
        for (int ch = 0; ch < h16; ++ch) acc[ch] = _mm256_setzero_si256();

        for (int j = 0; j < K; ++j) {
            if (j + 2 < K) {
                _mm_prefetch(reinterpret_cast<const char*>(embp + static_cast<size_t>(lut[f[j + 2]]) * static_cast<size_t>(stride)), _MM_HINT_T0);
            }
            const uint8_t* rp = embp + static_cast<size_t>(lut[f[j]]) * static_cast<size_t>(stride);
            for (int ch32 = 0; ch32 < h32; ++ch32) {
                __m128i raw = _mm_loadu_si128(reinterpret_cast<const __m128i*>(rp + ch32 * 16));
                acc[2 * ch32]     = _mm256_add_epi16(acc[2 * ch32],     _mm256_cvtepu8_epi16(_mm_and_si128(raw, m0f)));
                acc[2 * ch32 + 1] = _mm256_add_epi16(acc[2 * ch32 + 1], _mm256_cvtepu8_epi16(_mm_and_si128(_mm_srli_epi16(raw, 4), m0f)));
            }
        }

        const __m256i bias_sub = _mm256_set1_epi16(static_cast<int16_t>(8 * K));
        const __m256i z16 = _mm256_setzero_si256(), c16 = _mm256_set1_epi16(255);
        for (int ch32 = 0; ch32 < h32; ++ch32) {
            __m256i a = _mm256_adds_epi16(_mm256_slli_epi16(_mm256_sub_epi16(acc[2 * ch32], bias_sub), 3),
                                          _mm256_loadu_si256(reinterpret_cast<const __m256i*>(b1.data() + ch32 * 32)));
            __m256i b = _mm256_adds_epi16(_mm256_slli_epi16(_mm256_sub_epi16(acc[2 * ch32 + 1], bias_sub), 3),
                                          _mm256_loadu_si256(reinterpret_cast<const __m256i*>(b1.data() + ch32 * 32 + 16)));
            a = _mm256_min_epi16(_mm256_max_epi16(a, z16), c16);
            b = _mm256_min_epi16(_mm256_max_epi16(b, z16), c16);
            __m256i ab = _mm256_permute4x64_epi64(_mm256_packus_epi16(a, b), 0xD8);
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(h1 + ch32 * 32), ab);
        }
    }

    inline void emb_layer_3b_avx2(const uint16_t* f, uint8_t* h1) const noexcept {
        const uint16_t* lut = row_lut.data();
        const uint8_t* embp = emb.data();
        const __m256i m03 = _mm256_set1_epi8(0x03);
        const __m256i shuf_msb = _mm256_setr_epi8(
            0,0,0,0,0,0,0,0, 1,1,1,1,1,1,1,1,
            2,2,2,2,2,2,2,2, 3,3,3,3,3,3,3,3);
        const __m256i bit_mask = _mm256_setr_epi8(
            1,2,4,8,16,32,64,static_cast<char>(0x80),
            1,2,4,8,16,32,64,static_cast<char>(0x80),
            1,2,4,8,16,32,64,static_cast<char>(0x80),
            1,2,4,8,16,32,64,static_cast<char>(0x80));

        if (K <= 85) {
            const __m256i bias4K = _mm256_set1_epi16(static_cast<int16_t>(4 * K));
            const __m256i z16 = _mm256_setzero_si256(), c16 = _mm256_set1_epi16(255);

            if (H == 128) {
                __m256i lo0 = _mm256_setzero_si256(), lo1 = _mm256_setzero_si256();
                __m256i lo2 = _mm256_setzero_si256(), lo3 = _mm256_setzero_si256();
                __m256i hi0 = _mm256_setzero_si256(), hi1 = _mm256_setzero_si256();
                __m256i hi2 = _mm256_setzero_si256(), hi3 = _mm256_setzero_si256();
                for (int j = 0; j < K; ++j) {
                    if (j + 2 < K) {
                        _mm_prefetch(reinterpret_cast<const char*>(embp + static_cast<size_t>(lut[f[j + 2]]) * 48), _MM_HINT_T0);
                    }
                    const uint8_t* rp = embp + static_cast<size_t>(lut[f[j]]) * 48;
                    __m256i r2 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(rp));
                    lo0 = _mm256_add_epi8(lo0, _mm256_and_si256(r2, m03));
                    lo1 = _mm256_add_epi8(lo1, _mm256_and_si256(_mm256_srli_epi16(r2, 2), m03));
                    lo2 = _mm256_add_epi8(lo2, _mm256_and_si256(_mm256_srli_epi16(r2, 4), m03));
                    lo3 = _mm256_add_epi8(lo3, _mm256_and_si256(_mm256_srli_epi16(r2, 6), m03));
                    hi0 = _mm256_sub_epi8(hi0, unpack_msb32(rp + 32, shuf_msb, bit_mask));
                    hi1 = _mm256_sub_epi8(hi1, unpack_msb32(rp + 36, shuf_msb, bit_mask));
                    hi2 = _mm256_sub_epi8(hi2, unpack_msb32(rp + 40, shuf_msb, bit_mask));
                    hi3 = _mm256_sub_epi8(hi3, unpack_msb32(rp + 44, shuf_msb, bit_mask));
                }
                finish_3b_u8_group(0, lo0, hi0, bias4K, z16, c16, b1.data(), h1);
                finish_3b_u8_group(1, lo1, hi1, bias4K, z16, c16, b1.data(), h1);
                finish_3b_u8_group(2, lo2, hi2, bias4K, z16, c16, b1.data(), h1);
                finish_3b_u8_group(3, lo3, hi3, bias4K, z16, c16, b1.data(), h1);
                return;
            }

            if (H == 256) {
                __m256i lo[8], hi[8];
                for (int g = 0; g < 8; ++g) { lo[g] = _mm256_setzero_si256(); hi[g] = _mm256_setzero_si256(); }
                for (int j = 0; j < K; ++j) {
                    if (j + 2 < K) {
                        const char* pf = reinterpret_cast<const char*>(embp + static_cast<size_t>(lut[f[j + 2]]) * 96);
                        _mm_prefetch(pf, _MM_HINT_T0);
                        _mm_prefetch(pf + 64, _MM_HINT_T0);
                    }
                    const uint8_t* rp = embp + static_cast<size_t>(lut[f[j]]) * 96;
                    for (int blk = 0; blk < 2; ++blk) {
                        const uint8_t* bp = rp + blk * 48;
                        const int g0 = blk * 4;
                        __m256i r2 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(bp));
                        lo[g0 + 0] = _mm256_add_epi8(lo[g0 + 0], _mm256_and_si256(r2, m03));
                        lo[g0 + 1] = _mm256_add_epi8(lo[g0 + 1], _mm256_and_si256(_mm256_srli_epi16(r2, 2), m03));
                        lo[g0 + 2] = _mm256_add_epi8(lo[g0 + 2], _mm256_and_si256(_mm256_srli_epi16(r2, 4), m03));
                        lo[g0 + 3] = _mm256_add_epi8(lo[g0 + 3], _mm256_and_si256(_mm256_srli_epi16(r2, 6), m03));
                        hi[g0 + 0] = _mm256_sub_epi8(hi[g0 + 0], unpack_msb32(bp + 32, shuf_msb, bit_mask));
                        hi[g0 + 1] = _mm256_sub_epi8(hi[g0 + 1], unpack_msb32(bp + 36, shuf_msb, bit_mask));
                        hi[g0 + 2] = _mm256_sub_epi8(hi[g0 + 2], unpack_msb32(bp + 40, shuf_msb, bit_mask));
                        hi[g0 + 3] = _mm256_sub_epi8(hi[g0 + 3], unpack_msb32(bp + 44, shuf_msb, bit_mask));
                    }
                }
                for (int g = 0; g < 8; ++g) finish_3b_u8_group(g, lo[g], hi[g], bias4K, z16, c16, b1.data(), h1);
                return;
            }

            const int h32 = H / 32;
            const __m256i sh_lo2 = _mm256_setr_epi64x(0, 2, 4, 6);
            __m256i lo[8], hi[8];
            for (int g = 0; g < h32; ++g) { lo[g] = _mm256_setzero_si256(); hi[g] = _mm256_setzero_si256(); }
            for (int j = 0; j < K; ++j) {
                if (j + 2 < K) {
                    const char* pf = reinterpret_cast<const char*>(embp + static_cast<size_t>(lut[f[j + 2]]) * static_cast<size_t>(stride));
                    _mm_prefetch(pf, _MM_HINT_T0);
                    if (stride > 64) _mm_prefetch(pf + 64, _MM_HINT_T0);
                }
                const uint8_t* rp = embp + static_cast<size_t>(lut[f[j]]) * static_cast<size_t>(stride);
                for (int ch32 = 0; ch32 < h32; ++ch32) {
                    const uint8_t* cp = rp + ch32 * 12;
                    int64_t q64;
                    __builtin_memcpy(&q64, cp, 8);
                    __m256i v2 = _mm256_and_si256(_mm256_srlv_epi64(_mm256_set1_epi64x(q64), sh_lo2), m03);
                    lo[ch32] = _mm256_add_epi8(lo[ch32], v2);
                    hi[ch32] = _mm256_sub_epi8(hi[ch32], unpack_msb32(cp + 8, shuf_msb, bit_mask));
                }
            }
            for (int ch32 = 0; ch32 < h32; ++ch32) {
                finish_3b_u8_group(ch32, lo[ch32], hi[ch32], bias4K, z16, c16, b1.data(), h1);
            }
            return;
        }

        // Fallback for K > 85
        emb_layer_scalar(f, h1);
    }

    inline void forward_int_avx2(const uint16_t* f, int32_t* out_logits) const noexcept {
        alignas(32) uint8_t h1[256];
        if (ebits == 3) emb_layer_3b_avx2(f, h1);
        else            emb_layer_4b_avx2(f, h1);

        alignas(32) uint8_t h2[256];
        alignas(32) int32_t h3[256];
        dense_maddubs(w1.data(), b2.data(), H, W1, h1, h2, nullptr);
        dense_maddubs(w2.data(), b3.data(), W1, W2, h2, nullptr, h3);

        const int w2_8 = W2 / 8;
        for (int c = 0; c < OUT; ++c) {
            const int8_t* w4c = w4.data() + static_cast<size_t>(c) * static_cast<size_t>(W2);
            __m256i z = _mm256_setzero_si256();
            for (int k = 0; k < w2_8; ++k) {
                __m256i wk = _mm256_cvtepi8_epi32(_mm_loadl_epi64(reinterpret_cast<const __m128i*>(w4c + 8 * k)));
                z = _mm256_add_epi32(z, _mm256_mullo_epi32(wk, _mm256_load_si256(reinterpret_cast<const __m256i*>(h3 + 8 * k))));
            }
            __m128i q = _mm_add_epi32(_mm256_castsi256_si128(z), _mm256_extracti128_si256(z, 1));
            q = _mm_add_epi32(q, _mm_shuffle_epi32(q, 0x4E));
            q = _mm_add_epi32(q, _mm_shuffle_epi32(q, 0xB1));
            out_logits[c] = b4[c] + _mm_cvtsi128_si32(q);
        }
    }
#endif

    inline void forward_int(const uint16_t* f, int32_t* out_logits) const noexcept {
#ifdef __AVX2__
        forward_int_avx2(f, out_logits);
#else
        forward_int_scalar(f, out_logits);
#endif
    }
};

}  // namespace gnn

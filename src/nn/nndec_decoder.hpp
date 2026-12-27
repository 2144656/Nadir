#pragma once
// Unified exact neural endgame decoder (.nndec) supporting:
//   - NNDEC001 (2-stage: gate -> spec -> 1-bit Top-2 Ribbon + OutlierTable)
//   - NNDEC3S1 (3-stage: gate -> mid -> spec -> 1-bit Top-2 Ribbon + OutlierTable)
//   - 3-bit and 4-bit quantized embeddings (scalar C++17 & AVX2)
//   - 3val, split1b (wtm_bin + loss_only), gateonly, sym6p (color-symmetric), Mode A & Mode B
//   - Zero Fathom dependency at runtime (captures/promotions delegate to EndgameRegistry)

#include "funnel_net.hpp"
#include "generic_feat.hpp"
#include "outlier.hpp"
#include "ribbon.hpp"
#include "../core/registry.hpp"
#include "../core/table_blob.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>

namespace gnn {

inline void decode_int3(const int32_t* l, uint8_t& pred, uint8_t& second,
                        int32_t& margin, int32_t& m23, int32_t& win_gap) noexcept {
    int b1 = 0, b2 = 1;
    if (l[1] > l[0]) { b1 = 1; b2 = 0; }
    if (l[2] > l[b1]) { b2 = b1; b1 = 2; }
    else if (l[2] > l[b2]) { b2 = 2; }
    int b3 = 3 - b1 - b2;
    pred = static_cast<uint8_t>(b1);
    second = static_cast<uint8_t>(b2);
    margin = l[b1] - l[b2];
    m23 = l[b2] - l[b3];
    win_gap = l[2] - ((l[0] > l[1]) ? l[0] : l[1]);
}

inline void decode_int1(const int32_t* l, uint8_t& pred, int32_t& margin) noexcept {
    pred = (l[0] > 0) ? 1u : 0u;
    margin = (l[0] >= 0) ? l[0] : -l[0];
}

struct TurnCascade {
    FastFunnelIntNet gate, mid, spec;
    bool has_mid = false;
    bool has_spec = false;
    bool gate_only = false;
    int out_dim = 3;
    int32_t gth_i = 0, mth_i = 0, sth_i = 0, nw_th_i = 0, top3_m23_max = -1;
    OutlierTable gout, mout, sout, top3_out, nw_fn;
    rib::ShardedRibbon rib;

    bool read_bin_v1(FILE* f);
    bool read_bin_v2(FILE* f);

    uint8_t eval_3v(const uint16_t* fb, uint64_t k64) const noexcept;
    uint8_t eval_1b(const uint16_t* fb, uint64_t k64) const noexcept;
};

struct NNDecModel {
    syz::MaterialClass mc;
    FeatureSchema sc;
    TurnCascade W, L, B;
    bool has_L = false;
    bool has_B = false;
    bool do_mode_b = false;
    bool is_v2 = false;
    size_t file_bytes = 0;

    bool load_file(const std::string& mat_name, const std::string& path);
    bool read_stream(const std::string& mat_name, FILE* f);

    uint8_t eval(const syz::Position& pos, const syz::EndgameRegistry& reg,
                 const SubDecoderCache& sub_cache) const noexcept;
    uint8_t eval_wtm(const syz::Position& pos, const syz::EndgameRegistry& reg,
                     const SubDecoderCache& sub_cache) const noexcept;
    uint8_t eval_quiet(const syz::Position& pos, const uint16_t* fb, uint64_t k64, bool clb,
                       const syz::EndgameRegistry& reg,
                       const SubDecoderCache& sub_cache) const noexcept;
};

// Dynamic DecoderSpec holder so any `<MAT>.nndec` file can be registered into EndgameRegistry.
struct DynamicNNDecSpec {
    std::string material;
    std::string explicit_path; // optional; if empty resolves "<material>.nndec" in data_dir
    syz::DecoderSpec spec{};

    static std::unique_ptr<DynamicNNDecSpec> create(const std::string& material,
                                                    const std::string& explicit_path = "");
};

}  // namespace gnn

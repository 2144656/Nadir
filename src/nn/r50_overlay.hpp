#pragma once
// Unified 5-valued Syzygy WDL (50-move rule) overlay runtime.
//
// 5-valued WDL convention (matching Fathom TB_LOSS..TB_WIN verbatim):
//   0 = TB_LOSS, 1 = TB_BLESSED_LOSS, 2 = TB_DRAW, 3 = TB_CURSED_WIN, 4 = TB_WIN.
//
// Supported binary formats:
//   - R50OVL01:
//       kind=1 (Tier-2): Exact sparse OutlierTable membership set over unbounded base
//                        (W->CW and L->BL flips; draws exit immediately with 0 lookup).
//       kind=2 (Tier-3): 1-bit CW/BL Cascade1Bit neural overlay over unbounded base
//                        (Mode A with 1-ply + DTZ=100 boundary OutlierTable, or Mode B zero-search).
//       kind=3 (Tier-3): Direct OUT=5 Cascade5Val (Mode A-WTM, Mode A-BTM, or Mode B).
//   - NNDEC501 (backwards-compatible reader for verified standalone .nndec5 files).

#include "funnel_net.hpp"
#include "generic_feat.hpp"
#include "nndec_decoder.hpp"
#include "outlier.hpp"
#include "ribbon.hpp"
#include "../core/types.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>

namespace gnn {

inline constexpr uint8_t wdl5_to_unb(uint8_t w5) noexcept {
    return (w5 <= 1u) ? syz::WDL_LOSS : ((w5 == 2u) ? syz::WDL_DRAW : syz::WDL_WIN);
}

inline void mask_logits5(int32_t* il, int best_cap) noexcept {
    if (best_cap > 0) {
        for (int c = 0; c < best_cap; ++c) il[c] = -1000000000;
    }
}

inline void decode_int5(const int32_t* l, uint8_t& b1_out, uint8_t& b2_out,
                        int32_t& m12, int32_t& m23) noexcept {
    int i1 = 0, i2 = 1, i3 = 2;
    if (l[i2] > l[i1]) std::swap(i1, i2);
    if (l[i3] > l[i1]) { int t = i3; i3 = i2; i2 = i1; i1 = t; }
    else if (l[i3] > l[i2]) { std::swap(i2, i3); }
    for (int k = 3; k < 5; ++k) {
        if (l[k] > l[i1]) { i3 = i2; i2 = i1; i1 = k; }
        else if (l[k] > l[i2]) { i3 = i2; i2 = k; }
        else if (l[k] > l[i3]) { i3 = k; }
    }
    b1_out = static_cast<uint8_t>(i1);
    b2_out = static_cast<uint8_t>(i2);
    m12 = l[i1] - l[i2];
    m23 = l[i2] - l[i3];
}

inline uint8_t decode_alt5(uint8_t pred, uint8_t alt) noexcept {
    return static_cast<uint8_t>((pred + 1u + alt) % 5u);
}

inline uint8_t decode_top345(uint8_t b1, uint8_t b2, uint8_t alt) noexcept {
    uint8_t idx = 0;
    for (uint8_t c = 0; c < 5; ++c) {
        if (c == b1 || c == b2) continue;
        if (idx == alt) return c;
        ++idx;
    }
    return 0;
}

struct Cascade5Val {
    FastFunnelIntNet gate, spec;
    bool has_spec = false;
    int32_t gth_i = 0, sth_i = 0, top345_m23_max = -1;
    OutlierTable gout, top345_out, sout;
    rib::ShardedRibbon rib1b;

    bool read_bin(FILE* f);
    bool write_bin(FILE* f) const;
    uint8_t eval(const uint16_t* fb, uint64_t k64, int best_cap) const noexcept;
};

struct Cascade1Bit {
    FastFunnelIntNet gate, spec;
    bool has_gate = false;
    bool has_spec = false;
    int32_t gth_i = 0, sth_i = 0;
    OutlierTable gout, sout;
    rib::ShardedRibbon rib1b;

    bool read_bin(FILE* f);
    bool write_bin(FILE* f) const;
    uint8_t eval(const uint16_t* fb, uint64_t k64) const noexcept;
};

using EvalSub5Fn = uint8_t (*)(const void* ctx, const syz::Position& pos);
using EvalUnbFn  = uint8_t (*)(const void* ctx, const syz::Position& pos);

struct R50Overlay {
    enum class Kind : uint8_t {
        NONE = 0,
        SPARSE_EXACT = 1,    // Tier-2: OutlierTable membership set (turn-inclusive canonical key)
        NN_OVERLAY_1B = 2,   // Tier-3: 1-bit CW/BL overlay on top of external/embedded unbounded base
        DIRECT5_MODE_B = 3,  // Tier-3: Direct OUT=5 WTM + BTM (zero search)
        DIRECT5_MODE_A_WTM = 4, // Tier-3: Direct OUT=5 WTM + 1-ply BTM + exc
        DIRECT5_MODE_A_BTM = 5, // Tier-3: Direct OUT=5 BTM + 1-ply WTM + exc
    };

    Kind kind = Kind::NONE;
    syz::MaterialClass mc;
    FeatureSchema sc;      // turn-exclusive (for NN_OVERLAY_1B & DIRECT5)
    FeatureSchema sc_turn; // turn-inclusive (for SPARSE_EXACT)
    size_t file_bytes = 0;

    // Kind::SPARSE_EXACT
    OutlierTable sparse_r50_keys;

    // Kind::NN_OVERLAY_1B
    bool use_external_base = true; // true -> call unb_fn; false -> use embedded `embedded_base`
    bool use_mode_a = false;
    bool wtm_targets_loss = false;   // bit 2 of ov_flags: wtm_ov classifies BL vs L on WDL_LOSS (e.g. KBBvKQ)
    bool mode_a_primary_btm = false; // bit 3 of ov_flags: Mode-A primary side is BTM (WTM uses 1-ply minimax)
    uint8_t exc_m1_mask = 0u;
    NNDecModel embedded_base;
    Cascade1Bit wtm_ov, btm_ov;
    OutlierTable wtm_cw_fallback, wtm_bl_out, btm_bl_fallback, btm_cw_out, mode_a_exc;

    // Kind::DIRECT5_*
    Cascade5Val wtm5, btm5;

    bool load_file(const std::string& mat_name, const std::string& path);

    // Write clean Tier-2 R50OVL01 sparse exact overlay file.
    static bool write_sparse_exact(const std::string& path, const OutlierTable& keys_with_turn);

    // Evaluate exact 5-valued WDL (0..4) for `pos` matching `mc`.
    // `sub5_fn` evaluates any capture/promotion child in 5-valued mode (zero Fathom required).
    // `unb_fn` evaluates `pos` in 3-valued UNBOUNDED mode (for SPARSE_EXACT and external-base NN_OVERLAY_1B).
    uint8_t eval(const syz::Position& pos,
                 EvalSub5Fn sub5_fn, const void* sub5_ctx,
                 EvalUnbFn unb_fn, const void* unb_ctx,
                 const syz::EndgameRegistry* reg = nullptr,
                 const SubDecoderCache* sub3 = nullptr) const noexcept;
};

}  // namespace gnn

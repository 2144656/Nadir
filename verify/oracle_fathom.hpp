#pragma once

#include "../src/core/types.hpp"
#include <cstdint>
#include <string>

namespace syz {

// Strict wrapper around upstream Fathom (tbprobe.c/.h).
// Hard-fails with FEN + packed key diagnostics on any probe error (never falls through to Draw).
class FathomOracle {
public:
    FathomOracle() = default;
    ~FathomOracle();

    FathomOracle(const FathomOracle&) = delete;
    FathomOracle& operator=(const FathomOracle&) = delete;

    bool init(const std::string& wdl_dir, WdlMode mode = WdlMode::UNBOUNDED);
    void free();

    bool is_initialized() const noexcept { return initialized_; }
    WdlMode mode() const noexcept { return mode_; }
    unsigned largest_pieces() const noexcept { return largest_; }

    // Probe WDL in [0=Loss, 1=Draw, 2=Win] from side-to-move perspective.
    // Aborts immediately with diagnostic dump if Fathom returns TB_RESULT_FAILED or > TB_WIN.
    uint8_t probe_wdl(const Position& pos) const;

    // Raw Fathom probe result (TB_LOSS..TB_WIN) or aborts on failure.
    unsigned probe_raw(const Position& pos) const;

    static uint8_t convert_raw_wdl(unsigned raw, WdlMode mode) noexcept;

private:
    bool initialized_ = false;
    WdlMode mode_ = WdlMode::UNBOUNDED;
    unsigned largest_ = 0;
};

}  // namespace syz

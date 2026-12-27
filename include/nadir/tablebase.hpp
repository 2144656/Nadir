#pragma once
// Public C++17 API for nadir: Exact Hybrid Symbolic + Neural Endgame Tablebase (WDL).
// Supports 3p, 4p, 5p (and dynamically loaded 6p .nndec models), with optional 50-move rule overlays.
// Zero Fathom or external library dependencies at runtime.

#include "../../src/core/types.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace syz {
struct EndgameRegistry;
}

namespace nadir {

enum class Wdl : uint8_t {
    Loss   = 0,
    Draw   = 1,
    Win    = 2,
    Failed = 255,
};

// Exact 5-valued Syzygy WDL convention (matches Fathom TB_LOSS..TB_WIN verbatim).
enum class Wdl5 : uint8_t {
    Loss        = 0,
    BlessedLoss = 1,
    Draw        = 2,
    CursedWin   = 3,
    Win         = 4,
    Failed      = 255,
};

inline const char* wdl_to_string(Wdl w) noexcept {
    switch (w) {
        case Wdl::Loss: return "LOSS";
        case Wdl::Draw: return "DRAW";
        case Wdl::Win:  return "WIN";
        default:        return "FAILED";
    }
}

inline const char* wdl5_to_string(Wdl5 w) noexcept {
    switch (w) {
        case Wdl5::Loss:        return "LOSS";
        case Wdl5::BlessedLoss: return "BLESSED_LOSS";
        case Wdl5::Draw:        return "DRAW";
        case Wdl5::CursedWin:   return "CURSED_WIN";
        case Wdl5::Win:         return "WIN";
        default:                return "FAILED";
    }
}

struct InitOptions {
    bool load_rule50 = true;       // Load optional .r50 / .nndec5 overlays if present in tables_dir
    bool allow_partial_5p = true;  // Succeed with 3p+4p even if external 5p table files are absent
};

struct TablebaseStats {
    unsigned largest_pieces = 0;        // Max N where ALL N-piece endgames are loaded (0, 2, 3, 4, or 5)
    size_t classes_3p = 0;              // Ready 3p classes (complete = 5)
    size_t classes_4p = 0;              // Ready 4p classes (complete = 30)
    size_t classes_5p = 0;              // Ready 5p classes (complete = 110)
    size_t classes_6p = 0;              // Ready dynamically loaded 6p classes
    size_t nn_classes = 0;              // Classes backed by .nndec neural decoders
    size_t rule50_overlays = 0;         // Loaded .r50 / .nndec5 overlays (complete 5p = 20)
    bool rule50_complete_5p = false;    // True when all 20 rule-50-diverging 5p classes have overlays
    size_t external_unbounded_bytes = 0;
    size_t external_rule50_bytes = 0;
};

class Tablebase {
public:
    Tablebase();
    ~Tablebase();

    Tablebase(const Tablebase&) = delete;
    Tablebase& operator=(const Tablebase&) = delete;

    // Initialize from a Syzygy-style tables directory (may be empty for built-in 3p+4p+small-5p).
    // Recognizes both flat layout (<dir>/*.nndec, *.syzbin, *.r50) and structured
    // subdirectories (<dir>/unbounded/, <dir>/rule50/).
    bool init(const std::string& tables_dir = "", const InitOptions& opts = {});
    void reset();

    // Exact 3-valued unbounded WDL (ignores 50-move rule). Thread-safe after init().
    Wdl probe_wdl_unbounded(const syz::Position& pos) const noexcept;

    // Exact 5-valued WDL (0=L, 1=BL, 2=D, 3=CW, 4=W).
    // Uses loaded Rule-50 overlays if enabled; otherwise maps unbounded {0,1,2} -> {0,2,4}.
    // Thread-safe after init().
    Wdl5 probe_wdl5(const syz::Position& pos) const noexcept;

    // Probe directly from standard bitboards (Fathom / chess engine convention).
    // Returns Wdl5::Failed if castling != 0, rule50 != 0, or material is unavailable.
    Wdl5 probe_bitboards(uint64_t white, uint64_t black,
                         uint64_t kings, uint64_t queens, uint64_t rooks,
                         uint64_t bishops, uint64_t knights, uint64_t pawns,
                         unsigned rule50, unsigned castling, unsigned ep,
                         bool white_to_move, bool use_rule50 = true) const noexcept;

    // Convenience FEN probe (returns Wdl5::Failed on invalid/illegal FEN or missing material).
    Wdl5 probe_fen(const std::string& fen, bool use_rule50 = true) const;

    unsigned largest_pieces() const noexcept;
    bool has_material(const std::string& mat) const;
    bool has_rule50_overlay(const std::string& mat) const;
    bool is_rule50_enabled() const noexcept;

    TablebaseStats stats() const;
    std::vector<std::string> loaded_materials() const;

    const syz::EndgameRegistry& registry() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace nadir

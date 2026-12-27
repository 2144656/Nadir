#include "oracle_fathom.hpp"
#include "../src/core/bits.hpp"

extern "C" {
#include "tbprobe.h"
}

#include <cstdio>
#include <cstdlib>

namespace syz {

FathomOracle::~FathomOracle() {
    free();
}

bool FathomOracle::init(const std::string& wdl_dir, WdlMode mode) {
    if (initialized_) free();
    mode_ = mode;
    if (!tb_init(wdl_dir.c_str())) {
        std::fprintf(stderr, "[FathomOracle] tb_init failed for path: %s\n", wdl_dir.c_str());
        return false;
    }
    largest_ = TB_LARGEST;
    if (largest_ < 3) {
        std::fprintf(stderr, "[FathomOracle] No Syzygy WDL tables found in: %s (TB_LARGEST=%u)\n",
                     wdl_dir.c_str(), largest_);
        tb_free();
        largest_ = 0;
        return false;
    }
    initialized_ = true;
    return true;
}

void FathomOracle::free() {
    if (initialized_) {
        tb_free();
        initialized_ = false;
        largest_ = 0;
    }
}

uint8_t FathomOracle::convert_raw_wdl(unsigned raw, WdlMode mode) noexcept {
    if (mode == WdlMode::UNBOUNDED) {
        if (raw == TB_WIN || raw == TB_CURSED_WIN) return WDL_WIN;
        if (raw == TB_LOSS || raw == TB_BLESSED_LOSS) return WDL_LOSS;
        return WDL_DRAW;
    } else {
        if (raw == TB_WIN) return WDL_WIN;
        if (raw == TB_LOSS) return WDL_LOSS;
        return WDL_DRAW; // TB_DRAW, TB_CURSED_WIN, TB_BLESSED_LOSS
    }
}

unsigned FathomOracle::probe_raw(const Position& pos) const {
    if (!initialized_) {
        std::fprintf(stderr, "[FathomOracle] FATAL: probe_raw called before init()\n");
        std::abort();
    }
    if (pos.n_pieces == 2) return TB_DRAW;
    if (pos.n_pieces > largest_) {
        std::fprintf(stderr, "[FathomOracle] FATAL: n_pieces=%u exceeds TB_LARGEST=%u (FEN=%s)\n",
                     pos.n_pieces, largest_, to_fen(pos).c_str());
        std::abort();
    }

    uint64_t color[2] = {0ULL, 0ULL};
    uint64_t type[7] = {};
    for (int i = 0; i < pos.n_pieces; ++i) {
        uint64_t b = bit(pos.sq[i]);
        color[piece_color(pos.piece[i])] |= b;
        type[piece_type(pos.piece[i])] |= b;
    }

    unsigned ep = (pos.ep_sq >= 0 && pos.ep_sq < 64) ? static_cast<unsigned>(pos.ep_sq) : 0u;
    unsigned r = tb_probe_wdl(
        color[WHITE],
        color[BLACK],
        type[PT_KING],
        type[PT_QUEEN],
        type[PT_ROOK],
        type[PT_BISHOP],
        type[PT_KNIGHT],
        type[PT_PAWN],
        0u, // rule50
        0u, // castling
        ep,
        pos.white_to_move);

    if (r == TB_RESULT_FAILED || r > TB_WIN) {
        uint64_t key = pack_position_key(pos);
        std::fprintf(stderr,
                     "[FathomOracle] FATAL probe failure: rf=%u (0x%x) FEN=\"%s\" key=0x%016llx\n",
                     r, r, to_fen(pos).c_str(), static_cast<unsigned long long>(key));
        std::abort();
    }
    return r;
}

uint8_t FathomOracle::probe_wdl(const Position& pos) const {
    return convert_raw_wdl(probe_raw(pos), mode_);
}

}  // namespace syz

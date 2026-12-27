#ifndef NADIR_FATHOM_COMPAT_H
#define NADIR_FATHOM_COMPAT_H

/*
 * Drop-in Fathom-compatible C WDL API for nadir.
 *
 * Exposes the standard Fathom WDL symbols (`TB_LARGEST`, `tb_init`, `tb_free`,
 * `tb_probe_wdl`, `tb_probe_root_wdl`) so chess engines and test harnesses can
 * benchmark or test nadir without code changes.
 *
 * Note: nadir is WDL-only (no .rtbz / DTZ tables). `tb_probe_wdl` and
 * `tb_probe_root_wdl` are fully supported; DTZ-only queries return failure.
 */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TB_MAX_MOVES                (192 + 1)
#define TB_MAX_PLY                  256

#define TB_LOSS                     0       /* LOSS */
#define TB_BLESSED_LOSS             1       /* LOSS but 50-move draw */
#define TB_DRAW                     2       /* DRAW */
#define TB_CURSED_WIN               3       /* WIN but 50-move draw */
#define TB_WIN                      4       /* WIN */

#define TB_PROMOTES_NONE            0
#define TB_PROMOTES_QUEEN           1
#define TB_PROMOTES_ROOK            2
#define TB_PROMOTES_BISHOP          3
#define TB_PROMOTES_KNIGHT          4

#define TB_RESULT_FAILED            0xFFFFFFFFu

/* Maximum piece count N for which all N-piece WDL tables are loaded. */
extern unsigned TB_LARGEST;

/*
 * Initialize nadir from a Syzygy-style tables directory.
 * Pass NULL or "" to use built-in 3p+4p decoders with zero external files.
 * Loads 50-move overlays automatically if present in `path` or `path/rule50`.
 */
bool tb_init(const char* path);

/* Initialize in unbounded (non-50-move) mode even if rule50 overlays exist. */
bool tb_init_unbounded(const char* path);

/* Free all loaded tablebase resources and reset TB_LARGEST to 0. */
void tb_free(void);

/*
 * Probe exact WDL from bitboards (identical signature & semantics to Fathom).
 * Returns one of {TB_LOSS, TB_BLESSED_LOSS, TB_DRAW, TB_CURSED_WIN, TB_WIN},
 * or TB_RESULT_FAILED if castling != 0, rule50 != 0, or table is unavailable.
 */
unsigned tb_probe_wdl(
    uint64_t white,
    uint64_t black,
    uint64_t kings,
    uint64_t queens,
    uint64_t rooks,
    uint64_t bishops,
    uint64_t knights,
    uint64_t pawns,
    unsigned rule50,
    unsigned castling,
    unsigned ep,
    bool     turn);

typedef uint16_t TbMove;

#define TB_MOVE_FROM(move)      (((move) >> 6) & 0x3Fu)
#define TB_MOVE_TO(move)        ((move) & 0x3Fu)
#define TB_MOVE_PROMOTES(move)  (((move) >> 12) & 0x7u)

struct TbRootMove {
    TbMove move;
    TbMove pv[TB_MAX_PLY];
    unsigned pvSize;
    int32_t tbScore, tbRank;
};

struct TbRootMoves {
    unsigned size;
    struct TbRootMove moves[TB_MAX_MOVES];
};

/*
 * Rank all legal root moves using WDL tables only (no DTZ required).
 * Returns non-zero on success, 0 if any child probe failed.
 */
int tb_probe_root_wdl(
    uint64_t white,
    uint64_t black,
    uint64_t kings,
    uint64_t queens,
    uint64_t rooks,
    uint64_t bishops,
    uint64_t knights,
    uint64_t pawns,
    unsigned rule50,
    unsigned castling,
    unsigned ep,
    bool     turn,
    bool     useRule50,
    struct TbRootMoves* results);

#ifdef __cplusplus
}
#endif

#endif /* NADIR_FATHOM_COMPAT_H */

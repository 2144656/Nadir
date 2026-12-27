#include "../../include/nadir/fathom_compat.h"
#include "../../include/nadir/tablebase.hpp"

#include "../core/bitboards.hpp"
#include "../core/bits.hpp"
#include "../core/canonical.hpp"
#include "../core/legality.hpp"
#include "../core/lookahead.hpp"

#include <algorithm>
#include <memory>
#include <mutex>

extern "C" {

unsigned TB_LARGEST = 0;

namespace {
std::mutex g_tb_mu;
std::unique_ptr<nadir::Tablebase> g_tb;

static inline TbMove make_tb_move(int from, int to, unsigned promo) noexcept {
    return static_cast<TbMove>((from << 6) | to | (promo << 12));
}

static inline int32_t wdl5_to_score(unsigned w5, bool use_rule50) noexcept {
    if (!use_rule50) {
        if (w5 >= TB_CURSED_WIN) return 20000;
        if (w5 <= TB_BLESSED_LOSS) return -20000;
        return 0;
    }
    switch (w5) {
        case TB_WIN:          return 20000;
        case TB_CURSED_WIN:   return 1;
        case TB_DRAW:         return 0;
        case TB_BLESSED_LOSS: return -1;
        case TB_LOSS:         return -20000;
        default:              return 0;
    }
}
}  // namespace

static bool tb_init_internal(const char* path, bool load_rule50) {
    std::lock_guard<std::mutex> lk(g_tb_mu);
    auto tb = std::make_unique<nadir::Tablebase>();
    nadir::InitOptions opts;
    opts.load_rule50 = load_rule50;
    opts.allow_partial_5p = true;
    if (!tb->init(path ? path : "", opts)) {
        g_tb.reset();
        TB_LARGEST = 0;
        return false;
    }
    TB_LARGEST = tb->largest_pieces();
    g_tb = std::move(tb);
    return true;
}

bool tb_init(const char* path) {
    return tb_init_internal(path, true);
}

bool tb_init_unbounded(const char* path) {
    return tb_init_internal(path, false);
}

void tb_free(void) {
    std::lock_guard<std::mutex> lk(g_tb_mu);
    g_tb.reset();
    TB_LARGEST = 0;
}

unsigned tb_probe_wdl(uint64_t white, uint64_t black,
                      uint64_t kings, uint64_t queens, uint64_t rooks,
                      uint64_t bishops, uint64_t knights, uint64_t pawns,
                      unsigned rule50, unsigned castling, unsigned ep, bool turn) {
    if (!g_tb || castling != 0u || rule50 != 0u) return TB_RESULT_FAILED;
    nadir::Wdl5 r = g_tb->probe_bitboards(
        white, black, kings, queens, rooks, bishops, knights, pawns,
        rule50, castling, ep, turn, g_tb->is_rule50_enabled());
    return (r == nadir::Wdl5::Failed) ? TB_RESULT_FAILED : static_cast<unsigned>(r);
}

int tb_probe_root_wdl(uint64_t white, uint64_t black,
                      uint64_t kings, uint64_t queens, uint64_t rooks,
                      uint64_t bishops, uint64_t knights, uint64_t pawns,
                      unsigned rule50, unsigned castling, unsigned ep,
                      bool turn, bool useRule50, struct TbRootMoves* results) {
    (void)rule50;
    if (!g_tb || !results || castling != 0u) return 0;
    results->size = 0;

    // Reconstruct Position from bitboards
    uint64_t occ = white | black;
    int n = syz::popcount64(occ);
    if (n < 2 || n > syz::MAX_PIECES) return 0;
    uint64_t wk = white & kings, bk = black & kings;
    if (syz::popcount64(wk) != 1 || syz::popcount64(bk) != 1) return 0;

    syz::Position pos{};
    pos.n_pieces = static_cast<uint8_t>(n);
    pos.white_to_move = turn;
    pos.ep_sq = (ep > 0 && ep < 64) ? static_cast<int8_t>(ep) : syz::NO_EP;
    pos.sq[0] = static_cast<uint8_t>(syz::ctz64(wk));
    pos.piece[0] = syz::make_piece(syz::WHITE, syz::PT_KING);
    pos.sq[1] = static_cast<uint8_t>(syz::ctz64(bk));
    pos.piece[1] = syz::make_piece(syz::BLACK, syz::PT_KING);
    int idx = 2;
    auto push_bb = [&](uint64_t bb, syz::Color c, syz::PieceType pt) {
        uint8_t pc = syz::make_piece(c, pt);
        while (bb) {
            pos.sq[idx] = static_cast<uint8_t>(syz::pop_lsb(bb));
            pos.piece[idx] = pc;
            ++idx;
        }
    };
    push_bb(white & queens,  syz::WHITE, syz::PT_QUEEN);
    push_bb(white & rooks,   syz::WHITE, syz::PT_ROOK);
    push_bb(white & bishops, syz::WHITE, syz::PT_BISHOP);
    push_bb(white & knights, syz::WHITE, syz::PT_KNIGHT);
    push_bb(white & pawns,   syz::WHITE, syz::PT_PAWN);
    push_bb(black & queens,  syz::BLACK, syz::PT_QUEEN);
    push_bb(black & rooks,   syz::BLACK, syz::PT_ROOK);
    push_bb(black & bishops, syz::BLACK, syz::PT_BISHOP);
    push_bb(black & knights, syz::BLACK, syz::PT_KNIGHT);
    push_bb(black & pawns,   syz::BLACK, syz::PT_PAWN);
    if (idx != n) return 0;

    const auto& bb = syz::BB();
    const syz::Color stm = pos.white_to_move ? syz::WHITE : syz::BLACK;
    const syz::Color opp = pos.white_to_move ? syz::BLACK : syz::WHITE;
    uint64_t friendly_occ = (stm == syz::WHITE) ? white : black;
    uint64_t enemy_occ = (stm == syz::WHITE) ? black : white;
    bool all_ok = true;

    auto add_move = [&](int from, int to, unsigned promo, const syz::Position& ch) {
        if (results->size >= TB_MAX_MOVES) return;
        nadir::Wdl5 cw = useRule50 && g_tb->is_rule50_enabled()
                                  ? g_tb->probe_wdl5(ch)
                                  : [&]() {
                                        auto u = g_tb->probe_wdl_unbounded(ch);
                                        return (u == nadir::Wdl::Failed)
                                                   ? nadir::Wdl5::Failed
                                                   : static_cast<nadir::Wdl5>(static_cast<uint8_t>(u) << 1);
                                    }();
        if (cw == nadir::Wdl5::Failed) {
            all_ok = false;
            return;
        }
        unsigned w5 = 4u - static_cast<unsigned>(cw);
        auto& rm = results->moves[results->size++];
        rm.move = make_tb_move(from, to, promo);
        rm.pv[0] = rm.move;
        rm.pvSize = 1;
        rm.tbScore = wdl5_to_score(w5, useRule50);
        rm.tbRank = static_cast<int32_t>(w5) * 1000;
    };

    static constexpr syz::PieceType kPromoPt[4] = {syz::PT_QUEEN, syz::PT_ROOK, syz::PT_BISHOP, syz::PT_KNIGHT};
    static constexpr unsigned kPromoCode[4] = {TB_PROMOTES_QUEEN, TB_PROMOTES_ROOK, TB_PROMOTES_BISHOP, TB_PROMOTES_KNIGHT};

    for (int i = 0; i < pos.n_pieces; ++i) {
        if (syz::piece_color(pos.piece[i]) != stm) continue;
        int from = pos.sq[i];
        syz::PieceType pt = syz::piece_type(pos.piece[i]);
        if (pt == syz::PT_PAWN) {
            int dir = (stm == syz::WHITE) ? 8 : -8;
            int promo_rank = (stm == syz::WHITE) ? 7 : 0;
            int start_rank = (stm == syz::WHITE) ? 1 : 6;
            int to1 = from + dir;
            if (to1 >= 0 && to1 < 64 && !(occ & syz::bit(to1))) {
                uint64_t cocc1 = (occ ^ syz::bit(from)) | syz::bit(to1);
                if (syz::sq_rank(to1) == promo_rank) {
                    for (int k = 0; k < 4; ++k) {
                        syz::Position ch = pos;
                        ch.sq[i] = static_cast<uint8_t>(to1);
                        ch.piece[i] = syz::make_piece(stm, kPromoPt[k]);
                        ch.white_to_move = !pos.white_to_move;
                        ch.ep_sq = syz::NO_EP;
                        if (syz::detail::king_safe_after_move(ch, stm, cocc1)) {
                            add_move(from, to1, kPromoCode[k], ch);
                        }
                    }
                } else {
                    syz::Position ch = pos;
                    ch.sq[i] = static_cast<uint8_t>(to1);
                    ch.white_to_move = !pos.white_to_move;
                    ch.ep_sq = syz::NO_EP;
                    if (syz::detail::king_safe_after_move(ch, stm, cocc1)) {
                        add_move(from, to1, TB_PROMOTES_NONE, ch);
                    }
                    if (syz::sq_rank(from) == start_rank) {
                        int to2 = from + 2 * dir;
                        if (!(occ & syz::bit(to2))) {
                            uint64_t cocc2 = (occ ^ syz::bit(from)) | syz::bit(to2);
                            syz::Position ch2 = pos;
                            ch2.sq[i] = static_cast<uint8_t>(to2);
                            ch2.white_to_move = !pos.white_to_move;
                            ch2.ep_sq = syz::NO_EP;
                            if (syz::detail::king_safe_after_move(ch2, stm, cocc2)) {
                                syz::detail::finalize_double_push_ep(ch2, static_cast<int8_t>(to1), cocc2);
                                add_move(from, to2, TB_PROMOTES_NONE, ch2);
                            }
                        }
                    }
                }
            }
            uint64_t caps = bb.pawn_att[stm][from] & enemy_occ;
            while (caps) {
                int to = syz::pop_lsb(caps);
                int cap_idx = -1;
                for (int k = 2; k < pos.n_pieces; ++k) if (pos.sq[k] == to) { cap_idx = k; break; }
                if (cap_idx < 0) continue;
                uint64_t cocc = occ ^ syz::bit(from);
                if (syz::sq_rank(to) == promo_rank) {
                    for (int p = 0; p < 4; ++p) {
                        syz::Position ch = pos;
                        ch.sq[i] = static_cast<uint8_t>(to);
                        ch.piece[i] = syz::make_piece(stm, kPromoPt[p]);
                        for (int k = cap_idx + 1; k < ch.n_pieces; ++k) { ch.sq[k-1] = ch.sq[k]; ch.piece[k-1] = ch.piece[k]; }
                        --ch.n_pieces; ch.white_to_move = !pos.white_to_move; ch.ep_sq = syz::NO_EP;
                        if (syz::detail::king_safe_after_move(ch, stm, cocc)) {
                            add_move(from, to, kPromoCode[p], ch);
                        }
                    }
                } else {
                    syz::Position ch = pos;
                    ch.sq[i] = static_cast<uint8_t>(to);
                    for (int k = cap_idx + 1; k < ch.n_pieces; ++k) { ch.sq[k-1] = ch.sq[k]; ch.piece[k-1] = ch.piece[k]; }
                    --ch.n_pieces; ch.white_to_move = !pos.white_to_move; ch.ep_sq = syz::NO_EP;
                    if (syz::detail::king_safe_after_move(ch, stm, cocc)) {
                        add_move(from, to, TB_PROMOTES_NONE, ch);
                    }
                }
            }
            if (pos.ep_sq >= 0 && pos.ep_sq < 64 && (bb.pawn_att[stm][from] & syz::bit(pos.ep_sq))) {
                int cap_sq = (stm == syz::WHITE) ? (pos.ep_sq - 8) : (pos.ep_sq + 8);
                int cap_idx = -1;
                for (int k = 2; k < pos.n_pieces; ++k)
                    if (pos.sq[k] == cap_sq && pos.piece[k] == syz::make_piece(opp, syz::PT_PAWN)) { cap_idx = k; break; }
                if (cap_idx >= 0) {
                    uint64_t cocc = (occ ^ syz::bit(from) ^ syz::bit(cap_sq)) | syz::bit(pos.ep_sq);
                    syz::Position ch = pos;
                    ch.sq[i] = static_cast<uint8_t>(pos.ep_sq);
                    for (int k = cap_idx + 1; k < ch.n_pieces; ++k) { ch.sq[k-1] = ch.sq[k]; ch.piece[k-1] = ch.piece[k]; }
                    --ch.n_pieces; ch.white_to_move = !pos.white_to_move; ch.ep_sq = syz::NO_EP;
                    if (syz::detail::king_safe_after_move(ch, stm, cocc)) {
                        add_move(from, pos.ep_sq, TB_PROMOTES_NONE, ch);
                    }
                }
            }
            continue;
        }
        uint64_t dests = bb.piece_attacks(pos.piece[i], from, occ) & ~friendly_occ;
        while (dests) {
            int to = syz::pop_lsb(dests);
            if (enemy_occ & syz::bit(to)) {
                int cap_idx = -1;
                for (int k = 2; k < pos.n_pieces; ++k) if (pos.sq[k] == to) { cap_idx = k; break; }
                if (cap_idx < 0) continue;
                uint64_t cocc = occ ^ syz::bit(from);
                syz::Position ch = pos;
                ch.sq[i] = static_cast<uint8_t>(to);
                for (int k = cap_idx + 1; k < ch.n_pieces; ++k) { ch.sq[k-1] = ch.sq[k]; ch.piece[k-1] = ch.piece[k]; }
                --ch.n_pieces; ch.white_to_move = !pos.white_to_move; ch.ep_sq = syz::NO_EP;
                if (syz::detail::king_safe_after_move(ch, stm, cocc)) {
                    add_move(from, to, TB_PROMOTES_NONE, ch);
                }
            } else {
                uint64_t cocc = (occ ^ syz::bit(from)) | syz::bit(to);
                syz::Position ch = pos;
                ch.sq[i] = static_cast<uint8_t>(to);
                ch.white_to_move = !pos.white_to_move;
                ch.ep_sq = syz::NO_EP;
                if (syz::detail::king_safe_after_move(ch, stm, cocc)) {
                    add_move(from, to, TB_PROMOTES_NONE, ch);
                }
            }
        }
    }

    if (!all_ok) return 0;
    std::stable_sort(results->moves, results->moves + results->size,
                     [](const TbRootMove& a, const TbRootMove& b) { return a.tbRank > b.tbRank; });
    return 1;
}

}  // extern "C"

#pragma once
// Piece-list-driven canonicalizer & generic geometric + tactical feature extractor.
// Driven solely by syz::MaterialClass + core bitboards & EndgameRegistry.

#include "../core/bitboards.hpp"
#include "../core/canonical.hpp"
#include "../core/legality.hpp"
#include "../core/lookahead.hpp"
#include "../core/registry.hpp"
#include "../core/types.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace gnn {

using namespace syz;

static constexpr int MAX_FEAT = 128;

struct FeatureSchema {
    MaterialClass mat;
    bool include_turn = false;
    bool has_pawns = false;
    bool feat_v2 = false;
    bool feat_fast = false; // O(1) static v2 (skips slow STM & OPP 1-ply motif destination loops!)
    int anchor_slot = 1;       // 1 = BK (pawnless), or first pawn slot (pawnful)
    int anchor_states = 10;    // 10 (pawnless triangle) or 24 (pawnful 6 ranks x 4 files)
    bool has_dup_anchor_pawn = false;
    int n_feat = 0;
    int total_V = 0;
    int sz[MAX_FEAT] = {};
    int off[MAX_FEAT] = {};
    std::string names[MAX_FEAT];

    void add(int size, const std::string& nm) {
        sz[n_feat] = size;
        off[n_feat] = total_V;
        names[n_feat] = nm;
        total_V += size;
        ++n_feat;
    }

    static FeatureSchema build(const MaterialClass& m, bool inc_turn = false, bool use_v2 = false, bool use_fast = false) {
        FeatureSchema sc;
        sc.mat = m;
        sc.include_turn = inc_turn;
        sc.has_pawns = m.has_pawns;
        sc.feat_v2 = use_v2 || use_fast;
        sc.feat_fast = use_fast;
        sc.anchor_slot = 1; // BK for pawnless
        sc.anchor_states = 10;
        if (m.has_pawns) {
            for (int i = 2; i < m.n_pieces; ++i) {
                if (piece_type(m.piece[i]) == PT_PAWN) {
                    sc.anchor_slot = i;
                    break;
                }
            }
            sc.anchor_states = 24; // ranks 1..6 (6) x files a..d (4)
            int dup_cnt = 0;
            for (int i = 2; i < m.n_pieces; ++i)
                if (m.piece[i] == m.piece[sc.anchor_slot]) ++dup_cnt;
            sc.has_dup_anchor_pawn = (dup_cnt > 1);
        }
        int n = m.n_pieces;
        int turn_mult = inc_turn ? 2 : 1;

        // 1. Anchor-relative squares for all non-anchor pieces (turn-conditioned in both_3val!)
        for (int i = 0; i < n; ++i) {
            if (i == sc.anchor_slot) continue;
            sc.add(sc.anchor_states * 64 * turn_mult, "anc_sq_" + std::to_string(i));
        }
        // 2. All pairwise relative vectors rel(sq[i], sq[j])
        for (int i = 0; i < n; ++i) {
            for (int j = i + 1; j < n; ++j) {
                sc.add(225, "rel_" + std::to_string(i) + "_" + std::to_string(j));
            }
        }
        // 3. King-distance triples for each non-king piece: d(wk,i) + 8*d(bk,i) + 64*d(wk,bk)
        for (int i = 2; i < n; ++i) {
            sc.add(512, "kd3_" + std::to_string(i));
        }
        // 4. Pawn-specific generic geometry (only if pawns exist)
        std::vector<int> pawn_slots;
        for (int i = 2; i < n; ++i) {
            if (piece_type(m.piece[i]) == PT_PAWN) {
                pawn_slots.push_back(i);
                sc.add(64, "psq_" + std::to_string(i));
                sc.add(9 * turn_mult, "prule_sq_" + std::to_string(i));
                sc.add(32, "pking_pr_" + std::to_string(i)); // dist(ownK, promo) + 8*blocked + 16*passed
            }
        }
        if (pawn_slots.size() >= 2) {
            sc.add(64, "prank_pair");
            sc.add(15 * turn_mult, "prace_diff");
        }
        // 5. Slider alignment & blockers vs every other piece (or enemy king + enemy non-king)
        for (int i = 2; i < n; ++i) {
            PieceType pt = piece_type(m.piece[i]);
            if (pt == PT_ROOK || pt == PT_BISHOP || pt == PT_QUEEN) {
                for (int j = 0; j < n; ++j) {
                    if (j == i) continue;
                    // 0=unaligned, 1..4=aligned type + blocker presence
                    sc.add(9, "line_" + std::to_string(i) + "_" + std::to_string(j));
                }
                // Slider cut-off comparisons vs both kings (3^4 = 81)
                sc.add(81, "cut_" + std::to_string(i));
            }
        }
        // 6. Generic per-piece tactical state & safe mobility (all non-king pieces)
        for (int i = 2; i < n; ++i) {
            sc.add(8 * turn_mult, "tact_" + std::to_string(i)); // atk + 2*def + 4*pin
            sc.add(9 * turn_mult, "mob_" + std::to_string(i));  // safe mobility 0..8
        }
        // 7. Global STM tactical summary (checks, cap_lb, ep_avail, + optional 1-ply safe checks/forks/skewers/traps)
        sc.add(8 * turn_mult, "chk_caplb_ep");    // in_check + 2*cap_lb_draw + 4*has_ep
        if (!sc.feat_fast) {
            sc.add(4 * turn_mult, "safe_chks");       // 0..3
            sc.add(3 * turn_mult, "safe_forks");      // 0..2
            sc.add(3 * turn_mult, "safe_skewpin");    // 0..2
            sc.add(3 * turn_mult, "safe_traps");      // 0..2
            sc.add(108 * turn_mult, "motif_combo");   // chk + 4*(fork + 3*(skew + 3*trap))
        }
        // 8. King-to-king & edge geometry
        sc.add(32 * turn_mult, "king_edge_dist"); // edge(wk)*8 + edge(bk)*2? -> edge_bk(4)*8 dist(wk,bk)
        sc.add(256, "k_opp_rel");                 // king relative + opp flag
        if (inc_turn) {
            sc.add(2, "stm");
        }
        if (sc.feat_v2) {
            // 9. Opponent 1-ply tactical threats (skipped in feat_fast for 8.7x faster O(1) feature extraction!)
            if (!sc.feat_fast) {
                sc.add(4 * turn_mult, "opp_safe_chks");
                sc.add(3 * turn_mult, "opp_safe_forks");
                sc.add(3 * turn_mult, "opp_safe_skewpin");
                sc.add(3 * turn_mult, "opp_safe_traps");
                sc.add(108 * turn_mult, "opp_motif_combo");
            }
            // 10. In-check evasion summary (when in_chk == 1: k_evasions, nonk_evasions, checker_def, hanging_nonk)
            sc.add(64 * turn_mult, "chk_evasion_info");
            // 11. Square color parity across all pieces (up to 5 pieces -> 32 states)
            sc.add(1 << std::min(n, 5), "sq_color_bits");
            // 12. Friendly non-king pair fortress coordination + 3-piece king-pair triangles
            for (int i = 2; i < n; ++i) {
                for (int j = i + 1; j < n; ++j) {
                    if (piece_color(m.piece[i]) == piece_color(m.piece[j])) {
                        sc.add(64, "fpair_coord_" + std::to_string(i) + "_" + std::to_string(j));
                        sc.add(512, "fpair_ktri_" + std::to_string(i) + "_" + std::to_string(j));
                    } else {
                        sc.add(512, "epair_ktri_" + std::to_string(i) + "_" + std::to_string(j));
                    }
                }
            }
            // 13. Enemy attacker vs friendly non-king pair forkability
            for (int e = 2; e < n; ++e) {
                for (int i = 2; i < n; ++i) {
                    if (piece_color(m.piece[i]) == piece_color(m.piece[e])) continue;
                    for (int j = i + 1; j < n; ++j) {
                        if (piece_color(m.piece[j]) == piece_color(m.piece[e])) continue;
                        sc.add(32 * turn_mult, "forkpair_" + std::to_string(e) + "_" + std::to_string(i) + "_" + std::to_string(j));
                    }
                }
            }
        }
        return sc;
    }
};

// Triangle lookup for pawnless BK canonicalization (a1-d1-d4)
static constexpr int8_t TRI_IDX[64] = {
    0, 1, 2, 3,-1,-1,-1,-1,
   -1, 4, 5, 6,-1,-1,-1,-1,
   -1,-1, 7, 8,-1,-1,-1,-1,
   -1,-1,-1, 9,-1,-1,-1,-1,
   -1,-1,-1,-1,-1,-1,-1,-1,
   -1,-1,-1,-1,-1,-1,-1,-1,
   -1,-1,-1,-1,-1,-1,-1,-1,
   -1,-1,-1,-1,-1,-1,-1,-1,
};

// Canonicalize arbitrary legal Position into our anchor frame and return (canon_pos, anchor_idx, key64).
// Direct O(1) D8 triangle mapping (pawnless) or file-mirror (pawnful) — 100% identical to full symmetry scan.
inline void canonicalize_for_nn(const FeatureSchema& sc, const Position& in,
                                Position& out, int& anchor_idx, uint64_t& key64) noexcept {
    Position p = in;
    bool type_ordered = true;
    for (int i = 0; i < p.n_pieces; ++i) {
        if (p.piece[i] != sc.mat.piece[i]) { type_ordered = false; break; }
    }
    if (!type_ordered) normalize_piece_order(p);

    if (!sc.has_pawns) {
        const uint8_t flip = static_cast<uint8_t>(((p.sq[1] & 4u) ? 7u : 0u) ^ ((p.sq[1] & 32u) ? 56u : 0u));
        for (int i = 0; i < p.n_pieces; ++i) p.sq[i] ^= flip;
        const int bx = p.sq[1] & 7, by = p.sq[1] >> 3;
        auto diag_transpose = [](Position& q) noexcept {
            for (int i = 0; i < q.n_pieces; ++i) q.sq[i] = static_cast<uint8_t>(((q.sq[i] & 7u) << 3) | (q.sq[i] >> 3));
            sort_identical_pieces(q);
        };
        if (bx < by) {
            diag_transpose(p);
            out = p;
        } else if (bx > by) {
            sort_identical_pieces(p);
            out = p;
        } else {
            // Diagonal tie: only 2 valid triangle symmetries (identity vs diagonal transpose)
            Position c0 = p;
            sort_identical_pieces(c0);
            Position c1 = p;
            diag_transpose(c1);
            bool c1_less = false;
            for (int i = 0; i < c0.n_pieces; ++i) {
                int idx = (i == 0) ? 1 : (i == 1 ? 0 : i);
                if (c1.sq[idx] != c0.sq[idx]) { c1_less = c1.sq[idx] < c0.sq[idx]; break; }
            }
            out = c1_less ? c1 : c0;
        }
        anchor_idx = TRI_IDX[out.sq[1]];
    } else if (!sc.has_dup_anchor_pawn) {
        // Fast O(1) pawnful canonicalization: unique leading pawn directly determines file-flip!
        if (p.sq[sc.anchor_slot] & 4u) {
            for (int i = 0; i < p.n_pieces; ++i) p.sq[i] ^= 7u;
            if (p.ep_sq >= 0 && p.ep_sq < 64) p.ep_sq ^= 7;
        }
        sort_identical_pieces(p);
        out = p;
        int psq = out.sq[sc.anchor_slot];
        anchor_idx = ((psq >> 3) - 1) * 4 + (psq & 7);
    } else {
        // Multi-pawn anchor: only file-flip (sq ^ 7) is valid, break ties deterministically
        if (type_ordered) sort_identical_pieces(p);
        Position c0 = p;
        Position c1 = p;
        for (int i = 0; i < c1.n_pieces; ++i) c1.sq[i] ^= 7u;
        if (c1.ep_sq >= 0 && c1.ep_sq < 64) c1.ep_sq ^= 7;
        sort_identical_pieces(c1);
        int cmp = compare_canonical_tuple(c1, c0, true);
        out = (cmp < 0) ? c1 : c0;
        int psq = out.sq[sc.anchor_slot];
        anchor_idx = ((psq >> 3) - 1) * 4 + (psq & 7);
    }

    // Compact unique key: anchor_idx + non-anchor squares (6 bits each) + turn + ep_file
    uint64_t k = static_cast<uint64_t>(anchor_idx);
    int shift = 5;
    for (int i = 0; i < out.n_pieces; ++i) {
        if (i == sc.anchor_slot) continue;
        k |= static_cast<uint64_t>(out.sq[i] & 63u) << shift;
        shift += 6;
    }
    if (sc.include_turn) {
        k |= static_cast<uint64_t>(out.white_to_move ? 1u : 0u) << shift;
        shift += 1;
    }
    if (sc.has_pawns) {
        uint64_t ep = (out.ep_sq >= 0 && out.ep_sq < 64) ? static_cast<uint64_t>(out.ep_sq & 7) : 8ULL;
        k |= ep << shift;
    }
    key64 = k;
}

// Zero-allocation direct sub-endgame dispatch cache (eliminates ~138ns/cap std::string + hash lookup!).
struct SubDecoderCache {
    struct Slot {
        uint32_t sig = 0;
        const EndgameRegistry::Entry* entry = nullptr;
        bool flip = false;
        bool use_fathom = false;
    };
    Slot slots[64] = {};
    int count = 0;

    static inline uint32_t mat_sig(const Position& p) noexcept {
        uint32_t s = static_cast<uint32_t>(p.n_pieces) << 24;
        for (int i = 2; i < p.n_pieces; ++i)
            s |= static_cast<uint32_t>(p.piece[i] & 0xFu) << (4 * (i - 2));
        return s;
    }

    void add_pos(Position ch, const EndgameRegistry& reg) {
        normalize_piece_order(ch);
        if (ch.n_pieces <= 2) return;
        uint32_t sig = mat_sig(ch);
        for (int i = 0; i < count; ++i) if (slots[i].sig == sig) return;
        if (count >= 64) return;
        std::string mat = MaterialClass::material_string_of(ch);
        if (const auto* e = reg.find(mat)) {
            slots[count++] = {sig, e, false, false};
        } else if (const auto* ed = reg.find(MaterialClass::color_dual_name(mat))) {
            slots[count++] = {sig, ed, true, false};
        } else {
            slots[count++] = {sig, nullptr, false, true};
        }
    }

    static SubDecoderCache build(const MaterialClass& mc, const EndgameRegistry& reg) {
        SubDecoderCache c;
        Position base{};
        base.n_pieces = mc.n_pieces;
        for (int i = 0; i < mc.n_pieces; ++i) {
            base.piece[i] = mc.piece[i];
            base.sq[i] = static_cast<uint8_t>(i);
        }
        for (int i = 2; i < mc.n_pieces; ++i) {
            Position ch = base;
            for (int k = i + 1; k < ch.n_pieces; ++k) { ch.piece[k-1] = ch.piece[k]; ch.sq[k-1] = ch.sq[k]; }
            --ch.n_pieces;
            c.add_pos(ch, reg);
        }
        static constexpr PieceType kP[4] = {PT_QUEEN, PT_ROOK, PT_BISHOP, PT_KNIGHT};
        for (int i = 2; i < mc.n_pieces; ++i) {
            if (piece_type(mc.piece[i]) != PT_PAWN) continue;
            Color pc = piece_color(mc.piece[i]);
            for (PieceType pt : kP) {
                Position ch = base;
                ch.piece[i] = make_piece(pc, pt);
                c.add_pos(ch, reg);
                for (int j = 2; j < mc.n_pieces; ++j) {
                    if (piece_color(mc.piece[j]) == pc) continue;
                    Position ch2 = ch;
                    for (int k = j + 1; k < ch2.n_pieces; ++k) { ch2.piece[k-1] = ch2.piece[k]; ch2.sq[k-1] = ch2.sq[k]; }
                    --ch2.n_pieces;
                    c.add_pos(ch2, reg);
                }
            }
        }
        return c;
    }

    using FallbackFn = uint8_t (*)(const void* ctx, const Position& pos);

    inline uint8_t eval(const Position& child, const EndgameRegistry& reg,
                        FallbackFn fallback_fn = nullptr,
                        const void* fallback_ctx = nullptr) const noexcept {
        if (child.n_pieces <= 2) return WDL_DRAW;
        const uint32_t sig = mat_sig(child);
        for (int i = 0; i < count; ++i) {
            if (slots[i].sig == sig) {
                if (slots[i].entry) {
                    if (!slots[i].flip) return EndgameRegistry::eval_direct(*slots[i].entry, child);
                    Position d = flip_color_dual(child);
                    return EndgameRegistry::eval_direct(*slots[i].entry, d);
                }
                if (fallback_fn) return fallback_fn(fallback_ctx, child);
                break;
            }
        }
        return reg.eval_subposition(child);
    }
};

// Subposition evaluator: uses zero-allocation SubDecoderCache when provided, else EndgameRegistry.
inline uint8_t eval_sub_any(const Position& child, const EndgameRegistry& reg,
                            SubDecoderCache::FallbackFn fallback_fn = nullptr,
                            const void* fallback_ctx = nullptr,
                            const SubDecoderCache* sub_cache = nullptr) noexcept {
    if (sub_cache) return sub_cache->eval(child, reg, fallback_fn, fallback_ctx);
    if (!fallback_fn || child.n_pieces <= 4) return reg.eval_subposition(child);
    std::string mat = MaterialClass::material_string_of(child);
    if (reg.is_ready(mat)) return reg.eval_subposition(child);
    return fallback_fn(fallback_ctx, child);
}

// Fast exact capture/promotion/EP lower bound via EndgameRegistry (+ optional SubDecoderCache).
// Checks captures/promotions first and stops quiet legality scan on the VERY FIRST legal quiet move!
template <bool Pawnless>
inline uint8_t eval_boundaries_and_caps(const Position& pos, const EndgameRegistry& reg,
                                        bool& cap_lb_draw,
                                        const SubDecoderCache* sub_cache = nullptr,
                                        SubDecoderCache::FallbackFn fallback_fn = nullptr,
                                        const void* fallback_ctx = nullptr) noexcept {
    const auto& bb = BB();
    const Color stm = pos.white_to_move ? WHITE : BLACK;
    const Color opp = pos.white_to_move ? BLACK : WHITE;

    uint64_t occ = 0ULL, friendly_occ = 0ULL, enemy_occ = 0ULL;
    for (int i = 0; i < pos.n_pieces; ++i) {
        uint64_t b = bit(pos.sq[i]);
        occ |= b;
        if (piece_color(pos.piece[i]) == stm) friendly_occ |= b;
        else enemy_occ |= b;
    }

    uint8_t best_cap = WDL_LOSS;
    bool has_cap = false;

    // 1. Check captures, promotions, and EP only (typically 0-3 moves!)
    for (int idx = 0; idx < pos.n_pieces; ++idx) {
        if (piece_color(pos.piece[idx]) != stm) continue;
        const int from_sq = pos.sq[idx];
        const PieceType pt = piece_type(pos.piece[idx]);

        if constexpr (!Pawnless) {
            if (pt == PT_PAWN) {
                const int dir = (stm == WHITE) ? 8 : -8;
                const int promo_rank = (stm == WHITE) ? 7 : 0;
                const int to_one = from_sq + dir;
                if (to_one >= 0 && to_one < 64 && !(occ & bit(to_one)) && sq_rank(to_one) == promo_rank) {
                    uint64_t child_occ = (occ ^ bit(from_sq)) | bit(to_one);
                    static constexpr PieceType kPromos[4] = {PT_QUEEN, PT_ROOK, PT_BISHOP, PT_KNIGHT};
                    for (PieceType ppt : kPromos) {
                        Position ch = pos;
                        ch.sq[idx] = static_cast<uint8_t>(to_one);
                        ch.piece[idx] = make_piece(stm, ppt);
                        ch.white_to_move = !pos.white_to_move;
                        ch.ep_sq = NO_EP;
                        if (detail::king_safe_after_move(ch, stm, child_occ)) {
                            normalize_piece_order(ch);
                            has_cap = true;
                            uint8_t w = static_cast<uint8_t>(2u - eval_sub_any(ch, reg, fallback_fn, fallback_ctx, sub_cache));
                            if (w == WDL_WIN) { cap_lb_draw = false; return WDL_WIN; }
                            if (w > best_cap) best_cap = w;
                        }
                    }
                }
                uint64_t caps = bb.pawn_att[stm][from_sq] & enemy_occ;
                while (caps) {
                    int to_sq = pop_lsb(caps);
                    int cap_idx = -1;
                    for (int k = 2; k < pos.n_pieces; ++k) if (pos.sq[k] == to_sq) { cap_idx = k; break; }
                    if (cap_idx < 0) continue;
                    uint64_t child_occ = occ ^ bit(from_sq);
                    if (sq_rank(to_sq) == promo_rank) {
                        static constexpr PieceType kPromos[4] = {PT_QUEEN, PT_ROOK, PT_BISHOP, PT_KNIGHT};
                        for (PieceType ppt : kPromos) {
                            Position ch = pos;
                            ch.sq[idx] = static_cast<uint8_t>(to_sq);
                            ch.piece[idx] = make_piece(stm, ppt);
                            for (int k = cap_idx + 1; k < ch.n_pieces; ++k) { ch.sq[k-1] = ch.sq[k]; ch.piece[k-1] = ch.piece[k]; }
                            --ch.n_pieces; ch.white_to_move = !pos.white_to_move; ch.ep_sq = NO_EP;
                            if (detail::king_safe_after_move(ch, stm, child_occ)) {
                                normalize_piece_order(ch);
                                has_cap = true;
                                uint8_t w = static_cast<uint8_t>(2u - eval_sub_any(ch, reg, fallback_fn, fallback_ctx, sub_cache));
                                if (w == WDL_WIN) { cap_lb_draw = false; return WDL_WIN; }
                                if (w > best_cap) best_cap = w;
                            }
                        }
                    } else {
                        Position ch = pos;
                        ch.sq[idx] = static_cast<uint8_t>(to_sq);
                        for (int k = cap_idx + 1; k < ch.n_pieces; ++k) { ch.sq[k-1] = ch.sq[k]; ch.piece[k-1] = ch.piece[k]; }
                        --ch.n_pieces; ch.white_to_move = !pos.white_to_move; ch.ep_sq = NO_EP;
                        if (detail::king_safe_after_move(ch, stm, child_occ)) {
                            normalize_piece_order(ch);
                            has_cap = true;
                            uint8_t w = static_cast<uint8_t>(2u - eval_sub_any(ch, reg, fallback_fn, fallback_ctx, sub_cache));
                            if (w == WDL_WIN) { cap_lb_draw = false; return WDL_WIN; }
                            if (w > best_cap) best_cap = w;
                        }
                    }
                }
                if (pos.ep_sq >= 0 && pos.ep_sq < 64 && (bb.pawn_att[stm][from_sq] & bit(pos.ep_sq))) {
                    int cap_sq = (stm == WHITE) ? (pos.ep_sq - 8) : (pos.ep_sq + 8);
                    int cap_idx = -1;
                    for (int k = 2; k < pos.n_pieces; ++k) if (pos.sq[k] == cap_sq && pos.piece[k] == make_piece(opp, PT_PAWN)) { cap_idx = k; break; }
                    if (cap_idx >= 0) {
                        uint64_t child_occ = (occ ^ bit(from_sq) ^ bit(cap_sq)) | bit(pos.ep_sq);
                        Position ch = pos;
                        ch.sq[idx] = static_cast<uint8_t>(pos.ep_sq);
                        for (int k = cap_idx + 1; k < ch.n_pieces; ++k) { ch.sq[k-1] = ch.sq[k]; ch.piece[k-1] = ch.piece[k]; }
                        --ch.n_pieces; ch.white_to_move = !pos.white_to_move; ch.ep_sq = NO_EP;
                        if (detail::king_safe_after_move(ch, stm, child_occ)) {
                            normalize_piece_order(ch);
                            has_cap = true;
                            uint8_t w = static_cast<uint8_t>(2u - eval_sub_any(ch, reg, fallback_fn, fallback_ctx, sub_cache));
                            if (w == WDL_WIN) { cap_lb_draw = false; return WDL_WIN; }
                            if (w > best_cap) best_cap = w;
                        }
                    }
                }
                continue;
            }
        }

        uint64_t caps = bb.piece_attacks(pos.piece[idx], from_sq, occ) & enemy_occ;
        while (caps) {
            int to_sq = pop_lsb(caps);
            int cap_idx = -1;
            for (int k = 2; k < pos.n_pieces; ++k) if (pos.sq[k] == to_sq) { cap_idx = k; break; }
            if (cap_idx < 0) continue; // king square (illegal)
            uint64_t child_occ = (occ ^ bit(from_sq)) | bit(to_sq);
            Position ch = pos;
            ch.sq[idx] = static_cast<uint8_t>(to_sq);
            for (int k = cap_idx + 1; k < ch.n_pieces; ++k) { ch.sq[k-1] = ch.sq[k]; ch.piece[k-1] = ch.piece[k]; }
            --ch.n_pieces; ch.white_to_move = !pos.white_to_move; ch.ep_sq = NO_EP;
            if (detail::king_safe_after_move(ch, stm, child_occ)) {
                normalize_piece_order(ch);
                has_cap = true;
                uint8_t w = static_cast<uint8_t>(2u - eval_sub_any(ch, reg, fallback_fn, fallback_ctx, sub_cache));
                if (w == WDL_WIN) { cap_lb_draw = false; return WDL_WIN; }
                if (w > best_cap) best_cap = w;
            }
        }
    }

    // 2. Fast check for ANY legal quiet move (exits on very first legal quiet move!)
    bool has_quiet = false;
    const int ksq = (stm == WHITE) ? pos.sq[0] : pos.sq[1];
    for (int idx = 0; idx < pos.n_pieces && !has_quiet; ++idx) {
        if (piece_color(pos.piece[idx]) != stm) continue;
        const int from_sq = pos.sq[idx];
        const PieceType pt = piece_type(pos.piece[idx]);
        uint64_t quiets = 0ULL;
        if constexpr (!Pawnless) {
            if (pt == PT_PAWN) {
                const int dir = (stm == WHITE) ? 8 : -8;
                const int promo_rank = (stm == WHITE) ? 7 : 0;
                const int to_one = from_sq + dir;
                if (to_one >= 0 && to_one < 64 && !(occ & bit(to_one)) && sq_rank(to_one) != promo_rank) {
                    quiets = bit(to_one);
                    const int start_rank = (stm == WHITE) ? 1 : 6;
                    if (sq_rank(from_sq) == start_rank && !(occ & bit(from_sq + 2 * dir)))
                        quiets |= bit(from_sq + 2 * dir);
                }
            } else {
                quiets = bb.piece_attacks(pos.piece[idx], from_sq, occ) & ~occ;
            }
        } else {
            quiets = bb.piece_attacks(pos.piece[idx], from_sq, occ) & ~occ;
        }
        while (quiets) {
            int to_sq = pop_lsb(quiets);
            uint64_t child_occ = (occ ^ bit(from_sq)) | bit(to_sq);
            int chk_k = (pt == PT_KING) ? to_sq : ksq;
            if (!bb.is_attacked_by(pos, chk_k, opp, child_occ)) {
                has_quiet = true;
                break;
            }
        }
    }

    if (!has_quiet) {
        cap_lb_draw = false;
        if (has_cap) return best_cap;
        return bb.is_attacked_by(pos, ksq, opp, occ) ? WDL_LOSS : WDL_DRAW;
    }
    cap_lb_draw = (best_cap == WDL_DRAW);
    return WDL_ABSTAIN;
}

static inline int rel_vec(int a, int b) noexcept {
    return ((a & 7) - (b & 7) + 7) + 15 * ((a >> 3) - (b >> 3) + 7);
}
static inline int edge_dist(int s) noexcept {
    int x = s & 7, y = s >> 3;
    int dx = x < 4 ? x : 7 - x;
    int dy = y < 4 ? y : 7 - y;
    return dx < dy ? dx : dy;
}
static inline int cmp3_val(int a, int b) noexcept { return (a > b) - (a < b) + 1; }
static inline int cap_val(int x, int hi) noexcept { return x > hi ? hi : x; }

// Extract exact feature indices (already offset-added, 0..total_V-1) for a canonicalized Position.
inline void extract_features(const FeatureSchema& sc, const Position& p,
                             int anchor_idx, bool cap_lb_draw, uint16_t* out_f) noexcept {
    const auto& bb = BB();
    const int n = p.n_pieces;
    const Color stm = p.white_to_move ? WHITE : BLACK;
    const Color opp = p.white_to_move ? BLACK : WHITE;
    const int turn_bit = sc.include_turn ? (p.white_to_move ? 1 : 0) : 0;

    uint64_t occ = 0ULL, w_occ = 0ULL, b_occ = 0ULL;
    uint64_t att_by[2] = {0ULL, 0ULL};
    uint64_t p_att[MAX_PIECES] = {};
    for (int i = 0; i < n; ++i) {
        uint64_t b = bit(p.sq[i]);
        occ |= b;
        if (is_white_piece(p.piece[i])) w_occ |= b; else b_occ |= b;
    }
    for (int i = 0; i < n; ++i) {
        p_att[i] = bb.piece_attacks(p.piece[i], p.sq[i], occ);
        att_by[piece_color(p.piece[i])] |= p_att[i];
    }

    int k = 0;
    auto push = [&](int v) noexcept {
        out_f[k] = static_cast<uint16_t>(sc.off[k] + v);
        ++k;
    };

    // 1. Anchor-relative squares (turn-conditioned when include_turn=true)
    const int anc_turn_off = turn_bit * sc.anchor_states * 64;
    for (int i = 0; i < n; ++i) {
        if (i == sc.anchor_slot) continue;
        push(anc_turn_off + anchor_idx * 64 + p.sq[i]);
    }
    // 2. Pairwise relative vectors
    for (int i = 0; i < n; ++i) {
        for (int j = i + 1; j < n; ++j) {
            push(rel_vec(p.sq[i], p.sq[j]));
        }
    }
    // 3. King-distance triples
    int wk = p.sq[0], bk = p.sq[1];
    int dwb = bb.chebyshev[wk][bk];
    for (int i = 2; i < n; ++i) {
        int s = p.sq[i];
        push(bb.chebyshev[wk][s] + 8 * bb.chebyshev[bk][s] + 64 * dwb);
    }
    // 4. Pawn features (with passed-pawn indicator!)
    int p_slots[4], np = 0;
    for (int i = 2; i < n; ++i) {
        if (piece_type(p.piece[i]) == PT_PAWN) {
            p_slots[np++] = i;
            int s = p.sq[i];
            Color pc = piece_color(p.piece[i]);
            int r = s >> 3, f = s & 7;
            int promo_sq = (pc == WHITE) ? (56 + f) : f;
            int steps = (pc == WHITE) ? (7 - r) : r;
            if ((pc == WHITE && r == 1) || (pc == BLACK && r == 6)) --steps; // double push
            int opp_k = (pc == WHITE) ? bk : wk;
            int own_k = (pc == WHITE) ? wk : bk;
            int delta = static_cast<int>(bb.chebyshev[opp_k][promo_sq]) - steps;
            if (delta < -4) delta = -4;
            if (delta > 4) delta = 4;
            int front_sq = (pc == WHITE) ? (s + 8) : (s - 8);
            int blocked = (occ & bit(front_sq)) ? 1 : 0;
            // Passed pawn: no enemy pawn strictly ahead on files [f-1, f, f+1]
            int passed = 1;
            for (int j = 2; j < n; ++j) {
                if (piece_type(p.piece[j]) == PT_PAWN && piece_color(p.piece[j]) != pc) {
                    int ef = p.sq[j] & 7, er = p.sq[j] >> 3;
                    if (std::abs(ef - f) <= 1 && ((pc == WHITE && er > r) || (pc == BLACK && er < r))) {
                        passed = 0; break;
                    }
                }
            }
            push(s);
            push((delta + 4) + 9 * turn_bit);
            push(bb.chebyshev[own_k][promo_sq] + 8 * blocked + 16 * passed);
        }
    }
    if (np >= 2) {
        int r0 = p.sq[p_slots[0]] >> 3;
        int r1 = p.sq[p_slots[1]] >> 3;
        int d0 = is_white_piece(p.piece[p_slots[0]]) ? (7 - r0) : r0;
        int d1 = is_white_piece(p.piece[p_slots[1]]) ? (7 - r1) : r1;
        int diff = d0 - d1 + 7; // 0..14
        if (diff < 0) diff = 0;
        if (diff > 14) diff = 14;
        push(r0 * 8 + r1);
        push(diff + 15 * turn_bit);
    }
    // 5. Slider alignments & cut-off comparisons
    for (int i = 2; i < n; ++i) {
        PieceType pt = piece_type(p.piece[i]);
        if (pt == PT_ROOK || pt == PT_BISHOP || pt == PT_QUEEN) {
            int s = p.sq[i];
            for (int j = 0; j < n; ++j) {
                if (j == i) continue;
                int t = p.sq[j];
                int al = 0;
                if ((pt == PT_ROOK || pt == PT_QUEEN) && bb.is_orth(s, t)) al = 1 + (sq_rank(s) == sq_rank(t));
                else if ((pt == PT_BISHOP || pt == PT_QUEEN) && bb.is_diag(s, t)) al = 3 + ((sq_file(s) - sq_rank(s)) == (sq_file(t) - sq_rank(t)));
                if (!al) {
                    push(0);
                } else {
                    int blk = (bb.between[s][t] & occ) ? 1 : 0;
                    push(al + 4 * blk); // 1..8
                }
            }
            int cut = cmp3_val(s & 7, wk & 7) + 3 * (cmp3_val(s >> 3, wk >> 3) +
                      3 * (cmp3_val(s & 7, bk & 7) + 3 * cmp3_val(s >> 3, bk >> 3)));
            push(cut);
        }
    }
    // 6. Per-piece attacked/defended/pinned & safe mobility (precompute own_other[i] once!)
    uint64_t own_other_arr[MAX_PIECES] = {};
    for (int i = 2; i < n; ++i) {
        Color pc = piece_color(p.piece[i]);
        uint64_t oo = 0ULL;
        for (int j = 0; j < n; ++j) if (j != i && piece_color(p.piece[j]) == pc) oo |= p_att[j];
        own_other_arr[i] = oo;
    }
    for (int i = 2; i < n; ++i) {
        int s = p.sq[i];
        Color pc = piece_color(p.piece[i]);
        Color ec = (pc == WHITE) ? BLACK : WHITE;
        uint64_t sb = bit(s);
        int is_atk = (att_by[ec] & sb) ? 1 : 0;
        int is_def = (own_other_arr[i] & sb) ? 1 : 0;
        // simple pin check to own king (check O(1) between mask before magic bitboard!)
        int own_k = (pc == WHITE) ? wk : bk;
        int pinned = 0;
        if (bb.line[own_k][s]) {
            uint64_t occ_no_s = occ ^ sb;
            for (int j = 2; j < n; ++j) {
                if (piece_color(p.piece[j]) != ec) continue;
                PieceType ept = piece_type(p.piece[j]);
                if ((ept == PT_ROOK || ept == PT_BISHOP || ept == PT_QUEEN) &&
                    (bb.between[own_k][p.sq[j]] & sb) &&
                    (bb.piece_attacks(p.piece[j], p.sq[j], occ_no_s) & bit(own_k))) {
                    pinned = 1;
                    break;
                }
            }
        }
        push((is_atk + 2 * is_def + 4 * pinned) + 8 * turn_bit);

        // Safe non-capturing mobility
        uint64_t mob = 0ULL;
        if (piece_type(p.piece[i]) == PT_PAWN) {
            int front = (pc == WHITE) ? (s + 8) : (s - 8);
            if (front >= 0 && front < 64 && !(occ & bit(front))) mob |= bit(front);
            mob |= (bb.pawn_att[pc][s] & ((ec == WHITE) ? w_occ : b_occ));
        } else {
            mob = p_att[i] & ~occ;
        }
        // squares not attacked by enemy (or defended by own other piece if enemy attack is only non-king? Keep simple: ~att_by[ec] | own_other_att)
        // More accurately for trap detection: squares where enemy doesn't attack OR if piece is minor/rook, ~att_by[ec]
        uint64_t safe_mob = mob & ~att_by[ec];
        int sm = cap_val(popcount64(safe_mob), 8);
        push(sm + 9 * turn_bit);
    }

    // 7. STM 1-ply tactical motifs (generic across all pieces!)
    const int stm_k = (stm == WHITE) ? wk : bk;
    const int opp_k = (stm == WHITE) ? bk : wk;
    const int in_chk = (att_by[opp] & bit(stm_k)) ? 1 : 0;
    const uint64_t stm_occ = (stm == WHITE) ? w_occ : b_occ;
    const uint64_t opp_occ = (stm == WHITE) ? b_occ : w_occ;

    const int has_ep = (p.ep_sq >= 0 && p.ep_sq < 64) ? 1 : 0;
    push((in_chk + 2 * (cap_lb_draw ? 1 : 0) + 4 * has_ep) + 8 * turn_bit);

    if (!sc.feat_fast) {
        int safe_chks = 0, safe_forks = 0, safe_skewpin = 0, safe_traps = 0;
        uint64_t opp_nonking = opp_occ & ~bit(opp_k);

        if (!in_chk) {
            for (int i = 2; i < n; ++i) {
                if (piece_color(p.piece[i]) != stm) continue;
                PieceType pt = piece_type(p.piece[i]);
                if (pt == PT_PAWN) continue; // pawn pushes/captures handled separately
                int from = p.sq[i];
                uint64_t occ_no_i = occ ^ bit(from);
                uint64_t own_other = 0ULL;
                for (int j = 0; j < n; ++j) if (j != i && piece_color(p.piece[j]) == stm) own_other |= p_att[j];
                uint64_t opp_k_att = bb.king[opp_k];
                uint64_t opp_nonk_att = 0ULL;
                for (int j = 2; j < n; ++j) if (piece_color(p.piece[j]) == opp) opp_nonk_att |= p_att[j];
                uint64_t dests = p_att[i] & ~occ & ~opp_nonk_att & ~(opp_k_att & ~own_other);
                bool is_slider = (pt == PT_ROOK || pt == PT_BISHOP || pt == PT_QUEEN);

                while (dests) {
                    int to = pop_lsb(dests);
                    uint64_t occ2 = occ_no_i | bit(to);
                    uint64_t att2 = bb.piece_attacks(p.piece[i], to, occ2);
                    bool chk = (att2 & bit(opp_k)) != 0ULL;
                    uint64_t hit_nk = att2 & opp_nonking;
                    int nhit = popcount64(hit_nk);
                    if (chk) safe_chks++;
                    if ((chk && nhit >= 1) || nhit >= 2) safe_forks++;

                    if (is_slider && opp_nonking) {
                        uint64_t tmp = opp_nonking;
                        while (tmp) {
                            int esq = pop_lsb(tmp);
                            if (bb.aligned(to, opp_k, esq)) {
                                bool ok_dir = (pt == PT_QUEEN) ||
                                              (pt == PT_ROOK && bb.is_orth(to, opp_k)) ||
                                              (pt == PT_BISHOP && bb.is_diag(to, opp_k));
                                if (ok_dir) {
                                    if ((chk && (bb.between[to][esq] & bit(opp_k)) && !(bb.between[opp_k][esq] & occ2)) ||
                                        ((hit_nk & bit(esq)) && (bb.between[to][opp_k] & bit(esq)) && !(bb.between[esq][opp_k] & occ2))) {
                                        safe_skewpin++;
                                    }
                                }
                            }
                        }
                    }
                    if (hit_nk && !chk) {
                        uint64_t tmp = hit_nk;
                        while (tmp) {
                            int esq = pop_lsb(tmp);
                            if (bb.king[opp_k] & bit(esq)) continue;
                            int eidx = -1;
                            for (int j = 2; j < n; ++j) if (p.sq[j] == esq) { eidx = j; break; }
                            if (eidx >= 0 && piece_type(p.piece[eidx]) != PT_PAWN) {
                                uint64_t emob = bb.piece_attacks(p.piece[eidx], esq, occ2) & ~opp_occ;
                                uint64_t unsafe_e = (att2 & ~opp_k_att) | (bb.king[stm_k] & ~opp_k_att);
                                if (own_other & bit(to)) unsafe_e |= bit(to);
                                if ((emob & ~unsafe_e) == 0ULL) safe_traps++;
                            }
                        }
                    }
                }
            }
        }
        int sc_c = cap_val(safe_chks, 3);
        int sf_c = cap_val(safe_forks, 2);
        int ss_c = cap_val(safe_skewpin, 2);
        int st_c = cap_val(safe_traps, 2);
        push(sc_c + 4 * turn_bit);
        push(sf_c + 3 * turn_bit);
        push(ss_c + 3 * turn_bit);
        push(st_c + 3 * turn_bit);
        push((sc_c + 4 * (sf_c + 3 * (ss_c + 3 * st_c))) + 108 * turn_bit);
    }

    // 8. King geometry
    push((edge_dist(bk) * 8 + dwb) + 32 * turn_bit);
    int krel = rel_vec(wk, bk); // 0..224
    push(krel < 256 ? krel : 255);
    if (sc.include_turn) push(turn_bit);

    if (sc.feat_v2) {
        // 9. Opponent 1-ply tactical threats (skipped in feat_fast!)
        if (!sc.feat_fast) {
            int osc = 0, osf = 0, oss = 0, ost = 0;
            uint64_t stm_nonking = stm_occ & ~bit(stm_k);
            for (int i = 2; i < n; ++i) {
                if (piece_color(p.piece[i]) != opp) continue;
                PieceType pt = piece_type(p.piece[i]);
                if (pt == PT_PAWN) continue;
                int from = p.sq[i];
                uint64_t occ_no_i = occ ^ bit(from);
                uint64_t opp_other = 0ULL;
                for (int j = 0; j < n; ++j) if (j != i && piece_color(p.piece[j]) == opp) opp_other |= p_att[j];
                uint64_t stm_k_att = bb.king[stm_k];
                uint64_t stm_nonk_att = 0ULL;
                for (int j = 2; j < n; ++j) if (piece_color(p.piece[j]) == stm) stm_nonk_att |= p_att[j];
                uint64_t dests = p_att[i] & ~occ & ~stm_nonk_att & ~(stm_k_att & ~opp_other);
                bool is_slider = (pt == PT_ROOK || pt == PT_BISHOP || pt == PT_QUEEN);
                while (dests) {
                    int to = pop_lsb(dests);
                    uint64_t occ2 = occ_no_i | bit(to);
                    uint64_t att2 = bb.piece_attacks(p.piece[i], to, occ2);
                    bool chk = (att2 & bit(stm_k)) != 0ULL;
                    uint64_t hit_nk = att2 & stm_nonking;
                    int nhit = popcount64(hit_nk);
                    if (chk) osc++;
                    if ((chk && nhit >= 1) || nhit >= 2) osf++;
                    if (is_slider && stm_nonking) {
                        uint64_t tmp = stm_nonking;
                        while (tmp) {
                            int esq = pop_lsb(tmp);
                            if (bb.aligned(to, stm_k, esq)) {
                                bool ok_dir = (pt == PT_QUEEN) ||
                                              (pt == PT_ROOK && bb.is_orth(to, stm_k)) ||
                                              (pt == PT_BISHOP && bb.is_diag(to, stm_k));
                                if (ok_dir) {
                                    if ((chk && (bb.between[to][esq] & bit(stm_k)) && !(bb.between[stm_k][esq] & occ2)) ||
                                        ((hit_nk & bit(esq)) && (bb.between[to][stm_k] & bit(esq)) && !(bb.between[esq][stm_k] & occ2))) {
                                        oss++;
                                    }
                                }
                            }
                        }
                    }
                    if (hit_nk && !chk) {
                        uint64_t tmp = hit_nk;
                        while (tmp) {
                            int esq = pop_lsb(tmp);
                            if (bb.king[stm_k] & bit(esq)) continue;
                            int eidx = -1;
                            for (int j = 2; j < n; ++j) if (p.sq[j] == esq) { eidx = j; break; }
                            if (eidx >= 0 && piece_type(p.piece[eidx]) != PT_PAWN) {
                                uint64_t emob = bb.piece_attacks(p.piece[eidx], esq, occ2) & ~stm_occ;
                                uint64_t unsafe_e = (att2 & ~stm_k_att) | (bb.king[opp_k] & ~stm_k_att);
                                if (opp_other & bit(to)) unsafe_e |= bit(to);
                                if ((emob & ~unsafe_e) == 0ULL) ost++;
                            }
                        }
                    }
                }
            }
            int osc_c = cap_val(osc, 3), osf_c = cap_val(osf, 2), oss_c = cap_val(oss, 2), ost_c = cap_val(ost, 2);
            push(osc_c + 4 * turn_bit);
            push(osf_c + 3 * turn_bit);
            push(oss_c + 3 * turn_bit);
            push(ost_c + 3 * turn_bit);
            push((osc_c + 4 * (osf_c + 3 * (oss_c + 3 * ost_c))) + 108 * turn_bit);
        }

        // 10. In-check evasion summary (critical for the 11.2% in-check error regime!)
        int ev_code = 0;
        if (in_chk) {
            uint64_t occ_no_k = occ ^ bit(stm_k);
            // King quiet evasions
            int k_ev = 0;
            uint64_t km = bb.king[stm_k] & ~occ;
            while (km) {
                int to = pop_lsb(km);
                if (!bb.is_attacked_by(p, to, opp, occ_no_k | bit(to))) k_ev++;
            }
            // Count checkers & compute exact interposition ray mask + checker_def
            int n_chk = 0, chk_sq = -1, chk_def = 0;
            bool chk_slider = false;
            for (int j = 2; j < n; ++j) {
                if (piece_color(p.piece[j]) == opp && (p_att[j] & bit(stm_k))) {
                    n_chk++;
                    chk_sq = p.sq[j];
                    PieceType cpt = piece_type(p.piece[j]);
                    chk_slider = (cpt == PT_ROOK || cpt == PT_BISHOP || cpt == PT_QUEEN);
                    if (own_other_arr[j] & bit(chk_sq)) chk_def = 1;
                }
            }
            uint64_t interpose_mask = (n_chk == 1 && chk_slider) ? bb.between[stm_k][chk_sq] : 0ULL;
            // Non-king quiet interpositions (bit-exact: only squares on interpose_mask can block a single slider check!)
            int nk_ev = 0;
            int hanging_nk = 0;
            for (int i = 2; i < n; ++i) {
                if (piece_color(p.piece[i]) != stm) continue;
                int s = p.sq[i];
                if ((att_by[opp] & bit(s)) && !(own_other_arr[i] & bit(s))) hanging_nk = 1;
                if (nk_ev < 3 && interpose_mask && piece_type(p.piece[i]) != PT_PAWN) {
                    uint64_t qm = (p_att[i] & ~occ) & interpose_mask;
                    while (qm && nk_ev < 3) {
                        int to = pop_lsb(qm);
                        uint64_t occ2 = (occ ^ bit(s)) | bit(to);
                        if (!bb.is_attacked_by(p, stm_k, opp, occ2)) nk_ev++;
                    }
                }
            }
            ev_code = 1 + cap_val(k_ev, 3) + 4 * cap_val(nk_ev, 3) + 16 * hanging_nk + 32 * chk_def;
            if (ev_code >= 64) ev_code = 63;
        }
        push(ev_code + 64 * turn_bit);

        // 11. Square color parity
        int col_bits = 0;
        int nlim = std::min(n, 5);
        for (int i = 0; i < nlim; ++i) {
            int par = ((p.sq[i] & 1) ^ ((p.sq[i] >> 3) & 1));
            col_bits |= (par << i);
        }
        push(col_bits);

        // 12. Pair coordination & 3-piece king-pair triangles
        for (int i = 2; i < n; ++i) {
            for (int j = i + 1; j < n; ++j) {
                int si = p.sq[i], sj = p.sq[j];
                int dij = bb.chebyshev[si][sj];
                if (piece_color(p.piece[i]) == piece_color(p.piece[j])) {
                    int ok = is_white_piece(p.piece[i]) ? wk : bk;
                    int idefj = (p_att[i] & bit(sj)) ? 1 : 0;
                    int jdefi = (p_att[j] & bit(si)) ? 1 : 0;
                    int near_k = (bb.chebyshev[ok][si] <= 2 && bb.chebyshev[ok][sj] <= 2) ? 1 : 0;
                    push(dij + 8 * idefj + 16 * jdefi + 32 * near_k);
                    push(dij + 8 * bb.chebyshev[ok][si] + 64 * bb.chebyshev[ok][sj]);
                } else {
                    // Enemy pair triangle relative to stm_k
                    push(dij + 8 * bb.chebyshev[stm_k][si] + 64 * bb.chebyshev[stm_k][sj]);
                }
            }
        }

        // 13. Enemy attacker vs friendly non-king pair forkability (reuses precomputed own_other_arr!)
        for (int e = 2; e < n; ++e) {
            Color ec = piece_color(p.piece[e]);
            int se = p.sq[e];
            PieceType ept = piece_type(p.piece[e]);
            for (int i = 2; i < n; ++i) {
                if (piece_color(p.piece[i]) == ec) continue;
                int si = p.sq[i];
                int i_undef = (own_other_arr[i] & bit(si)) ? 0 : 1;
                int e_hit_i = ((p_att[e] & bit(si)) || (ept == PT_QUEEN && (bb.is_orth(se, si) || bb.is_diag(se, si)))) ? 1 : 0;
                for (int j = i + 1; j < n; ++j) {
                    if (piece_color(p.piece[j]) == ec) continue;
                    int sj = p.sq[j];
                    int j_undef = (own_other_arr[j] & bit(sj)) ? 0 : 1;
                    int e_hit_j = ((p_att[e] & bit(sj)) || (ept == PT_QUEEN && (bb.is_orth(se, sj) || bb.is_diag(se, sj)))) ? 1 : 0;
                    int close_ij = (bb.chebyshev[si][sj] <= 2) ? 1 : 0;
                    push((e_hit_i + 2 * e_hit_j + 4 * i_undef + 8 * j_undef + 16 * close_ij) + 32 * turn_bit);
                }
            }
        }
    }
}

}  // namespace gnn

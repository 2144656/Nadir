#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace syz {

// Maximum pieces supported without heap allocation (6p-ready at zero cost on 64-bit).
static constexpr int MAX_PIECES = 6;
static constexpr uint8_t NO_SQUARE = 63;   // Sentinel for unused slots in packed key
static constexpr int8_t NO_EP = -1;
static constexpr uint8_t EP_NONE_CODE = 8; // 4-bit code in packed key (0..7 = file a..h, 8 = none)

// WDL values from side-to-move perspective (single global convention).
static constexpr uint8_t WDL_LOSS    = 0;
static constexpr uint8_t WDL_DRAW    = 1;
static constexpr uint8_t WDL_WIN     = 2;
static constexpr uint8_t WDL_ABSTAIN = 255; // Rule layers only; final decoders must never return 255.

// Explicit WDL semantics mode. Project default is UNBOUNDED (no 50-move rule).
enum class WdlMode : uint8_t {
    UNBOUNDED  = 0, // TB_CURSED_WIN -> 2, TB_BLESSED_LOSS -> 0
    FIFTY_MOVE = 1, // TB_CURSED_WIN -> 1, TB_BLESSED_LOSS -> 1
};

inline const char* wdl_mode_name(WdlMode m) noexcept {
    return m == WdlMode::UNBOUNDED ? "UNBOUNDED" : "FIFTY_MOVE";
}

enum Color : uint8_t {
    WHITE = 0,
    BLACK = 1,
};

enum PieceType : uint8_t {
    PT_NONE   = 0,
    PT_PAWN   = 1,
    PT_KNIGHT = 2,
    PT_BISHOP = 3,
    PT_ROOK   = 4,
    PT_QUEEN  = 5,
    PT_KING   = 6,
};

// Piece encoding: low 3 bits = PieceType (1..6), bit 3 = Color (0=White, 1=Black).
inline constexpr uint8_t make_piece(Color c, PieceType pt) noexcept {
    return static_cast<uint8_t>((static_cast<uint8_t>(c) << 3) | static_cast<uint8_t>(pt));
}

inline constexpr PieceType piece_type(uint8_t p) noexcept {
    return static_cast<PieceType>(p & 7u);
}

inline constexpr Color piece_color(uint8_t p) noexcept {
    return static_cast<Color>((p >> 3) & 1u);
}

inline constexpr bool is_white_piece(uint8_t p) noexcept {
    return piece_color(p) == WHITE;
}

inline constexpr uint8_t flip_piece_color(uint8_t p) noexcept {
    return p ? static_cast<uint8_t>(p ^ 8u) : 0u;
}

inline constexpr int sq_file(int sq) noexcept { return sq & 7; }
inline constexpr int sq_rank(int sq) noexcept { return sq >> 3; }
inline constexpr int make_sq(int f, int r) noexcept { return (r << 3) | f; }
inline constexpr int flip_file_sq(int sq) noexcept { return sq ^ 7; }
inline constexpr int flip_rank_sq(int sq) noexcept { return sq ^ 56; }

// Canonical piece-type ordering used in Syzygy material names: K, Q, R, B, N, P.
inline constexpr int piece_type_order(PieceType pt) noexcept {
    switch (pt) {
        case PT_KING:   return 0;
        case PT_QUEEN:  return 1;
        case PT_ROOK:   return 2;
        case PT_BISHOP: return 3;
        case PT_KNIGHT: return 4;
        case PT_PAWN:   return 5;
        default:        return 6;
    }
}

inline constexpr char piece_type_char(PieceType pt) noexcept {
    switch (pt) {
        case PT_KING:   return 'K';
        case PT_QUEEN:  return 'Q';
        case PT_ROOK:   return 'R';
        case PT_BISHOP: return 'B';
        case PT_KNIGHT: return 'N';
        case PT_PAWN:   return 'P';
        default:        return '?';
    }
}

inline constexpr PieceType char_to_piece_type(char c) noexcept {
    switch (c) {
        case 'K': case 'k': return PT_KING;
        case 'Q': case 'q': return PT_QUEEN;
        case 'R': case 'r': return PT_ROOK;
        case 'B': case 'b': return PT_BISHOP;
        case 'N': case 'n': return PT_KNIGHT;
        case 'P': case 'p': return PT_PAWN;
        default:            return PT_NONE;
    }
}

inline constexpr char piece_fen_char(uint8_t p) noexcept {
    char c = piece_type_char(piece_type(p));
    return is_white_piece(p) ? c : static_cast<char>(c - 'A' + 'a');
}

// Single global Position representation.
// Invariant: sq[0]=WK, sq[1]=BK, sq[2..n_pieces-1]=extras ordered as White (Q,R,B,N,P) then Black (Q,R,B,N,P).
struct Position {
    uint8_t sq[MAX_PIECES]    = {0, 0, NO_SQUARE, NO_SQUARE, NO_SQUARE, NO_SQUARE};
    uint8_t piece[MAX_PIECES] = {0, 0, 0, 0, 0, 0};
    uint8_t n_pieces          = 0;     // 2..MAX_PIECES (3..6 in tablebase use)
    bool    white_to_move     = true;  // true = White, false = Black (matches Fathom verbatim)
    int8_t  ep_sq             = NO_EP; // -1 if none, otherwise 0..63 target square
};

// 64-bit packed position key:
//   bits  0..35 : sq[0..5] (6 bits each; unused slots = 63)
//   bit      36 : white_to_move (0 or 1)
//   bits 37..40 : ep_file (0..7 if ep valid, 8 if none)
//   bits 41..63 : reserved / zero
// Note: ep_sq rank is uniquely determined by white_to_move (rank 5 / "6" if White to move, rank 2 / "3" if Black to move).
inline uint64_t pack_position_key(const Position& pos) noexcept {
    uint64_t key = 0;
    for (int i = 0; i < MAX_PIECES; ++i) {
        uint64_t s = (i < pos.n_pieces) ? static_cast<uint64_t>(pos.sq[i] & 63u) : static_cast<uint64_t>(NO_SQUARE);
        key |= s << (6 * i);
    }
    if (pos.white_to_move) key |= (1ULL << 36);
    uint64_t ep_code = (pos.ep_sq >= 0 && pos.ep_sq < 64)
        ? static_cast<uint64_t>(pos.ep_sq & 7)
        : static_cast<uint64_t>(EP_NONE_CODE);
    key |= (ep_code << 37);
    return key;
}

inline Position unpack_position_key(uint64_t key, const uint8_t* piece_types, uint8_t n_pieces) noexcept {
    Position pos{};
    pos.n_pieces = n_pieces;
    for (int i = 0; i < MAX_PIECES; ++i) {
        pos.sq[i] = static_cast<uint8_t>((key >> (6 * i)) & 63ULL);
        pos.piece[i] = (i < n_pieces) ? piece_types[i] : 0;
    }
    pos.white_to_move = ((key >> 36) & 1ULL) != 0ULL;
    uint8_t ep_code = static_cast<uint8_t>((key >> 37) & 0xFULL);
    if (ep_code < 8) {
        int ep_rank = pos.white_to_move ? 5 : 2; // 0-indexed: rank 6 for WTM, rank 3 for BTM
        pos.ep_sq = static_cast<int8_t>(make_sq(ep_code, ep_rank));
    } else {
        pos.ep_sq = NO_EP;
    }
    return pos;
}

// Describes a material class (e.g. "KBNvKR", "KPvKP", "KPPvK").
struct MaterialClass {
    std::string name;               // Canonical string like "KBNvKR"
    uint8_t piece[MAX_PIECES] = {}; // piece[0]=WK, piece[1]=BK, piece[2..n-1]=extras
    uint8_t n_pieces = 0;
    uint8_t n_white_pawns = 0;
    uint8_t n_black_pawns = 0;
    bool has_pawns = false;

    static bool parse(const std::string& raw, MaterialClass& out) {
        out = MaterialClass{};
        auto vpos = raw.find('v');
        if (vpos == std::string::npos || raw.find('v', vpos + 1) != std::string::npos) return false;
        std::string ws = raw.substr(0, vpos);
        std::string bs = raw.substr(vpos + 1);
        if (ws.empty() || bs.empty() || ws[0] != 'K' || bs[0] != 'K') return false;
        size_t total = ws.size() + bs.size();
        if (total < 2 || total > static_cast<size_t>(MAX_PIECES)) return false;

        std::vector<PieceType> w_ext, b_ext;
        for (size_t i = 1; i < ws.size(); ++i) {
            PieceType pt = char_to_piece_type(ws[i]);
            if (pt == PT_NONE || pt == PT_KING) return false;
            w_ext.push_back(pt);
        }
        for (size_t i = 1; i < bs.size(); ++i) {
            PieceType pt = char_to_piece_type(bs[i]);
            if (pt == PT_NONE || pt == PT_KING) return false;
            b_ext.push_back(pt);
        }
        auto cmp = [](PieceType a, PieceType b) { return piece_type_order(a) < piece_type_order(b); };
        std::sort(w_ext.begin(), w_ext.end(), cmp);
        std::sort(b_ext.begin(), b_ext.end(), cmp);

        out.piece[0] = make_piece(WHITE, PT_KING);
        out.piece[1] = make_piece(BLACK, PT_KING);
        uint8_t idx = 2;
        out.name = "K";
        for (PieceType pt : w_ext) {
            out.piece[idx++] = make_piece(WHITE, pt);
            out.name.push_back(piece_type_char(pt));
            if (pt == PT_PAWN) ++out.n_white_pawns;
        }
        out.name.push_back('v');
        out.name.push_back('K');
        for (PieceType pt : b_ext) {
            out.piece[idx++] = make_piece(BLACK, pt);
            out.name.push_back(piece_type_char(pt));
            if (pt == PT_PAWN) ++out.n_black_pawns;
        }
        out.n_pieces = idx;
        out.has_pawns = (out.n_white_pawns + out.n_black_pawns) > 0;
        return true;
    }

    // Build canonical material string from an arbitrary Position.
    static std::string material_string_of(const Position& pos) {
        std::vector<PieceType> w_ext, b_ext;
        for (int i = 0; i < pos.n_pieces; ++i) {
            PieceType pt = piece_type(pos.piece[i]);
            if (pt == PT_KING || pt == PT_NONE) continue;
            if (is_white_piece(pos.piece[i])) w_ext.push_back(pt);
            else b_ext.push_back(pt);
        }
        auto cmp = [](PieceType a, PieceType b) { return piece_type_order(a) < piece_type_order(b); };
        std::sort(w_ext.begin(), w_ext.end(), cmp);
        std::sort(b_ext.begin(), b_ext.end(), cmp);
        std::string s = "K";
        for (PieceType pt : w_ext) s.push_back(piece_type_char(pt));
        s += "vK";
        for (PieceType pt : b_ext) s.push_back(piece_type_char(pt));
        return s;
    }

    // Color-dual material name (e.g. "KvKR" -> "KRvK", "KRvKQ" -> "KQvKR").
    static std::string color_dual_name(const std::string& mat_name) {
        auto vpos = mat_name.find('v');
        if (vpos == std::string::npos) return mat_name;
        return mat_name.substr(vpos + 1) + "v" + mat_name.substr(0, vpos);
    }

    // Standard Syzygy side ordering: White side >= Black side by piece count,
    // then lexicographically by piece value (Q > R > B > N > P).
    static bool is_syzygy_canonical_side_order(const std::string& mat_name) {
        auto vpos = mat_name.find('v');
        if (vpos == std::string::npos) return false;
        std::string w = mat_name.substr(0, vpos);
        std::string b = mat_name.substr(vpos + 1);
        if (w.size() != b.size()) return w.size() > b.size();
        for (size_t i = 1; i < w.size(); ++i) {
            int ow = piece_type_order(char_to_piece_type(w[i]));
            int ob = piece_type_order(char_to_piece_type(b[i]));
            if (ow != ob) return ow < ob;
        }
        return true;
    }
};

// Format Position as a standard FEN string (no castling, halfmove=0, fullmove=1).
inline std::string to_fen(const Position& pos) {
    char board[64];
    for (int i = 0; i < 64; ++i) board[i] = 0;
    for (int i = 0; i < pos.n_pieces; ++i) {
        if (pos.sq[i] < 64) board[pos.sq[i]] = piece_fen_char(pos.piece[i]);
    }
    std::string fen;
    for (int r = 7; r >= 0; --r) {
        int empty = 0;
        for (int f = 0; f < 8; ++f) {
            char c = board[make_sq(f, r)];
            if (c) {
                if (empty) { fen.push_back(static_cast<char>('0' + empty)); empty = 0; }
                fen.push_back(c);
            } else {
                ++empty;
            }
        }
        if (empty) fen.push_back(static_cast<char>('0' + empty));
        if (r > 0) fen.push_back('/');
    }
    fen += pos.white_to_move ? " w - " : " b - ";
    if (pos.ep_sq >= 0 && pos.ep_sq < 64) {
        fen.push_back(static_cast<char>('a' + sq_file(pos.ep_sq)));
        fen.push_back(static_cast<char>('1' + sq_rank(pos.ep_sq)));
    } else {
        fen.push_back('-');
    }
    fen += " 0 1";
    return fen;
}

// Parse standard FEN into Position (normalized piece order: WK, BK, White Q..P, Black Q..P).
inline bool from_fen(const std::string& fen, Position& out) {
    out = Position{};
    struct Entry { uint8_t sq; uint8_t piece; };
    std::vector<Entry> w_ext, b_ext;
    int wk = -1, bk = -1;

    size_t i = 0;
    int r = 7, f = 0;
    while (i < fen.size() && fen[i] != ' ') {
        char c = fen[i++];
        if (c == '/') {
            if (f != 8 || r == 0) return false;
            --r; f = 0;
        } else if (c >= '1' && c <= '8') {
            f += (c - '0');
            if (f > 8) return false;
        } else {
            if (f >= 8) return false;
            PieceType pt = char_to_piece_type(c);
            if (pt == PT_NONE) return false;
            Color col = std::isupper(static_cast<unsigned char>(c)) ? WHITE : BLACK;
            int sq = make_sq(f++, r);
            if (pt == PT_KING) {
                if (col == WHITE) { if (wk != -1) return false; wk = sq; }
                else              { if (bk != -1) return false; bk = sq; }
            } else {
                uint8_t p = make_piece(col, pt);
                if (col == WHITE) w_ext.push_back({static_cast<uint8_t>(sq), p});
                else              b_ext.push_back({static_cast<uint8_t>(sq), p});
            }
        }
    }
    if (r != 0 || f != 8 || wk < 0 || bk < 0) return false;
    if (2 + w_ext.size() + b_ext.size() > static_cast<size_t>(MAX_PIECES)) return false;

    auto cmp = [](const Entry& a, const Entry& b) {
        int oa = piece_type_order(piece_type(a.piece));
        int ob = piece_type_order(piece_type(b.piece));
        if (oa != ob) return oa < ob;
        return a.sq < b.sq;
    };
    std::sort(w_ext.begin(), w_ext.end(), cmp);
    std::sort(b_ext.begin(), b_ext.end(), cmp);

    out.sq[0] = static_cast<uint8_t>(wk); out.piece[0] = make_piece(WHITE, PT_KING);
    out.sq[1] = static_cast<uint8_t>(bk); out.piece[1] = make_piece(BLACK, PT_KING);
    uint8_t idx = 2;
    for (const auto& e : w_ext) { out.sq[idx] = e.sq; out.piece[idx] = e.piece; ++idx; }
    for (const auto& e : b_ext) { out.sq[idx] = e.sq; out.piece[idx] = e.piece; ++idx; }
    out.n_pieces = idx;

    // Side to move
    while (i < fen.size() && fen[i] == ' ') ++i;
    if (i >= fen.size()) return false;
    if (fen[i] == 'w') out.white_to_move = true;
    else if (fen[i] == 'b') out.white_to_move = false;
    else return false;
    ++i;

    // Castling (skip token)
    while (i < fen.size() && fen[i] == ' ') ++i;
    while (i < fen.size() && fen[i] != ' ') ++i;

    // En passant
    while (i < fen.size() && fen[i] == ' ') ++i;
    if (i < fen.size() && fen[i] != '-') {
        if (i + 1 >= fen.size()) return false;
        int ef = fen[i] - 'a', er = fen[i + 1] - '1';
        if (ef < 0 || ef > 7 || er < 0 || er > 7) return false;
        out.ep_sq = static_cast<int8_t>(make_sq(ef, er));
    } else {
        out.ep_sq = NO_EP;
    }
    return true;
}

}  // namespace syz

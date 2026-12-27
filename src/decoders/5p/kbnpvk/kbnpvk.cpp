// KBNPvK: trapped-knight geometry + bounded draw certificates; zero residual.
#include "../../../core/bitboards.hpp"
#include "../../../core/bits.hpp"
#include "../../../core/lookahead.hpp"
#include "../../../core/registry.hpp"

namespace syz {
namespace decoders_5p {
namespace {
using U = uint64_t;
struct KingMoves { U attacked, legal, caps; };

// All positions passed to this helper are file-normalized (pawn a-d).
static inline KingMoves black_moves(const Position& p) noexcept {
    const auto& a=BB();
    int w=p.sq[0],k=p.sq[1],b=p.sq[2],n=p.sq[3],s=p.sq[4];
    U men=bit(b)|bit(n)|bit(s);
    U att=a.king[w]|a.knight[n]|a.pawn_att[WHITE][s]|
          a.bishop_attacks(b,bit(w)|men);
    U legal=a.king[k]&~att;
    return {att,legal,legal&men};
}

// Immediate draw certificate: stalemate or a legal capture into a drawn 4p class.
static bool boundary(const Position& p, KingMoves m, const EndgameRegistry& reg) {
    if (!m.legal) return !(m.attacked&bit(p.sq[1]));
    if (!m.caps) return false;
    for (int i=2;i<5;++i) if (m.caps&bit(p.sq[i])) {
        Position q=p;
        q.sq[1]=p.sq[i]; q.white_to_move=true; q.n_pieces=4;
        for (int j=i;j<4;++j) {q.sq[j]=p.sq[j+1];q.piece[j]=p.piece[j+1];}
        if (reg.eval_subposition(q)==WDL_DRAW) return true;
    }
    return false;
}

// a8 knight trapped by b7 king; wrong bishop, a2/a3/a4 pawn.
// Exact WTM draw iff neither knight exit (b6,c7) is currently defended.
static inline bool trapped(const Position& p) noexcept {
    const auto& a=BB();
    int w=p.sq[0],b=p.sq[2],s=p.sq[4];
    if (p.sq[1]!=49 || p.sq[3]!=56 || (s!=8&&s!=16&&s!=24) || ((b^(b>>3))&1)) return false;
    return !((a.king[w]|a.bishop_attacks(b,bit(w)|bit(s)|bit(56)))&(bit(41)|bit(50)));
}

// Verified necessary support of WTM draws, a-d pawn orientation.
// Rook pawn: edge a3..a8 or b8/c8/e8, plus the two trapped-knight gates.
// Non-rook pawn: b6/a8 or a rank-seven pawn blocked on its promotion square.
static inline U targets(int s,int n) noexcept {
    if (!(s&7)) {
        U mask=0x1701010101010000ULL; // a3-a8, b8,c8,e8
        if (n==56 && s<=24) mask|=bit(49);
        if (n==56 && s<=16) mask|=bit(42);
        return mask;
    }
    if (s==41 && n==49) return bit(56);
    if (s>=49 && n==s-16) return bit(s+8);
    return 0;
}

// All legal White moves have an immediate boundary draw, or (only in the
// second trap family) permit Kc6-b7 into the exact trapped-knight predicate.
static bool certificate(const Position& p, const EndgameRegistry& reg, bool extended) {
    return for_each_legal_move<false>(p,[&](const MoveInfo& mi) {
        if (mi.is_promotion) return reg.eval_subposition(mi.child)==WDL_DRAW;
        const Position& q=mi.child;
        KingMoves m=black_moves(q);
        if (boundary(q,m,reg)) return true;
        if (extended && (m.legal&~m.caps&bit(49))) {
            Position r=q;r.sq[1]=49;r.white_to_move=true;
            return trapped(r);
        }
        return false;
    });
}

static bool white_draw(const Position& p, const EndgameRegistry& reg) {
    int k=p.sq[1],n=p.sq[3],s=p.sq[4];
    if (!(targets(s,n)&bit(k))) return false;
    if (k==49) return trapped(p);
    if (k==42) {
        // Deeper family: same-color diagonal WK/B obstruction, exact via certificate.
        if (n!=56 || (s!=8&&s!=16) || ((p.sq[2]^(p.sq[2]>>3))&1) ||
            !BB().is_diag(p.sq[0],p.sq[2])) return false;
        return certificate(p,reg,true);
    }
    KingMoves m=black_moves(p);
    U quiet=m.legal&~m.caps;
    // Exhaustively observed for the remaining 725 WTM draws: <=2 quiet
    // black destinations; if any quiet exists then a capture exists as well.
    if (popcount64(quiet)>2 || (quiet&&!m.caps)) return false;
    return certificate(p,reg,false);
}

static bool init(void** ctx,const char*,const EndgameRegistry* reg) {
    if (!reg) return false;
    for (const char* name : {"KBNvK","KBPvK","KNPvK","KQBNvK","KRBNvK","KBBNvK","KBNNvK"})
        if (!reg->has_material(name)) return false;
    *ctx=const_cast<EndgameRegistry*>(reg);return true;
}
static uint8_t eval(const void* raw,const Position* in) {
    const auto& reg=*static_cast<const EndgameRegistry*>(raw);
    Position p=*in;
    if (p.sq[4]&4) for(int i=0;i<5;++i)p.sq[i]^=7;
    if (p.white_to_move) return white_draw(p,reg)?WDL_DRAW:WDL_WIN;
    KingMoves m=black_moves(p);
    if (boundary(p,m,reg)) return WDL_DRAW;
    U dest=m.legal&~m.caps&targets(p.sq[4],p.sq[3]);
    p.white_to_move=true;
    while(dest) {p.sq[1]=pop_lsb(dest);if(white_draw(p,reg))return WDL_DRAW;}
    return WDL_LOSS;
}
} // namespace
} // namespace decoders_5p
const DecoderSpec* decoder_kbnpvk() {
    static const DecoderSpec spec={"KBNPvK",WdlMode::UNBOUNDED,decoders_5p::init,nullptr,decoders_5p::eval,nullptr};
    return &spec;
}
} // namespace syz

#define SYZ_KRVKP_USE_PROMOTION_REGISTRY
#include "../../../core/registry.hpp"
#include "../../../core/bitboards.hpp"
#include "../../../core/bits.hpp"
#include <cstdlib>

namespace syz { namespace decoders_4p { namespace krvkp_impl {
// One packed dictionary per presence map, one or two frequency tiers per mask ID,
// optionally factor the final dictionary into 8/16/32-bit subpatterns.
struct RankMap { const uint64_t* words; const uint16_t* prefix; const uint8_t* map; uint8_t width; };
struct Plane {
    RankMap presence, rare;
    const void* masks; const uint8_t* subids;
    const uint8_t* lo; const uint8_t* hi;
    uint8_t subbits, subwidth, lowwidth, highwidth;
};
#include "krvkp_data.hpp"

struct Ctx { const EndgameRegistry* reg; };
static bool init(void** raw,const char*,const EndgameRegistry* reg) {
    if (!reg->has_material("KPvK") || !reg->has_material("KRvK")) return false;
#ifdef SYZ_KRVKP_USE_PROMOTION_REGISTRY
    for (const char* m : {"KQvKR", "KRvKR", "KRvKB", "KRvKN", "KQvK", "KBvK", "KNvK"})
        if (!reg->has_material(m)) return false;
#endif
    *raw=new Ctx{reg}; return true;
}
static void destroy(void* raw) { delete static_cast<Ctx*>(raw); }

static inline unsigned unpack(const uint8_t* a,unsigned width,unsigned index) noexcept {
    unsigned off=index*width;
    const uint8_t* p=a+(off>>3);
    unsigned raw=unsigned(p[0]) | (unsigned(p[1])<<8) | (unsigned(p[2])<<16);
    return (raw>>(off&7))&((1u<<width)-1);
}
static inline uint64_t word_at(const RankMap& a,unsigned word) noexcept {
    return a.words[a.map ? unpack(a.map,a.width,word) : word];
}
static inline bool rank_of(const RankMap& a,unsigned index,unsigned& rank) noexcept {
    unsigned word=index>>6; uint64_t m=word_at(a,word),b=bit(index&63);
    rank=a.prefix[word]+popcount64(m&(b-1)); return (m&b)!=0;
}
static bool probe(const Plane& pl,unsigned row,unsigned sq) noexcept {
    unsigned word=row>>6;uint64_t m=word_at(pl.presence,word),b=bit(row&63);
    if (!(m&b)) return false;
    unsigned rank=pl.presence.prefix[word]+popcount64(m&(b-1)),id;
    if (pl.rare.words) {
        unsigned highrank;
        bool rare=rank_of(pl.rare,rank,highrank);
        id=rare ? (1u<<pl.lowwidth)+unpack(pl.hi,pl.highwidth,highrank)
                : unpack(pl.lo,pl.lowwidth,rank-highrank);
    } else id=unpack(pl.lo,pl.lowwidth,rank);
    unsigned sub=pl.subbits;
    if(sub==64) return (static_cast<const uint64_t*>(pl.masks)[id]>>sq)&1;
    unsigned sid=unpack(pl.subids,pl.subwidth,id*(64/sub)+sq/sub);
    unsigned mask=sub==32 ? static_cast<const uint32_t*>(pl.masks)[sid] :
                  sub==16 ? static_cast<const uint16_t*>(pl.masks)[sid] : static_cast<const uint8_t*>(pl.masks)[sid];
    return (mask>>(sq&(sub-1)))&1;
}

struct Squares {
    int w,b,r,p; unsigned pi;
    explicit Squares(const Position& pos) noexcept {
        int m=(pos.sq[3]&4)?7:0;
        w=pos.sq[0]^m; b=pos.sq[1]^m; r=pos.sq[2]^m; p=pos.sq[3]^m;
        pi=unsigned((p>>3)-1)*4+(p&7);
    }
    unsigned wkrow() const noexcept { return (pi*64+b)*64+r; }
    unsigned wrrow() const noexcept { return (pi*64+w)*64+b; }
};
// Positive winning certificate: only used AFTER the exact XOR residual.
// Both captures remove the only black non-king attacker; king capture must
// not land next to BK. Do not assume that the resulting KRvK is always won.
static uint8_t pawn_capture_value(const Position& pos,const EndgameRegistry& reg,const Bitboards& bb) {
    int w=pos.sq[0],b=pos.sq[1],r=pos.sq[2],p=pos.sq[3];
    uint64_t pb=bit(p); uint8_t best=WDL_LOSS;
    if ((bb.king[w]&pb) && !(bb.king[b]&pb)) {
        Position child=pos;child.n_pieces=3;child.white_to_move=false;child.sq[0]=p;child.ep_sq=NO_EP;
        best=2-reg.eval_subposition(child);if(best==WDL_WIN)return best;
    }
    if (bb.rook_attacks(r,bit(w)|bit(b)|pb)&pb) {
        Position child=pos;child.n_pieces=3;child.white_to_move=false;child.sq[2]=p;child.ep_sq=NO_EP;
        uint8_t v=2-reg.eval_subposition(child);if(v>best)best=v;
    }
    return best;
}
static uint8_t white_stored(const Position& pos,const EndgameRegistry& reg) {
    Squares s(pos); const auto& bb=BB();
    bool prediction=pred_white(bb,s.w,s.b,s.r,s.p);
#ifdef SYZ_KRVKP_USE_PROMOTION_REGISTRY
    bool nonwin=prediction ^ probe(wn,s.wrrow(),s.r);
#else
    bool nonwin=prediction ^ probe(wn,s.wrrow()-16384,s.r);
#endif
    if (!nonwin || pawn_capture_value(pos,reg,bb)==WDL_WIN) return WDL_WIN;
#ifdef SYZ_KRVKP_USE_PROMOTION_REGISTRY
    if(s.pi<4 && probe(wl,s.wkrow(),s.w))return WDL_LOSS;
#endif
    return WDL_DRAW;
}
#ifndef SYZ_KRVKP_USE_PROMOTION_REGISTRY
static uint8_t black_rank2(const Position& pos) {
    Squares s(pos); const auto& bb=BB();
    if(pred_blackwin(bb,s.w,s.b,s.r,s.p)^probe(bn,s.wkrow(),s.w)) return WDL_WIN;
    return (pred_blackdraw(bb,s.w,s.b,s.r,s.p)^probe(bd,s.wrrow(),s.r))?WDL_DRAW:WDL_LOSS;
}
// White has only a king and rook. In a pawn check, no rook interposition is
// possible: the rook may only capture the checking pawn. Otherwise all quiet
// rook rays are legal. The two king attacks and pawn attacks give exact king
// destinations. This is the class-specific preimage, not a second generic movegen.
static uint8_t white_rank2(const Position& pos,const EndgameRegistry& reg) {
    const auto& bb=BB(); int w=pos.sq[0],b=pos.sq[1],r=pos.sq[2],p=pos.sq[3];
    uint8_t best=pawn_capture_value(pos,reg,bb); if(best==WDL_WIN)return best;
    bool legal=best!=WDL_LOSS;
    const uint64_t pawn=bb.pawn_att[BLACK][p]; const bool check=(pawn&bit(w))!=0;
    uint64_t kings=bb.king[w]&~(bb.king[b]|pawn|bit(r)|bit(p));
    uint64_t rooks=check?0:bb.rook_attacks(r,bit(w)|bit(b)|bit(p))&~(bit(w)|bit(b)|bit(p));
    if(kings|rooks)legal=true;
    Position child=pos;child.white_to_move=false;child.ep_sq=NO_EP;
    // Prefer checking rook moves: exact ray intersection from the enemy king.
    uint64_t checks=rooks&bb.rook_attacks(b,bit(w)|bit(p));rooks&=~checks;
    while(checks) {
        child.sq[2]=pop_lsb(checks);uint8_t v=2-black_rank2(child);if(v==WDL_WIN)return v;if(v>best)best=v;
    }
    child.sq[2]=r;
    while(kings) {
        child.sq[0]=pop_lsb(kings);uint8_t v=2-black_rank2(child);if(v==WDL_WIN)return v;if(v>best)best=v;
    }
    child.sq[0]=w;
    while(rooks) {
        child.sq[2]=pop_lsb(rooks);uint8_t v=2-black_rank2(child);if(v==WDL_WIN)return v;if(v>best)best=v;
    }
    return legal || check ? best : WDL_DRAW;
}
#endif
static uint8_t white_any(const Position& pos,const EndgameRegistry& reg) {
#ifndef SYZ_KRVKP_USE_PROMOTION_REGISTRY
    if(pos.sq[3]<16)return white_rank2(pos,reg);
#endif
    return white_stored(pos,reg);
}
#ifdef SYZ_KRVKP_USE_PROMOTION_REGISTRY
static uint8_t promotion_value(Position child,int slot,const EndgameRegistry& reg) {
    uint8_t best=WDL_LOSS;
    for(PieceType t : {PT_QUEEN,PT_ROOK,PT_BISHOP,PT_KNIGHT}) {
        child.piece[slot]=make_piece(BLACK,t);uint8_t v=2-reg.eval_subposition(child);
        if(v==WDL_WIN)return v;
        if(v>best)best=v;
    }
    return best;
}
#endif
// Exact BTM preimage, using shared attack bitboards and lower-material registry.
// On ranks 3--7, no quiet king move can win, and only the rank-3 single push
// could win. Check captures and that push first, then any draw witness suffices.
// On rank 2, evaluate all promotions and retain the full ternary maximization.
static uint8_t black_preimage(const Position& pos,const EndgameRegistry& reg) {
    const auto& bb=BB(); int w=pos.sq[0],b=pos.sq[1],r=pos.sq[2],p=pos.sq[3];
#ifdef SYZ_KRVKP_USE_PROMOTION_REGISTRY
    const bool promotes=p<16;
#else
    constexpr bool promotes=false;
#endif
    uint64_t rb=bit(r),pb=bit(p),wb=bit(w),bbm=bit(b);
    uint8_t best=WDL_LOSS; bool legal=false;
    Position child=pos;child.white_to_move=true;child.ep_sq=NO_EP;
    if ((bb.king[b]&rb) && !(bb.king[w]&rb)) {
        Position cap=child;cap.n_pieces=3;cap.sq[1]=r;cap.sq[2]=p;cap.piece[2]=pos.piece[3];
        best=2-reg.eval_subposition(cap);legal=true;if(best==WDL_WIN)return best;
    }
    if (bb.pawn_att[BLACK][p]&rb) {
        Position cap=child;cap.n_pieces=3;cap.sq[2]=r;cap.piece[2]=pos.piece[3];
        uint8_t v;
#ifdef SYZ_KRVKP_USE_PROMOTION_REGISTRY
        if(promotes)v=promotion_value(cap,2,reg);else
#endif
        v=2-reg.eval_subposition(cap);
        legal=true;if(v>best)best=v;if(best==WDL_WIN)return best;
    }
    if (p>=24 && best==WDL_DRAW) return best;
    // Single/double pushes: evaluate final occupancy separately. An illegal
    // single push is NOT in general a reason to reject the double push.
    uint64_t occ=wb|bbm|rb;
    if (!(occ&bit(p-8))) {
        if (!(bb.rook_attacks(r,wb|bbm|bit(p-8))&bbm)) {
            child.sq[3]=p-8;legal=true;uint8_t v;
#ifdef SYZ_KRVKP_USE_PROMOTION_REGISTRY
            if(promotes)v=promotion_value(child,3,reg);else
#endif
            v=2-white_any(child,reg);
            if(v>best)best=v;
            if(best==WDL_WIN || (!promotes && best==WDL_DRAW))return best;
        }
        if(p>=48 && !(occ&bit(p-16)) && !(bb.rook_attacks(r,wb|bbm|bit(p-16))&bbm)) {
            child.sq[3]=p-16;legal=true;
            uint8_t v=2-white_any(child,reg);if(v>best)best=v;
            if(best!=WDL_LOSS)return best;
        }
    }
    if(!promotes && best==WDL_DRAW)return best;
    child.sq[3]=p;
    uint64_t r_att=bb.rook_attacks(r,wb|pb);
    uint64_t targets=bb.king[b]&~(bb.king[w]|r_att|pb|rb);
    if(targets)legal=true;
    while(targets) {
        child.sq[1]=pop_lsb(targets);
        uint8_t v=2-white_stored(child,reg);if(v>best)best=v;
        if(best==WDL_WIN || (!promotes && best==WDL_DRAW))return best;
    }
    return legal || (r_att&bbm) ? best : WDL_DRAW;
}
static uint8_t eval(const void* raw,const Position* pos) {
    const auto& reg=*static_cast<const Ctx*>(raw)->reg;
    if(pos->white_to_move)return white_any(*pos,reg);
    #ifndef SYZ_KRVKP_USE_PROMOTION_REGISTRY
    if(pos->sq[3]<16)return black_rank2(*pos);
#endif
    return black_preimage(*pos,reg);
}
}} // decoders_4p::krvkp_impl
const DecoderSpec* decoder_krvkp() {
    static const DecoderSpec spec={"KRvKP",WdlMode::UNBOUNDED,decoders_4p::krvkp_impl::init,decoders_4p::krvkp_impl::destroy,decoders_4p::krvkp_impl::eval,nullptr};
    return &spec;
}
} // syz

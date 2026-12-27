// Exact symbolic WDL decoder for KRRvKB (unbounded).
#include "../../../core/bitboards.hpp"
#include "../../../core/registry.hpp"
#include "../../../core/lemmas.hpp"
#include "../../../core/canonical.hpp"

namespace syz { namespace krrvkb_detail {
using U = uint64_t;
struct P { int w, k, r, s, b; };
struct Ctx { const EndgameRegistry::Entry* rb; };

static P unpack(const Position& x) {
    return {x.sq[0], x.sq[1], x.sq[2], x.sq[3], x.sq[4]};
}
static Position pack(P p, bool turn) {
    Position x{};
    x.n_pieces = 5;
    x.white_to_move = turn;
    x.sq[0]=p.w; x.sq[1]=p.k; x.sq[2]=p.r; x.sq[3]=p.s; x.sq[4]=p.b;
    x.piece[0]=make_piece(WHITE,PT_KING);
    x.piece[1]=make_piece(BLACK,PT_KING);
    x.piece[2]=x.piece[3]=make_piece(WHITE,PT_ROOK);
    x.piece[4]=make_piece(BLACK,PT_BISHOP);
    return x;
}

struct Moves { U km, bm; bool check; };
static Moves black_moves(P p) {
    const auto& bb=BB();
    const U w=bit(p.w), k=bit(p.k), r=bit(p.r), s=bit(p.s), b=bit(p.b);
    const U a=bb.rook_attacks(p.r,w|s|b)|bb.rook_attacks(p.s,w|r|b);
    const U km=bb.king[p.k]&~(bb.king[p.w]|w|b|a);
    U bm=bb.bishop_attacks(p.b,w|k|r|s)&~(w|k);
    if (bb.is_orth(p.r,p.k) && !(bb.between[p.r][p.k]&(w|s)))
        bm &= bb.between[p.r][p.k]|r;
    if (bb.is_orth(p.s,p.k) && !(bb.between[p.s][p.k]&(w|r)))
        bm &= bb.between[p.s][p.k]|s;
    return {km,bm,bool(a&k)};
}

static bool capture_draw(const Ctx& c, P p, int t, bool king) {
    Position x=pack(p,true);
    x.n_pieces=4;
    x.sq[1]=king?t:p.k;
    x.sq[2]=t==p.r?p.s:p.r;
    x.sq[3]=king?p.b:t;
    x.piece[3]=make_piece(BLACK,PT_BISHOP);
    return EndgameRegistry::eval_direct(*c.rb,x)==WDL_DRAW;
}

static bool white_capture_draw(P p, int mover) {
    if (mover==0) p.w=p.b;
    else if (mover==2) p.r=p.b;
    else p.s=p.b;
    const auto& bb=BB();
    const U w=bit(p.w), r=bit(p.r), s=bit(p.s);
    return lemmas::eval_bare_king_two_attackers_btm(
        p.k, bb.king[p.w]|bb.rook_attacks(p.r,w|s)|bb.rook_attacks(p.s,w|r))
        ==WDL_DRAW;
}

// G1: necessary, not sufficient, for WTM draws.
static U diagonals(const Bitboards& bb,int q) {
    return bb.ray[RAY_NE][q]|bb.ray[RAY_NW][q]|bb.ray[RAY_SW][q]|bb.ray[RAY_SE][q];
}
static bool gate(P p) {
    const auto& bb=BB();
    const U h=bb.king[p.k], r=bit(p.r), s=bit(p.s);
    const bool near=h&(r|s), aligned=bb.is_diag(p.w,p.b) && !(bb.between[p.w][p.b]&bit(p.k));
    if (!near && !aligned) return false;
    if (bb.is_diag(p.r,p.b)||bb.is_diag(p.s,p.b)) return true;
    if (near) return aligned || ((h&r)&&(h&s));
    return bb.chebyshev[p.w][p.k]==2 && (bb.king[p.w]&(r|s));
}

// F: normalize relative to BK, with near rook at (1,1) and both rooks
// on y=1. Transposition/reflection depend on their actual locations.
static bool fortress(P p) {
    const auto& bb=BB();
    if (!bb.is_orth(p.r,p.s) || !bb.is_diag(p.w,p.b)) return false;
    if (bb.chebyshev[p.k][p.s]<bb.chebyshev[p.k][p.r]) std::swap(p.r,p.s);
    if (bb.chebyshev[p.k][p.r]!=1 || !bb.is_diag(p.k,p.r)) return false;
    const bool tr=sq_file(p.r)==sq_file(p.s);
    const int fx=tr?sq_rank(p.k):sq_file(p.k), fy=tr?sq_file(p.k):sq_rank(p.k);
    auto X=[&](int q){return (tr?sq_rank(q):sq_file(q))-fx;};
    auto Y=[&](int q){return (tr?sq_file(q):sq_rank(q))-fy;};
    const int sx=X(p.r), sy=Y(p.r), wx=X(p.w)*sx, wy=Y(p.w)*sy,
              j=X(p.s)*sx, bx=X(p.b)*sx, by=Y(p.b)*sy;
    // Virtual square (-1,3) must be on the board, even if not occupied.
    if (fx-sx<0 || fx-sx>7 || fy+3*sy<0 || fy+3*sy>7) return false;
    if (j>=2 && ((wx==2&&wy==0)||(wx==3&&wy==-1)))
        return by>=2 && bx==2-by;
    return j<=-2 && wx==-2 && wy==0 && bx==0 && by==2;
}

static bool black_draw(const Ctx&, P, unsigned);

// A(B_stage): all legal White moves admit a draw defense.
static bool white_all(const Ctx& c, P p, unsigned stage) {
    const auto& bb=BB();
    const U w=bit(p.w), k=bit(p.k), r=bit(p.r), s=bit(p.s), b=bit(p.b);
    U km=bb.king[p.w]&~(bb.king[p.k]|k|r|s|bb.bishop_attacks(p.b,k|r|s));
    U ra=bb.rook_attacks(p.r,w|k|s|b)&~(w|k|s);
    U sa=bb.rook_attacks(p.s,w|k|r|b)&~(w|k|r);
    if (bb.is_diag(p.w,p.b) && !(bb.between[p.w][p.b]&(k|s)))
        ra &= bb.between[p.w][p.b]|b;
    if (bb.is_diag(p.w,p.b) && !(bb.between[p.w][p.b]&(k|r)))
        sa &= bb.between[p.w][p.b]|b;
    // Winning White captures refute the entire universal certificate.
    if (((km&b)&&!white_capture_draw(p,0)) ||
        ((ra&b)&&!white_capture_draw(p,2)) ||
        ((sa&b)&&!white_capture_draw(p,3))) return false;
    km&=~b; ra&=~b; sa&=~b;
    while (km) { P z=p; z.w=pop_lsb(km); if (!black_draw(c,z,stage)) return false; }
    while (ra) { P z=p; z.r=pop_lsb(ra); if (!black_draw(c,z,stage)) return false; }
    while (sa) { P z=p; z.s=pop_lsb(sa); if (!black_draw(c,z,stage)) return false; }
    return true;
}

// stage=1 permits F or W1; stage=2 adds the gated W2 certificate.
static bool white_candidate(const Ctx& c, P p, unsigned stage) {
    if (fortress(p) || white_all(c,p,0)) return true;
    const auto& bb=BB();
    return stage>1 && ((bb.king[p.k]&(bit(p.r)|bit(p.s))) ||
           (bb.chebyshev[p.w][p.k]>=3 && !bb.is_orth(p.r,p.s))) &&
           bb.same_sq_color(p.w,p.b) &&
           !bb.is_orth(p.k,p.r) && !bb.is_orth(p.k,p.s) &&
           bb.chebyshev[p.w][p.b]>=2 && bb.chebyshev[p.k][p.b]>=2 &&
           (bb.same_sq_color(p.r,p.b)||bb.same_sq_color(p.s,p.b)) &&
           white_all(c,p,1);
}

// B_stage: B0 or the quiet preimage of the relevant White draw set.
static bool white_draw(const Ctx& c,P p,unsigned stage) {return gate(p) && white_candidate(c,p,stage);}

// Generate only moves that could satisfy the drawing certificate.  A legal
// move outside the candidate set still counts for the stalemate test.
static bool black_draw(const Ctx& c, P p, unsigned stage) {
    const auto& bb=BB();
    const U w=bit(p.w), k=bit(p.k), r=bit(p.r), s=bit(p.s), b=bit(p.b), rs=r|s;
    const U km=bb.king[p.k]&~(bb.king[p.w]|w|b);
    const U db=diagonals(bb,p.b);
    U bm=db&~(w|k);
    U permit=~U(0);
    if (bb.is_orth(p.r,p.k) && !(bb.between[p.r][p.k]&(w|s)))
        permit&=bb.between[p.r][p.k]|r;
    if (bb.is_orth(p.s,p.k) && !(bb.between[p.s][p.k]&(w|r)))
        permit&=bb.between[p.s][p.k]|s;
    bm&=permit;
    bool legal=false;
    U a=km&rs;
    auto king_legal=[&](int q) {
        return !(bb.is_orth(q,p.r)&&!(bb.between[q][p.r]&(w|s|b))) &&
               !(bb.is_orth(q,p.s)&&!(bb.between[q][p.s]&(w|r|b)));
    };
    auto bishop_legal=[&](int q) {return !(bb.between[p.b][q]&(w|k|rs));};
    while (a) {int q=pop_lsb(a);if(king_legal(q)){legal=true;if(capture_draw(c,p,q,true))return true;}}
    a=bm&rs;
    while (a) {int q=pop_lsb(a);if(bishop_legal(q)){legal=true;if(capture_draw(c,p,q,false))return true;}}
    if (stage) {
        const U h1=bb.king[p.r], h2=bb.king[p.s], halo=h1|h2;
        const bool wb=bb.is_diag(p.w,p.b), rb=bool(db&rs);
        const U aa=wb?~bb.between[p.w][p.b]:0;
        U kt=rb?halo|aa:(halo&aa)|(h1&h2);
        if (!rb && (bb.king[p.w]&rs)) kt|=aa;
        a=km&~rs&kt;
        while (a) {int q=pop_lsb(a);if(king_legal(q)){legal=true;P z=p;z.k=q;if(white_candidate(c,z,stage))return true;}}
        a=bm&~rs;
        if (a && !(h1&h2&k)) {
            const U dr=diagonals(bb,p.r)|diagonals(bb,p.s);
            if (!(halo&k)) {
                if (!bb.same_sq_color(p.w,p.b)) a=0;
                else {
                    a&=bb.bishop_attacks(p.w,k)&~k;
                    if (bb.chebyshev[p.w][p.k]!=2 || !(bb.king[p.w]&rs)) a&=dr;
                }
            } else a&=(bb.bishop_attacks(p.w,k)&~k)|dr;
        }
        while (a) {int q=pop_lsb(a);if(bishop_legal(q)){legal=true;P z=p;z.b=q;if(white_candidate(c,z,stage))return true;}}
    }
    if (legal) return false;
    // A legal one-square bishop move proves non-stalemate. A current
    // rook check does too; the rare remainder uses complete move masks.
    if (bb.king[p.b]&db&permit&~(w|k|rs)) return false;
    if (permit!=~U(0) && !(permit&b)) return false;
    const auto m=black_moves(p);
    return !(m.km|m.bm)&&!m.check;
}

static bool init(void** c, const char*, const EndgameRegistry* reg) {
    auto rb=reg->find("KRvKB");
    if (!rb) return false;
    *c=new Ctx{rb};
    return true;
}
static void destroy(void* c) { delete static_cast<Ctx*>(c); }
static uint8_t eval(const void* c, const Position* x) {
    const auto& r=*static_cast<const Ctx*>(c);
    const P p=unpack(*x);
    return x->white_to_move ? (white_draw(r,p,2)?WDL_DRAW:WDL_WIN)
                            : (black_draw(r,p,2)?WDL_DRAW:WDL_LOSS);
}
} // namespace krrvkb_detail

const DecoderSpec* decoder_krrvkb() {
    static const DecoderSpec s={"KRRvKB", WdlMode::UNBOUNDED,
        krrvkb_detail::init,krrvkb_detail::destroy,krrvkb_detail::eval,nullptr};
    return &s;
}
} // namespace syz


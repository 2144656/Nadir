// KBBNvK: finite capture/stalemate draw attractor, no residual table.
// Exhaustive certificates: 5738 shallow W draws, 2 deeper W draws.
#include "../../../core/bitboards.hpp"
#include "../../../core/registry.hpp"
#include <cstdint>
namespace syz {
namespace decoders_5p {
namespace {
using U = uint64_t;
struct P {int w,k,a,b,n;};
struct Ctx {const EndgameRegistry::Entry* kbb; const EndgameRegistry::Entry* kbn;};
constexpr U corners=0x8100000000000081ULL;
constexpr U outer2=0xFFFFC3C3C3C3FFFFULL;
inline bool same(int a,int b) noexcept {unsigned d=a^b;return ((d^(d>>3))&1)==0;}
inline int trans(int a) noexcept {return ((a&7)<<3)|(a>>3);}
inline U occupied(P p) noexcept {return bit(p.w)|bit(p.a)|bit(p.b)|bit(p.n);}
inline U attacks(P p) noexcept {const auto& bb=BB();U o=occupied(p);return bb.king[p.w]|bb.knight[p.n]|bb.bishop_attacks(p.a,o)|bb.bishop_attacks(p.b,o);}
static bool capture_draw(const Ctx& c,P p,int to) noexcept {
    if(to==p.n && same(p.a,p.b))return true;
    Position q{};q.n_pieces=4;q.white_to_move=true;
    q.sq[0]=p.w;q.sq[1]=to;
    q.piece[0]=make_piece(WHITE,PT_KING);q.piece[1]=make_piece(BLACK,PT_KING);
    q.piece[2]=make_piece(WHITE,PT_BISHOP);
    if(to==p.n){q.sq[2]=p.a;q.sq[3]=p.b;q.piece[3]=q.piece[2];return EndgameRegistry::eval_direct(*c.kbb,q)==WDL_DRAW;}
    q.sq[2]=to==p.a?p.b:p.a;q.sq[3]=p.n;q.piece[3]=make_piece(WHITE,PT_KNIGHT);
    return EndgameRegistry::eval_direct(*c.kbn,q)==WDL_DRAW;
}
static bool boundary_draw(const Ctx& c,P p,U att,U legal) noexcept {
    if(!legal)return !(att&bit(p.k));
    U caps=legal&(bit(p.a)|bit(p.b)|bit(p.n));
    while(caps)if(capture_draw(c,p,pop_lsb(caps)))return true;
    return false;
}
inline bool black0(const Ctx& c,P p) noexcept {U a=attacks(p);return boundary_draw(c,p,a,BB().king[p.k]&~a);}
// Two D8 orbits of round-2 draws, normalized by the knight corner.
static bool deep(P p) noexcept {
    if(!(corners&bit(p.n)))return false;
    int f=((p.n&7)?7:0)|((p.n&56)?56:0);
    if((p.k^f)!=18)return false;
    int w=p.w^f,a=p.a^f,b=p.b^f;
    if(a==56||b==56){a=trans(a);b=trans(b);w=trans(w);}
    return (w==21||w==28)&&((a==7&&b==14)||(a==14&&b==7));
}
// Audited necessary support: adjacent N in the outer two rings, or a corner cage.
inline bool shallow_support(P p) noexcept {
    return ((outer2&bit(p.n))&&(BB().king[p.n]&bit(p.k))) ||
           ((corners&bit(p.k))&&BB().chebyshev[p.k][p.n]==3);
}
static bool white_draw(const Ctx& c,P p) noexcept {
    if(!same(p.a,p.b))return false;
    if(!shallow_support(p))return deep(p);
    const auto& bb=BB();U o=occupied(p)|bit(p.k),m;
    // A knight escape is usually the fastest refutation of a draw.
    m=bb.knight[p.n]&~o;while(m){P q=p;q.n=pop_lsb(m);if(!black0(c,q))return false;}
    m=bb.king[p.w]&~(o|bb.king[p.k]);while(m){P q=p;q.w=pop_lsb(m);if(!black0(c,q))return false;}
    m=bb.bishop_attacks(p.a,o)&~o;while(m){P q=p;q.a=pop_lsb(m);if(!black0(c,q))return false;}
    m=bb.bishop_attacks(p.b,o)&~o;while(m){P q=p;q.b=pop_lsb(m);if(!black0(c,q))return false;}
    return true;
}
static bool init(void** out,const char*,const EndgameRegistry* r){if(!r)return false;auto a=r->find("KBBvK"),b=r->find("KBNvK");if(!a||!b)return false;*out=new Ctx{a,b};return true;}
static void destroy(void* raw){delete static_cast<Ctx*>(raw);}
static uint8_t eval(const void* raw,const Position* x){
    const auto& c=*static_cast<const Ctx*>(raw);P p{x->sq[0],x->sq[1],x->sq[2],x->sq[3],x->sq[4]};
    if(x->white_to_move)return white_draw(c,p)?WDL_DRAW:WDL_WIN;
    const auto& bb=BB();U att=attacks(p),legal=bb.king[p.k]&~att;
    if(boundary_draw(c,p,att,legal))return WDL_DRAW;
    if(!same(p.a,p.b))return WDL_LOSS;
    U quiet=legal&~occupied(p);
    // Preimage support for shallow draws, plus the two deep corner-N orbits.
    U support=corners;
    if(outer2&bit(p.n))support|=bb.king[p.n];
    if(corners&bit(p.n))support|=bit(p.n^18);
    quiet&=support;
    while(quiet){P q=p;q.k=pop_lsb(quiet);if(white_draw(c,q))return WDL_DRAW;}
    return WDL_LOSS;
}
} }
const DecoderSpec* decoder_kbbnvk(){static const DecoderSpec spec={"KBBNvK",WdlMode::UNBOUNDED,decoders_5p::init,decoders_5p::destroy,decoders_5p::eval,nullptr};return &spec;}
}

#include "../../../core/bitboards.hpp"
#include "../../../core/registry.hpp"
#include <algorithm>
namespace syz { namespace decoders_5p { namespace {
struct S { unsigned w,k,r,a,b; };
static unsigned tr(unsigned s) noexcept { return ((s&7u)<<3)|(s>>3); }
static S transpose(S s) noexcept { return {tr(s.w),tr(s.k),tr(s.r),tr(s.a),tr(s.b)}; }
static bool pair(S s,unsigned a,unsigned b) noexcept {return (s.a==a&&s.b==b)||(s.a==b&&s.b==a);}
// BK normalized to a1..d1 or b2. Every rule is a finite draw certificate.
static bool cage(S s) noexcept {
    if(s.k==0) {
        if(pair(s,1,8)) {
            if(s.r==9) return true;
            if(s.r>=10&&s.r<=15) return s.w==17||(s.r==10&&s.w==2)||(s.r==11&&s.w==10);
        }
        if(s.w==2&&(s.r==10||s.r==11)) {
            unsigned x=17+9*(s.r-10);
            return pair(s,8,x)||pair(s,8,x+9);
        }
        return false;
    }
    if(s.k==9) return s.r==0&&(pair(s,1,8)||(pair(s,3,24)&&s.w!=11&&s.w!=25));
    if(s.k>3) return false;
    // BK on noncorner edge, rook diagonally adjacent, bishops flank BK.
    // White king on the opposite side; signed file tests prevent wraparound.
    for(int d:{-1,1}) {
        int k=int(s.k), f=k+d;
        if(f<0||f>7||s.r!=unsigned(f+8)||!pair(s,unsigned(f),s.k+8)) continue;
        int dx=(int(s.w&7)-k)*(-d), y=int(s.w>>3);
        if((dx==2&&y<=2)||(dx==1&&y==2)) return true;
    }
    return false;
}
static bool wdraw(S s) noexcept {
    unsigned k=s.k;
    unsigned flip=((k&7)>3?7u:0u)|((k>>3)>3?56u:0u);
    s={s.w^flip,s.k^flip,s.r^flip,s.a^flip,s.b^flip};
    if((s.k>>3)>(s.k&7))s=transpose(s);
    if(cage(s)) return true;
    return (s.k==0||s.k==9)&&cage(transpose(s));
}
static bool init(void** ctx,const char*,const EndgameRegistry* reg) {
    auto e=reg?reg->find("KBBvK"):nullptr;
    if(!e)return false;
    *ctx=const_cast<EndgameRegistry::Entry*>(e);return true;
}
static uint8_t eval(const void* ctx,const Position* p) {
    S s{p->sq[0],p->sq[1],p->sq[2],p->sq[3],p->sq[4]};
    const auto& bb=BB();
    if(p->white_to_move) return bb.is_diag(s.a,s.b)&&wdraw(s)?WDL_DRAW:WDL_WIN;
    uint64_t rb=bit(s.r),ab=bit(s.a),bbm=bit(s.b),occ=bit(s.w)|rb|ab|bbm;
    uint64_t att=bb.king[s.w]|bb.rook_attacks(s.r,occ)|bb.bishop_attacks(s.a,occ)|bb.bishop_attacks(s.b,occ);
    uint64_t legal=bb.king[s.k]&~att;
    if(!legal)return (att&bit(s.k))?WDL_LOSS:WDL_DRAW;
    if(legal&rb) {
        Position q=*p;q.n_pieces=4;q.white_to_move=true;q.sq[1]=s.r;q.sq[2]=s.a;q.sq[3]=s.b;q.piece[2]=q.piece[3]=make_piece(WHITE,PT_BISHOP);
        if(EndgameRegistry::eval_direct(*static_cast<const EndgameRegistry::Entry*>(ctx),q)==WDL_DRAW)return WDL_DRAW;
    }
    if(!bb.is_diag(s.a,s.b)) return WDL_LOSS;
    // Only boundary and near-corner diagonal destinations can be cages.
    constexpr uint64_t support=0xffc381818181c3ffULL;
    uint64_t quiet=legal&~occ&support;
    while(quiet){s.k=pop_lsb(quiet);if(wdraw(s))return WDL_DRAW;}
    return WDL_LOSS;
}
}} // namespaces
const DecoderSpec* decoder_krbbvk(){static const DecoderSpec spec={"KRBBvK",WdlMode::UNBOUNDED,decoders_5p::init,nullptr,decoders_5p::eval,nullptr};return &spec;}
}

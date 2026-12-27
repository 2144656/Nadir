#include "../../../core/bitboards.hpp"
#include "../../../core/registry.hpp"
namespace syz {
namespace bbb {
struct Board { unsigned w,k,a,b,c; }; // c is minority bishop, a/b majority
static inline unsigned color(unsigned s) { return (s^(s>>3))&1; }
static inline bool normalize(Board& p) {
    if(color(p.a)==color(p.b)) return color(p.a)!=color(p.c);
    if(color(p.a)==color(p.c)) { unsigned t=p.b;p.b=p.c;p.c=t; }
    else { unsigned t=p.a;p.a=p.c;p.c=t; }
    return true;
}
static inline uint64_t occ(Board p) { return bit(p.w)|bit(p.a)|bit(p.b)|bit(p.c); }
static inline uint64_t attacks(Board p) {
    const auto& bb=BB(); const auto o=occ(p);
    return bb.king[p.w]|bb.bishop_attacks(p.a,o)|bb.bishop_attacks(p.b,o)|bb.bishop_attacks(p.c,o);
}
static inline uint64_t legal_black(Board p,uint64_t att) { return BB().king[p.k]&~att; }
static bool cap_draw(const EndgameRegistry::Entry& sub,Board p,unsigned dest) {
    if(dest==p.c) return true;
    Position ch{};ch.n_pieces=4;ch.white_to_move=true;ch.ep_sq=NO_EP;
    ch.sq[0]=p.w;ch.sq[1]=dest;ch.sq[2]=dest==p.a?p.b:p.a;ch.sq[3]=p.c;
    ch.piece[0]=make_piece(WHITE,PT_KING);ch.piece[1]=make_piece(BLACK,PT_KING);
    ch.piece[2]=ch.piece[3]=make_piece(WHITE,PT_BISHOP);
    return EndgameRegistry::eval_direct(sub,ch)==WDL_DRAW;
}
static inline bool black_base(const EndgameRegistry::Entry& sub,Board p,uint64_t att,uint64_t legal) {
    if(!legal) return !(att&bit(p.k));
    if(legal&bit(p.c)) return true;
    if((legal&bit(p.a))&&cap_draw(sub,p,p.a)) return true;
    if((legal&bit(p.b))&&cap_draw(sub,p,p.b)) return true;
    return false;
}
template<class F> static bool any_white(Board p,F f) {
    const auto& bb=BB(); const uint64_t o=occ(p)|bit(p.k);
    uint64_t d=bb.king[p.w]&~(o|bb.king[p.k]);
    while(d) { Board q=p;q.w=pop_lsb(d);if(f(q)) return true; }
    for(unsigned i=0;i<3;++i) {
        unsigned s=i==0?p.a:i==1?p.b:p.c;
        d=bb.bishop_attacks(s,o)&~o;
        while(d) { Board q=p;unsigned t=pop_lsb(d);if(i==0)q.a=t;else if(i==1)q.b=t;else q.c=t;if(f(q))return true; }
    }
    return false;
}
}
}

#ifndef BBB_AUDIT_ONLY
namespace syz {
namespace bbb {
// Orient the defending king to a1..d1, just as the KBBvK edge fortress.
static bool fortress(Board p, bool white) {
    const auto& bb=BB();
    if (bb.chebyshev[p.w][p.k]!=2 || !(bit(p.k)&(FILE_A_BB|FILE_H_BB|RANK_1_BB|RANK_8_BB))) return false;
    if (white && (bb.chebyshev[p.k][p.c]!=1 || color(p.k)==color(p.c))) return false;
    if (!white && bb.chebyshev[p.k][p.c]!=2) return false;
    if (p.k>=8 && p.k<56) {
        auto transpose=[](unsigned s){return (s>>3)|((s&7)<<3);};
        p.w=transpose(p.w);p.k=transpose(p.k);p.a=transpose(p.a);p.b=transpose(p.b);p.c=transpose(p.c);
    }
    const unsigned flip=(p.k>=56?56:0)^((p.k&7)>3?7:0);
    p.w^=flip;p.k^=flip;p.a^=flip;p.b^=flip;p.c^=flip;
    if (white && p.k==0) {
        // Remaining diagonal stabilizer exchanges a2 and b1.
        return (p.c==8 && (p.w==2||p.w==10)) ||
               (p.c==1 && (p.w==16||p.w==17));
    }
    if(p.c!=0) return false;
    if(white ? (p.k!=1 || (p.w!=3 && p.w!=11 && p.w!=18)) : (p.k!=2 || p.w!=18)) return false;
    // At least one majority bishop lies on b3,c4,d5,e6,f7,g8.
    return ((bit(p.a)|bit(p.b)) & (0x4020100804020000ULL)) != 0;
}
static bool init(void** ctx,const char*,const EndgameRegistry* reg) {
    if(!reg)return false;
    const auto* sub=reg->find("KBBvK");
    if(!sub)return false;
    *ctx=const_cast<EndgameRegistry::Entry*>(sub);return true;
}
static uint8_t eval(const void* ctx,const Position* pos) {
    Board p{pos->sq[0],pos->sq[1],pos->sq[2],pos->sq[3],pos->sq[4]};
    if(!normalize(p))return WDL_DRAW;
    if(pos->white_to_move)return fortress(p,true)?WDL_DRAW:WDL_WIN;
    const auto att=attacks(p);const auto legal=legal_black(p,att);
    // In the normalized c1/a1 cage, b1 is the only possible safe
    // move adjacent to the minority bishop (b2 is attacked by it).
    if((legal & BB().king[p.c]) && fortress(p,false))return WDL_DRAW;
    return black_base(*static_cast<const EndgameRegistry::Entry*>(ctx),p,att,legal)?WDL_DRAW:WDL_LOSS;
}
}
const DecoderSpec* decoder_kbbbvk() {
    static const DecoderSpec spec={"KBBBvK",WdlMode::UNBOUNDED,bbb::init,nullptr,bbb::eval,nullptr};return &spec;
}
}

#endif

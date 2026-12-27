// Exact symbolic WDL decoder for KBvKB (unbounded).
#include "../../../core/bitboards.hpp"
#include "../../../core/registry.hpp"
#include <algorithm>
#include <new>
namespace syz { namespace kqbvkb_r3 {
using U=uint64_t;
struct S { int a,k,q,w,z; };
struct Moves { U k,q,b; };
struct Ctx { const EndgameRegistry::Entry *bb,*qb,*qbare; };
static inline bool edge(int x) noexcept {return (x&7)%7==0||(x>>3)%7==0;}
static inline bool corner(int x) noexcept {return (x&7)%7==0&&(x>>3)%7==0;}
static inline bool cage(const S& s) noexcept {return corner(s.q)&&((s.a^s.q)==1||(s.a^s.q)==8)&&((s.w^s.q)==((s.a^s.q)^9));}
static inline bool support(const S& s) noexcept {return BB().is_diag(s.a,s.z)||(cage(s)&&BB().is_diag(s.q,s.z));}
static inline bool loss_support(const S& s) noexcept {return edge(s.a)&&(BB().king[s.a]&bit(s.w))&&!BB().same_sq_color(s.a,s.w)&&!BB().is_diag(s.q,s.z);}
static inline bool fortress(const S& s) noexcept {
    const auto& b=BB();
    return corner(s.z)&&((s.k^s.z)==1||(s.k^s.z)==8)&&b.is_diag(s.a,s.z)&&
           (b.between[s.a][s.z]&bit(s.q))&&!b.same_sq_color(s.w,s.z);
}
static inline bool qhits(int q,int k,U occ) noexcept {const auto& b=BB();return (b.is_diag(q,k)||b.is_orth(q,k))&&!(b.between[q][k]&occ);}
static inline bool bhits(int q,int k,U occ) noexcept {const auto& b=BB();return b.is_diag(q,k)&&!(b.between[q][k]&occ);}
static inline U diag(int a) noexcept {const auto& b=BB();return b.ray[RAY_NE][a]|b.ray[RAY_NW][a]|b.ray[RAY_SW][a]|b.ray[RAY_SE][a];}
static inline U quiet_support(const S& s) noexcept {return diag(s.a)|(cage(s)?diag(s.q):0);}
static inline bool white_check(const S& s) noexcept {return bhits(s.z,s.a,bit(s.k)|bit(s.q)|bit(s.w));}
static inline bool black_check(const S& s) noexcept {return qhits(s.q,s.k,bit(s.a)|bit(s.w)|bit(s.z))||bhits(s.w,s.k,bit(s.a)|bit(s.q)|bit(s.z));}
static Moves white_moves(const S& s) noexcept {
    const auto& b=BB();const U A=bit(s.a),K=bit(s.k),Q=bit(s.q),W=bit(s.w),Z=bit(s.z),o=A|K|Q|W|Z;
    Moves m{b.king[s.a]&~(b.king[s.k]|Q|W|b.bishop_attacks(s.z,o^A)),
            b.queen_attacks(s.q,o)&~(A|W|K),b.bishop_attacks(s.w,o)&~(A|Q|K)};
    if(b.is_diag(s.a,s.z)){U line=b.between[s.a][s.z];if(!(line&(K|W)))m.q&=line|Z;if(!(line&(K|Q)))m.b&=line|Z;}
    return m;
}
static Moves black_moves(const S& s) noexcept {
    const auto& b=BB();const U A=bit(s.a),K=bit(s.k),Q=bit(s.q),W=bit(s.w),Z=bit(s.z),o=A|K|Q|W|Z;
    Moves m{b.king[s.k]&~(b.king[s.a]|b.queen_attacks(s.q,o^K)|b.bishop_attacks(s.w,o^K)|Z),0,b.bishop_attacks(s.z,o)&~(A|K)};
    if(qhits(s.q,s.k,A|W))m.b&=b.between[s.q][s.k]|Q;
    if(bhits(s.w,s.k,A|Q))m.b&=b.between[s.w][s.k]|W;
    return m;
}
static uint8_t four(const EndgameRegistry::Entry* e,int a,int k,int x,int y,bool wt,int xp,int yp) noexcept {
    Position p{};p.n_pieces=4;p.ep_sq=NO_EP;p.white_to_move=wt;
    p.sq[0]=a;p.sq[1]=k;p.sq[2]=x;p.sq[3]=y;
    p.piece[0]=make_piece(WHITE,PT_KING);p.piece[1]=make_piece(BLACK,PT_KING);p.piece[2]=xp;p.piece[3]=yp;
    return EndgameRegistry::eval_direct(*e,p);
}
static inline uint8_t bb_child(const Ctx& c,const S& s,int k,int z) noexcept {return four(c.bb,s.a,k,s.w,z,true,make_piece(WHITE,PT_BISHOP),make_piece(BLACK,PT_BISHOP));}
static inline uint8_t qb_child(const Ctx& c,const S& s,int k,int z) noexcept {return four(c.qb,s.a,k,s.q,z,true,make_piece(WHITE,PT_QUEEN),make_piece(BLACK,PT_BISHOP));}
static inline uint8_t bare_child(const Ctx& c,const S& s) noexcept {return four(c.qbare,s.a,s.k,s.q,s.w,false,make_piece(WHITE,PT_QUEEN),make_piece(WHITE,PT_BISHOP));}
static uint8_t queen_capture(const Ctx& c,const S& s) noexcept {
    const auto& b=BB();const U A=bit(s.a),K=bit(s.k),Q=bit(s.q),W=bit(s.w),Z=bit(s.z);
    uint8_t v=WDL_LOSS;
    if(bhits(s.z,s.q,A|K|W)&&!bhits(s.w,s.k,A|Q))v=2-bb_child(c,s,s.k,s.q);
    if(v!=WDL_WIN&&(b.king[s.k]&Q)&&!(b.king[s.a]&Q)&&!bhits(s.w,s.q,A|Z))v=std::max(v,uint8_t(2-bb_child(c,s,s.q,s.z)));
    return v;
}
static uint8_t captures(const Ctx& c,const S& s,Moves m) noexcept {
    const U Q=bit(s.q),W=bit(s.w);uint8_t v=WDL_LOSS;
    if(m.b&Q)v=2-bb_child(c,s,s.k,s.q);
    if(v!=WDL_WIN&&(m.k&Q))v=std::max(v,uint8_t(2-bb_child(c,s,s.q,s.z)));
    if(v!=WDL_WIN&&(m.b&W))v=std::max(v,uint8_t(2-qb_child(c,s,s.k,s.w)));
    if(v!=WDL_WIN&&(m.k&W))v=std::max(v,uint8_t(2-qb_child(c,s,s.w,s.z)));
    return v;
}
static bool white_nonwin(const Ctx& c,const S& s,int depth) noexcept;
static bool black_nonloss(const Ctx& c,const S& s,int depth) noexcept {
    if(queen_capture(c,s)!=WDL_LOSS)return true;
    const U W=bit(s.w),Q=bit(s.q);Moves m=black_moves(s);
    if((m.b&W)&&qb_child(c,s,s.k,s.w)!=WDL_WIN)return true;
    if((m.k&W)&&qb_child(c,s,s.w,s.z)!=WDL_WIN)return true;
    if(!(m.k|m.b))return !black_check(s);
    if(!depth)return false;
    const U sup=quiet_support(s);
    if(sup&bit(s.z)){U km=m.k&~(W|Q);while(km){S t=s;t.k=pop_lsb(km);if(white_nonwin(c,t,depth-1))return true;}}
    U bm=m.b&sup&~(W|Q);while(bm){S t=s;t.z=pop_lsb(bm);if(white_nonwin(c,t,depth-1))return true;}
    return false;
}
static bool white_nonwin(const Ctx& c,const S& s,int depth) noexcept {
    if(!support(s))return false;
    if(fortress(s))return true;
    if(depth){const auto& b=BB();if(!b.is_diag(s.a,s.z)||!(b.between[s.a][s.z]&bit(s.q))||corner(s.z))depth=0;
        else if(depth==2&&(!edge(s.k)||b.same_sq_color(s.w,s.z)))depth=1;}
    Moves m=white_moves(s);const U Z=bit(s.z);
    if(m.k&Z){S t=s;t.a=s.z;if(bare_child(c,t)==WDL_LOSS)return false;}
    if(m.q&Z){S t=s;t.q=s.z;if(bare_child(c,t)==WDL_LOSS)return false;}
    if(m.b&Z){S t=s;t.w=s.z;if(bare_child(c,t)==WDL_LOSS)return false;}
    U qm=m.q&~Z;while(qm){S t=s;t.q=pop_lsb(qm);if(!black_nonloss(c,t,depth))return false;}
    U km=m.k&~Z;while(km){S t=s;t.a=pop_lsb(km);if(!black_nonloss(c,t,depth))return false;}
    U bm=m.b&~Z;while(bm){S t=s;t.w=pop_lsb(bm);if(!black_nonloss(c,t,depth))return false;}
    return true;
}
static bool white_loss(const Ctx& c,const S& s) noexcept {
    if(!loss_support(s))return false;
    Moves m=white_moves(s);const U Z=bit(s.z);
    if(!(m.k|m.q|m.b))return white_check(s);
    if((m.k|m.q|m.b)&Z)return false;
    while(m.q){S t=s;t.q=pop_lsb(m.q);if(queen_capture(c,t)!=WDL_WIN)return false;}
    while(m.k){S t=s;t.a=pop_lsb(m.k);if(queen_capture(c,t)!=WDL_WIN)return false;}
    while(m.b){S t=s;t.w=pop_lsb(m.b);if(queen_capture(c,t)!=WDL_WIN)return false;}
    return true;
}
static uint8_t eval(const void* raw,const Position* p) noexcept {
    const auto& c=*static_cast<const Ctx*>(raw);S s{p->sq[0],p->sq[1],p->sq[2],p->sq[3],p->sq[4]};
    if(p->white_to_move){if(!white_nonwin(c,s,2))return WDL_WIN;return white_loss(c,s)?WDL_LOSS:WDL_DRAW;}
    Moves m=black_moves(s);if(!(m.k|m.b))return black_check(s)?WDL_LOSS:WDL_DRAW;
    uint8_t v=captures(c,s,m);if(v==WDL_WIN)return v;
    U W=bit(s.w),Q=bit(s.q),sup=quiet_support(s);U km=(sup&bit(s.z))?m.k&~(W|Q):0,bm=m.b&sup&~(W|Q);
    if(edge(s.a)&&(BB().king[s.a]&W)&&!BB().same_sq_color(s.a,s.w)){
        U x=km;while(x){S t=s;t.k=pop_lsb(x);if(white_loss(c,t))return WDL_WIN;}
        x=bm;while(x){S t=s;t.z=pop_lsb(x);if(white_loss(c,t))return WDL_WIN;}
    }
    if(v==WDL_DRAW)return v;
    while(km){S t=s;t.k=pop_lsb(km);if(white_nonwin(c,t,2))return WDL_DRAW;}
    while(bm){S t=s;t.z=pop_lsb(bm);if(white_nonwin(c,t,2))return WDL_DRAW;}
    return WDL_LOSS;
}
static bool init(void** ctx,const char*,const EndgameRegistry* r){
    if(!r)return false;
    auto bb=r->find("KBvKB"),qb=r->find("KQvKB"),qbare=r->find("KQBvK");
    if(!bb||!qb||!qbare)return false;
    *ctx=new(std::nothrow) Ctx{bb,qb,qbare};
    return *ctx!=nullptr;
}
static void destroy(void* p){delete static_cast<Ctx*>(p);}
} // namespace kqbvkb_r3
const DecoderSpec* decoder_kqbvkb(){static const DecoderSpec spec={"KQBvKB",WdlMode::UNBOUNDED,kqbvkb_r3::init,kqbvkb_r3::destroy,kqbvkb_r3::eval,nullptr};return &spec;}
} // namespace syz

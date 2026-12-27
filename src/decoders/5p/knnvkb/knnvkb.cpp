#include "../../../core/registry.hpp"
#include "../../../core/bitboards.hpp"
#include "../../../core/canonical.hpp"

namespace syz { namespace knnvkb {
using U = uint64_t;
constexpr U EDGE=0xff818181818181ffULL, CORNER=0x8100000000000081ULL;
struct P { int k,h,a,c,b; bool t; }; // t = Black to move
static inline U knights(P p) {return bit(p.a)|bit(p.c);}
// Check by a bishop along an unblocked diagonal; endpoints do not matter.
static inline bool sees(const Bitboards& bb,int a,int b,U blockers) {
    return ((a^b)&7)&&((a^b)&56)&&bb.line[a][b]&&!(bb.between[a][b]&blockers);
}
// A single mate certificate for both turns. In the locally legal domain
// any checking knight is unique. For BTM use the actual checking square;
// for WTM use a legal jump to a checking square.
static bool whiteMateBoth(const Bitboards& bb,P p) {
    U kings=bit(p.k)|bit(p.h),cand=bb.knight[p.h] & (p.t?knights(p):~(kings|knights(p)));
    if(!cand)return false;
    U escape=bb.king[p.h]&~(bb.king[p.k]|bit(p.b));
    for(int i=0;i<2;++i) {
        int s=i?p.c:p.a,other=i?p.a:p.c;
        U m=(p.t?bit(s):bb.knight[s])&cand,need=escape&~bb.knight[other];
        while(m) {
            int d=pop_lsb(m);
            if(need&~bb.knight[d])continue;
            U stationary=kings|bit(other);
            if(d==p.b||(!sees(bb,p.b,p.k,stationary|bit(d))&&!sees(bb,p.b,d,stationary)))return true;
        }
    }
    return false;
}
// In a corner bishop mate, the only legal king/blocker geometry is
// WK=a1, BK=c2, N=a2, B=b2 (or a D8 image). See proof in NOTES.
static bool blackWin(P p) {
    if(!(CORNER&bit(p.k)))return false;
    int delta=p.k^p.h;
    if(delta!=10&&delta!=17)return false;
    const auto& bb=BB();
    int blocker=p.k^(delta==10?8:1),target=p.k^9;
    U ns=knights(p);
    if(!(ns&bit(blocker)))return false;
    if(!p.t)return p.b==target&&!(bb.knight[target]&ns);
    if((bb.knight[target]|bb.knight[p.h])&ns)return false;
    return sees(bb,p.b,target,bit(p.k)|bit(p.h)|ns);
}
// Map only the near-corner representatives, via SDK symmetry table.
// First map black king into the a1/a2 triangle; remaining diagonal symmetry
// is considered separately. No dependence on knight order.
static int transform(int h) {
    int t=((h>>2)&1)|((h>>4)&2);
    // After reflecting the corner to a1, transpose a b-file king to a2.
    if((h^(h>>2))&1)t=4|(t^((t&1)<<1));
    return t;
}
static inline P apply(const SymmetryTables& sym,P p,int t) {
    return {sym.d8[t][p.k],sym.d8[t][p.h],sym.d8[t][p.a],sym.d8[t][p.c],sym.d8[t][p.b],p.t};
}
static bool deeperGate(const Bitboards& bb,P p) {
    return (0xc3810000000081c3ULL & bit(p.h)) && bb.chebyshev[p.h][p.k]<=3;
}
#include "knnvkb_data.hpp"
// Exact relational preimage of the 582 locally legal nonterminal Black-to-move losses.
// The target is known legal and contains the same bishop. Matching all
// stationary pieces and one king/knight jump proves the quiet move legal.
static bool residualPreimage(const Bitboards& bb,P p) {
    const auto& sym=SYM();int t=transform(p.h);p=apply(sym,p,t);
    int flips=p.h==0?2:1;
    for(int f=0;f<flips;++f) {
        if(f)p=apply(sym,p,4);
        U ns=knights(p);uint32_t b=1u<<(p.b>>1);
        bool light=(p.b^(p.b>>3))&1;
        for(unsigned j=0;j+1<sizeof(groups)/sizeof(*groups);++j) {
            auto g=groups[j]; if((g.hk&64)!=p.h*8)continue;
            int k=g.hk&63;bool same=k==p.k;
            if(!same&&(p.t||!(bb.king[p.k]&bit(k))))continue;
            for(int i=g.start;i<groups[j+1].start;++i) {
                auto e=entries[i];
                if(!((light?lightMasks[e>>13]:darkMasks[(e>>8)&31])&b))continue;
                U target=bit(anchors[e&3])|bit((e>>2)&63);
                if(p.t||!same) {if(target==ns)return true;continue;}
                U common=ns&target;
                if(common&&common!=ns&&(bb.knight[ctz64(ns&~common)]&(target&~common)))return true;
            }
        }
    }
    return false;
}

static uint8_t eval(const void*,const Position* pos) {
    P p{pos->sq[0],pos->sq[1],pos->sq[2],pos->sq[3],pos->sq[4],!pos->white_to_move};
    if(!(EDGE&bit(p.h)))return blackWin(p)?(p.t?WDL_WIN:WDL_LOSS):WDL_DRAW;
    const auto& bb=BB();
    bool w=whiteMateBoth(bb,p)||(deeperGate(bb,p)&&residualPreimage(bb,p));

    return w?(p.t?WDL_LOSS:WDL_WIN):WDL_DRAW;
}
} // namespace knnvkb
const DecoderSpec* decoder_knnvkb() {
    static const DecoderSpec spec={"KNNvKB",WdlMode::UNBOUNDED,nullptr,nullptr,knnvkb::eval,nullptr};
    return &spec;
}
} // namespace syz

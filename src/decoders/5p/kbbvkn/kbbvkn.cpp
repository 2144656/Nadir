// KBBvKN: opposite-color capture/fork certificates, same-color corner cage,
// quiet pressure certificates, rare Black-win preimage, and WTM witness basis.
// UNBOUNDED WDL. No direct BTM residual bits are stored.
#include "../../../core/bitboards.hpp"
#include "../../../core/canonical.hpp"
#include "../../../core/lookahead.hpp"
#include "../../../core/registry.hpp"
#include "../../../core/row_codec.hpp"
#include <algorithm>
#include <cstdint>

namespace syz { namespace decoders_5p { namespace kbbvkn_detail {
static unsigned color(int s) noexcept { return (s ^ (s >> 3)) & 1; }
static bool corner(int s) noexcept { return (s == 0 || s == 7 || s == 56 || s == 63); }
static uint64_t occupied(int w,int k,int a,int b,int n) noexcept {
    return bit(w)|bit(k)|bit(a)|bit(b)|bit(n);
}
// Preconditions: BTM, opposite-colored bishops, locally legal. The other
// bishop cannot defend a bishop captured by BK. A knight capture is legal iff
// the remaining bishop does not check BK with the knight on its capture square.
static bool legal_bishop_capture(const Bitboards& bb,int w,int k,int a,int b,int n,uint64_t occ) noexcept {
    uint64_t bishops=bit(a)|bit(b);
    if (bb.king[k]&bishops&~bb.king[w]) return true;
    uint64_t targets=bb.knight[n]&bishops;
    if (!targets) return false;
    int victim=ctz64(targets); // knight attacks only one square color
    int other=victim==a?b:a;
    return !(bb.bishop_attacks(other,occ^bit(n))&bit(k));
}
// WTM royal fork certificate (opposite-colored bishops, a legal board).
// The victim and WK share a color; the other bishop is the only piece
// which could capture the checking knight. WK cannot uncover a check by
// the other bishop when evading check (opposite color). The fork capture
// answers any discovered check by the victim itself. BUT the knight must
// not be pinned on the other bishop's diagonal (important for branch 2).
static bool fork_nonwin(const Bitboards& bb,int w,int k,int victim,int other,int n,uint64_t occ) noexcept {
    if (!(bb.bishop_attacks(other,occ)&bit(n))) return true;
    if (bb.bishop_attacks(other,occ^bit(n))&bit(k)) return false; // pin veto
    // Other bishop can capture N. If BK can recapture or is stalemated,
    // the capture does not win KBBvK. N checks WK, so WK cannot guard N.
    if (bb.king[k]&bit(n)) return true;
    uint64_t att=bb.bishop_attacks(victim,bit(w))|bb.bishop_attacks(n,bit(w));
    return !(att&bit(k))&&!(bb.king[k]&~(bb.king[w]|att));
}
static bool unanswerable_fork(const Bitboards& bb,int w,int k,int a,int b,int n,uint64_t occ) noexcept {
    int victim=color(w)==color(a)?a:b, other=victim==a?b:a;
    uint64_t dest=bb.knight[n]&bb.knight[w]&bb.knight[victim]&~occ;
    while(dest){
        int t=pop_lsb(dest);
        uint64_t o=(occ^bit(n))|bit(t);
        if ((bb.bishop_attacks(a,o)|bb.bishop_attacks(b,o))&bit(k)) continue;
        if (fork_nonwin(bb,w,k,victim,other,t,o)) return true;
    }
    return false;
}
// The only same-color mating cage up to D8 (exhaustive support result).
// Normalize BK=a1, BN=a2, WK=c2. B on b2 is mate; WTM can enter it
// with an unobstructed move to b2. The king cannot itself enter the cage
// on WTM since an existing b2 bishop would make the parent illegal.
static bool same_cage(const Bitboards& bb,int w,int k,int a,int b,int n,bool white) noexcept {
    if(!corner(k)||color(a)!=color(k)||!(bb.king[k]&bit(n))||color(n)==color(k)) return false;
    int mask=((k&7)?7:0)^((k&56)?56:0);
    w^=mask; a^=mask; b^=mask; n^=mask;
    if(n==1){w=SYM().d8[4][w];a=SYM().d8[4][a];b=SYM().d8[4][b];n=8;}
    if(n!=8||w!=10)return false;
    if(!white)return a==9||b==9;
    uint64_t occ=occupied(w,0,a,b,n);
    return ((bb.bishop_attacks(a,occ)|bb.bishop_attacks(b,occ))&bit(9))!=0;
}
// Exact terminal test for locally legal WTM: a knight check cannot be
// blocked, and the checking knight cannot be reached by WK itself.
static bool white_mated(const Bitboards& bb,int w,int k,int a,int b,int n) noexcept {
    if (!(bb.knight[n]&bit(w))) return false;
    if (bb.king[w]&~(bb.king[k]|bb.knight[n]|bit(a)|bit(b))) return false;
    uint64_t occ=occupied(w,k,a,b,n);
    return !((bb.bishop_attacks(a,occ)|bb.bishop_attacks(b,occ))&bit(n));
}
// Every White reply concedes an immediate bishop capture or royal fork.
// If White takes N, use exact lower-material WDL. No recursive probing.
static bool forced_nonwin(const EndgameRegistry& reg,const Position& p) {
    const auto& bb=BB();int w=p.sq[0],k=p.sq[1],a=p.sq[2],b=p.sq[3],n=p.sq[4];
    uint64_t occ=occupied(w,k,a,b,n),bs=bit(a)|bit(b);
    uint64_t km=bb.king[w]&~(bb.king[k]|bb.knight[n]|bs);
    // If a capture of N wins KBBvK, no certificate. Each such capture
    // is legal: N is the only nonking attacker and the kings are nonadjacent.
    uint64_t aa=bb.bishop_attacks(a,occ),ab=bb.bishop_attacks(b,occ);
    if((km|aa|ab)&bit(n)){
        Position q=p;q.n_pieces=4;q.white_to_move=false;
        q.piece[4]=0;q.sq[4]=NO_SQUARE;
        if(km&bit(n)){
            q.sq[0]=n;
            if(reg.eval_subposition(q)==WDL_LOSS)return false;
            q.sq[0]=w;
        }
        if((aa|ab)&bit(n)){
            q.sq[(aa&bit(n))?2:3]=n;
            sort_identical_pieces(q);
            if(reg.eval_subposition(q)==WDL_LOSS)return false;
        }
    }
    // White king quiet moves: all legal by the mask. White bishop quiet
    // moves are legal iff WK is not in knight check. The two bishop
    // colors mean at most one bishop can capture the knight.
    auto cert=[&](int x,int d,int e,uint64_t o){
        return legal_bishop_capture(bb,x,k,d,e,n,o)||unanswerable_fork(bb,x,k,d,e,n,o);
    };
    km&=~occ;
    while(km){int x=pop_lsb(km);if(!cert(x,a,b,(occ^bit(w))|bit(x)))return false;}
    if(bb.knight[n]&bit(w))return true;
    aa&=~occ;ab&=~occ;
    while(aa){int x=pop_lsb(aa);if(!cert(w,x,b,(occ^bit(a))|bit(x)))return false;}
    while(ab){int x=pop_lsb(ab);if(!cert(w,a,x,(occ^bit(b))|bit(x)))return false;}
    return true;
}
// BTM quiet-move nonloss preimage, gated by direct attack on either bishop
// or check. All candidates are legal; every WTM reply is certified.
static bool pressure_nonloss(const EndgameRegistry& reg,const Position& p) {
    const auto& bb=BB();int w=p.sq[0],k=p.sq[1],a=p.sq[2],b=p.sq[3],n=p.sq[4];
    uint64_t occ=occupied(w,k,a,b,n),bs=bit(a)|bit(b);
    uint64_t knight_to=bb.knight[n]&~occ;
    uint64_t king_to=bb.king[k]&~(occ|bb.king[w]);
    // Removing N exposes at most one bishop attack on BK. If there is
    // such a ray, the only legal knight destinations are on that ray.
    // For a pinned knight this intersection is automatically empty.
    uint64_t xray=bb.bishop_attacks(k,occ^bit(n))&bs;
    bool check=false;
    if(xray){uint64_t between=bb.between[k][ctz64(xray)];
        check=!(between&bit(n));knight_to&=between;
    }
    uint64_t ka=bb.bishop_attacks(a,occ^bit(k))|bb.bishop_attacks(b,occ^bit(k));
    king_to&=~ka;
    if(!king_to&&!knight_to)return !check; // no capture (caller has ruled it out)
    uint64_t candidates=knight_to;
    if(!(bb.king[k]&bs&~bb.king[w]))candidates&=bb.knight[w]|bb.knight[a]|bb.knight[b];
    Position q=p;q.white_to_move=true;
    while(candidates){q.sq[4]=pop_lsb(candidates);if(forced_nonwin(reg,q))return true;}
    q.sq[4]=n;
    candidates=king_to;
    if(!(bb.knight[n]&bs))candidates&=bb.king[a]|bb.king[b];
    while(candidates){q.sq[1]=pop_lsb(candidates);if(forced_nonwin(reg,q))return true;}
    return false;
}
// Coinductive two-check loop. At q and q2 the knight checks the king.
// Every White reply either concedes C, or allows the other checking state.
// q2 returns to q exactly (same five squares), not merely by symmetry.
static bool check_capture_nonwin(const EndgameRegistry& reg,const Position& p) {
    const auto& bb=BB();int w=p.sq[0],k=p.sq[1],a=p.sq[2],b=p.sq[3],n=p.sq[4];
    uint64_t o=occupied(w,k,a,b,n);
    int victim=color(n)==color(a)?a:b;
    if(!(bb.bishop_attacks(victim,o)&bit(n)))return true;
    Position q=p;q.n_pieces=4;q.white_to_move=false;q.piece[4]=0;q.sq[4]=NO_SQUARE;
    q.sq[victim==a?2:3]=n;sort_identical_pieces(q);
    return reg.eval_subposition(q)!=WDL_LOSS;
}
static bool base_cert(const Bitboards& bb,int w,int k,int a,int b,int n,uint64_t o) {
    return legal_bishop_capture(bb,w,k,a,b,n,o)||unanswerable_fork(bb,w,k,a,b,n,o);
}
static bool cycle_nonwin(const EndgameRegistry& reg,const Position& p) {
    const auto& bb=BB();int w=p.sq[0],k=p.sq[1],a=p.sq[2],b=p.sq[3],n=p.sq[4];
    if(!(bb.knight[n]&bit(w)))return false;
    if(!check_capture_nonwin(reg,p))return false;
    uint64_t fixed=bit(k)|bit(a)|bit(b);
    uint64_t km=bb.king[w]&~(fixed|bb.king[k]|bb.knight[n]);
    while(km){
        int x=pop_lsb(km);uint64_t r=fixed|bit(x)|bit(n);
        if(base_cert(bb,x,k,a,b,n,r))continue;
        uint64_t cand=bb.knight[n]&bb.knight[x]&~r;
        bool ok=false;
        while(cand){
            int t=pop_lsb(cand);uint64_t s=fixed|bit(x)|bit(t);
            if(bb.bishop_attacks(k,s)&(bit(a)|bit(b)))continue;
            Position q=p;q.sq[0]=x;q.sq[4]=t;
            if(!check_capture_nonwin(reg,q))continue;
            uint64_t reply=bb.king[x]&~(fixed|bb.king[k]|bb.knight[t]|bit(w));
            // If White returns to w, t->n legally returns to original q.
            bool all=true;
            while(reply){int y=pop_lsb(reply);if(!base_cert(bb,y,k,a,b,t,fixed|bit(y)|bit(t))){all=false;break;}}
            if(all){ok=true;break;}
        }
        if(!ok)return false;
    }
    return true;
}
static bool perpetual_nonloss(const EndgameRegistry& reg,const Position& p) {
    const auto& bb=BB();int w=p.sq[0],k=p.sq[1],a=p.sq[2],b=p.sq[3],n=p.sq[4];
    uint64_t occ=occupied(w,k,a,b,n),bs=bit(a)|bit(b);
    uint64_t cand=bb.knight[n]&bb.knight[w]&~occ;
    if(!cand)return false;
    Position q=p;q.white_to_move=true;
    while(cand){int t=pop_lsb(cand);uint64_t o=(occ^bit(n))|bit(t);
        if(bb.bishop_attacks(k,o)&bs)continue;
        q.sq[4]=t;if(cycle_nonwin(reg,q))return true;
    }
    return false;
}

// Normalize the stationary white army, independent of BOTH black pieces.
// The two opposite-color bishops kill the possible diagonal stabilizer.
// Thus one WTM witness can cover both king and knight inverse neighborhoods.
struct ArmyAddress { unsigned row, k, n; int w,a,b; };
static ArmyAddress army_address(int w,int k,int a,int b,int n) noexcept {
    if(color(a)!=color(w))std::swap(a,b);
    int m=((w&7)>3?7:0)^((w>>3)>3?56:0);
    w^=m;k^=m;a^=m;b^=m;n^=m;
    const auto& d=SYM().d8[4];
    if((w&7)<(w>>3)||((w&7)==(w>>3)&&(d[a]<a||(d[a]==a&&d[b]<b)))){
        w=d[w];k=d[k];a=d[a];b=d[b];n=d[n];
    }
    unsigned rank=w>>3, wi=rank*(7-rank)/2+(w&7);
    return {(wi*32+static_cast<unsigned>(a/2))*32+static_cast<unsigned>(b/2),static_cast<unsigned>(k),static_cast<unsigned>(n),w,a,b};
}
}}} // namespace syz::decoders_5p::kbbvkn_detail

#include "kbbvkn_hints.hpp"
namespace syz { namespace decoders_5p { namespace kbbvkn_detail {
// Lossy hints are NOT outcome labels. A hit only permits proof search.
// Every accepted WTM state has all legal replies certified. An ancestor
// match closes a coinductive cycle, modulo exact D8/identical-piece symmetry.
static bool hinted_row(unsigned row) noexcept {
    return (hint_rows[row>>6]>>(row&63))&1;
}
static bool hinted(unsigned key) noexcept {
    uint32_t h=key;
    h=(h^(h>>16))*0x7feb352dU;h=(h^(h>>15))*0x846ca68bU;h^=h>>16;
    for(unsigned i=0;i<hint_hashes;++i){unsigned t=(h>>(i*hint_bits))&hint_mask;
        if(!(hint_words[t>>6]&bit(t&63)))return false;}
    return true;
}
#ifndef KBBVKN_PROOF_DEPTH
#define KBBVKN_PROOF_DEPTH 4
#endif
static constexpr int proof_depth=KBBVKN_PROOF_DEPTH;
struct ProofPath {unsigned keys[proof_depth];};
static bool prove_black(const EndgameRegistry&,const Position&,ProofPath&,int);
// q is already in the stationary white-army frame; key is its exact address.
static bool prove_white(const EndgameRegistry& reg,const Position& q,ProofPath& path,int d,unsigned key) {
    for(int i=0;i<d;++i)if(path.keys[i]==key)return true;
    if(d==proof_depth)return false;
    path.keys[d]=key;
    return for_each_legal_move<true>(q,[&](const MoveInfo& m){
        if(m.is_capture)return reg.eval_subposition(m.child)!=WDL_LOSS;
        return prove_black(reg,m.child,path,d+1);
    });
}
static bool prove_quiet(const EndgameRegistry& reg,const Position& p,ProofPath& path,int d) {
    const auto f=army_address(p.sq[0],p.sq[1],p.sq[2],p.sq[3],p.sq[4]);
    if(!hinted_row(f.row))return false;
    const auto& bb=BB();int w=f.w,k=f.k,a=f.a,b=f.b,n=f.n;
    uint64_t o=occupied(w,k,a,b,n),bs=bit(a)|bit(b);
    Position q=p;q.white_to_move=true;q.sq[0]=w;q.sq[1]=k;q.sq[2]=std::min(a,b);q.sq[3]=std::max(a,b);q.sq[4]=n;
    unsigned row=f.row*4096;
    uint64_t nm=bb.knight[n]&~o;
    if(nm){
        uint64_t xray=bb.bishop_attacks(k,o^bit(n))&bs;
        if(xray)nm&=bb.between[k][ctz64(xray)];
        while(nm){int t=pop_lsb(nm);unsigned key=row+k*64+t;
            if(!hinted(key))continue;
            q.sq[4]=t;if(prove_white(reg,q,path,d,key))return true;}
    }
    q.sq[4]=n;
    uint64_t km=bb.king[k]&~(o|bb.king[w]);
    if(km)km&=~(bb.bishop_attacks(a,o^bit(k))|bb.bishop_attacks(b,o^bit(k)));
    while(km){int t=pop_lsb(km);unsigned key=row+t*64+n;
        if(!hinted(key))continue;
        q.sq[1]=t;if(prove_white(reg,q,path,d,key))return true;}
    return false;
}
static bool prove_black(const EndgameRegistry& reg,const Position& p,ProofPath& path,int d) {
    int w=p.sq[0],k=p.sq[1],a=p.sq[2],b=p.sq[3],n=p.sq[4];
    if(base_cert(BB(),w,k,a,b,n,occupied(w,k,a,b,n))||pressure_nonloss(reg,p)||perpetual_nonloss(reg,p))return true;
    return prove_quiet(reg,p,path,d);
}
static bool residual_draw(const EndgameRegistry& reg,const Position& p) {
    ProofPath path{};return prove_quiet(reg,p,path,0);
}
// All 222 Black-win orbits have WK at a corner and BK two squares away
// along its edge, and all are one-ply wins. Tested against all BTM states.
static bool black_win(const EndgameRegistry& reg,const Position& p,const Bitboards& bb) {
    int w=p.sq[0],k=p.sq[1];
    if(!corner(w)||bb.chebyshev[w][k]!=2||!bb.is_orth(w,k))return false;
    bool win=false;
    for_each_legal_move<true>(p,[&](const MoveInfo& mi){
        if(mi.is_capture)win=reg.eval_subposition(mi.child)==WDL_LOSS;
        else {const auto& c=mi.child;win=white_mated(bb,c.sq[0],c.sq[1],c.sq[2],c.sq[3],c.sq[4]);}
        return !win;
    });
    return win;
}
static uint8_t black_eval(const EndgameRegistry& reg,const Position& p) {
    const auto& bb=BB();int w=p.sq[0],k=p.sq[1],a=p.sq[2],b=p.sq[3],n=p.sq[4];
    if(black_win(reg,p,bb))return WDL_WIN;
    if(color(a)==color(b))return same_cage(bb,w,k,a,b,n,false)?WDL_LOSS:WDL_DRAW;
    uint64_t occ=occupied(w,k,a,b,n);
    if(legal_bishop_capture(bb,w,k,a,b,n,occ)||unanswerable_fork(bb,w,k,a,b,n,occ))return WDL_DRAW;
    if(pressure_nonloss(reg,p)||perpetual_nonloss(reg,p))return WDL_DRAW;
    return residual_draw(reg,p)?WDL_DRAW:WDL_LOSS;
}
static uint8_t white_eval(const EndgameRegistry& reg,const Position& p) {
    const auto& bb=BB();int w=p.sq[0],k=p.sq[1],a=p.sq[2],b=p.sq[3],n=p.sq[4];
    if(color(a)==color(b)){
        if(white_mated(bb,w,k,a,b,n))return WDL_LOSS;
        return same_cage(bb,w,k,a,b,n,true)?WDL_WIN:WDL_DRAW;
    }
    // A royal fork with no winning reply is an exact nonwin.
    if(bb.knight[n]&bit(w)){
        int victim=color(w)==color(a)?a:b,other=victim==a?b:a;
        if((bb.knight[n]&bit(victim))&&fork_nonwin(bb,w,k,victim,other,n,occupied(w,k,a,b,n)))
            return white_mated(bb,w,k,a,b,n)?WDL_LOSS:WDL_DRAW;
    }
    return eval_by_1ply_lookahead<true>(p,reg,[&](const Position& child){return black_eval(reg,child);});
}
static bool init(void** ctx,const char*,const EndgameRegistry* reg) {
    if(!reg||!reg->has_material("KBvKN")||!reg->has_material("KBBvK"))return false;
    *ctx=const_cast<EndgameRegistry*>(reg);return true;
}
static uint8_t eval(const void* ctx,const Position* p) {
    const auto& reg=*static_cast<const EndgameRegistry*>(ctx);
    return p->white_to_move?white_eval(reg,*p):black_eval(reg,*p);
}
}} // decoders_5p::kbbvkn_detail
const DecoderSpec* decoder_kbbvkn(){
    static const DecoderSpec spec={"KBBvKN",WdlMode::UNBOUNDED,decoders_5p::kbbvkn_detail::init,nullptr,decoders_5p::kbbvkn_detail::eval,nullptr};
    return &spec;
}
} // syz

// KQPvKN, exact UNBOUNDED WDL, SDK v2. See NOTES.md for proofs and measurements.
// Default: production DecoderSpec. KQPVKN_SELFTEST: verification/benchmark main.
// KQPVKN_SCAN: independent unchecked-WTM oracle census main.
#include "../../../core/registry.hpp"
#include "../../../core/bitboards.hpp"
#include <algorithm>
#include <cstdint>

namespace syz { namespace {
using U=uint64_t;
struct Edges { U next; uint8_t base; };
// The four unchecked draws per file-mirror orbit share a frozen corner
// geometry: WK a8, pawn a7, BK c8, Q d2. N controls c7 but is not
// capturable by Q (d5 is excluded). This is an oracle-certified finite gate.
static bool corner(int w,int q,int p) noexcept {
    int f=(p&4)?7:0; return (w^f)==56 && (q^f)==11 && (p^f)==48;
}
static U corner_knights(const Bitboards& bb,int p) noexcept {
    int f=(p&4)?7:0; return bb.knight[50^f]&~(bit(56^f)|bit(35^f));
}
static bool quiet_draw(const Bitboards& bb,int w,int k,int q,int p,int n) noexcept {
    return corner(w,q,p) && k==(58^((p&4)?7:0)) && (corner_knights(bb,p)&bit(n));
}
struct Game {
    const EndgameRegistry& reg;
    const Bitboards& bb;
    int k,q,p;
    U fixed;
    Position root(int w,int n,bool white) const {
        Position a{}; a.n_pieces=5; a.white_to_move=white;
        a.sq[0]=w; a.sq[1]=k; a.sq[2]=q; a.sq[3]=p; a.sq[4]=n;
        a.piece[0]=6; a.piece[1]=14; a.piece[2]=5; a.piece[3]=1; a.piece[4]=10;
        return a;
    }
    uint8_t black_capture(int w,int n,int target,bool by_knight) const {
        Position a=root(w,n,true); a.n_pieces=4;
        if(by_knight) a.sq[4]=target; else a.sq[1]=target;
        int i=target==q?2:3;
        for(;i<4;++i){a.sq[i]=a.sq[i+1];a.piece[i]=a.piece[i+1];}
        return 2-reg.eval_subposition(a);
    }
    uint8_t white_capture(int w,int n,bool queen) const {
        Position a=root(w,n,false); a.n_pieces=4;
        a.sq[queen?2:3]=n;
        if(queen || n<56) return 2-reg.eval_subposition(a);
        uint8_t best=0;
        for(uint8_t t=PT_QUEEN;t>=PT_KNIGHT;--t){
            a.piece[3]=t; // Q,R,B,N in correct slot order (two Qs sorted below).
            if(t==PT_QUEEN && a.sq[2]>a.sq[3])std::swap(a.sq[2],a.sq[3]);
            best=std::max(best,uint8_t(2-reg.eval_subposition(a)));
            if(best==2)return best;
            a.sq[2]=q; a.sq[3]=n;
        }
        return best;
    }
    Edges white(int w,int n) const {
        if (!(bb.knight[n]&bit(w))) return {0,uint8_t(quiet_draw(bb,w,k,q,p,n)?1:2)};
        U occ=fixed|bit(w)|bit(n);
        uint8_t base=0;
        if(bb.line[q][n] && !(bb.between[q][n]&occ))base=white_capture(w,n,true);
        if(base!=2 && (bb.pawn_att[WHITE][p]&bit(n)))base=std::max(base,white_capture(w,n,false));
        return {bb.king[w]&~(fixed|bit(n)|bb.king[k]|bb.knight[n]),base};
    }
    Edges black(int w,int n) const {
        U occ=fixed|bit(w)|bit(n), nok=occ^bit(k);
        U pa=bb.pawn_att[WHITE][p];
        U attacked=bb.king[w]|pa|bb.queen_attacks(q,nok);
        U kings=bb.king[k]&~(attacked|bit(n)|bit(w));
        U knights=bb.knight[n]&~(bit(k)|bit(w));
        U non=occ^bit(n);
        if(bb.line[k][q] && !(bb.between[k][q]&non))knights &= bb.between[k][q]|bit(q);
        if(pa&bit(k))knights &= bit(p);
        if(!(kings|knights))return {0,uint8_t((attacked&bit(k))?0:1)};
        uint8_t base=0;
        if(kings&bit(q))base=black_capture(w,n,q,false);
        if(base!=2 && (knights&bit(q)))base=std::max(base,black_capture(w,n,q,true));
        if(base!=2 && (kings&bit(p)))base=std::max(base,black_capture(w,n,p,false));
        if(base!=2 && (knights&bit(p)))base=std::max(base,black_capture(w,n,p,true));
        if(base==0 && corner(w,q,p)){
            int target=58^((p&4)?7:0); U ns=corner_knights(bb,p);
            if(((kings&bit(target))&&(ns&bit(n))) || (k==target&&(knights&ns)))base=1;
        }
        return {knights&bb.knight[w]&~(bit(q)|bit(p)),base};
    }
    Edges edges(int id) const { int w=(id>>6)&63,n=id&63; return id&4096?white(w,n):black(w,n); }
    static int child(int id,int sq) { return id&4096 ? (sq<<6)|(id&63) : 4096|(id&4032)|sq; }
    uint8_t bounded(int id,int depth) const {
        auto e=edges(id); int lo=e.base,hi=e.base;
        if(lo==2||!e.next)return 4*lo;
        if(!depth)return 3*lo+2;
        while(e.next){int v=bounded(child(id,pop_lsb(e.next)),depth-1);lo=std::max(lo,2-v%3);hi=std::max(hi,2-v/3);if(lo==2)return 8;}
        return 3*lo+hi;
    }
    uint8_t exact(int rootid) const {
        // Separate arrays avoid padding in 8192 aligned node structs.
        U next[8192],seen[128]={}; uint8_t lo[8192],hi[8192],base[8192]; uint16_t todo[8192];int count=0;
        auto add=[&](int id){U m=bit(id&63);if(!(seen[id>>6]&m)){seen[id>>6]|=m;todo[count++]=id;}};
        add(rootid);
        for(int i=0;i<count;++i){int id=todo[i];auto e=edges(id);if(e.base==2)e.next=0;next[id]=e.next;base[id]=lo[id]=e.base;hi[id]=e.next?2:e.base;U m=e.next;while(m)add(child(id,pop_lsb(m)));}
        bool changed;
        do {changed=false;for(int i=count-1;i>=0;--i){int id=todo[i];if(lo[id]==hi[id])continue;int l=base[id],h=base[id];U m=next[id];while(m){int c=child(id,pop_lsb(m));l=std::max(l,2-hi[c]);h=std::max(h,2-lo[c]);}if(l!=lo[id]||h!=hi[id]){lo[id]=l;hi[id]=h;changed=true;}}
            if(lo[rootid]==hi[rootid])return lo[rootid];
        }while(changed);
        return 1;
    }
};
static bool init(void** ctx,const char*,const EndgameRegistry* reg){
    if(!reg || !reg->find("KQPvK") || !reg->find("KQvKN") || !reg->find("KNvKP") || !reg->find("KQQvK") || !reg->find("KQRvK") || !reg->find("KQBvK") || !reg->find("KQNvK"))return false;
    *ctx=const_cast<EndgameRegistry*>(reg);return true;
}
static uint8_t eval(const void* ctx,const Position* z){
    const auto& bb=BB();int w=z->sq[0],k=z->sq[1],q=z->sq[2],p=z->sq[3],n=z->sq[4];
    if(z->white_to_move && !(bb.knight[n]&bit(w)))return quiet_draw(bb,w,k,q,p,n)?1:2;
    Game g{*static_cast<const EndgameRegistry*>(ctx),bb,k,q,p,bit(k)|bit(q)|bit(p)};
    int id=(z->white_to_move?4096:0)|(w<<6)|n;int v=g.bounded(id,3);return v/3==v%3?v/3:g.exact(id);
}
} // namespace
const DecoderSpec* decoder_kqpvkn(){static const DecoderSpec s={"KQPvKN",WdlMode::UNBOUNDED,init,nullptr,eval,nullptr};return &s;}
} // namespace syz


// Exact symbolic WDL decoder for KQBvKN (unbounded).
#include "../../../core/registry.hpp"
#include "../../../core/bitboards.hpp"
#include <cstdint>
#include <algorithm>

namespace syz { namespace {
struct Context { const EndgameRegistry::Entry *qb, *qn, *bn; };
static bool init(void** raw, const char*, const EndgameRegistry* reg) {
    if (!reg) return false;
    auto qb=reg->find("KQBvK"), qn=reg->find("KQvKN"), bn=reg->find("KBvKN");
    if (!qb || !qn || !bn) return false;
    *raw=new Context{qb,qn,bn}; return true;
}
static void destroy(void* raw) { delete static_cast<Context*>(raw); }
using U=uint64_t;
struct Edges { U next; uint8_t base; };
struct Game {
    const Context& ctx;
    const Bitboards& bb;
    int k,q,b;
    U fixed;
    // Every capture exits to an already exact 4-man class.
    uint8_t capture(int w,int n,int target,bool knight) const {
        Position p{}; p.n_pieces=4; p.white_to_move=true; p.ep_sq=NO_EP;
        p.sq[0]=w; p.sq[1]=knight?k:target;
        p.sq[2]=target==q?b:q; p.sq[3]=knight?target:n;
        p.piece[0]=make_piece(WHITE,PT_KING); p.piece[1]=make_piece(BLACK,PT_KING);
        p.piece[2]=make_piece(WHITE,target==q?PT_BISHOP:PT_QUEEN);
        p.piece[3]=make_piece(BLACK,PT_KNIGHT);
        return 2-EndgameRegistry::eval_direct(target==q?*ctx.bn:*ctx.qn,p);
    }
    uint8_t white_capture(int w,int n,bool queen) const {
        Position p{}; p.n_pieces=4; p.white_to_move=false; p.ep_sq=NO_EP;
        p.sq[0]=w; p.sq[1]=k; p.sq[2]=queen?n:q; p.sq[3]=queen?b:n;
        p.piece[0]=make_piece(WHITE,PT_KING); p.piece[1]=make_piece(BLACK,PT_KING);
        p.piece[2]=make_piece(WHITE,PT_QUEEN); p.piece[3]=make_piece(WHITE,PT_BISHOP);
        return 2-EndgameRegistry::eval_direct(*ctx.qb,p);
    }
    Edges white(int w,int n) const {
        if (!(bb.knight[n]&bit(w))) return {0,WDL_WIN};
        U occ=fixed|bit(w)|bit(n);
        uint8_t base=WDL_LOSS;
        // A knight check cannot be blocked. Only slider captures or king escapes.
        if (bb.queen_attacks(q,occ)&bit(n)) base=white_capture(w,n,true);
        if (base!=WDL_WIN && (bb.bishop_attacks(b,occ)&bit(n)))
            base=std::max(base,white_capture(w,n,false));
        return {bb.king[w]&~(fixed|bit(n)|bb.king[k]|bb.knight[n]),base};
    }
    Edges black(int w,int n) const {
        U occ=fixed|bit(w)|bit(n), nok=occ^bit(k);
        U attacked=bb.king[w]|bb.queen_attacks(q,nok)|bb.bishop_attacks(b,nok);
        U kings=bb.king[k]&~(attacked|bit(n)|bit(w));
        // Removing N exposes every possible slider check/pin. To be legal, N must
        // capture the checking slider or occupy a strictly-between square for each ray.
        U non=occ^bit(n);
        U knights=bb.knight[n]&~(bit(k)|bit(w));
        if (bb.queen_attacks(k,non)&bit(q)) knights &= bb.between[k][q]|bit(q);
        if (bb.bishop_attacks(k,non)&bit(b)) knights &= bb.between[k][b]|bit(b);
        if (!(kings|knights)) return {0,static_cast<uint8_t>((attacked&bit(k))?WDL_LOSS:WDL_DRAW)};
        uint8_t base=WDL_LOSS;
        if (kings&bit(q)) base=capture(w,n,q,false);
        if (base!=WDL_WIN && (knights&bit(q))) base=std::max(base,capture(w,n,q,true));
        if (base!=WDL_WIN && (kings&bit(b))) base=std::max(base,capture(w,n,b,false));
        if (base!=WDL_WIN && (knights&bit(b))) base=std::max(base,capture(w,n,b,true));
        return {knights&bb.knight[w]&~(bit(q)|bit(b)),base};
    }
    Edges edges(int id) const { int w=(id>>6)&63,n=id&63; return id&4096?white(w,n):black(w,n); }
    static int child(int id,int sq) { return id&4096 ? (sq<<6)|(id&63) : 4096|(id&4032)|sq; }
    // Interval bounds under depth-limited expansion. 3*lo+hi encodes [lo,hi].
    uint8_t bounded(int id,int depth) const {
        auto e=edges(id); int lo=e.base, hi=e.base;
        if (lo==2 || !e.next) return 4*lo;
        if (!depth) return 3*lo+2;
        while(e.next) {
            int v=bounded(child(id,pop_lsb(e.next)),depth-1);
            lo=std::max(lo,2-v%3); hi=std::max(hi,2-v/3);
            if (lo==2) return 8;
        }
        return 3*lo+hi;
    }
    // Construct only the reachable finite graph, then solve both reachability
    // attractors simultaneously. Unresolved states at the fixed point are draws.
    uint8_t exact(int root) const {
        struct Node { U next; uint8_t lo,hi,base; };
        Node nodes[8192];
        uint64_t seen[128]={}; uint16_t todo[8192]; int count=0;
        auto add=[&](int id) { U m=bit(id&63); if (!(seen[id>>6]&m)) { seen[id>>6]|=m; todo[count++]=id; } };
        add(root);
        for(int i=0;i<count;++i) {
            int id=todo[i]; auto e=edges(id);
            if(e.base==2) e.next=0;
            nodes[id]={e.next,e.base,static_cast<uint8_t>(e.next?2:e.base),e.base};
            U m=e.next; while(m) add(child(id,pop_lsb(m)));
        }
        bool changed;
        do {
            changed=false;
            for(int i=count-1;i>=0;--i) {
                int id=todo[i]; auto& p=nodes[id]; if(p.lo==p.hi) continue;
                int lo=p.base,hi=p.base; U m=p.next;
                while(m) { auto& c=nodes[child(id,pop_lsb(m))]; lo=std::max(lo,2-c.hi); hi=std::max(hi,2-c.lo); }
                if(lo!=p.lo || hi!=p.hi) { p.lo=lo; p.hi=hi; changed=true; }
            }
            if(nodes[root].lo==nodes[root].hi) return nodes[root].lo;
        } while(changed);
        return WDL_DRAW;
    }
};
static uint8_t eval(const void* raw,const Position* p) {
    const auto& bb=BB(); int w=p->sq[0], k=p->sq[1], q=p->sq[2], b=p->sq[3], n=p->sq[4];
    if(p->white_to_move && !(bb.knight[n]&bit(w))) return WDL_WIN;
    Game g{*static_cast<const Context*>(raw),bb,k,q,b,bit(k)|bit(q)|bit(b)};
    int id=(p->white_to_move?4096:0)|(w<<6)|n;
    int v=g.bounded(id,3); if(v/3==v%3) return v/3;
    return g.exact(id);
}
} // namespace
const DecoderSpec* decoder_kqbvkn() {
    static const DecoderSpec spec={"KQBvKN",WdlMode::UNBOUNDED,init,destroy,eval,nullptr}; return &spec;
}
} // namespace syz

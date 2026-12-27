#include "../../../core/registry.hpp"
#include "../../../core/bitboards.hpp"
#include "kqbvkp_data.hpp"
#include <algorithm>
namespace syz { namespace kqbvkp_detail {
struct Ctx {
    const EndgameRegistry* reg;
    const EndgameRegistry::Entry* qb;
};
using namespace kqbvkp_data;
static uint8_t white(const Ctx& c,const Position& s);
static inline uint8_t quiet_white(int w,int k,int q,int b,int p) {
    if(p>=16)return WDL_WIN;
    int mir=(p&4)?7:0; p^=mir;w^=mir;k^=mir;q^=mir;b^=mir;
    uint16_t key=(p&3)*4096+k*64+b;
    auto it=std::lower_bound(std::begin(keys),std::end(keys),key);
    if(it==std::end(keys)||*it!=key)return WDL_WIN;
    unsigned j=unsigned(it-keys);
    for(unsigned i=offsets[j];i<offsets[j+1];++i){unsigned code=codes[i],a=code&63;if(a==unsigned(q))return (masks[code>>6]&bit(w))?WDL_DRAW:WDL_WIN;if(a>unsigned(q))break;}
    return WDL_WIN;
}
static inline bool hitQ(int q,int k,uint64_t occ) {const auto& bb=BB();return (bb.is_orth(q,k)||bb.is_diag(q,k))&&!(bb.between[q][k]&occ);}
static inline bool hitB(int b,int k,uint64_t occ) {const auto& bb=BB();return bb.is_diag(b,k)&&!(bb.between[b][k]&occ);}
// Black moves: exact one-ply preimage. Quiet king moves cannot create pawn check.
// Only a pawn push can enter the recursive WTM-check branch; rank decreases.
static uint8_t black(const Ctx& c,const Position& s) {
    const auto& bb=BB();int w=s.sq[0],k=s.sq[1],q=s.sq[2],b=s.sq[3],p=s.sq[4];
    uint64_t occ=bit(w)|bit(k)|bit(q)|bit(b)|bit(p), base=occ^bit(k);
    uint64_t kd=bb.king[k]&~(bb.king[w]|bit(w)|bit(p));
    bool any=false;uint8_t best=WDL_LOSS;
    // A quiet king move is either a known White win or a rank-2 draw.
    // The draw support contains only legal child positions, even during init.
    // Therefore defer checking losing quiet moves until stalemate is possible.
    uint64_t caps=kd&(bit(q)|bit(b)), quiet=kd&~(bit(q)|bit(b));
    while(caps){int t=pop_lsb(caps);bool cq=t==q,cb=t==b;
        if((!cq&&hitQ(q,t,base))||(!cb&&hitB(b,t,base)))continue;
        any=true;Position z=s;z.white_to_move=true;z.sq[1]=t;int cap=cq?2:3;for(int i=cap;i<4;i++){z.sq[i]=z.sq[i+1];z.piece[i]=z.piece[i+1];}z.n_pieces=4;
        best=std::max(best,uint8_t(2-c.reg->eval_subposition(z)));if(best==WDL_WIN)return best;
    }
    if(p<16&&best==WDL_LOSS){uint64_t d=quiet;while(d){int t=pop_lsb(d);if(quiet_white(w,t,q,b,p)==WDL_DRAW){best=WDL_DRAW;any=true;break;}}}
    // Pawn may push, double push or capture. Generate only its geometrically legal destinations.
    uint64_t pd=bb.pawn_att[BLACK][p]&(bit(q)|bit(b));int t1=p-8;
    if(!(occ&bit(t1))){pd|=bit(t1);if(p>=48&&!(occ&bit(p-16)))pd|=bit(p-16);}
    while(pd){int t=ctz64(pd);pd&=pd-1;bool cq=t==q,cb=t==b;uint64_t po=(occ^bit(p))|bit(t);
        if((!cq&&hitQ(q,k,po))||(!cb&&hitB(b,k,po)))continue;
        any=true;Position z=s;z.white_to_move=true;z.sq[4]=t;
        if(cq||cb){int cap=cq?2:3;for(int i=cap;i<4;i++){z.sq[i]=z.sq[i+1];z.piece[i]=z.piece[i+1];}z.n_pieces=4;}
        if(t<8){for(auto pt:{PT_QUEEN,PT_ROOK,PT_BISHOP,PT_KNIGHT}){z.piece[z.n_pieces-1]=make_piece(BLACK,pt);best=std::max(best,uint8_t(2-c.reg->eval_subposition(z)));if(best==WDL_WIN)return best;}}
        else {uint8_t v=(cq||cb)?c.reg->eval_subposition(z):white(c,z);best=std::max(best,uint8_t(2-v));if(best==WDL_WIN)return best;}
    }
    if(!any&&!hitQ(q,k,occ)&&!hitB(b,k,occ)){
        while(quiet){int t=pop_lsb(quiet);if(!hitQ(q,t,base)&&!hitB(b,t,base))return WDL_LOSS;}
        return WDL_DRAW;
    }
    return best;
}
static uint8_t white(const Ctx& c,const Position& s){
    const auto& bb=BB();int w=s.sq[0],k=s.sq[1],q=s.sq[2],b=s.sq[3],p=s.sq[4];
    if(!(bb.pawn_att[BLACK][p]&bit(w)))return quiet_white(w,k,q,b,p);
    int mir=(p&4)?7:0,pp=p^mir,ww=w^mir,kk=k^mir;
    unsigned idx=((pp/8-1)*4+(pp&3))*2+((ww&7)>(pp&7));
    if(!(check_gate[idx]&bit(kk)))return WDL_WIN;
    // A pawn check cannot be interposed: only king moves or capture of P.
    const uint64_t occ=bit(w)|bit(k)|bit(q)|bit(b)|bit(p);
    uint8_t best=WDL_LOSS;
    Position z=s; z.white_to_move=false; z.n_pieces=4;
    if(hitQ(q,p,occ)){z.sq[2]=p;best=2-EndgameRegistry::eval_direct(*c.qb,z);if(best==WDL_WIN)return best;z.sq[2]=q;}
    if(hitB(b,p,occ)){z.sq[3]=p;best=std::max(best,uint8_t(2-EndgameRegistry::eval_direct(*c.qb,z)));if(best==WDL_WIN)return best;z.sq[3]=b;}
    uint64_t kd=bb.king[w]&~(bb.king[k]|bit(k)|bit(q)|bit(b)|bb.pawn_att[BLACK][p]);
    while(kd){int t=ctz64(kd);kd&=kd-1;z.sq[0]=t;z.n_pieces=t==p?4:5;
        uint8_t v=t==p?EndgameRegistry::eval_direct(*c.qb,z):black(c,z);
        best=std::max(best,uint8_t(2-v));if(best==WDL_WIN)return best;
    }
    return best;
}
static bool init(void** p,const char*,const EndgameRegistry* r){auto qb=r->find("KQBvK");if(!qb)return false;*p=new Ctx{r,qb};return true;}
static void destroy(void* p){delete static_cast<Ctx*>(p);}
static uint8_t eval(const void* p,const Position* s){const auto& c=*static_cast<const Ctx*>(p);return s->white_to_move?white(c,*s):black(c,*s);}
}}
namespace syz {const DecoderSpec* decoder_kqbvkp(){static const DecoderSpec spec={"KQBvKP",WdlMode::UNBOUNDED,kqbvkp_detail::init,kqbvkp_detail::destroy,kqbvkp_detail::eval,nullptr};return &spec;}}

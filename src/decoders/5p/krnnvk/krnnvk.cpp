#include "../../../core/bitboards.hpp"
#include "../../../core/registry.hpp"

namespace syz { namespace decoders_5p { namespace {

// Returns the unique candidate black king square of a forced-draw cage,
// or 64. Caller guarantees local legality or intersects with legal quiet moves.
// Normalize rook to lower-left octant. No canonicalization of the whole position.
static inline unsigned transpose(unsigned s) noexcept { return ((s&7)<<3)|(s>>3); }
static unsigned cage_target(unsigned w,unsigned r,unsigned n,unsigned m) noexcept {
    const unsigned flip=((r&4)?7:0)|((r&32)?56:0);
    r^=flip;
    const bool tr=(r&7)<(r>>3);
    if(tr)r=transpose(r);
    if(r!=0 && r!=1 && r!=10 && r!=11) return 64;
    w^=flip;n^=flip;m^=flip;
    if(tr){w=transpose(w);n=transpose(n);m=transpose(m);}
    if(n>m){unsigned t=n;n=m;m=t;}
    unsigned b;
    if(r==0){
        // R a1, N b1/a2, BK b2. Legal WK is outside a1:c3.
        if(n!=1 || m!=8) return 64;
        b=9;
    }else if(r==1){
        // R b1, BK a2, N b2 and d3/c4, WK a4/b4.
        if((w!=24 && w!=25)||n!=9||(m!=19 && m!=26))return 64;
        b=8;
    }else{
        // R c2/d2, BK a1, WK c1, N a2/c3.
        if(w!=2||n!=8||m!=18)return 64;
        b=0;
    }
    return (tr?transpose(b):b)^flip;
}

static bool init(void** ctx,const char*,const EndgameRegistry* reg){
    const auto* e=reg?reg->find("KNNvK"):nullptr;
    if(!e)return false;
    *ctx=const_cast<EndgameRegistry::Entry*>(e);return true;
}
static uint8_t eval(const void* raw,const Position* p){
    const unsigned w=p->sq[0],b=p->sq[1],r=p->sq[2],n=p->sq[3],m=p->sq[4];
    if(p->white_to_move)return cage_target(w,r,n,m)==b?WDL_DRAW:WDL_WIN;
    const auto& bb=BB();
    const uint64_t rb=bit(r),o=bit(w)|rb|bit(n)|bit(m);
    const uint64_t a=bb.king[w]|bb.rook_attacks(r,o)|bb.knight[n]|bb.knight[m];
    const uint64_t l=bb.king[b]&~a;
    if(!l)return (a&bit(b))?WDL_LOSS:WDL_DRAW;
    if(l&rb){
        Position c{};c.n_pieces=4;c.white_to_move=true;c.ep_sq=NO_EP;
        c.sq[0]=w;c.sq[1]=r;c.sq[2]=n;c.sq[3]=m;
        c.piece[0]=p->piece[0];c.piece[1]=p->piece[1];c.piece[2]=c.piece[3]=p->piece[3];
        if(EndgameRegistry::eval_direct(*static_cast<const EndgameRegistry::Entry*>(raw),c)!=WDL_WIN)return WDL_DRAW;
    }
    // Knight captures enter KRNvK, whose legal WTM states all win.
    const unsigned target=cage_target(w,r,n,m);
    return target<64 && (l&~o&bit(target))?WDL_DRAW:WDL_LOSS;
}
} } 
const DecoderSpec* decoder_krnnvk(){
    static const DecoderSpec spec={"KRNNvK",WdlMode::UNBOUNDED,decoders_5p::init,nullptr,decoders_5p::eval,nullptr};
    return &spec;
}
}

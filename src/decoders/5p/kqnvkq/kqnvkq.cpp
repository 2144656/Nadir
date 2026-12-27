// Exact loss-only support + finite queen conversion + geometric quiet pullback.
#include "../../../core/registry.hpp"
#include "../../../core/row_codec.hpp"
#include "kqnvkq_geometry.hpp"
#include "kqnvkq_data.hpp"
#include "rank.hpp"
#include "rank3.hpp"
#include "anchor.hpp"
#include "tactical_care.hpp"
#include "unchecked_care.hpp"
namespace syz { namespace decoders_5p { namespace kqnvkq_detail {
using namespace qnq;
using namespace qnq_data;
struct MaskRows {
    const uint64_t *raw,*dict;const uint16_t* code;bool compressed;
    uint64_t get(unsigned j)const noexcept {
        if(!compressed)return raw[j];
        unsigned c=code[j];if(!c)return 0;
        if(c<=64)return bit(c-1);
        if(c<4161){c-=65;return bit(c>>6)|bit(c&63);}
        return dict[c-4161];
    }
};
#define QNQ_MASKS(p) MaskRows{p,p##_dict,p##_code,p##_compressed}
struct Hierarchy {
    const uint64_t* kp; const uint32_t *gb,*rb;
    MaskRows rows;const uint16_t* local;
    int index(unsigned r) const noexcept {
        unsigned k=r>>12,g=(r>>6)&63,s=r&63;uint64_t a=kp[k],b=bit(g);
        if(!(a&b))return -1;
        unsigned j=gb[k]+popcount64(a&(b-1));a=rows.get(j);b=bit(s);
        if(!(a&b))return -1;
        return rb[k]+local[j]+popcount64(a&(b-1));
    }
};
static Hierarchy h0{}, h1{}, h2{};
struct Planes {
    uint64_t mask0(unsigned k,int q,int n)const noexcept {
        int j=h0.index(row(k,q,n));return j<0?0:(p0_dict[PackedBitArray{p0_ids,p0_width}.get(j)] & tactical_care(0,k,q,n));
    }
    uint64_t mask1(unsigned k,int n,int z)const noexcept {
        int j=h1.index(row(k,n,z));return j<0?0:(p1_dict[PackedBitArray{p1_ids,p1_width}.get(j)] & knight_queen_care(k,n,z));
    }
    uint64_t mask2(unsigned k,int z,int n)const noexcept {
        int j=h2.index(row(k,n,z));return j<0?0:(p2_dict[PackedBitArray{p2_ids,p2_width}.get(j)] & tactical_care(2,k,z,n));
    }
};
static bool checked_loss2(const Planes& p,const Frame& f,bool white){
    if(f.k<0)return false;
    if(white)return p.mask0(f.k,f.q,f.n)&bit(f.z);
    if(BB().knight[f.b]&bit(f.n))return p.mask1(f.k,f.n,f.z)&bit(f.q);
    return p.mask2(f.k,f.z,f.n)&bit(f.q);
}
static bool checked_win2(const Planes& p,const Frame& f,bool white,uint64_t qdest,uint64_t ndest){
    const auto& bb=BB();uint64_t o=occ(f);
    if(white){
        if(qdest&&(qdest&p.mask2(f.k,f.z,f.n)))return true;
        uint64_t nc=ndest&bb.knight[f.b];
        while(nc){int n=pop_lsb(nc);if(p.mask1(f.k,n,f.z)&bit(f.q))return true;}
        if(discovered(f.b,f.q,f.n,o))while(ndest){int n=pop_lsb(ndest);if(p.mask2(f.k,f.z,n)&bit(f.q))return true;}
        if(discovered(f.b,f.q,f.w,o)){
            uint64_t d=bb.king[f.w]&~(o|bb.king[f.b]);
            while(d){int w=pop_lsb(d);if(checked_loss2(p,frame(w,f.b,f.q,f.n,f.z),false))return true;}
        }
    }else{
        if(qdest&&(qdest&p.mask0(f.k,f.q,f.n)))return true;
        if(discovered(f.w,f.z,f.b,o)){
            uint64_t d=bb.king[f.b]&~(o|bb.king[f.w]);
            while(d){int b=pop_lsb(d);if(checked_loss2(p,frame(f.w,b,f.q,f.n,f.z),true))return true;}
        }
    }
    return false;
}
struct Gate {
    const uint64_t *kp,*dict;const uint32_t* base;const uint8_t* ids;unsigned width;
    bool contains(int k,int s,int x,int y)const noexcept {
        uint64_t a=kp[k],b=bit(s);if(!(a&b))return false;
        unsigned j=base[k]+popcount64(a&(b-1));
        unsigned c=PackedBitArray{ids,static_cast<uint8_t>(width)}.get(j);
        return dict[c>>1]&bit((c&1)?y:x);
    }
};
static Gate g0{}, g1{}, g2{};
static bool gate_white(int w,int b,int q,int n,int z){
    auto f=frame(w,b,q,n,z);if(f.k<0)return false;
    if(BB().knight[f.b]&bit(f.n))return g1.contains(f.k,f.n,f.q,f.z);
    return g2.contains(f.k,f.q,f.z,f.n);
}
static bool gate_black(int w,int b,int q,int n,int z){
    auto f=frame(w,b,q,n,z);return f.k>=0&&g0.contains(f.k,f.z,f.q,f.n);
}
static bool gated_white_rank2(int w,int b,int q,int n,int z){return gate_white(w,b,q,n,z)&&white_rank2(w,b,q,n,z);}
template<class Lower> static bool gated_black_rank2(int w,int b,int q,int n,int z,Lower lower){return gate_black(w,b,q,n,z)&&black_rank2(w,b,q,n,z,lower);}
// The anchor support is the stored queen-only loss plane. It never refers to
// another anchored proof, so no cycle can justify itself.
static bool queen_seed_win(const Frame& f){
    const auto& bb=BB();const Planes p;uint64_t o=occ(f);
    if((queen_fast(bb,f.q,o)&~o)&p.mask2(f.k,f.z,f.n))return true;
    if(discovered(f.b,f.q,f.n,o)){
        uint64_t d=bb.knight[f.n]&~o;
        while(d){int n=pop_lsb(d);if(p.mask2(f.k,f.z,n)&bit(f.q))return true;}
    }
    if(discovered(f.b,f.q,f.w,o)){
        uint64_t d=bb.king[f.w]&~(o|bb.king[f.b]);
        while(d){int w=pop_lsb(d);auto c=frame(w,f.b,f.q,f.n,f.z);if(c.k>=0&&(p.mask2(c.k,c.z,c.n)&bit(c.q)))return true;}
    }
    return false;
}
static bool white_deep(int w,int b,int q,int n,int z){
    if(BB().knight[b]&bit(n))return white_anchor(w,b,q,n,z,[&](int w,int b,int q,int n,int z){auto f=frame(w,b,q,n,z);return queen_seed_win(f)||rank1_white_win(w,b,q,n,z)||white_check_preimage(f,gated_white_rank2);});
    return white_rank2(w,b,q,n,z)||white_rank3(w,b,q,n,z,gated_white_rank2);
}
static bool gated_white_deep(int w,int b,int q,int n,int z){return gate_white(w,b,q,n,z)&&white_deep(w,b,q,n,z);}
template<class Lower> static bool black_deep(int w,int b,int q,int n,int z,Lower lower){return black_rank2(w,b,q,n,z,lower)||black_rank3(w,b,q,n,z,lower,[&](int w,int b,int q,int n,int z){return gated_black_rank2(w,b,q,n,z,lower);});}
template<class Lower> static bool gated_black_deep(int w,int b,int q,int n,int z,Lower lower){return gate_black(w,b,q,n,z)&&black_deep(w,b,q,n,z,lower);}
static Hierarchy hu0{}, hu1{};
static uint64_t un0(int k,int n,int z){
    int j=hu0.index(row(k,n,z));return j<0?0:(u0_dict[PackedBitArray{u0_ids,u0_width}.get(j)]&unchecked_care(0,k,n,z));
}
static uint64_t un1(int k,int q,int n){
    int j=hu1.index(row(k,q,n));return j<0?0:(u1_dict[PackedBitArray{u1_ids,u1_width}.get(j)]&unchecked_care(1,k,q,n));
}
struct KingGate {
    MaskRows masks[3];const uint16_t* base[2];
    bool contains(int d,int q,int n,int z)const noexcept {
        unsigned j=d;int sq[3]={q,n,z};
        for(int i=0;i<3;i++){
            uint64_t a=masks[i].get(j),b=bit(sq[i]);if(!(a&b))return false;
            if(i<2)j=base[i][j]+popcount64(a&(b-1));
        }
        return true;
    }
};
static KingGate ku0{}, ku1{};
static void bind_tables() {
    h0={p0_kp,p0_gb,p0_rb,QNQ_MASKS(p0_rows),p0_local};
    h1={p1_kp,p1_gb,p1_rb,QNQ_MASKS(p1_rows),p1_local};
    h2={p2_kp,p2_gb,p2_rb,QNQ_MASKS(p2_rows),p2_local};
    g0={g0_kp,g0_dict,g0_base,g0_ids,g0_width};
    g1={g1_kp,g1_dict,g1_base,g1_ids,g1_width};
    g2={g2_kp,g2_dict,g2_base,g2_ids,g2_width};
    hu0={u0_kp,u0_gb,u0_rb,QNQ_MASKS(u0_rows),u0_local};
    hu1={u1_kp,u1_gb,u1_rb,QNQ_MASKS(u1_rows),u1_local};
    ku0={{QNQ_MASKS(k0_m0),QNQ_MASKS(k0_m1),QNQ_MASKS(k0_m2)},{k0_b0,k0_b1}};
    ku1={{QNQ_MASKS(k1_m0),QNQ_MASKS(k1_m1),QNQ_MASKS(k1_m2)},{k1_b0,k1_b1}};
}
// A stationary-frame canonicalization (defender king, WQ, WN, BQ).
// The moving attacker king is a passenger, not part of the lexicographic key.
#undef QNQ_MASKS
static bool unchecked_king_preimage(const Frame& f,bool white){
    int d=white?f.b:f.w,m=white?f.w:f.b,q=f.q,n=f.n,z=f.z;
    int x=(d&7)>3?7:0;if((d>>3)>3)x^=56;
    d^=x;m^=x;q^=x;n^=x;z^=x;
    if((d&7)<(d>>3)||((d&7)==(d>>3)&&((transpose(q)<q)||(transpose(q)==q&&((transpose(n)<n)||(transpose(n)==n&&transpose(z)<z)))))){
        d=transpose(d);m=transpose(m);q=transpose(q);n=transpose(n);z=transpose(z);
    }
    if(!(white?ku0:ku1).contains(d,q,n,z))return false;
    uint64_t dest=BB().king[m]&~(bit(d)|bit(q)|bit(n)|bit(z)|BB().king[d]);
    while(dest){int s=pop_lsb(dest);auto c=white?frame(s,d,q,n,z):frame(d,s,q,n,z);
        if(c.k>=0&&(white?(un0(c.k,c.n,c.z)&bit(c.q)):(un1(c.k,c.q,c.n)&bit(c.z))))return true;
    }
    return false;
}
static int unchecked_outcome(const Frame& f,bool white,uint64_t qdest,uint64_t ndest){
    const auto& bb=BB();uint64_t o=occ(f);
    if(white){
        if(un1(f.k,f.q,f.n)&bit(f.z))return WDL_LOSS;
        if(un0(f.k,f.n,f.z)&qdest)return WDL_WIN;
        uint64_t d=ndest&u0_kp[f.k];
        while(d){int n=pop_lsb(d);if(un0(f.k,n,f.z)&bit(f.q))return WDL_WIN;}
    }else{
        if(un0(f.k,f.n,f.z)&bit(f.q))return WDL_LOSS;
        if(un1(f.k,f.q,f.n)&qdest)return WDL_WIN;
    }
    if(unchecked_king_preimage(f,white))return WDL_WIN;
    return -1;
}
// A pseudo-legal quiet move into an exactly certified loss is legal: the
// certificate checks the nonmoving king in the child. Restrict the search
// to geometrically possible checking destinations; unchecked wins are
// recovered separately by exact geometric loss-set preimages.
static bool certificate_preimage(const Frame& f,uint64_t qd,uint64_t nd) noexcept {
    const auto& bb=BB();uint64_t o=occ(f);
    uint64_t nc=nd&bb.knight[f.b];
    while(nc){int n=pop_lsb(nc);if(white_conversion_certificate(f.w,f.b,f.q,n,f.z))return true;}
    if(discovered(f.b,f.q,f.n,o)){
        uint64_t d=nd&~(bb.knight[f.b]|bb.between[f.b][f.q]);
        while(d){int n=pop_lsb(d);if(white_conversion_certificate(f.w,f.b,f.q,n,f.z))return true;}
    }
    while(qd){int q=pop_lsb(qd);if(white_conversion_certificate(f.w,f.b,q,f.n,f.z))return true;}
    if(discovered(f.b,f.q,f.w,o)){
        uint64_t d=bb.king[f.w]&~(o|bb.king[f.b]|bb.between[f.b][f.q]);
        while(d){int w=pop_lsb(d);if(white_conversion_certificate(w,f.b,f.q,f.n,f.z))return true;}
    }
    return false;
}
template<class Lower> static bool black_certificate_preimage(const Frame& f,uint64_t qd,Lower lower) noexcept {
    const auto& bb=BB();uint64_t o=occ(f);
    while(qd){int z=pop_lsb(qd);if(black_conversion_certificate(f.w,f.b,f.q,f.n,z,lower))return true;}
    if(discovered(f.w,f.z,f.b,o)){
        uint64_t d=bb.king[f.b]&~(o|bb.king[f.w]|bb.between[f.w][f.z]);
        while(d){int b=pop_lsb(d);if(black_conversion_certificate(f.w,b,f.q,f.n,f.z,lower))return true;}
    }
    return false;
}
struct Ctx {
    const EndgameRegistry* reg;
    const EndgameRegistry::Entry *qn,*qq;
    bool lower(int w,int b,int q,int x,bool queen) const noexcept {
        Position p{};p.n_pieces=4;p.white_to_move=false;
        p.sq[0]=w;p.sq[1]=b;p.sq[2]=q;p.sq[3]=x;
        p.piece[0]=make_piece(WHITE,PT_KING);p.piece[1]=make_piece(BLACK,PT_KING);
        p.piece[2]=make_piece(WHITE,PT_QUEEN);p.piece[3]=make_piece(BLACK,queen?PT_QUEEN:PT_KNIGHT);
        return EndgameRegistry::eval_direct(*(queen?qq:qn),p)==WDL_LOSS;
    }
};
static bool init_fn(void** raw,const char* data_dir,const EndgameRegistry* reg){
    const auto* qn=reg->find("KQvKN");const auto* qq=reg->find("KQvKQ");
    if(!qn||!qq||!reg->has_material("KQNvK")||!qnq_data::load_syzbin(data_dir))return false;
    bind_tables();
    *raw=new Ctx{reg,qn,qq};return true;
}
static void destroy_fn(void* raw){delete static_cast<Ctx*>(raw);}
static size_t ext_bytes_fn(const void*){return qnq_data::loaded_bytes();}
static uint8_t eval_fn(const void* raw,const Position* p){
    const auto& bb=BB();const Frame f=frame(*p);const bool white=p->white_to_move;
    const uint64_t o=occ(f);const Planes planes;
    const auto* ctx=static_cast<const Ctx*>(raw);
    auto lower=[&](int w,int b,int q,int x,bool queen){return ctx->lower(w,b,q,x,queen);};
    if(white?white_queen_conversion(f.w,f.b,f.q,f.n,f.z):black_conversion(f.w,f.b,f.q,f.n,f.z,lower))return WDL_WIN;
    if(white){
        if(ray_check(f.w,f.z,o)&&(checked_loss2(planes,f,true)||black_conversion_certificate(f.w,f.b,f.q,f.n,f.z,lower)||gated_black_deep(f.w,f.b,f.q,f.n,f.z,lower)))return WDL_LOSS;
    }else if((bb.knight[f.b]&bit(f.n))||ray_check(f.b,f.q,o)){
        if(checked_loss2(planes,f,false)||white_conversion_certificate(f.w,f.b,f.q,f.n,f.z)||gated_white_deep(f.w,f.b,f.q,f.n,f.z))return WDL_LOSS;
    }
    uint64_t qdest=queen_fast(bb,white?f.q:f.z,o)&~o;
    uint64_t ndest=white?(bb.knight[f.n]&~o):0;
    // A quiet non-king evasion must block the checking ray, and cannot evade a knight check.
    if(white){if(ray_check(f.w,f.z,o)){uint64_t block=bb.between[f.w][f.z];qdest&=block;ndest&=block;}}
    else if(bb.knight[f.b]&bit(f.n))qdest=0;
    else if(ray_check(f.b,f.q,o))qdest&=bb.between[f.b][f.q];
    if(checked_win2(planes,f,white,qdest,ndest))return WDL_WIN;
    uint64_t qchecks=qdest? qdest&queen_fast(bb,white?f.b:f.w,o^bit(white?f.q:f.z)):0;
    if(white?certificate_preimage(f,qchecks,ndest):black_certificate_preimage(f,qchecks,lower))return WDL_WIN;
    int e=unchecked_outcome(f,white,qdest,ndest);
    if(e>=0)return static_cast<uint8_t>(e);
    // Reuse the same checking destinations for the deep proof, without
    // re-canonicalizing fixed-king-pair moves just to inspect their gate.
    if(white){
        uint64_t nc=ndest&bb.knight[f.b];
        while(nc){int n=pop_lsb(nc);if(g1.contains(f.k,n,f.q,f.z)&&white_deep(f.w,f.b,f.q,n,f.z))return WDL_WIN;}
        while(qchecks){int q=pop_lsb(qchecks);if(g2.contains(f.k,q,f.z,f.n)&&white_deep(f.w,f.b,q,f.n,f.z))return WDL_WIN;}
        if(discovered(f.b,f.q,f.n,o)){uint64_t d=ndest&~(bb.knight[f.b]|bb.between[f.b][f.q]);while(d){int n=pop_lsb(d);if(g2.contains(f.k,f.q,f.z,n)&&white_deep(f.w,f.b,f.q,n,f.z))return WDL_WIN;}}
        if(discovered(f.b,f.q,f.w,o)){uint64_t d=bb.king[f.w]&~(o|bb.king[f.b]|bb.between[f.b][f.q]);while(d){int w=pop_lsb(d);if(gated_white_deep(w,f.b,f.q,f.n,f.z))return WDL_WIN;}}
    }else{
        while(qchecks){int z=pop_lsb(qchecks);if(g0.contains(f.k,z,f.q,f.n)&&black_deep(f.w,f.b,f.q,f.n,z,lower))return WDL_WIN;}
        if(discovered(f.w,f.z,f.b,o)){uint64_t d=bb.king[f.b]&~(o|bb.king[f.w]|bb.between[f.w][f.z]);while(d){int b=pop_lsb(d);if(gated_black_deep(f.w,b,f.q,f.n,f.z,lower))return WDL_WIN;}}
    }
    return WDL_DRAW;
}
}} // namespace decoders_5p::kqnvkq_detail
const DecoderSpec* decoder_kqnvkq(){
    using namespace decoders_5p::kqnvkq_detail;
    static const DecoderSpec spec={"KQNvKQ",WdlMode::UNBOUNDED,init_fn,destroy_fn,eval_fn,ext_bytes_fn};return &spec;
}
} // namespace syz

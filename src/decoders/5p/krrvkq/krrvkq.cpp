#define KRRQ_HARD 1
// KRRvKQ: capture-certificate residual + loss-only stationary-coordinate fibers.
#include "../../../core/table_blob.hpp"
#include "krrvkq_proof.hpp"
#include "../../../core/bits.hpp"
#include <fstream>
#include <vector>
#include <memory>
#include <cstring>
namespace syz { namespace krrvkq_detail {
using U=uint64_t;
// Unaligned little-endian read. Native memcpy is safe on known LE targets;
// other architectures retain the portable SDK implementation.
static U read64(const uint8_t* p) noexcept {
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    U v;std::memcpy(&v,p,8);return v;
#else
    return load_u64_le(p);
#endif
}
struct Sparse {
    const uint8_t *top=nullptr,*wbase=nullptr,*rbase=nullptr,*words=nullptr,*offset=nullptr;
    int index(unsigned row)const noexcept {
        unsigned g=row>>12; U t=read64(top+g*8), wb=bit((row>>6)&63);
        if(!(t&wb))return -1;
        unsigned i=load_u32_le(wbase+g*4)+popcount64(t&(wb-1));U m=read64(words+i*8),b=bit(row&63);
        if(!(m&b))return -1;
        return int(load_u32_le(rbase+g*4)+load_u16_le(offset+i*2)+popcount64(m&(b-1)));
    }
};
struct Plane {
    Sparse present,escape; const uint8_t *ids=nullptr,*dict=nullptr,*raw=nullptr; unsigned width=0;
    U value(const uint8_t* p)const noexcept {return width==2?load_u16_le(p):width==4?load_u32_le(p):read64(p);}
    U get(unsigned row)const noexcept {int i=present.index(row);if(i<0)return 0;unsigned j=ids[i];return j==255?value(raw+width*escape.index(i)):value(dict+width*j);}
};
struct Ctx{const EndgameRegistry::Entry *rr=nullptr,*qr=nullptr;std::vector<uint8_t> data;Plane wc,wu,bc,bu;};
static bool init(void** raw,const char* data_dir,const EndgameRegistry* reg){
    auto c=std::make_unique<Ctx>();c->rr=reg->find("KRRvK");c->qr=reg->find("KQvKR");if(!c->rr||!c->qr)return false;
    size_t left=0; if(!load_table_file(data_dir,"KRRvKQ.syzbin",c->data,&left)||left<8)return false;
    const uint8_t* p=c->data.data();
    if(std::memcmp(p,"KRRQF06\0",8)!=0)return false;p+=8;left-=8;
    auto take=[&](size_t len)->const uint8_t*{if(len>left)return nullptr;auto* r=p;p+=len;left-=len;return r;};
    auto read_sparse=[&](Sparse& s,unsigned nrows){auto* h=take(4);if(!h)return false;unsigned nw=load_u32_le(h);if(nw>(nrows+63)/64)return false;size_t ng=(nrows+4095)/4096;s.top=take(ng*8);s.wbase=take(ng*4);s.rbase=take(ng*4);s.words=take(size_t(nw)*8);s.offset=take(size_t(nw)*2);return s.top&&s.wbase&&s.rbase&&s.words&&s.offset;};
    int i=0;for(auto* plane:{&c->wc,&c->wu,&c->bc,&c->bu}){auto* h=take(20);if(!h)return false;unsigned rows=load_u32_le(h),a=load_u32_le(h+4),d=load_u32_le(h+8),e=load_u32_le(h+12),w=load_u32_le(h+16);if(rows!=unsigned(i<2?462*2016:462*4096)||w!=unsigned(i==0?4:i==2?2:8)||a>rows||e>a||d>255)return false;i++;plane->width=w;if(!read_sparse(plane->present,rows)||!read_sparse(plane->escape,a))return false;plane->ids=take(a);plane->dict=take(size_t(d)*w);plane->raw=take(size_t(e)*w);if(!plane->raw||!plane->ids||!plane->dict)return false;}
    if(left)return false;*raw=c.release();return true;
}
static void destroy(void* p){delete static_cast<Ctx*>(p);} static size_t bytes(const void* p){auto n=static_cast<const Ctx*>(p)->data.size();return n>=8?n-8:0;}
// Canonicalize only the kings. ALL stabilizer duplicates are retained in fibers.
static int normalize(Position& p){auto& sym=SYM();int k=sym.kp_lut[p.sq[0]][p.sq[1]];if(k<0)for(int t=1;t<8;t++){auto* d=sym.d8[t];k=sym.kp_lut[d[p.sq[0]]][d[p.sq[1]]];if(k>=0){for(int j=0;j<5;j++)p.sq[j]=d[p.sq[j]];break;}}if(p.sq[2]>p.sq[3])std::swap(p.sq[2],p.sq[3]);return k;}
static unsigned wi(int k,int r,int s){if(r>s)std::swap(r,s);return k*2016+s*(s-1)/2+r;}
static unsigned bi(int k,int fixed,int q){return k*4096+fixed*64+q;}
static bool test(U packed,U ray,int sq){return (ray&bit(sq))&&(packed&bit(popcount64(ray&(bit(sq)-1))));}
static bool intersects(U dest,U packed,U ray){if(!packed)return false;
#if defined(__BMI2__)
return (pext_u64(dest,ray)&packed)!=0;
#else
while(dest){int sq=pop_lsb(dest);if(test(packed,ray,sq))return true;}return false;
#endif
}
static bool residual_loss(const Ctx& c,const Position& p,int k,bool* checked=nullptr){auto& bb=BB();int w=p.sq[0],b=p.sq[1],r=p.sq[2],s=p.sq[3],q=p.sq[4];U occ=bit(w)|bit(b)|bit(r)|bit(s)|bit(q);bool ck;
    if(p.white_to_move){ck=(bb.queen_attacks(w,occ)&bit(q))!=0;if(checked)*checked=ck;unsigned id=wi(k,r,s);return ck?test(c.wc.get(id),bb.queen_attacks(w,0),q):(c.wu.get(id)&bit(q))!=0;}
    U checkers=bb.rook_attacks(b,occ)&(bit(r)|bit(s));ck=checkers!=0;if(checked)*checked=ck;if(!ck&&bb.is_orth(b,q))checkers=bb.rook_attacks(b,occ^bit(q))&(bit(r)|bit(s));if(checked)*checked=checkers!=0;
    if(checkers){int a=ctz64(checkers),fixed=a==r?s:r;return test(c.bc.get(bi(k,fixed,q)),bb.rook_attacks(b,0),a);}return (c.bu.get(bi(k,s,q))&bit(r))!=0;
}
// Quiet rook/queen moves that leave own king safe are exactly ray destinations
// intersected with every newly exposed checking line's strict interposition set.
static U quiet_rook(int w,int r,int q,U occ){auto& bb=BB();U fixed=occ^bit(r);U d=bb.rook_attacks(r,occ)&~occ;if(bb.queen_attacks(w,fixed)&bit(q))d&=bb.between[w][q];return d;}
static U quiet_queen(int b,int r,int s,int q,U occ){auto& bb=BB();U fixed=occ^bit(q);U d=bb.queen_attacks(q,occ)&~occ;U ck=bb.rook_attacks(b,fixed)&(bit(r)|bit(s));while(ck)d&=bb.between[b][pop_lsb(ck)];return d;}
static bool is_win(const Ctx& c,const Position& p,int k,bool no_capture=false){
    const auto& bb=BB();const int w=p.sq[0],b=p.sq[1],r=p.sq[2],s=p.sq[3],q=p.sq[4];const U occ=bit(w)|bit(b)|bit(r)|bit(s)|bit(q);auto lower=[&](const Position& a){
        if(a.piece[3]==make_piece(WHITE,PT_ROOK))return EndgameRegistry::eval_direct(*c.rr,a);
        Position z=a;z.white_to_move=!a.white_to_move;
        z.sq[0]=a.sq[1]^56;z.sq[1]=a.sq[0]^56;z.sq[2]=a.sq[3]^56;z.sq[3]=a.sq[2]^56;
        z.piece[2]=make_piece(WHITE,PT_QUEEN);z.piece[3]=make_piece(BLACK,PT_ROOK);
        return EndgameRegistry::eval_direct(*c.qr,z);
    };
    if(!no_capture&&fast_capture(p,lower))return true;
    // Slider preimage: all residual winning destinations, including unchecked endpoints.
    // Also collect all checking children for the certificate fallback.
    U chk[2]={};Position child=p;child.white_to_move=!p.white_to_move;
    if(p.white_to_move){for(int i=0;i<2;i++){int a=i?s:r,other=i?r:s;U d=quiet_rook(w,a,q,occ),fixed=occ^bit(a);if(!d)continue;unsigned id=bi(k,other,q);if(d&c.bu.get(id))return true;U visible=bb.rook_attacks(b,fixed),direct=d&visible,ray=bb.rook_attacks(b,0);U discovered=0;if(visible&bit(other))discovered=d&~bb.between[b][other];U pin=0,stationary_pin=0;
        if(bb.is_orth(b,q)){U exposed=bb.rook_attacks(b,fixed^bit(q));pin=d&exposed&~visible&~discovered;if((exposed&~visible)&bit(other))stationary_pin=d&~bb.between[b][other]&~(direct|discovered);}
        if((direct|pin)&&intersects(direct|pin,c.bc.get(id),ray))return true;chk[i]=direct|discovered|pin|stationary_pin;U v=(discovered&~direct)|stationary_pin;while(v){child.sq[2+i]=pop_lsb(v);if(residual_loss(c,child,k))return true;}child.sq[2+i]=a;}}
    else{U d=quiet_queen(b,r,s,q,occ);unsigned id=wi(k,r,s);if(d&c.wu.get(id))return true;chk[0]=d&bb.queen_attacks(w,occ^bit(q));if(chk[0]&&intersects(chk[0],c.wc.get(id),bb.queen_attacks(w,0)))return true;}
    // King moves change the stationary fiber. Save checked non-residual endpoints for L2.
    Position king_children[8];int nk=0;int idx=p.white_to_move?0:1;int from=p.sq[idx];U dest=bb.king[from]&~occ&~bb.king[p.sq[1-idx]];
    while(dest){int to=pop_lsb(dest);child=p;child.white_to_move=!p.white_to_move;child.sq[idx]=to;U o=(occ^bit(from))|bit(to);if(p.white_to_move?(bb.queen_attacks(to,o)&bit(q)):(bb.rook_attacks(to,o)&(bit(r)|bit(s))))continue;int ck=normalize(child);bool checked=false;if(residual_loss(c,child,ck,&checked))return true;if(checked)king_children[nk++]=child;}
    // If the root itself has an exact loss proof, no opponent loss is reachable.
    for(int i=0;i<nk;i++)if(proof_loss(king_children[i],lower))return true;
    child=p;child.white_to_move=!p.white_to_move;
    if(p.white_to_move){for(int i=0;i<2;i++){while(chk[i]){child.sq[2+i]=pop_lsb(chk[i]);if(proof_loss(child,lower))return true;}child.sq[2+i]=p.sq[2+i];}}
    else while(chk[0]){child.sq[4]=pop_lsb(chk[0]);if(proof_loss(child,lower))return true;}
    return false;
}
static uint8_t eval(const void* raw,const Position* input){
    auto& c=*static_cast<const Ctx*>(raw);Position p=*input;
    // Capture-first fast path: legal winning captures comprise ~79% of all wins.
    auto lower=[&](const Position& a){
        if(a.piece[3]==make_piece(WHITE,PT_ROOK))return EndgameRegistry::eval_direct(*c.rr,a);
        Position z=a;z.white_to_move=!a.white_to_move;
        z.sq[0]=a.sq[1]^56;z.sq[1]=a.sq[0]^56;z.sq[2]=a.sq[3]^56;z.sq[3]=a.sq[2]^56;
        z.piece[2]=make_piece(WHITE,PT_QUEEN);z.piece[3]=make_piece(BLACK,PT_ROOK);
        return EndgameRegistry::eval_direct(*c.qr,z);
    };
    if(fast_capture(p,lower))return WDL_WIN;
    int k=normalize(p);bool support=false;if(residual_loss(c,p,k,&support))return WDL_LOSS;
    if(support&&proof_loss(p,lower))return WDL_LOSS;
    if(is_win(c,p,k,true))return WDL_WIN;
    if(!support)return WDL_DRAW;
    // Exact win witnesses are a cover, not a complete loss table. Recover the
    // omitted losses by universal predecessor of the now-exact win predicate.
    if(!each_capture(p,[&](const Position& a){return lower(a)==WDL_WIN;}))return WDL_DRAW;
    if(!each_quiet(p,[&](const Position& a){Position z=a;int ck=normalize(z);return is_win(c,z,ck);}))return WDL_DRAW;
    // Support is checked or pinned, so no unchecked stalemate can reach here.
    return WDL_LOSS;
}
}}
namespace syz {const DecoderSpec* decoder_krrvkq(){static const DecoderSpec spec={"KRRvKQ",WdlMode::UNBOUNDED,krrvkq_detail::init,krrvkq_detail::destroy,krrvkq_detail::eval,krrvkq_detail::bytes};return &spec;}}

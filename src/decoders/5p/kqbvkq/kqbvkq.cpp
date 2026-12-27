/* KQBvKQ round 4: integration-speed profiles (v5/v7/vA + root gates).
 * Exact unbounded WDL. Batched king-evasion conversion and interposition
 * geometry, cheap lower-material capture refutation, and root win projections.
 * See RESEARCH.md for the derivations and oracle audit.
 */
#include "../../../core/table_blob.hpp"
#include "../../../core/bitboards.hpp"
#include "../../../core/canonical.hpp"
#include "../../../core/lookahead.hpp"
#include "../../../core/registry.hpp"
#include <array>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
namespace syz { namespace kqbvkq_detail {
static const auto& bbfast=BB();
static const auto& symfast=SYM();
inline uint64_t fast_ray(int sq,int d,uint64_t occ){uint64_t a=bbfast.ray[d][sq],b=a&occ;return a^bbfast.ray[d][d<4?ctz64(b|(1ull<<63)):msb64(b|1)];}
inline uint64_t fast_bishop(int sq,uint64_t occ){return fast_ray(sq,2,occ)|fast_ray(sq,3,occ)|fast_ray(sq,6,occ)|fast_ray(sq,7,occ);}
inline uint64_t fast_queen(int sq,uint64_t occ){return fast_bishop(sq,occ)|fast_ray(sq,0,occ)|fast_ray(sq,1,occ)|fast_ray(sq,4,occ)|fast_ray(sq,5,occ);}
static const std::array<uint64_t,64> emptyQ=[](){std::array<uint64_t,64>a{};for(int i=0;i<64;i++)a[i]=fast_queen(i,0);return a;}();
static const std::array<uint64_t,64> emptyB=[](){std::array<uint64_t,64>a{};for(int i=0;i<64;i++)a[i]=fast_bishop(i,0);return a;}();
inline bool qhit(int a,int b,uint64_t occ){return (emptyQ[a]&bit(b))&&!(bbfast.between[a][b]&occ);}
inline bool bhit(int a,int b,uint64_t occ){return (emptyB[a]&bit(b))&&!(bbfast.between[a][b]&occ);}
struct Header {uint32_t block_map,block_prefix,row_masks,row_prefix,codes,esc_masks,esc_prefix,esc_codes,dict,nrows,ndict,wide;};
struct Ctx {
    const EndgameRegistry* reg;
    const EndgameRegistry::Entry* qq;
    const EndgameRegistry::Entry* qb;
    std::vector<uint8_t> data;
    Header h[4];
    bool proof=false,offproof=false,forkproof=false,gate=false,seedproof=false;
    uint32_t fast_off[7]={};
    uint32_t gate_off[4]={};
    unsigned proof_shift=0;
    uint64_t u64(size_t off)const{return load_u64_le(data.data()+off);}
    uint32_t u32(size_t off)const{return load_u32_le(data.data()+off);}
    uint16_t u16(size_t off)const{return load_u16_le(data.data()+off);}
    bool projection(unsigned which,unsigned k,unsigned a,unsigned b)const {
        uint32_t base=gate_off[which];uint64_t m=u64(base+8*k),v=bit(a);
        if(!(m&v))return false;
        unsigned j=u32(base+462*8+4*k)+popcount64(m&(v-1));
        size_t off=base+462*12;
        if(which>=2&&proof_shift){unsigned shift=proof_shift;unsigned group=(b^((b&((1u<<shift)-1))<<3))>>shift;
            if(shift==1)return (u32(off+4*j)&(1u<<group))!=0;
            if(shift==2)return (u16(off+2*j)&(1u<<group))!=0;
            return (data[off+j]&(1u<<group))!=0;
        }
        return (u64(off+8*j)&bit(b))!=0;
    }
    uint64_t fastmask(unsigned which,unsigned k,unsigned a)const {
        uint32_t base=fast_off[which]; if(!base)return ~0ull;
        uint64_t m=u64(base+8*k),v=bit(a);if(!(m&v))return 0;
        unsigned j=u32(base+462*8+4*k)+popcount64(m&(v-1));
        return u64(base+462*12+8*j);
    }
    bool fastgate(unsigned which,unsigned k,unsigned a,unsigned b)const {
        uint32_t off=fast_off[which];if(!(off&0x80000000))return (fastmask(which,k,a)&bit(b))!=0;
        uint32_t base=off&0x7fffffff;uint64_t m=u64(base+8*k),v=bit(a);if(!(m&v))return false;
        unsigned j=u32(base+462*8+4*k)+popcount64(m&(v-1));uint32_t start=base+462*12;
        unsigned n=u32(start),code=u16(start+4+2*j),mode=(data[start+4+2*n+j/2]>>(4*(j&1)))&15;
        if(!mode)return b==(code&63)||b==((code>>6)&63);
        unsigned f=b&7,r=b>>3,x=f^r,group;
        switch(mode){case 1:group=(f>>1)+4*(r>>1);break;case 2:group=x+8*(r>>2);break;case 3:group=x+8*(r&1);break;case 4:group=f+8*(r>>2);break;case 5:group=r+8*(f>>2);break;default:{unsigned dx=unsigned(std::abs(int(a&7)-int(f))),dy=unsigned(std::abs(int(a>>3)-int(r)));group=(dx>dy?dx:dy)+8*((f+r)&1);}}
        return (code&(1u<<group))!=0;
    }
    bool offwin_gate(bool white,unsigned k,unsigned a,unsigned b)const{return projection(white?0:1,k,a,b);}
    uint64_t row(int plane,unsigned k,unsigned q,unsigned z)const {
        const auto& a=h[plane]; uint64_t m=u64(a.block_map+8*k),v=bit(q);
        if(!(m&v))return 0;
        unsigned j=u32(a.block_prefix+4*k)+popcount64(m&(v-1));
        m=u64(a.row_masks+8*j);v=bit(z);if(!(m&v))return 0;
        j=u32(a.row_prefix+4*j)+popcount64(m&(v-1));
        unsigned id;
        if(a.wide==1)id=data[a.codes+j];
        else if(a.wide==2)id=u16(a.codes+2*j);
        else if(a.wide==4)id=u32(a.codes+4*j);
        else {id=data[a.codes+j];if(id==255){m=u64(a.esc_masks+8*(j/64));v=bit(j%64);id=u16(a.esc_codes+2*(u32(a.esc_prefix+4*(j/64))+popcount64(m&(v-1))));}}
        return u64(a.dict+8*id);
    }
};
struct Frame {unsigned k,t;};
// A 12-bit (canonical king-pair, transform) code, invariant in size across
// every material class. The first transform exactly matches the generator.
static const std::array<uint16_t,4096> frames=[](){std::array<uint16_t,4096> a{};a.fill(0xffff);const auto&s=symfast;
    for(int w=0;w<64;w++)for(int k=0;k<64;k++)for(unsigned t=0;t<8;t++){
        int j=s.kp_lut[s.d8[t][w]][s.d8[t][k]];if(j>=0){a[64*w+k]=uint16_t(8*j+t);break;}}
    return a;}();
inline Frame frame(int w,int k){unsigned v=frames[64*w+k];return {v>>3,v&7};}
struct Geo {int w,k,q,b,z;uint64_t W,K,Q,B,Z,occ;explicit Geo(const Position& p):w(p.sq[0]),k(p.sq[1]),q(p.sq[2]),b(p.sq[3]),z(p.sq[4]),W(bit(w)),K(bit(k)),Q(bit(q)),B(bit(b)),Z(bit(z)),occ(W|K|Q|B|Z){} };
// Maximum over legal captures, LOSS also means no non-losing capture.
inline uint8_t white_capture(const Position& p) {
    const auto& bb=bbfast;Geo g(p);bool draw=false;
    for(int i: {2,3,0}) {
        int a=p.sq[i];bool att=i==0?bool(bb.king[a]&g.Z):(i==2?qhit(a,g.z,g.occ):bhit(a,g.z,g.occ));
        if(!att||(i==0&&(bb.king[g.k]&g.Z)))continue;
        int ww=i==0?g.z:g.w,qq=i==2?g.z:g.q,bi=i==3?g.z:g.b;
        uint64_t oo=bit(ww)|bit(qq)|bit(bi);
        bool adj=bb.king[g.k]&bit(qq);
        if(adj&&!(bb.king[ww]&bit(qq))&&!bhit(bi,qq,oo)){draw=true;continue;}
        if(qhit(qq,g.k,oo)||bhit(bi,g.k,oo))return WDL_WIN;
        uint64_t attacked=bb.king[ww]|fast_queen(qq,oo)|fast_bishop(bi,oo);
        uint64_t legal=bb.king[g.k]&~attacked;
        if(!(legal&bit(qq))&&(legal||(attacked&g.K)))return WDL_WIN;
        draw=true;
    }
    return draw?WDL_DRAW:WDL_LOSS;
}
inline uint8_t black_capture(const Ctx& c,const Position&p, bool* any=nullptr){
    Geo g(p);const auto& bb=bbfast;uint8_t best=WDL_LOSS;bool has=false;
    uint64_t katt=bb.king[g.k];
    for(int mover:{4,1})for(int cap:{2,3}){
        uint64_t target=bit(p.sq[cap]);if(!(mover==4?qhit(g.z,p.sq[cap],g.occ):bool(katt&target)))continue;
        uint64_t oo=g.occ^bit(p.sq[mover]);int kk=mover==1?p.sq[cap]:g.k;
        if(bb.king[g.w]&bit(kk))continue;
        if(cap==2?bhit(g.b,kk,oo):qhit(g.q,kk,oo))continue;
        has=true;Position ch=p;ch.sq[mover]=p.sq[cap];for(int j=cap+1;j<5;j++){ch.sq[j-1]=ch.sq[j];ch.piece[j-1]=ch.piece[j];}ch.n_pieces=4;ch.white_to_move=true;
        uint8_t v;
        if(cap==3)v=EndgameRegistry::eval_direct(*c.qq,ch);
        else {Position dual=flip_color_dual(ch);v=EndgameRegistry::eval_direct(*c.qb,dual);}
        if(2-v>best)best=2-v;if(best==WDL_WIN){if(any)*any=true;return best;}
    }
    if(any)*any=has;return best;
}
// Exact quiet queen and king destinations, by removal of the moving piece.
// A slider attack revealed by removing the queen requires interposition.
inline uint64_t black_qquiet(const Geo& g){const auto& bb=bbfast;uint64_t f=g.occ^g.Z;uint64_t a=fast_queen(g.z,g.occ)&~g.occ;
    if(qhit(g.q,g.k,f))a&=bb.between[g.q][g.k];
    if(bhit(g.b,g.k,f))a&=bb.between[g.b][g.k];return a;
}
inline uint64_t black_kquiet(const Geo& g){const auto& bb=bbfast;uint64_t f=g.occ^g.K;return bb.king[g.k]&~(g.occ|bb.king[g.w]|fast_queen(g.q,f)|fast_bishop(g.b,f));}
inline uint64_t white_quiet(const Geo& g,int i){const auto&bb=bbfast;if(i==0)return bb.king[g.w]&~(g.occ|bb.king[g.k]|fast_queen(g.z,g.occ^g.W));
    int a=i==2?g.q:g.b;uint64_t f=g.occ^bit(a);uint64_t t=(i==2?fast_queen(a,g.occ):fast_bishop(a,g.occ))&~g.occ;
    if(qhit(g.z,g.w,f))t&=bb.between[g.z][g.w];return t;
}
// Proof of a black loss: every legal black move either loses in a conversion
// or leaves a geometrically certified winning white capture of BQ.
// A whole set of queen exits is rejected at once by the reverse attack union.
inline bool trap(const Ctx& c,const Position&p,const Geo& g,bool check,int capture=-1){
    const auto&bb=bbfast;uint64_t f=g.occ^g.Z;
    uint64_t attacks=bb.king[g.w]|fast_queen(g.q,f)|fast_bishop(g.b,f);
    if(!check&&!(attacks&g.Z))return false; // restricted off-check proof domain
    uint64_t a=black_qquiet(g);if(a&~attacks)return false;
    uint64_t k=black_kquiet(g);Position ch=p;ch.white_to_move=true;bool quiet=(a|k)!=0;
    while(k){ch.sq[1]=pop_lsb(k);if(white_capture(ch)!=WDL_WIN)return false;}
    ch.sq[1]=g.k;while(a){ch.sq[4]=pop_lsb(a);if(white_capture(ch)!=WDL_WIN)return false;}
    bool any=false;if(capture<0||(!check&&!quiet))capture=black_capture(c,p,&any);
    return capture==WDL_LOSS&&(check||quiet||any);
}
// All quiet BK evasions can be evaluated simultaneously. Removing BK from
// occupancy makes the blocking sets of potential white queen captures static.
inline uint64_t neighbours(uint64_t x){
    uint64_t e=(x&~FILE_H_BB)<<1,w=(x&~FILE_A_BB)>>1,u=x|e|w;
    return e|w|(u<<8)|(u>>8);
}
inline bool batch_trap(const Ctx&c,const Position&p,const Geo&g,bool check,int capture=-1){
    if(!check)return trap(c,p,g,false,capture);
    const auto&bb=bbfast;uint64_t f=g.occ^g.K;
    uint64_t bad=~0ull;uint64_t qblock=~0ull,bblock=~0ull,kblock=~0ull;
    if(qhit(g.q,g.z,f))bad&=(qblock=bb.between[g.q][g.z]);
    if(bhit(g.b,g.z,f))bad&=(bblock=bb.between[g.b][g.z]);
    if(bb.king[g.w]&g.Z)bad&=(kblock=bb.king[g.z]);
    uint64_t dest=black_kquiet(g);if(dest&bad)return false;
    if(dest){
        for(int i:{2,3,0}){
            uint64_t eligible=dest&~(i==2?qblock:i==3?bblock:kblock);if(!eligible)continue;
            int w=i==0?g.z:g.w,q=i==2?g.z:g.q,b=i==3?g.z:g.b;
            uint64_t occ=bit(w)|bit(q)|bit(b);uint64_t protectedq=(bb.king[w]&bit(q))||bhit(b,q,occ);
            if(!protectedq)eligible&=~bb.king[q];
            if(!eligible)continue;
            uint64_t a=bb.king[w]|fast_queen(q,occ)|fast_bishop(b,occ);
            // A BK square loses iff it is checked or has at least one legal
            // escape, and does not permit an immediate capture of WQ.
            eligible&=a|neighbours(~a);dest&=~eligible;if(!dest)break;
        }
        if(dest)return false;
    }
    bool qc=qhit(g.q,g.k,g.occ),bc=bhit(g.b,g.k,g.occ);
    // Quiet queen interpositions against a checking queen are winning
    // conversions by the checker except possibly the square next to BK.
    // Against a checking bishop, WQ must not be left capturable by BK.
    uint64_t risky=0;
    if(qc&&!bc){uint64_t a=bb.between[g.q][g.k]&bb.king[g.k];if(a){int t=ctz64(a);uint64_t occ=g.W|g.B|bit(t);if(!(bb.king[g.w]&a)&&!bhit(g.b,t,occ))risky=a;}}
    else if(bc&&!qc&&(bb.king[g.k]&g.Q)&&!(bb.king[g.w]&g.Q)){
        // After B captures the interposing BQ, WQ is protected precisely
        // when the bishop is on a visible diagonal from WQ (BK removed).
        risky=bb.between[g.b][g.k]&~fast_bishop(g.q,g.W|g.Q);
    }
    if(risky){uint64_t a=black_qquiet(g)&risky;Position ch=p;ch.white_to_move=true;while(a){ch.sq[4]=pop_lsb(a);if(white_capture(ch)!=WDL_WIN)return false;}}
    if(capture<0)capture=black_capture(c,p);return capture==WDL_LOSS;
}

// Exact quiet checking destinations: direct checks plus discovered checks.
inline uint64_t white_checkquiet(const Geo&g,int mover){
    const auto&bb=bbfast;uint64_t f=g.occ^bit(mover==0?g.w:(mover==2?g.q:g.b)),a=0;
    if(mover==2)a=fast_queen(g.k,f);
    if(mover==3)a=fast_bishop(g.k,f);
    if(mover!=2&&(qhit(g.q,g.k,f)))a|=~bb.between[g.q][g.k];
    if(mover!=3&&(bhit(g.b,g.k,f)))a|=~bb.between[g.b][g.k];
    return a&white_quiet(g,mover);
}
inline uint64_t black_checkquiet(const Geo&g,int mover){const auto&bb=bbfast;
    if(mover==4)return black_qquiet(g)&fast_queen(g.w,g.occ^g.Z);
    if(!(qhit(g.z,g.w,g.occ^g.K)))return 0;
    return black_kquiet(g)&~bb.between[g.z][g.w];
}
inline bool candidate(const Ctx&c,const Position&p,const Geo&g,bool check){
    auto f=frame(g.w,g.k);const auto&s=symfast.d8[f.t];int q=s[g.q],z=s[g.z],b=s[g.b];
    int plane=p.white_to_move?(check?0:1):(check?2:3);uint64_t v=c.row(plane,f.k,q,z);if(!v)return false;
    if(plane==2){const auto&bb=bbfast;int w=s[g.w],k=s[g.k];uint64_t occ=bit(w)|bit(k)|bit(q)|bit(z);
        // If WQ cannot give check even with the bishop removed, the only
        // checked positions lie on the visible diagonals from BK. PEXT rank.
        if(!qhit(q,k,occ)){uint64_t support=fast_bishop(k,occ)&~occ;unsigned r=popcount64(support&(bit(b)-1));return ((v>>r)&1)!=0;}}
    return (v&bit(b))!=0;
}
// Finite, nonrecursive seed certificate. Base consists exclusively of stored
// true loss seeds and independently proved immediate capture traps.
inline bool capture_wq_refutes(const Geo&g);
inline bool seed_base(const Ctx&c,const Position&p){
    Geo g(p);if(capture_wq_refutes(g))return false;if(candidate(c,p,g,true))return black_capture(c,p)==WDL_LOSS;
    return batch_trap(c,p,g,true);
}
inline bool seed_win(const Ctx&c,const Position&p){
    if(white_capture(p)==WDL_WIN)return true;
    Geo g(p);Position ch=p;ch.white_to_move=false;
    for(int mover:{2,3,0}){uint64_t a=white_checkquiet(g,mover);
        while(a){ch.sq[mover]=pop_lsb(a);if(seed_base(c,ch))return true;}ch.sq[mover]=p.sq[mover];
    }return false;
}
inline bool seed_trap(const Ctx&c,const Position&p,const Geo&g,bool check,int capture){
    auto f=frame(g.w,g.k);const auto&s=symfast.d8[f.t];
    if(!c.projection(check?2:3,f.k,s[g.z],s[g.b]))return false;
    bool any=false;if(capture<0)capture=black_capture(c,p,&any);if(capture>0)return false;
    Position ch=p;ch.white_to_move=true;bool quiet=false;
    for(int mover:{4,1}){uint64_t a=mover==4?black_qquiet(g):black_kquiet(g);quiet|=a!=0;
        while(a){ch.sq[mover]=pop_lsb(a);if(!seed_win(c,ch))return false;}ch.sq[mover]=p.sq[mover];
    }
    if(!check&&!quiet&&!any)capture=black_capture(c,p,&any);
    return capture==WDL_LOSS&&(check||quiet||any);
}
// KQvKB is an exact lower-material lemma: the bishop side never wins.
// Therefore any legal black capture of WQ refutes black loss immediately.
inline bool capture_wq_refutes(const Geo&g){
    if(qhit(g.z,g.q,g.occ)&&!bhit(g.b,g.k,g.occ^g.Z))return true;
    return (bbfast.king[g.k]&g.Q)&&!(bbfast.king[g.w]&g.Q)&&!bhit(g.b,g.q,g.occ^g.K);
}
inline bool white_nonloss_capture(const Geo&g){return qhit(g.q,g.z,g.occ)||bhit(g.b,g.z,g.occ)||((bbfast.king[g.w]&g.Z)&&!(bbfast.king[g.k]&g.Z));}
inline bool loss(const Ctx&c,const Position&p,int capture=-1){
    Geo g(p);if(capture>0)return false;
    if(capture<0&&(p.white_to_move?white_nonloss_capture(g):capture_wq_refutes(g)))return false;
    bool check=p.white_to_move?qhit(g.z,g.w,g.occ):(qhit(g.q,g.k,g.occ)||bhit(g.b,g.k,g.occ));
    if(candidate(c,p,g,check)){
        if(capture<0)capture=p.white_to_move?white_capture(p):black_capture(c,p);
        return capture==WDL_LOSS;
    }
    if(!p.white_to_move){if(batch_trap(c,p,g,check,capture))return true;if(c.seedproof)return seed_trap(c,p,g,check,capture);}
    return false;
}
static uint8_t eval_fn(const void* raw,const Position* p){
    const auto& c=*static_cast<const Ctx*>(raw);Geo g(*p);
    int capture=p->white_to_move?white_capture(*p):black_capture(c,*p);
    if(capture==WDL_WIN)return WDL_WIN;
    auto fr=frame(g.w,g.k);const auto& d=symfast.d8[fr.t];unsigned q=d[g.q],z=d[g.z],b=d[g.b];
    if(p->white_to_move){
        if(capture==WDL_LOSS&&(c.fastmask(3,fr.k,q)&bit(z))&&loss(c,*p,capture))return WDL_LOSS;
        if(!c.fastgate(0,fr.k,z,b))return WDL_DRAW;
        bool all=c.offwin_gate(true,fr.k,z,b);
        Position child=*p;child.white_to_move=false;
        for(int i:{2,3,0}){uint64_t m=all?white_quiet(g,i):white_checkquiet(g,i);
            while(m){child.sq[i]=pop_lsb(m);if(loss(c,child))return WDL_WIN;}child.sq[i]=p->sq[i];}
    }else{
        if(capture==WDL_LOSS&&loss(c,*p,capture))return WDL_LOSS;
        if(!(c.fastmask(1,fr.k,q)&bit(b))||!(c.fastmask(2,fr.k,q)&bit(z)))return WDL_DRAW;
        bool all=c.offwin_gate(false,fr.k,q,z);Position child=*p;child.white_to_move=true;
        uint64_t projected=c.fastmask(3,fr.k,q);
        uint64_t m=all?black_qquiet(g):black_checkquiet(g,4);
        while(m){child.sq[4]=pop_lsb(m);if((projected&bit(d[child.sq[4]]))&&loss(c,child))return WDL_WIN;}
        child.sq[4]=p->sq[4];m=all?black_kquiet(g):black_checkquiet(g,1);
        while(m){child.sq[1]=pop_lsb(m);auto cf=frame(g.w,child.sq[1]);const auto& cd=symfast.d8[cf.t];
            if((c.fastmask(3,cf.k,cd[g.q])&bit(cd[g.z]))&&loss(c,child))return WDL_WIN;}
    }
    return WDL_DRAW;
}
static bool init_fn(void** out,const char* data_dir,const EndgameRegistry* reg){
    auto*c=new Ctx{};c->reg=reg;c->qq=reg->find("KQvKQ");c->qb=reg->find("KQvKB");if(!c->qq||!c->qb){delete c;return false;}
    size_t n=0;if(!load_table_file(data_dir,"KQBvKQ.syzbin",c->data,&n)||n<200){delete c;return false;}
    if(memcmp(c->data.data(),"KQBL00",6)){delete c;return false;}
    uint32_t old=c->u32(n-32);if(old<200||old>=uint32_t(n-32)||(c->u32(n-28)&0x7fffffff)!=old){delete c;return false;}
    for(int i=0;i<7;i++)c->fast_off[i]=c->u32(n-28+4*i);
    for(int i=0;i<4;i++){uint32_t off=c->fast_off[i]&0x7fffffff;if(off<old||off>=uint32_t(n-32)||(i>0&&(c->fast_off[i]&0x80000000))){delete c;return false;}}
    if(c->fast_off[4]||c->fast_off[5]||c->fast_off[6]){delete c;return false;}n=old;
    unsigned ver=c->data[6];if(ver!='5'&&ver!='7'&&ver!='A'){delete c;return false;}c->proof=true;c->offproof=true;c->forkproof=false;c->gate=true;c->seedproof=ver>='7';c->proof_shift=ver=='A'?3:(ver>='7'?ver-'7':0);if(c->gate){unsigned m=c->seedproof?4:2;for(unsigned i=0;i<m;i++)c->gate_off[i]=c->u32(n-4*m+4*i);}
    static_assert(sizeof(Header)==48,"header layout");for(int i=0;i<4;i++){uint32_t a[12];for(int j=0;j<12;j++)a[j]=c->u32(8+48*i+4*j);memcpy(&c->h[i],a,48);}
    *out=c;return true;
}
static void destroy_fn(void*p){delete static_cast<Ctx*>(p);}
static size_t size_fn(const void*p){auto n=static_cast<const Ctx*>(p)->data.size();return n>=8?n-8:0;}
}}
namespace syz {const DecoderSpec* decoder_kqbvkq(){static const DecoderSpec spec={"KQBvKQ",WdlMode::UNBOUNDED,kqbvkq_detail::init_fn,kqbvkq_detail::destroy_fn,kqbvkq_detail::eval_fn,kqbvkq_detail::size_fn};return &spec;}}

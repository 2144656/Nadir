// KQPvKR, unbounded WDL. Upper certificate + pawn-factored residual.
// Black WDL is the exact legal preimage of the White certificate.
#include "../../../core/bitboards.hpp"
#include "../../../core/registry.hpp"
#include <algorithm>
#include "kqpvkr_data.hpp"
namespace syz { namespace kqpvkr {
using U=uint64_t;
using Boundary=EndgameRegistry;
static int boundary(const Boundary& reg,const Position& c){
return reg.eval_subposition(c);
}
struct Moves { U k,b; };
static Moves black_moves(const Position& s) {
    const auto& bb=BB();
    int w=s.sq[0],k=s.sq[1],q=s.sq[2],p=s.sq[3],b=s.sq[4];
    U W=bit(w),K=bit(k),Q=bit(q),P=bit(p),B=bit(b);
    U pa=bb.pawn_att[WHITE][p];
    U km=bb.king[k]&~(W|B|bb.king[w]|pa|bb.queen_attacks(q,W|P|B));
    U bm=bb.rook_attacks(b,W|K|Q|P)&~(W|K);
    if(pa&K) bm&=P;
    if ((bb.is_diag(q,k)||bb.is_orth(q,k)) && !(bb.between[q][k]&(W|P))) bm&=bb.between[q][k]|Q;
    return {km,bm};
}
static int cap_value(const Boundary& reg,const Position& s,int mover,int victim) {
    Position c=s; c.white_to_move=true; c.sq[mover]=s.sq[victim];
    for(int j=victim;j<4;j++){c.sq[j]=c.sq[j+1];c.piece[j]=c.piece[j+1];}
    c.n_pieces=4; c.sq[4]=NO_SQUARE;c.piece[4]=0;
    return 2-boundary(reg,c);
}
static int b0(const Boundary& reg,const Position& s,Moves m) {
    if(!(m.k|m.b)) return BB().in_check(s,BLACK)?0:1;
    int v=0;
    for(int i=2;i<=3;i++) {
        U target=bit(s.sq[i]);
        if(m.k&target) {v=std::max(v,cap_value(reg,s,1,i));if(v==2)return v;}
        if(m.b&target) {v=std::max(v,cap_value(reg,s,4,i));if(v==2)return v;}
    }
    return v;
}
// Specialized White legal masks. The only enemy nonking is the rook, and
// the pawn cannot en-passant; a vacated pin ray must remain blocked.
static Moves white_moves(const Position& s, U& pm) {
    const auto& bb=BB();
    int w=s.sq[0],k=s.sq[1],q=s.sq[2],p=s.sq[3],b=s.sq[4];
    U W=bit(w),K=bit(k),Q=bit(q),P=bit(p),B=bit(b),occ=W|K|Q|P|B;
    U km=bb.king[w]&~(Q|P|K|bb.king[k]|bb.rook_attacks(b,Q|P|K));
    U qm=bb.queen_attacks(q,occ)&~(W|P|K);
    pm=bb.pawn_att[WHITE][p]&B;
    if(!(occ&bit(p+8))){pm|=bit(p+8);if(p<16&&!(occ&bit(p+16)))pm|=bit(p+16);}
    if(bb.is_orth(w,b)) {
        U line=bb.between[w][b];
        if(!(line&(P|K)))qm&=line|B;
        if(!(line&(Q|K)))pm&=line|B;
    }
    return {km,qm};
}
static int white_boundary(const Boundary& reg, Position& c, bool cap, bool promo) {
    if(cap){c.n_pieces=4;c.sq[4]=NO_SQUARE;c.piece[4]=0;}
    if(!promo)return 2-boundary(reg,c);
    int best=0;
    for(PieceType pt:{PT_QUEEN,PT_ROOK,PT_BISHOP,PT_KNIGHT}) {
        c.piece[3]=make_piece(WHITE,pt);best=std::max(best,2-int(boundary(reg,c)));if(best==2)break;
    }
    return best;
}

static int b1(const Boundary&,const Position&,Moves,int,int=0);
static int upper(const Boundary& reg,const Position& s, int depth=0,int goal=2) {
    U pm;Moves m=white_moves(s,pm);
    if(!(m.k|m.b|pm))return BB().in_check(s,WHITE)?0:1;
    int best=0;
    // Capture and countercheck first: on a checking ray these usually end
    // the tactical subgame without a second rook move.
    U rook=bit(s.sq[4]);
    U cq=m.b&BB().queen_attacks(s.sq[1],bit(s.sq[0])|bit(s.sq[3])|rook);
    for(int stage=0;stage<6;stage++) {
        int i=stage==0?0:stage==1||stage==3||stage==5?2:stage==2?3:0;
        U dest=stage==0?m.k&rook:stage==1?m.b&rook:stage==2?pm:stage==3?cq&~rook:stage==4?m.k&~rook:m.b&~(cq|rook);
        while(dest){int d=pop_lsb(dest);Position c=s;c.white_to_move=false;c.sq[i]=d;
            bool cap=d==s.sq[4],promo=i==3&&d>=56;
            int v=cap||promo?white_boundary(reg,c,cap,promo):2-(depth?b1(reg,c,black_moves(c),2-best,depth-1):b0(reg,c,black_moves(c)));
            best=std::max(best,v);if(best>=goal)return best;
        }
    }
    return best;
}
static bool mainray(const Position& s){const auto& bb=BB();int w=s.sq[0],r=s.sq[4];return bb.is_orth(w,r)&&!(bb.between[w][r]&(bit(s.sq[1])|bit(s.sq[3])));}
static bool edge(int a){return (a&7)==0||(a&7)==7||a<8||a>=56;}
// All off-ray exceptions have Q adjacent to WK, except the two long
// opposite-rank traps (WK XOR Q = 57). Keep a symmetric superset.
static bool rare_possible(const Position& s){int w=s.sq[0],q=s.sq[2];return edge(q)&&(BB().chebyshev[w][q]<=1||(w^q)==57);}
static uint32_t key(const Position& s){return s.sq[0]|(s.sq[1]<<6)|(s.sq[2]<<12)|(s.sq[3]<<18)|(s.sq[4]<<24);}
static void quiet_support(const Position& s,Moves m,U& rd,U& kd) {
    const auto& bb=BB();int w=s.sq[0],k=s.sq[1],q=s.sq[2],p=s.sq[3],r=s.sq[4];
    U caps=bit(q)|bit(p);rd=m.b&~caps;kd=m.k&~caps;
    // Outside this preimage, a quiet move cannot reach the certified support.
    rd&=bb.rook_attacks(w,bit(k)|bit(p));
    if(!bb.is_orth(w,r)||(bb.between[w][r]&bit(p)))kd=0;else kd&=~bb.between[w][r];
}
static int b1(const Boundary& reg,const Position& s,Moves m,int goal,int depth) {
    int best=b0(reg,s,m);if(best>=goal||!(m.k|m.b))return best;
    U rd,kd;quiet_support(s,m,rd,kd);Position c=s;c.white_to_move=true;
    while(rd){c.sq[4]=pop_lsb(rd);best=std::max(best,2-upper(reg,c,depth,2-best));if(best>=goal)return best;}
    c.sq[4]=s.sq[4];
    while(kd){c.sq[1]=pop_lsb(kd);best=std::max(best,2-upper(reg,c,depth,2-best));if(best>=goal)return best;}
    return best;
}
// A quiet move into an explicitly verified off-ray nonwin is a valid
// Black nonloss exit. Match the fixed White coordinates and one of the
// two legal Black move masks; never infer an off-ray draw from geometry.
static bool rare_exit(const Position& c,Moves bm,const uint32_t* begin,const uint32_t* end){
    if(!begin||!rare_possible(c))return false;
    constexpr uint32_t white_mask=63u|(63u<<12)|(63u<<18);
    unsigned base=key(c)&white_mask;
    for(auto it=begin;it!=end;++it){unsigned x=*it;if((x&white_mask)!=base)continue;
        int k=(x>>6)&63,r=(x>>24)&63;
        if((r==c.sq[4]&&(bm.k&bit(k)))||(k==c.sq[1]&&(bm.b&bit(r))))return true;
    }
    return false;
}
static bool certified_exit(const Boundary& reg,const Position& c,Moves bm,int depth,const uint32_t* begin,const uint32_t* end){
    return b1(reg,c,bm,1)>=1||rare_exit(c,bm,begin,end)||(depth&&b1(reg,c,bm,1,depth)>=1);
}
// A checking strategy is a subgraph of the 64 x 16 king/rail geometry.
// Each White escape is an obligation with at most two checking successors.
// Select one successor, then propagate refutations through reverse links.
// Activate the alternative only if the selected successor is refuted.
// At termination the surviving selected edges form a closed certificate.
static bool checking_game(const Boundary& reg,Position s,bool single_rail,int depth=0,const uint32_t* begin=nullptr,const uint32_t* end=nullptr){
    const auto& bb=BB();int k=s.sq[1],q=s.sq[2],p=s.sq[3];
    if(!bb.in_check(s,WHITE))return false;
    U fixed=bit(k)|bit(q)|bit(p);
    auto coord=[](int w,int r){return uint16_t(16*w+((w>>3)==(r>>3)?(r&7):8+(r>>3)));};
    auto rook=[](unsigned id){int w=id>>4,j=id&15;return j<8?(w&56)|j:(w&7)|((j-8)<<3);};
    unsigned root=coord(s.sq[0],s.sq[4]),rail=root&15;
    U allowed=single_rail?(rail<8?0x0101010101010101ULL<<rail:0xffULL<<(8*(rail-8))):~U(0);
    constexpr uint16_t none=65535;
    uint8_t state[1024]={};uint16_t head[1024]={},next[8192],alt[8192],todo[1024],dead[1024];
    unsigned nt=0,it=0,nd=0,id=0;
    auto activate=[&](unsigned v){if(!state[v]){state[v]=1;todo[nt++]=v;}};
    auto kill=[&](unsigned v){if(state[v]!=2){state[v]=2;dead[nd++]=v;}};
    auto link=[&](unsigned e,unsigned v){next[e]=head[v];head[v]=e+1;activate(v);};
    activate(root);
    while(it<nt||id<nd){
        if(state[root]==2)return false;
        if(id<nd){
            unsigned v=dead[id++],e=head[v];head[v]=0;
            while(e){--e;unsigned ne=next[e],u=e>>3;
                if(state[u]!=2){
                    unsigned a=alt[e];
                    if(a!=none&&state[a]!=2){alt[e]=none;link(e,a);}
                    else {Position c=s;c.white_to_move=false;c.sq[0]=v>>4;c.sq[4]=rook(u);
                        if(!certified_exit(reg,c,black_moves(c),depth,begin,end))kill(u);
                    }
                }
                e=ne;
            }
            continue;
        }
        unsigned u=todo[it++];if(state[u]==2)continue;
        int w=u>>4,r=rook(u);Position a=s;a.sq[0]=w;a.sq[4]=r;
        U pm;Moves m=white_moves(a,pm);unsigned n=0;
        for(int i:{2,3,0}){
            U ds=i==0?m.k:i==2?m.b:pm;
            while(ds){int d=pop_lsb(ds);Position c=a;c.white_to_move=false;c.sq[i]=d;
                bool cap=d==r,promo=i==3&&d>=56;
                if(cap||promo){if(white_boundary(reg,c,cap,promo)==2){kill(u);break;}continue;}
                Moves bm=black_moves(c);
                if(i!=0){if(certified_exit(reg,c,bm,depth,begin,end))continue;kill(u);break;}
                U checks=bm.b&bb.rook_attacks(d,fixed)&~fixed;
                if(single_rail){
                    if(rail<8)checks&=allowed&(0xffULL<<(d&56));
                    else checks&=allowed&(0x0101010101010101ULL<<(d&7));
                }
                unsigned x=none,y=none;
                if(checks){int z=pop_lsb(checks);x=coord(d,z);if(state[x]==2)x=none;
                    if(checks){int zz=pop_lsb(checks);y=coord(d,zz);if(state[y]==2)y=none;
                        if(y!=none&&(x==none||state[y]>state[x]||(state[y]==state[x]&&bb.chebyshev[d][zz]>bb.chebyshev[d][z])))std::swap(x,y);
                    }
                }
                if(x==none){if(certified_exit(reg,c,bm,depth,begin,end))continue;kill(u);break;}
                unsigned e=(u<<3)|n++;alt[e]=y;link(e,x);
            }
            if(state[u]==2)break;
        }
    }
    return state[root]!=2;
}
static int rare_value(const Position& s){
    if(!rare_possible(s))return 2;
    uint32_t x=key(s);auto it=std::lower_bound(std::begin(rare),std::end(rare),x,[](uint32_t a,uint32_t b){return (a&0x3fffffff)<b;});
    return it!=std::end(rare)&&(*it&0x3fffffff)==x?int(*it>>30):2;
}
// Gate symmetry is deliberately a superset: only the dispatch geometry is
// transformed. The actual certificate uses the original pawn direction.
static unsigned gate(const Position& s,unsigned& p,unsigned& railbit){
 int k=s.sq[1],q=s.sq[2],w=s.sq[0],r=s.sq[4];p=s.sq[3];unsigned j=(w>>3)==(r>>3)?(r&7):8+(r>>3);
 if(k&4){k^=7;q^=7;p^=7;if(j<8)j^=7;}
 if(k&32){k^=56;q^=56;p^=56;if(j>=8)j^=7;}
 if((k&7)>(k>>3)||((k&7)==(k>>3)&&(q&7)>(q>>3))){auto t=[](int a){return ((a&7)<<3)|(a>>3);};k=t(k);q=t(q);p=t(p);j^=8;}
 railbit=1u<<j;U m=gate_present[k],b=bit(q);return (m&b)?gate_rows[gate_prefix[k]+popcount64(m&(b-1))]:0;
}
static int white(const Boundary& reg,const Position& s,int goal=2){
 if(!mainray(s))return rare_value(s);
 if(goal==1)return upper(reg,s,1,goal);
 int v=upper(reg,s,1,goal);if(v!=2)return v;
 unsigned p,rb,g=gate(s,p,rb);if(!g)return 2;
 const auto* m=gate_masks+(g&1023);unsigned flags=g>>10;
 if(flags&1){if((*m++&rb)&&checking_game(reg,s,true))return 1;}
 if(flags&2){unsigned i=*m++;U ps=free_pawns[i],b=bit(p);if((ps&b)&&(free_rails[free_prefix[i]+popcount64(ps&(b-1))]&rb)&&checking_game(reg,s,false))return 1;}
 if(flags&4){if((*m++&rb)&&(v=upper(reg,s,2))<2)return v;}
 if(flags&8){if((*m++&rb)&&(v=upper(reg,s,3))<2)return v;}
 if((flags&16)&&(*m&rb)&&checking_game(reg,s,true,1,rare,std::end(rare)))return 1;
 return 2;
}
static int black(const Boundary& reg,const Position& s){
    Moves m=black_moves(s);int best=b0(reg,s,m);
    if(best==2||!(m.k|m.b))return best;
    const auto& bb=BB();int w=s.sq[0],k=s.sq[1],q=s.sq[2],p=s.sq[3],r=s.sq[4];
    U caps=bit(q)|bit(p);Position c=s;c.white_to_move=true;
    bool rare_ok=rare_possible(s);
    // Any nonexceptional White nonwin has the rook checking WK or pinning Q.
    // A rook move can only reach this line; a king move can only uncover it.
    U rd=m.b&~caps, kd=m.k&~caps;
    if(!rare_ok){rd&=bb.rook_attacks(w,bit(k)|bit(p));if(!bb.is_orth(w,r)||(bb.between[w][r]&bit(p)))kd=0;else kd&=~bb.between[w][r];}
    while(rd){c.sq[4]=pop_lsb(rd);best=std::max(best,2-white(reg,c,2-best));if(best==2)return best;}
    c.sq[4]=r;
    while(kd){c.sq[1]=pop_lsb(kd);best=std::max(best,2-white(reg,c,2-best));if(best==2)return best;}
    return best;
}
static int eval_boundary(const Boundary& reg,const Position& in){Position s=in;if(s.sq[3]&4)for(int i=0;i<5;++i)s.sq[i]^=7;return s.white_to_move?white(reg,s):black(reg,s);}
static bool init(void** ctx,const char*,const EndgameRegistry* reg){
    for(const char* name:{"KQvKR","KRvKP","KQPvK","KQQvKR","KQRvKR","KQBvKR","KQNvKR","KQQvK","KQRvK","KQBvK","KQNvK"})if(!reg->has_material(name))return false;
    *ctx=const_cast<EndgameRegistry*>(reg);return true;
}
static uint8_t eval(const void* ctx,const Position* s){return eval_boundary(*static_cast<const EndgameRegistry*>(ctx),*s);}
} // namespace kqpvkr
const DecoderSpec* decoder_kqpvkr(){static const DecoderSpec d={"KQPvKR",WdlMode::UNBOUNDED,kqpvkr::init,nullptr,kqpvkr::eval,nullptr};return &d;}
} // namespace syz

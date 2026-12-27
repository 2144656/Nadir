// KQPvKB, unbounded WDL. Table-free bounded tactical certificate.
// Black WDL is the exact legal preimage of the White certificate.
#include "../../../core/bitboards.hpp"
#include "../../../core/registry.hpp"
#include <algorithm>
namespace syz { namespace kqpvkb {
using U=uint64_t;
struct Moves { U k,b; };
static Moves black_moves(const Position& s) {
    const auto& bb=BB();
    int w=s.sq[0],k=s.sq[1],q=s.sq[2],p=s.sq[3],b=s.sq[4];
    U W=bit(w),K=bit(k),Q=bit(q),P=bit(p),B=bit(b);
    U pa=bb.pawn_att[WHITE][p];
    U km=bb.king[k]&~(W|B|bb.king[w]|pa|bb.queen_attacks(q,W|P|B));
    U bm=bb.bishop_attacks(b,W|K|Q|P)&~(W|K);
    if(pa&K) bm&=P;
    if ((bb.is_diag(q,k)||bb.is_orth(q,k)) && !(bb.between[q][k]&(W|P))) bm&=bb.between[q][k]|Q;
    return {km,bm};
}
static int cap_value(const EndgameRegistry& reg,const Position& s,int mover,int victim) {
    Position c=s; c.white_to_move=true; c.sq[mover]=s.sq[victim];
    for(int j=victim;j<4;j++){c.sq[j]=c.sq[j+1];c.piece[j]=c.piece[j+1];}
    c.n_pieces=4; c.sq[4]=NO_SQUARE;c.piece[4]=0;
    return 2-reg.eval_subposition(c);
}
static int b0(const EndgameRegistry& reg,const Position& s,Moves m) {
    if(!(m.k|m.b)) return BB().in_check(s,BLACK)?0:1;
    int v=0;
    for(int i=2;i<=3;i++) {
        U target=bit(s.sq[i]);
        if(m.k&target) {v=std::max(v,cap_value(reg,s,1,i));if(v==2)return v;}
        if(m.b&target) {v=std::max(v,cap_value(reg,s,4,i));if(v==2)return v;}
    }
    return v;
}
// Specialized White legal masks. The only enemy nonking is B, and
// the pawn cannot en-passant; a vacated pin ray must remain blocked.
static Moves white_moves(const Position& s, U& pm) {
    const auto& bb=BB();
    int w=s.sq[0],k=s.sq[1],q=s.sq[2],p=s.sq[3],b=s.sq[4];
    U W=bit(w),K=bit(k),Q=bit(q),P=bit(p),B=bit(b),occ=W|K|Q|P|B;
    U km=bb.king[w]&~(Q|P|K|bb.king[k]|bb.bishop_attacks(b,Q|P|K));
    U qm=bb.queen_attacks(q,occ)&~(W|P|K);
    pm=bb.pawn_att[WHITE][p]&B;
    if(!(occ&bit(p+8))){pm|=bit(p+8);if(p<16&&!(occ&bit(p+16)))pm|=bit(p+16);}
    if(bb.is_diag(w,b)) {
        U line=bb.between[w][b];
        if(!(line&(P|K)))qm&=line|B;
        if(!(line&(Q|K)))pm&=line|B;
    }
    return {km,qm};
}
static int white_boundary(const EndgameRegistry& reg, Position& c, bool cap, bool promo) {
    if(cap){c.n_pieces=4;c.sq[4]=NO_SQUARE;c.piece[4]=0;}
    if(!promo)return 2-reg.eval_subposition(c);
    int best=0;
    for(PieceType pt:{PT_QUEEN,PT_ROOK,PT_BISHOP,PT_KNIGHT}) {
        c.piece[3]=make_piece(WHITE,pt);best=std::max(best,2-int(reg.eval_subposition(c)));if(best==2)break;
    }
    return best;
}
static int black(const EndgameRegistry&,const Position&,unsigned);
static int upper(const EndgameRegistry& reg,const Position& s,unsigned depth) {
    U pm;Moves m=white_moves(s,pm);
    if(!(m.k|m.b|pm))return BB().in_check(s,WHITE)?0:1;
    int best=0;
    for(int i:{0,2,3}) {
        U dest=i==0?m.k:i==2?m.b:pm;
        while(dest){int d=pop_lsb(dest);Position c=s;c.white_to_move=false;c.sq[i]=d;
            bool cap=d==s.sq[4],promo=i==3&&d>=56;
            int v=cap||promo?white_boundary(reg,c,cap,promo):2-(depth?black(reg,c,depth-1):b0(reg,c,black_moves(c)));
            best=std::max(best,v);if(best==2)return best;
        }
    }
    return best;
}
// A bishop fork, pin or skewer is necessary unless the king is boxed in
// or the exceptional a8/b8/c8 stalemate cage occurs. The 23 off-diagonal
// roots have the queen boxed on a1 by a2 and a bishop attack.
static bool gate(const Position& s) {
    const auto& bb=BB();int w=s.sq[0],k=s.sq[1],q=s.sq[2],p=s.sq[3],b=s.sq[4];
    U P=bit(p),K=bit(k),W=bit(w),Q=bit(q),B=bit(b);
    if(bb.is_diag(w,b)&&!(bb.between[w][b]&(P|K))) {
        if(bb.is_diag(q,b)&&!(bb.between[q][b]&(P|K)))return true;
        if(p==41&&q==58&&k==56&&b==57)return true;
        if(w%8!=0&&w%8!=7&&w/8!=0&&w/8!=7)return false;
        return !(bb.king[w]&~(bb.king[k]|Q|P|B|bb.bishop_attacks(b,P|Q|K)));
    }
    return p==8&&q==0&&bb.is_diag(q,b)&&!(bb.between[q][b]&(W|K|P));
}
static bool deep_gate(const Position& s) {
    const auto& bb=BB();int w=s.sq[0],k=s.sq[1],q=s.sq[2],p=s.sq[3],b=s.sq[4];
    return (bb.is_diag(q,b)&&!(bb.between[q][b]&(bit(w)|bit(k)|bit(p)))) || (p==8&&w==0&&q==1&&(b==18||b==27));
}
// The 25 roots not certified by U2 all lie in this relative geometry:
// bishop 3-4 ranks ahead of pawn, adjacent to BK on the opposite flank;
// king is at least 4 diagonal steps below bishop. No exact keys stored.
static bool third_gate(const Position& s) {
    const auto& bb=BB();int w=s.sq[0],k=s.sq[1],p=s.sq[3],b=s.sq[4];
    int dr=b/8-p/8,df=b%8-p%8;
    return (p%8==2||p%8==3) && (df==1||df==-1) && (dr==3||dr==4) &&
           (bb.king[b]&bit(k)) && (k%8-b%8)==df && b/8-w/8>=4;
}
// U1, U2, U3 are upper bounds on White's value. At each layer a
// proved nonwin is exact: all actual White losses are already U1=0.
// The gates are exhaustively audited necessary support, not assumed theorems.
static int white(const EndgameRegistry& reg,const Position& s,unsigned depth) {
    if(!gate(s))return 2;
    int v=upper(reg,s,0);if(v<2||!depth)return v;
    if(!deep_gate(s))return 2;
    v=upper(reg,s,1);if(v<2||depth==1)return v;
    if(!third_gate(s))return 2;
    return upper(reg,s,2);
}
static int black(const EndgameRegistry& reg,const Position& s,unsigned depth) {
    Moves m=black_moves(s);int best=b0(reg,s,m);
    if(best==2||!(m.k|m.b))return best;
    int w=s.sq[0],k=s.sq[1],q=s.sq[2],p=s.sq[3],b=s.sq[4];
    bool loss_possible=(p&7)==0&&(w&7)==0&&std::abs(w-p)==8;
    if(best==1&&!loss_possible)return 1;
    const auto& bb=BB();U caps=bit(q)|bit(p);
    // Quiet bishop preimage: intersect the move ray with the king-check/pin ray.
    U dest=bb.bishop_attacks(w,bit(p)|bit(k))&~(bit(p)|bit(k));
    if(p==8&&q==0)dest|=bb.bishop_attacks(q,bit(w)|bit(k)|bit(p))&~(bit(w)|bit(k)|bit(p));
    Position c=s;c.white_to_move=true;
    U bm=m.b&~caps&dest;
    while(bm){c.sq[4]=pop_lsb(bm);int v=2-(white(reg,c,depth));best=std::max(best,v);if(best==2||(best==1&&!loss_possible))return best;}
    c.sq[4]=b;
    // Quiet king preimage: only a bishop already aligned with WK (or boxed queen) can qualify.
    U km=m.k&~caps;U allowed=0;
    if(bb.is_diag(w,b)&&!(bb.between[w][b]&bit(p)))allowed|=~bb.between[w][b];
    if(p==8&&q==0&&bb.is_diag(q,b)&&!(bb.between[q][b]&(bit(w)|bit(p))))allowed|=~bb.between[q][b];
    km&=allowed;
    while(km){c.sq[1]=pop_lsb(km);int v=2-(white(reg,c,depth));best=std::max(best,v);if(best==2||(best==1&&!loss_possible))return best;}
    return best;
}
static bool init(void** ctx,const char*,const EndgameRegistry* reg){
    for(const char* name:{"KQvKB","KBvKP","KQPvK","KQQvKB","KQRvKB","KQBvKB","KQNvKB","KQQvK","KQRvK","KQBvK","KQNvK"})if(!reg->has_material(name))return false;
    *ctx=const_cast<EndgameRegistry*>(reg);return true;
}
static uint8_t eval(const void* ctx,const Position* in){
    Position s=*in;if(s.sq[3]&4)for(int i=0;i<5;i++)s.sq[i]^=7;
    const auto& reg=*static_cast<const EndgameRegistry*>(ctx);
    return s.white_to_move?white(reg,s,2):black(reg,s,2);
}
} const DecoderSpec* decoder_kqpvkb(){static const DecoderSpec d={"KQPvKB",WdlMode::UNBOUNDED,kqpvkb::init,nullptr,kqpvkb::eval,nullptr};return &d;}}

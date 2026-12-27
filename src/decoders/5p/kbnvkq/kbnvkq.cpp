// RULES_BEGIN
#include "../../../core/lookahead.hpp"
#include "../../../core/canonical.hpp"
namespace syz::kbnvkq_detail {
inline uint8_t queen_capture(const Position& p, const EndgameRegistry& reg) {
    const auto& bb=BB();
    int w=p.sq[0], k=p.sq[1], b=p.sq[2], n=p.sq[3], q=p.sq[4];
    uint64_t occ=bit(w)|bit(k)|bit(b)|bit(n)|bit(q);
    unsigned m=0;
    if ((bb.king[w]&bit(q)) && !(bb.king[k]&bit(q))) m|=1;
    if (bb.is_diag(b,q) && !(bb.between[b][q]&occ)) m|=4;
    if (bb.knight[n]&bit(q)) m|=8;
    if (!m) return WDL_LOSS;
    Position c=p; c.n_pieces=4; c.white_to_move=false; c.sq[4]=NO_SQUARE; c.piece[4]=0;
    uint8_t best=0;
    while(m) {
        int i=ctz64(m); m &= m-1; c.sq[i]=q;
        uint8_t v=2-reg.eval_subposition(c); c.sq[i]=p.sq[i];
        if(v==2) return 2;
        if(v>best) best=v;
    }
    return best;
}
// Existence of a legal quiet black move after which Q cannot be taken.
// A legal black king cannot stand between B and Q on an unblocked B ray.
inline bool quiet_escape(const Position& p) {
    const auto& a=BB();
    int w=p.sq[0],k=p.sq[1],b=p.sq[2],n=p.sq[3],q=p.sq[4];
    uint64_t white=bit(w)|bit(b)|bit(n), occ=white|bit(k)|bit(q);
    uint64_t nk=a.knight[n], wk=a.king[w];
    // K moves: Q is fixed. Remove K from occupancy to test the new K square.
    if(!(nk&bit(q)) && !(a.is_diag(b,q) && !(a.between[b][q]&(bit(w)|bit(n))))) {
        uint64_t dest=a.king[k]&~(occ|wk|nk|a.bishop_attacks(b,white|bit(q)));
        if(wk&bit(q)) dest&=a.king[q];
        if(dest) return true;
    }
    // Q moves: N check cannot be interposed; B line may constrain Q.
    if(nk&bit(k)) return false;
    uint64_t dest=a.queen_attacks(q,occ)&~occ;
    if(a.is_diag(b,k) && !(a.between[b][k]&(bit(w)|bit(n)))) dest&=a.between[b][k];
    // On legal child positions BK does not obstruct an active bishop ray to Q.
    uint64_t cap=nk|(wk&~a.king[k])|a.bishop_attacks(b,white|bit(k));
    return (dest&~cap)!=0;
}
// 0 exact; 1 upper bound; 2 empirical default.
inline uint8_t prediction_slow(const Position& p, const EndgameRegistry& reg) {
    uint8_t best=0; int count=0;
    for_each_legal_move<true>(p,[&](const MoveInfo& mi){
        uint8_t x=mi.is_capture ? 2-reg.eval_subposition(mi.child) : 2-queen_capture(mi.child,reg);
        if(x>best) best=x;
        return best!=2;
    },&count);
    return count ? best : (BB().in_check(p,BLACK) ? 0 : 1);
}
// Oracle-audited corner fortress, up to D8. The queen has no winning
// quiet BTM position with this protected diagonal configuration, except
// for the two black-king approach squares excluded in the corner-B case.
inline bool corner_fortress(const Position& p) {
    int n=p.sq[3];if(n!=27&&n!=28&&n!=35&&n!=36)return false;
    int flip=(n&7)==4?7:0;if((n>>3)==4)flip^=56;
    int w=p.sq[0]^flip,b=p.sq[2]^flip,k=p.sq[1]^flip,q=p.sq[4]^flip;
    if(w!=0&&w!=1&&w!=8)return false;
    if(b!=9&&!(b==0&&w!=0))return false;
    if(b==0){
        if(w==8){k=(k>>3)|((k&7)<<3);q=(q>>3)|((q&7)<<3);}
        if(k==16||(k==25&&(q&7)==1&&(q>>3)>=5))return false;
    }
    const auto& a=BB();int bk=p.sq[1],bs=p.sq[2];
    return !(a.knight[n]&bit(bk)) && !(a.is_diag(bs,bk)&&!(a.between[bs][bk]&(bit(p.sq[0])|bit(n)|bit(p.sq[4]))));
}
// Geometric preimage of the fortress under one White move, ignoring
// blockers and check. Black quiet moves do not alter this triple.
constexpr uint64_t FORTRESS_DIAGONALS=0x8040201008040201ULL|(1ULL<<2)|(1ULL<<16);
inline bool fortress_gate(const Position& p) {
    int w=p.sq[0],f=(w&4?7:0)^(w&32?56:0);w^=f;
    if((w&7)>2||(w>>3)>2)return false;
    int b=p.sq[2]^f,n=p.sq[3]^f;
    bool core=w==0||w==1||w==8, anchor=b==0||b==9;
    if(n==27)return anchor||(core&&(FORTRESS_DIAGONALS&bit(b)));
    return core&&anchor&&(BB().knight[n]&bit(27));
}
inline bool white_fortress(const Position& p,const EndgameRegistry& reg) {
    if(queen_capture(p,reg)>=1)return true;
    // Only destinations within the single corner's motif can certify draw.
    const auto& a=BB();int w=p.sq[0],f=(w&4?7:0)^(w&32?56:0);
    int b=p.sq[2],n=p.sq[3],k=p.sq[1],q=p.sq[4];
    uint64_t occ=bit(w)|bit(k)|bit(b)|bit(n)|bit(q);
    uint64_t wk=bit(f)|bit(1^f)|bit(8^f),bs=bit(f)|bit(9^f);
    uint64_t masks[3]={0,0,0};
    if(n==(27^f)){
        if(bs&bit(b))masks[0]=a.king[w]&wk;
        if(wk&bit(w))masks[1]=a.bishop_attacks(b,occ)&bs;
    }
    if((wk&bit(w))&&(bs&bit(b)))masks[2]=a.knight[n]&bit(27^f);
    Position c=p;c.white_to_move=false;
    constexpr int slots[]={0,2,3};
    for(int j=0;j<3;j++){
        int i=slots[j];uint64_t m=masks[j]&~occ;
        while(m){int t=pop_lsb(m);c.sq[i]=t;int cw=c.sq[0];
            if(!(a.king[k]&bit(cw))&&!(a.line[cw][q]&&!(a.between[cw][q]&((occ^bit(p.sq[i]))|bit(t))))&&corner_fortress(c))return true;
        }
        c.sq[i]=p.sq[i];
    }
    return false;
}
inline bool black_fortress_bound(const Position& p,const EndgameRegistry& reg) {
    bool ok=true;for_each_legal_move<true>(p,[&](const MoveInfo& m){
        if(!(m.is_capture?reg.eval_subposition(m.child)>=1:white_fortress(m.child,reg))){ok=false;return false;}
        return true;
    });return ok;
}
inline uint8_t prediction(const Position& p,const EndgameRegistry& reg,bool /*checked*/=false) {
    if(corner_fortress(p))return 1;
    uint8_t v=quiet_escape(p)?2:prediction_slow(p,reg);
    if(v==2&&fortress_gate(p)&&black_fortress_bound(p,reg))return 1;
    return v;
}
// A two-round loss certificate using only White knight checks and Q captures.
// All legal Black replies must preserve a White forced win. Knight checks can
// be direct or discovered; the intersection with the queen ray gives legality.
inline uint8_t knight_bound(const Position& p,const EndgameRegistry&reg){
    uint8_t best=queen_capture(p,reg);if(best==2)return 2;
    const auto&a=BB();int w=p.sq[0],k=p.sq[1],b=p.sq[2],n=p.sq[3],q=p.sq[4];
    uint64_t occ=bit(w)|bit(k)|bit(b)|bit(n)|bit(q);
    uint64_t targets=a.knight[n]&~occ;
    uint64_t checks=a.knight[k], bkline=a.between[b][k];
    if(a.is_diag(b,k)&&(bkline&occ)==bit(n))checks|=~bkline;
    targets&=checks;
    uint64_t inter=a.between[w][q];
    if(a.line[w][q]&&!(inter&(occ^bit(n))))targets&=inter;
    Position c=p;c.white_to_move=false;
    while(targets){c.sq[3]=pop_lsb(targets);if(!quiet_escape(c)){uint8_t v=2-prediction_slow(c,reg);if(v==2)return 2;if(v>best)best=v;}}
    return best;
}
inline uint8_t tactical_upper(const Position& p,const EndgameRegistry&reg){
    if(!BB().in_check(p,BLACK))return 2;
    uint8_t best=0;
    for_each_legal_move<true>(p,[&](const MoveInfo&m){
        uint8_t v=2-(m.is_capture?reg.eval_subposition(m.child):knight_bound(m.child,reg));
        if(v>best)best=v;
        return best!=2;
    });
    return best;
}

// Canonical ordered king pair, then its stabilizer on B,N,Q.
inline unsigned row_index(const Position& p, int& q) {
    const auto& s=SYM();
    int w=p.sq[0], k=p.sq[1];
    int x=w&7,y=w>>3,t=0;
    if(x>3){x=7-x;t|=1;}
    if(y>3){y=7-y;t|=2;}
    if(y>x){constexpr uint8_t transpose[4]={4,7,6,5};t=transpose[t];}
    const auto* a=s.d8[t];
    int cw=a[w],ck=a[k], b=a[p.sq[2]],n=a[p.sq[3]];q=a[p.sq[4]];
    if((cw&7)==(cw>>3)) {
        const auto* d=s.d8[4];
        int dk=d[ck],db=d[b],dn=d[n],dq=d[q];
        if(dk<ck || (dk==ck && (db*4096+dn*64+dq < b*4096+n*64+q))) {ck=dk;b=db;n=dn;q=dq;}
    }
    unsigned kp=s.kp_lut[cw][ck];
    return kp*4096+b*64+n;
}
} // namespace syz::kbnvkq_detail
// RULES_END
#include "kbnvkq_data.hpp"
namespace syz::kbnvkq_detail {
inline uint32_t read_entry(unsigned i) {
    const uint8_t* p=row_entry+3*i;
    return unsigned(p[0])|(unsigned(p[1])<<8)|(unsigned(p[2])<<16);
}
// Sparse correction in the Q-square fiber over (WK,BK,B,N).
inline uint8_t correction_at(unsigned kp,unsigned key,int q) {
    if(!(active_bishop[kp]&bit(key>>6)))return WDL_ABSTAIN;
    unsigned lo=row_start[kp],hi=row_start[kp+1];
    while(lo<hi){unsigned mid=(lo+hi)/2;if((read_entry(mid)&4095)<key)lo=mid+1;else hi=mid;}
    if(lo==row_start[kp+1])return WDL_ABSTAIN;
    unsigned v=read_entry(lo);if((v&4095)!=key)return WDL_ABSTAIN;
    unsigned c=v>>12;uint64_t qb=bit(q);
    if(c<mask_count)return (row_masks[c]&qb)?0:WDL_ABSTAIN;
    if(c<2*mask_count)return (row_masks[c-mask_count]&qb)?1:WDL_ABSTAIN;
    unsigned i=2*(c-2*mask_count);
    if(row_masks[both_masks[i]]&qb)return 0;
    return (row_masks[both_masks[i+1]]&qb)?1:WDL_ABSTAIN;
}
inline uint8_t correction(const Position& p) {
    int q;unsigned row=row_index(p,q);return correction_at(row>>12,row&4095,q);
}
inline bool tactical_gate(unsigned kp,unsigned key){
    return (active_bishop[kp]&bit(key>>6)) && (tactical_knight[kp]&bit(key&63));
}
inline uint8_t black_eval(const Position& p,const EndgameRegistry& reg) {
    int q;unsigned row=row_index(p,q);unsigned kp=row>>12,key=row&4095;
    uint8_t v=correction_at(kp,key,q);if(v!=WDL_ABSTAIN)return v;
    v=prediction(p,reg);if(v&&tactical_gate(kp,key)){uint8_t t=tactical_upper(p,reg);if(t<v)v=t;}
    return v;
}
struct Ctx {const EndgameRegistry* reg;};
static bool init(void** c,const char*,const EndgameRegistry* reg){*c=new Ctx{reg};return true;}
static void destroy(void* c){delete static_cast<Ctx*>(c);}
static uint8_t eval(const void* ctx,const Position* p){
    const auto& reg=*static_cast<const Ctx*>(ctx)->reg;
    if(!p->white_to_move)return black_eval(*p,reg);
    uint8_t best=queen_capture(*p,reg);if(best==2)return 2;
    // Work in a single canonical king-pair frame for all minor moves.
    int q;unsigned row=row_index(*p,q),kp=row>>12;
    Position canon=*p;const auto& sym=SYM();
    canon.sq[0]=sym.kp_wk[kp];canon.sq[1]=sym.kp_bk[kp];
    canon.sq[2]=(row>>6)&63;canon.sq[3]=row&63;canon.sq[4]=q;
    p=&canon;
    bool stable=sym.kp_stab_cnt[kp]==1;
    const auto& a=BB();
    int w=p->sq[0],k=p->sq[1],b=p->sq[2],n=p->sq[3];
    uint64_t occ=bit(w)|bit(k)|bit(b)|bit(n)|bit(q);
    uint64_t between=a.between[w][q], blockers=between&occ;
    bool aligned=a.line[w][q]!=0, checked=aligned&&!blockers;
    uint64_t moves[3]={a.king[w]&~(occ|a.king[k]|a.queen_attacks(q,occ^bit(w))),
        a.bishop_attacks(b,occ)&~occ,a.knight[n]&~occ};
    if(aligned){
        if(checked||blockers==bit(b))moves[1]&=between;
        if(checked||blockers==bit(n))moves[2]&=between;
    }
    if(!(moves[0]|moves[1]|moves[2]) && !best)return checked?0:1;
    // One legal black king escape valid for every move in a minor-piece family.
    // A bishop never attacks the opposite square color. After a knight move its
    // attack squares have the original knight's color. Exclude all reachable
    // knight squares from the common king destinations as well.
    uint64_t king_dest=a.king[k]&~(occ|a.king[w]);
    if(a.king[w]&bit(q))king_dest&=a.king[q];
    uint64_t bc=(bit(b)&LIGHT_SQ_BB)?LIGHT_SQ_BB:DARK_SQ_BB;
    uint64_t nc=(bit(n)&LIGHT_SQ_BB)?LIGHT_SQ_BB:DARK_SQ_BB;
    bool bulk_b=!(bit(q)&(bc|a.knight[n])) && (king_dest&~(bc|a.knight[n]));
    uint64_t bishop_free=a.bishop_attacks(b,bit(w)|bit(q));
    bool bulk_n=!(bit(q)&(nc|bishop_free)) && (king_dest&~(nc|moves[2]|bishop_free));
    // A quiet fortress draw can override the shallow escape bound.
    if((w&7)<=2&&(w>>3)<=2){
        if(n==27||(a.knight[n]&bit(27)))bulk_b=false;
        if(FORTRESS_DIAGONALS&bit(b))bulk_n=false;
    }
    if(stable){
        if(bulk_b)moves[1]&=active_bishop[kp];
        if(bulk_n&&!(active_bishop[kp]&bit(b)))moves[2]=0;
    }
    Position c=*p;c.white_to_move=false;
    constexpr int slots[]={0,2,3};
    for(int j=0;j<3;j++){
        int i=slots[j];
        while(moves[j]){
            int t=pop_lsb(moves[j]);c.sq[i]=t;
            if(best==1){
                int cb=c.sq[2],cn=c.sq[3],cw=c.sq[0];
                if(!(a.knight[cn]&bit(k))&&!(a.is_diag(cb,k)&&!(a.between[cb][k]&(bit(cw)|bit(cn)|bit(q)))))continue;
            }
            uint8_t v;
            if(j==0)v=black_eval(c,reg);
            else {
                v=stable?correction_at(kp,c.sq[2]*64+c.sq[3],q):correction(c);
                if(v==WDL_ABSTAIN){
                    unsigned ck=kp,key=c.sq[2]*64+c.sq[3];
                    if(!stable){int cq;unsigned cr=row_index(c,cq);ck=cr>>12;key=cr&4095;}
                    v=(j==1?bulk_b:bulk_n)?2:prediction(c,reg);
                    if(v&&tactical_gate(ck,key)){uint8_t t=tactical_upper(c,reg);if(t<v)v=t;}
                }
            }
            v=2-v;if(v>best)best=v;if(best==2)return 2;
        }
        c.sq[i]=p->sq[i];
    }
    return best;
}
}
namespace syz {
const DecoderSpec* decoder_kbnvkq(){static const DecoderSpec spec={"KBNvKQ",WdlMode::UNBOUNDED,kbnvkq_detail::init,kbnvkq_detail::destroy,kbnvkq_detail::eval,nullptr};return &spec;}
}

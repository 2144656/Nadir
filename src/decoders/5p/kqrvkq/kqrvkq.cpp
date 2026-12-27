// KQRvKQ exact decoder (Profile 1: transfer quotient + batched depth-zero certificates).
#include "../../../core/table_blob.hpp"
#include <mutex>
#include "../../../core/lookahead.hpp"
#include "../../../core/bitboards.hpp"
#include "../../../core/canonical.hpp"
#include <cstdint>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <chrono>
namespace syz { namespace kqrvkq_impl {
// Canonicalize only the stationary white triple, retaining the black coordinates.
static unsigned white_key(const Position& p, int& trans) {
    const auto& d=SYM().d8;
    // First reflect WK into the 4x4 quadrant; then put it above/on its diagonal.
    // Only diagonal WK squares admit a second candidate. Break ties on WQ, WR.
    int wk=p.sq[0]; int t=(sq_file(wk)>=4?1:0)|(sq_rank(wk)>=4?2:0);
    static constexpr uint8_t transpose[4]={4,7,6,5};
    int u=transpose[t], a=d[t][wk], b=d[u][wk];
    if(b<a || (b==a && (d[u][p.sq[2]]<d[t][p.sq[2]] ||
        (d[u][p.sq[2]]==d[t][p.sq[2]] && d[u][p.sq[3]]<d[t][p.sq[3]]))))t=u;
    trans=t; unsigned z=d[t][wk], r=z>>3, f=z&7;
    return ((r*(9-r)/2+f-r)<<12)|(unsigned(d[t][p.sq[2]])<<6)|d[t][p.sq[3]];
}
static constexpr unsigned CW0=9, HW0=7;
static constexpr unsigned CW1=12, HW1=7;
static constexpr unsigned CW2=8, HW2=6;
static constexpr unsigned CW3=10, HW3=6;
static syz::SyzBinContainer& kqr_container() { static syz::SyzBinContainer c; return c; }
static const uint64_t* outside_triples = nullptr;
static const uint16_t* outside_rank = nullptr;
static const uint16_t* outside_off = nullptr;
static const char* outside_local = nullptr;
static const uint32_t* transfer_dict0 = nullptr;
static const uint32_t* transfer_dict1 = nullptr;
static const uint64_t* extra_dict0 = nullptr;
static const uint64_t* extra_dict1 = nullptr;
static const uint64_t* triple_present = nullptr;
static const uint16_t* triple_rank = nullptr;
static const uint64_t* row_present = nullptr;
static const uint32_t* row_checkpoint = nullptr;
static const uint64_t* plane0 = nullptr;
static const uint32_t* plane0_rank = nullptr;
static const uint64_t* hot0 = nullptr;
static const uint32_t* hot0_rank = nullptr;
static const char* hotcode0 = nullptr;
static const char* coldcode0 = nullptr;
static const uint64_t* plane1 = nullptr;
static const uint32_t* plane1_rank = nullptr;
static const uint64_t* hot1 = nullptr;
static const uint32_t* hot1_rank = nullptr;
static const char* hotcode1 = nullptr;
static const char* coldcode1 = nullptr;
static const uint64_t* plane2 = nullptr;
static const uint32_t* plane2_rank = nullptr;
static const uint64_t* hot2 = nullptr;
static const uint32_t* hot2_rank = nullptr;
static const char* hotcode2 = nullptr;
static const char* coldcode2 = nullptr;
static const uint64_t* plane3 = nullptr;
static const uint32_t* plane3_rank = nullptr;
static const uint64_t* hot3 = nullptr;
static const uint32_t* hot3_rank = nullptr;
static const char* hotcode3 = nullptr;
static const char* coldcode3 = nullptr;
static const uint16_t* anchor_base = nullptr;
static const uint64_t* wg_present = nullptr;
static const uint16_t* wg_rank = nullptr;
static const uint16_t* wg_vals = nullptr;
static const uint64_t* pg_present0 = nullptr;
static const uint16_t* pg_rank0 = nullptr;
static const uint16_t* pg_vals0 = nullptr;
static const uint64_t* pg_present1 = nullptr;
static const uint16_t* pg_rank1 = nullptr;
static const uint16_t* pg_vals1 = nullptr;
static bool kqr_load_syzbin(const char* data_dir) {
    static std::mutex mu; std::lock_guard<std::mutex> lk(mu);
    auto& c = kqr_container();
    if (c.sections.size() == 46) return true;
    if (!c.load(data_dir, "KQRvKQ.syzbin") || c.sections.size() != 46) return false;
    outside_triples = c.section_as<uint64_t>(0);
    outside_rank = c.section_as<uint16_t>(1);
    outside_off = c.section_as<uint16_t>(2);
    outside_local = c.section_as<char>(3);
    transfer_dict0 = c.section_as<uint32_t>(4);
    transfer_dict1 = c.section_as<uint32_t>(5);
    extra_dict0 = c.section_as<uint64_t>(6);
    extra_dict1 = c.section_as<uint64_t>(7);
    triple_present = c.section_as<uint64_t>(8);
    triple_rank = c.section_as<uint16_t>(9);
    row_present = c.section_as<uint64_t>(10);
    row_checkpoint = c.section_as<uint32_t>(11);
    plane0 = c.section_as<uint64_t>(12);
    plane0_rank = c.section_as<uint32_t>(13);
    hot0 = c.section_as<uint64_t>(14);
    hot0_rank = c.section_as<uint32_t>(15);
    hotcode0 = c.section_as<char>(16);
    coldcode0 = c.section_as<char>(17);
    plane1 = c.section_as<uint64_t>(18);
    plane1_rank = c.section_as<uint32_t>(19);
    hot1 = c.section_as<uint64_t>(20);
    hot1_rank = c.section_as<uint32_t>(21);
    hotcode1 = c.section_as<char>(22);
    coldcode1 = c.section_as<char>(23);
    plane2 = c.section_as<uint64_t>(24);
    plane2_rank = c.section_as<uint32_t>(25);
    hot2 = c.section_as<uint64_t>(26);
    hot2_rank = c.section_as<uint32_t>(27);
    hotcode2 = c.section_as<char>(28);
    coldcode2 = c.section_as<char>(29);
    plane3 = c.section_as<uint64_t>(30);
    plane3_rank = c.section_as<uint32_t>(31);
    hot3 = c.section_as<uint64_t>(32);
    hot3_rank = c.section_as<uint32_t>(33);
    hotcode3 = c.section_as<char>(34);
    coldcode3 = c.section_as<char>(35);
    anchor_base = c.section_as<uint16_t>(36);
    wg_present = c.section_as<uint64_t>(37);
    wg_rank = c.section_as<uint16_t>(38);
    wg_vals = c.section_as<uint16_t>(39);
    pg_present0 = c.section_as<uint64_t>(40);
    pg_rank0 = c.section_as<uint16_t>(41);
    pg_vals0 = c.section_as<uint16_t>(42);
    pg_present1 = c.section_as<uint64_t>(43);
    pg_rank1 = c.section_as<uint16_t>(44);
    pg_vals1 = c.section_as<uint16_t>(45);
    return true;
}
// Runtime: data and proof leaves use only existing SDK dependencies.
struct Leaves {
    const EndgameRegistry::Entry *qq,*qr,*qrv;
    uint8_t operator()(const Position& p)const {
        if(p.piece[3]==make_piece(WHITE,PT_ROOK))return EndgameRegistry::eval_direct(*qrv,p);
        if(p.piece[2]==make_piece(WHITE,PT_QUEEN))return EndgameRegistry::eval_direct(*qq,p);
        Position c=flip_color_dual(p);return EndgameRegistry::eval_direct(*qr,c);
    }
};
static bool conversion(const Leaves& reg,unsigned wk,unsigned bk,unsigned q,unsigned r,unsigned br,unsigned limit) {
    const auto& bb=BB();uint64_t wb=bit(wk),kb=bit(bk),qb=bit(q),rb=bit(r),sb=bit(br),occ=wb|kb|qb|rb|sb;
    uint64_t rd=bb.queen_attacks(br,occ)&(qb|rb),kd=bb.king[bk]&(qb|rb)&~bb.king[wk];
    if(!(rd|kd))return false;
    for(unsigned i=0;i<2;++i){unsigned target=i?r:q,other=i?q:r;uint64_t tb=bit(target);if(!((rd|kd)&tb))continue;
        Position p{};p.n_pieces=4;p.white_to_move=true;p.ep_sq=NO_EP;
        p.sq[0]=wk;p.sq[2]=other;
        p.piece[0]=make_piece(WHITE,PT_KING);p.piece[1]=make_piece(BLACK,PT_KING);p.piece[2]=make_piece(WHITE,i?PT_QUEEN:PT_ROOK);p.piece[3]=make_piece(BLACK,PT_QUEEN);

        if(rd&tb){uint64_t post=occ^sb;uint64_t at=i?bb.queen_attacks(other,post):bb.rook_attacks(other,post);if(!(at&kb)){
            p.sq[1]=bk;p.sq[3]=target;if(reg(p)<=limit)return true;
        }}
        if(kd&tb){uint64_t post=occ^kb;uint64_t at=i?bb.queen_attacks(other,post):bb.rook_attacks(other,post);if(!(at&tb)){
            p.sq[1]=target;p.sq[3]=br;if(reg(p)<=limit)return true;
        }}
    }return false;
}
struct Five {unsigned w,k,q,r,b;};
static bool terminal_white_capture(const Leaves& leaves,Five p,unsigned i,unsigned limit){
    Position c{};c.n_pieces=4;c.white_to_move=false;
    c.sq[0]=p.w;c.sq[1]=p.k;c.sq[2]=p.q;c.sq[3]=p.r;c.sq[i]=p.b;
    c.piece[0]=make_piece(WHITE,PT_KING);c.piece[1]=make_piece(BLACK,PT_KING);c.piece[2]=make_piece(WHITE,PT_QUEEN);c.piece[3]=make_piece(WHITE,PT_ROOK);
    return unsigned(2-leaves(c))<=limit;
}
struct BlackMoves {uint64_t kd,rd;bool check;};
static BlackMoves black_moves(Five p){
    const auto& bb=BB();unsigned w=p.w,k=p.k,q=p.q,r=p.r,b=p.b;
    uint64_t wb=bit(w),kb=bit(k),qb=bit(q),rb=bit(r),brb=bit(b),occ=wb|kb|qb|rb|brb;
    uint64_t wat=bb.king[w]|bb.queen_attacks(q,occ^kb)|bb.rook_attacks(r,occ^kb);
    uint64_t kd=bb.king[k]&~(brb|wat|wb),rd=bb.queen_attacks(b,occ)&~(kb|wb);
    if(bb.is_orth(k,q)||bb.is_diag(k,q)){uint64_t l=bb.between[k][q];if(!(l&(occ^brb)))rd&=l|qb;}
    if(bb.is_orth(k,r)){uint64_t l=bb.between[k][r];if(!(l&(occ^brb)))rd&=l|rb;}
    return {kd,rd,bool(wat&kb)};
}
// For a fixed (WK,BK,WQ,WR) after White's evasion, classify a mask of BQ
// origins by exact immediate conversion or stalemate. Geometry rejects all
// origins that cannot capture and cannot stalemate before calling leaves.
static uint64_t batch_boundary(const Leaves& leaves,Five p,uint64_t C,unsigned limit){
    const auto&bb=BB();uint64_t wb=bit(p.w),kb=bit(p.k),qb=bit(p.q),rb=bit(p.r),occ=wb|kb|qb|rb;
    uint64_t potential=bb.queen_attacks(p.q,occ)|bb.queen_attacks(p.r,occ);
    if(bb.king[p.k]&(qb|rb)&~bb.king[p.w])potential=~0ULL;
    if(limit==WDL_DRAW){uint64_t safe=bb.king[p.k]&~(wb|bb.king[p.w]|bb.queen_attacks(p.q,occ^kb)|bb.rook_attacks(p.r,occ^kb));if(!safe)potential=~0ULL;else if(!(safe&(safe-1)))potential|=safe;}
    uint64_t out=0;for(uint64_t z=C&potential;z;){p.b=pop_lsb(z);if(conversion(leaves,p.w,p.k,p.q,p.r,p.b,limit)){out|=bit(p.b);continue;}if(limit==WDL_DRAW){auto m=black_moves(p);if(!(m.kd|m.rd)&&!m.check)out|=bit(p.b);}}
    return out;
}
// Exact d=0 upper certificate simultaneously for a set of legal checking
// BQ squares. King moves first: v is a legal noncapture evasion iff its
// origin checker is outside reverse attacks from v with old WK removed.
static uint64_t batch_d0(const Leaves&leaves,Five p,uint64_t C,unsigned limit){
    const auto&bb=BB();uint64_t fixed=bit(p.k)|bit(p.q)|bit(p.r),occ=fixed|bit(p.w);
    for(uint64_t vs=bb.king[p.w]&~(fixed|bb.king[p.k]);vs&&C;){unsigned v=pop_lsb(vs);uint64_t vb=bit(v);if(C&vb){Five s=p;s.b=v;if(!terminal_white_capture(leaves,s,0,limit))C&=~vb;}
        uint64_t evasions=C&~(bb.queen_attacks(v,fixed)|vb);if(evasions){Five s=p;s.w=v;C&=~(evasions&~batch_boundary(leaves,s,evasions,limit));}
    }
    // The survivors must cover all slider captures/interpositions too.
    uint64_t good=0;for(uint64_t z=C;z;){p.b=pop_lsb(z);uint64_t sb=bit(p.b),o=occ|sb,targets=bb.between[p.w][p.b]|sb;uint64_t qm=bb.queen_attacks(p.q,o)&targets,rm=bb.rook_attacks(p.r,o)&targets;
        if(((qm&sb)&&!terminal_white_capture(leaves,p,2,limit))||((rm&sb)&&!terminal_white_capture(leaves,p,3,limit)))continue;
        bool ok=true;for(uint64_t m=qm&~sb;m&&ok;){Five s=p;s.q=pop_lsb(m);ok=batch_boundary(leaves,s,sb,limit)!=0;}for(uint64_t m=rm&~sb;m&&ok;){Five s=p;s.r=pop_lsb(m);ok=batch_boundary(leaves,s,sb,limit)!=0;}
        if(ok)good|=sb;
    }return good;
}
static uint32_t get(const char* p,unsigned idx,unsigned w) noexcept {
    unsigned off=idx*w;return uint32_t(load_u64_le(reinterpret_cast<const uint8_t*>(p)+(off>>3))>>(off&7))&((1u<<w)-1);
}
struct View{unsigned key;Five p;uint64_t white,rays;};
static View view(const Position&p){int t;unsigned k=white_key(p,t);const auto*d=SYM().d8[t];Five f{d[p.sq[0]],d[p.sq[1]],d[p.sq[2]],d[p.sq[3]],d[p.sq[4]]};return{k,f,bit(f.w)|bit(f.q)|bit(f.r),BB().queen_attacks(f.w,0)};}
static unsigned slot(const View&v,unsigned b){return popcount64(v.rays&(bit(b)-1));}
static unsigned anchor(const View&v,unsigned b){return anchor_base[v.key>>12]+slot(v,b);}
static unsigned tile(unsigned s){return ((s>>4)<<2)|((s&7)>>1);}
static bool has_out(unsigned k){return (outside_triples[k>>6]&bit(k&63))!=0;}
static unsigned outside_index(unsigned k){uint64_t m=outside_triples[k>>6];return outside_rank[k>>6]+popcount64(m&(bit(k&63)-1));}
static uint8_t outside_one(unsigned k,int bk,int bq){
    if(!has_out(k))return WDL_WIN;unsigned j=outside_index(k),base=(bk<<7)|(bq<<1);
    for(unsigned i=outside_off[j];i<outside_off[j+1];++i){unsigned z=get(outside_local,i,13);if((z>>1)==(base>>1))return z&1;if(z>base+1)break;}return WDL_WIN;
}
// Transfer quotient. Data words are labels of an existential move relation,
// not actual WTM WDL. Never return a WTM outcome from them directly.
static bool wtm_gate(const View&v){unsigned a=anchor(v,v.p.b);uint64_t m=wg_present[a],kb=bit(v.p.k);if(!(m&kb))return false;unsigned i=wg_rank[a]+popcount64(m&(kb-1));return (wg_vals[2*i]&(1u<<tile(v.p.q)))&&(wg_vals[2*i+1]&(1u<<tile(v.p.r)));}
static bool proof_gate(const View&v,unsigned k,unsigned b,unsigned limit){unsigned a=anchor(v,b);const uint64_t* pr=limit?pg_present1:pg_present0;const uint16_t* rk=limit?pg_rank1:pg_rank0;const uint16_t* val=limit?pg_vals1:pg_vals0;uint64_t m=pr[a],kb=bit(k);if(!(m&kb))return false;unsigned i=rk[a]+popcount64(m&(kb-1));return (val[2*i]&(1u<<tile(v.p.q)))&&(val[2*i+1]&(1u<<tile(v.p.r)));}
static bool d0_moves(const Leaves&leaves,const View&v,uint64_t kc,uint64_t qc,unsigned limit){
    for(uint64_t z=kc;z;){unsigned k=pop_lsb(z);if(proof_gate(v,k,v.p.b,limit)){Five p=v.p;p.k=k;if(batch_d0(leaves,p,bit(p.b),limit))return true;}}
    uint64_t C=0;for(uint64_t z=qc;z;){unsigned b=pop_lsb(z);if(proof_gate(v,v.p.k,b,limit))C|=bit(b);}
    return C&&batch_d0(leaves,v.p,C,limit);
}
static constexpr unsigned NO_ROW=0xffffffffu;
static unsigned row_index(const View&v){unsigned k=v.key;uint64_t b=bit(k&63),m=triple_present[k>>6];if(!(m&b))return NO_ROW;unsigned i=triple_rank[k>>6]+popcount64(m&(b-1));uint64_t r=row_present[i],kb=bit(v.p.k);if(!(r&kb))return NO_ROW;unsigned off=row_checkpoint[i>>2];for(unsigned j=i&~3u;j<i;++j)off+=popcount64(row_present[j]);return off+popcount64(r&(kb-1));}
static unsigned id_get(unsigned i,const uint64_t* pres,const uint32_t* rank,const uint64_t* hot,const uint32_t* hrank,const char* hc,const char* cc,unsigned hw,unsigned cw){uint64_t m=pres[i>>6],b=bit(i&63);if(!(m&b))return 0;i=rank[i>>6]+popcount64(m&(b-1));m=hot[i>>6];b=bit(i&63);unsigned h=hrank[i>>6]+popcount64(m&(b-1));return m&b?get(hc,h,hw):get(cc,i-h,cw);}
#define ID(i,N) id_get(i,plane##N,plane##N##_rank,hot##N,hot##N##_rank,hotcode##N,coldcode##N,HW##N,CW##N)
static uint8_t black_value(const Leaves&leaves,const View&v){
    const auto&bb=BB();Five p=v.p;uint64_t kb=bit(p.k),bq=bit(p.b),wq=bit(p.q),wr=bit(p.r),occ=v.white|kb|bq;
    auto bm=black_moves(p);if(!(bm.kd|bm.rd))return bm.check?WDL_LOSS:WDL_DRAW;
    unsigned best=0;for(unsigned i=0;i<2;++i){uint64_t c=(i?bm.rd:bm.kd)&(wq|wr);while(c){unsigned to=pop_lsb(c);Position child{};child.n_pieces=4;child.white_to_move=true;child.ep_sq=NO_EP;
       child.sq[0]=p.w;child.sq[1]=i?p.k:to;child.sq[2]=to==p.q?p.r:p.q;child.sq[3]=i?to:p.b;
       child.piece[0]=make_piece(WHITE,PT_KING);child.piece[1]=make_piece(BLACK,PT_KING);child.piece[2]=make_piece(WHITE,to==p.q?PT_ROOK:PT_QUEEN);child.piece[3]=make_piece(BLACK,PT_QUEEN);
       unsigned a=2-leaves(child);if(a==2)return WDL_WIN;if(a>best)best=a;}}
    unsigned idx=row_index(v);
    // Exact legal checked queen moves. No synthetic endpoint can be used
    // unless it is an actual legal quiet queen destination giving check.
    uint64_t qc=bm.rd&~v.white&bb.queen_attacks(p.w,occ^bq);unsigned packed=0;for(uint64_t z=qc;z;){unsigned b=pop_lsb(z);packed|=1u<<slot(v,b);}
    uint64_t line=bb.between[p.w][p.b],kc=(bb.line[p.w][p.b]&&(line&occ)==kb)?bm.kd&~(v.white|line):0;
    if(idx!=NO_ROW&&((packed&&((transfer_dict0[ID(idx,0)]&packed)!=0))||(extra_dict0[ID(idx,2)]&bq)))return WDL_WIN;
    if(d0_moves(leaves,v,kc,qc,WDL_LOSS))return WDL_WIN;
    if(best==WDL_DRAW)return WDL_DRAW;
    if(idx!=NO_ROW&&((packed&&((transfer_dict1[ID(idx,1)]&packed)!=0))||(extra_dict1[ID(idx,3)]&bq)))return WDL_DRAW;
    if(d0_moves(leaves,v,kc,qc,WDL_DRAW))return WDL_DRAW;
    return WDL_LOSS;
}
#undef ID
static uint8_t white_value(const Leaves&leaves,const View&v,const Position&pos){
    Five p=v.p;const auto&bb=BB();uint64_t kb=bit(p.k),bq=bit(p.b);
    if(!(v.rays&bq)||(bb.between[p.w][p.b]&(v.white|kb)))return outside_one(v.key,p.k,p.b);
    if(!wtm_gate(v))return WDL_WIN;
    unsigned best=0;for_each_legal_move<true>(pos,[&](const MoveInfo&m){unsigned a=2-(m.is_capture?leaves(m.child):black_value(leaves,view(m.child)));if(a>best)best=a;return best<2;});return best;
}
static bool init(void**c,const char*data_dir,const EndgameRegistry*reg){if(!kqr_load_syzbin(data_dir))return false;auto*l=new Leaves{reg->find("KQvKQ"),reg->find("KQvKR"),reg->find("KQRvK")};if(!(l->qq&&l->qr&&l->qrv)){delete l;return false;}*c=l;return true;}
static size_t ext_bytes(const void*){return kqr_container().file_bytes;}
static void destroy(void*c){delete static_cast<Leaves*>(c);}
static uint8_t eval(const void*raw,const Position*p){const auto&leaves=*static_cast<const Leaves*>(raw);View v=view(*p);return p->white_to_move?white_value(leaves,v,*p):black_value(leaves,v);}

}}
namespace syz {const DecoderSpec* decoder_kqrvkq(){static const DecoderSpec s={"KQRvKQ",WdlMode::UNBOUNDED,kqrvkq_impl::init,kqrvkq_impl::destroy,kqrvkq_impl::eval,kqrvkq_impl::ext_bytes};return &s;}}


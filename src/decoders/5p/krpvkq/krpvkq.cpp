#include "krpvkq_rules.hpp"
#include "geometry.hpp"
#include "tactics.hpp"
#include "../../../core/bits.hpp"
#include "../../../core/table_blob.hpp"
#include <memory>
#include <cstring>
#include <vector>
#include <string>
namespace syz::krpvkq_detail {
struct Plane {
    const uint8_t* v[8]{}; const uint8_t* top=nullptr; const uint8_t* orient=nullptr; const uint8_t* defaults=nullptr; unsigned hw=0,high=0,marker=0;
    bool open(const uint8_t* p,size_t n){
        if(n<48)return false;unsigned last=48;
        for(unsigned j=0;j<8;j++){unsigned a=load_u32_le(p+4*j);if(a<last||a>=n)return false;v[j]=p+a;last=a;}
        hw=load_u32_le(p+32);high=load_u32_le(p+36);marker=load_u32_le(p+40);unsigned t=load_u32_le(p+44);if(t){if(t<last||size_t(t)+1024+2*12288>n)return false;top=p+t;orient=top+1024;defaults=orient+12288;}return hw>=1&&hw<=24&&high<=1;
    }
    static unsigned rank(uint64_t m,unsigned i){return popcount64(m&(bit(i)-1));}
    inline bool template_test(unsigned row,unsigned q,unsigned code) const noexcept {
        if(code>=16384)return geometry_test(Geometry(row),q,code,top);
        unsigned k=row&63,r=(row>>6)&63,w=(row>>12)&63,pi=row>>18,a=(pi/4+1)*8+(pi&3);
        const auto& bb=BB();uint64_t occ=bit(w)|bit(k)|bit(r)|bit(a);
        auto reach=[&](unsigned d){return d!=q&&bb.line[q][d]&&!(bb.between[q][d]&occ);};
        if(code<4096)return !reach(code>>6)&&!reach(code&63);
        return (load_u64_le(top+8*((code-4096)>>6))&bit(q))&&!reach(code&63);
    }
    inline bool test(unsigned row,unsigned q) const noexcept {
        unsigned g=row>>6, gb=g>>6, gi=g&63;
        if((orient[g>>3]>>(g&7))&1){unsigned k=row&63;row=(row&~63u)|q;q=k;}
        uint64_t gm=load_u64_le(v[0]+8*gb);if(!(gm&bit(gi)))return false;
        unsigned a=load_u32_le(v[1]+4*gb)+rank(gm,gi);
        uint64_t rm=load_u64_le(v[2]+8*a);unsigned ri=row&63;bool def=(defaults[g>>3]>>(g&7))&1,exc=(rm&bit(ri))!=0;if(!exc&&!def)return false;
        unsigned i=load_u32_le(v[3]+4*a)+(exc?unsigned(def)+rank(rm,ri):0), ii=i&63;
        const uint8_t* b=v[4]+(high?20:12)*(i>>6);
        uint64_t mid=load_u64_le(b+4),hi=high?load_u64_le(b+12):0;
        unsigned off=load_u32_le(b)+ii+rank(mid,ii)+rank(hi,ii);
        unsigned id=v[5][off];if(mid&bit(ii))id|=unsigned(v[5][off+1])<<8;if(hi&bit(ii))id|=unsigned(v[5][off+2])<<16;
        size_t at=size_t(2*id+(q>>5))*hw;
        unsigned half=(load_u32_le(v[7]+at/8)>>(at&7))&((1u<<hw)-1);
        unsigned word=load_u32_le(v[6]+4*half);
        if(top&&(word&0xfffc0000u)==marker)return template_test(row,q,word&0x3ffff);
        return (word>>(q&31))&1;
    }
};
struct Leaves {
    const EndgameRegistry::Entry *rp,*qp,*qr,*promo[4],*cap_promo[4];
    static unsigned promotion_index(const Position& p){
        if(piece_type(p.piece[2])==PT_QUEEN)return 0;
        switch(piece_type(p.piece[3])){case PT_ROOK:return 1;case PT_BISHOP:return 2;default:return 3;}
    }
    inline uint8_t operator()(const Position& p) const {
        if(p.n_pieces==5)return EndgameRegistry::eval_direct(*promo[promotion_index(p)],p);
        if(piece_color(p.piece[3])==BLACK){Position d=flip_color_dual(p);return EndgameRegistry::eval_direct(*(piece_type(p.piece[2])==PT_PAWN?qp:qr),d);}
        if(piece_type(p.piece[3])==PT_PAWN)return EndgameRegistry::eval_direct(*rp,p);
        return EndgameRegistry::eval_direct(*cap_promo[promotion_index(p)],p);
    }
};
struct Context {
    std::vector<uint8_t> blob; size_t blob_sz=0;
    Plane nonwin,loss;Leaves leaves;
    const uint8_t* flags=nullptr;
    static constexpr unsigned flag_bytes=24*64*64/8;
    bool gate(unsigned which,unsigned row) const {return (flags[which*flag_bytes+(row>>9)]>>((row>>6)&7))&1;}
};
static bool init(void** out,const char* data_dir,const EndgameRegistry* reg){
    if(!reg)return false;auto c=std::make_unique<Context>();
    c->leaves.rp=reg->find("KRPvK");c->leaves.qp=reg->find("KQvKP");c->leaves.qr=reg->find("KQvKR");
    const char* promo[]={"KQRvKQ","KRRvKQ","KRBvKQ","KRNvKQ"};const char* cap[]={"KQRvK","KRRvK","KRBvK","KRNvK"};
    if(!c->leaves.rp||!c->leaves.qp||!c->leaves.qr)return false;
    for(unsigned i=0;i<4;i++){c->leaves.promo[i]=reg->find(promo[i]);c->leaves.cap_promo[i]=reg->find(cap[i]);if(!c->leaves.promo[i]||!c->leaves.cap_promo[i])return false;}
    if(!load_table_file(data_dir,"KRPvKQ.syzbin",c->blob,&c->blob_sz))return false;
    const uint8_t* p=c->blob.data();size_t n=c->blob_sz;
    if(n<16||memcmp(p,"KRPQv008",8))return false;
    size_t a=load_u32_le(p+8),b=load_u32_le(p+12);if(a+b+16+6*Context::flag_bytes!=n||!c->nonwin.open(p+16,a)||!c->loss.open(p+16+a,b))return false;
    c->flags=p+16+a+b;*out=c.release();return true;
}
static void destroy(void* c){delete static_cast<Context*>(c);}
static size_t ext_bytes(const void* c){return static_cast<const Context*>(c)->blob_sz;}
inline unsigned row_index(const Position& p,unsigned& q){
    unsigned a=p.sq[3],m=(a&4)?7:0;a^=m;q=p.sq[4]^m;
    return (((((a>>3)-1)*4+(a&3))*64+(p.sq[0]^m))*64+(p.sq[2]^m))*64+(p.sq[1]^m);
}
inline bool checked_black(const Position& p){
    const auto& bb=BB();int k=p.sq[1],r=p.sq[2],a=p.sq[3];
    return (bb.pawn_att[WHITE][a]&bit(k))||(bb.is_orth(k,r)&&!(bb.between[k][r]&(bit(p.sq[0])|bit(a)|bit(p.sq[4]))));
}
template<bool OnlyLoss=false,class Eval> inline uint8_t upper_bound(const Context& c,unsigned row,const Position& p,Eval&& leaf,bool checked){
    if(checked)return conversion_upper<OnlyLoss>(p,leaf);
    if(c.gate(OnlyLoss?1:0,row)&&unchecked_gate(p))return unchecked_upper<OnlyLoss>(p,leaf);
    return WDL_WIN;
}
template<class Eval> inline bool extra_win(const Context& c,unsigned row,const Position& p,Eval&& leaf){return c.gate(3,row)&&black_check_conversion<WDL_WIN>(p,leaf);}
template<class Eval> inline bool extra_nonloss(const Context& c,unsigned row,const Position& p,Eval&& leaf){return (c.gate(4,row)&&black_check_conversion<WDL_DRAW>(p,leaf))||(c.gate(5,row)&&black_cycle(p,leaf));}
template<class Eval> inline uint8_t black(const Context& c,const Position& p,Eval&& leaf,bool checked){
    const auto& nonwin=c.nonwin;const auto& loss=c.loss;
    unsigned q,row=row_index(p,q);
    if(!nonwin.test(row,q)){
        uint8_t u=upper_bound(c,row,p,leaf,checked);
        if(u==WDL_DRAW&&loss.test(row,q)&&black_capture_bound(p,leaf)==WDL_LOSS&&!extra_nonloss(c,row,p,leaf))return WDL_LOSS;
        return u;
    }
    uint8_t lower=black_capture_bound(p,leaf);
    if(lower==WDL_WIN||(c.gate(2,row)&&black_fork_win(p,leaf))||extra_win(c,row,p,leaf))return WDL_WIN;
    if(lower==WDL_DRAW)return WDL_DRAW;
    if(loss.test(row,q))return extra_nonloss(c,row,p,leaf)?WDL_DRAW:WDL_LOSS;
    if(upper_bound<true>(c,row,p,leaf,checked)==WDL_LOSS)return WDL_LOSS;
    return WDL_DRAW;
}
template<class Eval> inline bool black_loss(const Context& c,const Position& p,Eval&& leaf,bool checked){
    const auto& nonwin=c.nonwin;const auto& loss=c.loss;
    unsigned q,row=row_index(p,q);
    if(!loss.test(row,q))return upper_bound<true>(c,row,p,leaf,checked)==WDL_LOSS;
    if(black_capture_bound(p,leaf)!=WDL_LOSS||extra_nonloss(c,row,p,leaf))return false;
    if(nonwin.test(row,q))return (!c.gate(2,row)||!black_fork_win(p,leaf))&&!extra_win(c,row,p,leaf);
    return upper_bound(c,row,p,leaf,checked)!=WDL_WIN;
}
static uint8_t white(const Context& c,const Position& p){
    const auto& bb=BB();int w=p.sq[0],k=p.sq[1],r=p.sq[2],a=p.sq[3],q=p.sq[4];
    uint64_t wb=bit(w),kb=bit(k),rb=bit(r),ab=bit(a),qb=bit(q),occ=wb|kb|rb|ab|qb;
    uint64_t qa=bb.queen_attacks(q,occ^wb),rk=bb.rook_attacks(r,occ);
    uint64_t km=bb.king[w]&~(kb|rb|ab|bb.king[k]);
    uint64_t rm=rk&~(wb|kb|ab);
    uint64_t pm=bb.pawn_att[WHITE][a]&qb;
    if(!(occ&bit(a+8))){pm|=bit(a+8);if(a<16&&!(occ&bit(a+16)))pm|=bit(a+16);}
    // Capture of Q removes the only non-king attacker. For quiet moves,
    // the stationary king's safety is exactly the queen-between constraint.
    if(qa&wb){uint64_t b=bb.between[q][w];rm&=b|qb;pm&=b|qb;}
    else if(bb.line[q][w]){
        uint64_t b=bb.between[q][w];
        if((b&occ)==rb)rm&=b|qb;
        if((b&occ)==ab)pm&=b|qb;
    }
    km&=~qa|qb;
    bool legal=(km|rm|pm)!=0;uint8_t best=WDL_LOSS;
    Position child=p;child.white_to_move=false;
    auto conversion=[&](int i,int d,bool promo){
        child.sq[i]=d;child.n_pieces=(d==q?4:5);
        if(promo){
            for(auto pt:{PT_QUEEN,PT_ROOK,PT_BISHOP,PT_KNIGHT}){Position t=child;t.piece[3]=pt;normalize_piece_order(t);best=std::max<uint8_t>(best,2-c.leaves(t));if(best==WDL_WIN)break;}
        }else best=std::max<uint8_t>(best,2-c.leaves(child));
        child=p;child.white_to_move=false;return best==WDL_WIN;
    };
    if((km&qb)&&conversion(0,q,false))return best;
    if((rm&qb)&&conversion(2,q,false))return best;
    if((pm&qb)&&conversion(3,q,a>=48))return best;
    km&=~qb;rm&=~qb;pm&=~qb;
    if(a>=48&&pm){if(conversion(3,a+8,true))return best;pm=0;}
    // Most losing black positions are in check; search checking moves first.
    uint64_t rc=rm&bb.rook_attacks(k,occ^rb),pc=pm&bb.pawn_att[BLACK][k];
    uint64_t kc=0;if(bb.is_orth(k,r)&&((bb.between[k][r]&occ)==wb))kc=km&~bb.between[k][r];
    if(bb.is_orth(k,r)&&((bb.between[k][r]&occ)==ab))pc|=pm&~bb.between[k][r];
    auto quiet=[&](int i,uint64_t m,bool checked){
        while(m){child.sq[i]=pop_lsb(m);if(best==WDL_DRAW){if(black_loss(c,child,c.leaves,checked)){best=WDL_WIN;return true;}}else{best=2-black(c,child,c.leaves,checked);if(best==WDL_WIN)return true;}}
        child.sq[i]=p.sq[i];return false;
    };
    if(quiet(2,rc,true)||quiet(3,pc,true)||quiet(0,kc,true)||quiet(3,pm&~pc,false)||quiet(2,rm&~rc,false)||quiet(0,km&~kc,false))return best;
    return legal?best:((qa&wb)?WDL_LOSS:WDL_DRAW);
}
static uint8_t eval(const void* raw,const Position* p){
    const auto& c=*static_cast<const Context*>(raw);
    return p->white_to_move?white(c,*p):black(c,*p,c.leaves,checked_black(*p));
}

}
namespace syz {const DecoderSpec* decoder_krpvkq(){static const DecoderSpec spec={"KRPvKQ",WdlMode::UNBOUNDED,krpvkq_detail::init,krpvkq_detail::destroy,krpvkq_detail::eval,krpvkq_detail::ext_bytes};return &spec;}}

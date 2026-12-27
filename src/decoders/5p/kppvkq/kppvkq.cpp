#define KPPVKQ_USE_QUEEN_PROVIDER
#define KPPVKQ_USE_REVERSE
#define KPPVKQ_REVERSE_FAST
#define KPPVKQ_REVERSE_REFUTE
#include "../../../core/registry.hpp"
#include "../../../core/bits.hpp"
#include "kppvkq_rules.hpp"
#include "kppvkq_data.hpp"
#include "kppvkq_check.hpp"
#include "kppvkq_capture.hpp"
#ifdef KPPVKQ_USE_QUEEN_PROVIDER
#include "kppvkq_draw.hpp"
#include "kppvkq_gate.hpp"
#endif
#if defined(KPPVKQ_USE_GRAPH) && !defined(KPPVKQ_USE_QUEEN_PROVIDER)
#error Graph mode requires the exact queen provider
#endif
#if defined(KPPVKQ_USE_PROMOTION_PROVIDERS) && defined(KPPVKQ_USE_QUEEN_PROVIDER)
#error Select only one promotion provider mode
#endif
#if !defined(KPPVKQ_USE_PROMOTION_PROVIDERS) && !defined(KPPVKQ_USE_QUEEN_PROVIDER)
#include "kppvkq_reply.hpp"
#endif
#ifdef KPPVKQ_USE_PROMOTION_PROVIDERS
#include "../../../core/lookahead.hpp"
#endif
#ifdef KPPVKQ_USE_QUEEN_PROVIDER
#include "kppvkq_under_rules.hpp"
#include "kppvkq_under.hpp"
#endif
#ifdef KPPVKQ_USE_ANCHOR
#if !defined(KPPVKQ_USE_QUEEN_PROVIDER) || defined(KPPVKQ_USE_GRAPH)
#error "Anchor requires queen provider and excludes graph"
#endif
#include "kppvkq_anchor.hpp"
#include "kppvkq_anchor_gate.hpp"
#endif
#ifdef KPPVKQ_USE_REVERSE
#if !defined(KPPVKQ_USE_QUEEN_PROVIDER) || defined(KPPVKQ_USE_GRAPH) || defined(KPPVKQ_USE_ANCHOR)
#error "Reverse requires queen provider and excludes graph and anchor"
#endif
#include "kppvkq_reverse.hpp"
#include "kppvkq_reverse_gate.hpp"
#ifdef KPPVKQ_REVERSE_REFUTE
#ifndef KPPVKQ_REVERSE_FAST
#error "Refute witnesses require the fast reverse gate"
#endif
#include "kppvkq_refute.hpp"
#endif
#endif
#include <algorithm>
#include <cstdint>
namespace syz::kppvkq_detail {
struct Frame { unsigned pair,w,k,q; };
static inline Frame frame(const Position& p) noexcept {
    int a=p.sq[2],b=p.sq[3],w=p.sq[0],k=p.sq[1],q=p.sq[4];
    if(a>b)std::swap(a,b);
    int x=std::min(a^7,b^7),y=std::max(a^7,b^7);
    if(a>x||(a==x&&(b>y||(b==y&&(w&4))))){a=x;b=y;w^=7;k^=7;q^=7;}
    // 576 unordered pawn-pair mirror orbits, ranked lexicographically.
    int r=a>>3,f=a&7;
    int j=(r-1)*(208-16*r)+f*(8*(6-r)+8-f)+((b>>3)==r?b-a-1:(7-2*f)+b-((a|7)+1));
    return {unsigned(j),unsigned(w),unsigned(k),unsigned(q)};
}
static inline unsigned readbits(const uint8_t* p,unsigned i,unsigned width) noexcept {
    unsigned at=i*width, off=at>>3;
    unsigned x=unsigned(p[off])|(unsigned(p[off+1])<<8)|(unsigned(p[off+2])<<16);
    return (x>>(at&7))&((1u<<width)-1u);
}
struct Table {
    const uint64_t *pairmask,*groupmask,*primary,*secondary_presence,*secondary;
    const uint32_t *pairbase,*groupbase,*secondary_base;
    const uint8_t *primary_ids,*secondary_ids;
    unsigned aw,bw;
    const uint64_t *anchor=nullptr,*delta_presence=nullptr;
    const uint8_t* anchor_ids=nullptr;
    const uint32_t* delta_base=nullptr;
    unsigned cw=0;
#ifdef KPPVKQ_USE_REVERSE
    inline uint64_t primary_mask(Frame f) const noexcept {
        uint64_t w=bit(f.w),k=bit(f.k),pm=pairmask[f.pair];if(!(pm&w))return 0;
        unsigned g=pairbase[f.pair]+popcount64(pm&(w-1));uint64_t gm=groupmask[g];if(!(gm&k))return 0;
        unsigned row=groupbase[g]+popcount64(gm&(k-1));return primary[readbits(primary_ids,row,aw)];
    }
#endif
    inline uint8_t get(Frame f) const noexcept {
        uint64_t w=bit(f.w),k=bit(f.k),q=bit(f.q),pm=pairmask[f.pair];
        if(!(pm&w))return 0;
        unsigned g=pairbase[f.pair]+popcount64(pm&(w-1));
        uint64_t gm=groupmask[g];if(!(gm&k))return 0;
        unsigned row=groupbase[g]+popcount64(gm&(k-1));
        uint64_t mask;
        if(anchor){
            mask=anchor[readbits(anchor_ids,g,cw)];
            unsigned block=row>>6;uint64_t m=delta_presence[block],s=bit(row&63);
            if(m&s){unsigned j=delta_base[block]+popcount64(m&(s-1));mask^=primary[readbits(primary_ids,j,aw)];}
        } else mask=primary[readbits(primary_ids,row,aw)];
        if(!(mask&q))return 0;
        unsigned block=row>>6;uint64_t m=secondary_presence[block],s=bit(row&63);
        if(!(m&s))return 1;
        unsigned j=secondary_base[block]+popcount64(m&(s-1));
        return (secondary[readbits(secondary_ids,j,bw)]&q)?2:1;
    }
};
#define TABLE_INIT(n) data::n::pairmask,data::n::groupmask,data::n::primary,data::n::secondary_presence,data::n::secondary,data::n::pairbase,data::n::groupbase,data::n::secondary_base,data::n::primary_ids,data::n::secondary_ids,data::n::aw,data::n::bw
static Table black_table={};
#if !defined(KPPVKQ_USE_PROMOTION_PROVIDERS) && !defined(KPPVKQ_USE_QUEEN_PROVIDER)
static Table promo_table={};
#endif
static void bind_tables() {
    black_table={TABLE_INIT(btm)};
#if !defined(KPPVKQ_USE_PROMOTION_PROVIDERS) && !defined(KPPVKQ_USE_QUEEN_PROVIDER)
    promo_table={TABLE_INIT(correction),data::correction::anchor,data::correction::delta_presence,data::correction::anchor_ids,data::correction::delta_base,data::correction::cw};
#endif
}
#undef TABLE_INIT
static inline uint8_t black(const Position& p,const kppq_r2::CheckProviders& d
#ifdef KPPVKQ_USE_QUEEN_PROVIDER
,const EndgameRegistry::Entry& queen
#endif
) noexcept {
    auto v=kppq_r2::check_cert(p,d);if(v!=WDL_ABSTAIN)return v;
    Frame f=frame(p);unsigned stored=black_table.get(f);
    // Capture-wins are wildcard bits; only check them on residual hits.
    if(stored){auto bound=kppq_r3::capture_bound(p,d);if(bound==2)return 2;
#ifdef KPPVKQ_USE_QUEEN_PROVIDER
        // If a wildcard draw appears as a loss, its drawing capture resolves it.
        if(stored==2&&bound==1)return 1;
#endif
        return 2-stored;
    }
#ifdef KPPVKQ_USE_QUEEN_PROVIDER
    if((data::gate::bk[f.pair]&bit(f.k))&&(data::gate::wk[f.pair]&bit(f.w))&&kppq_r3::drawing_escape(p,d,queen))return 1;
#endif
    return 2;
}
#ifdef KPPVKQ_USE_PROMOTION_PROVIDERS
struct Context { const EndgameRegistry::Entry *capture; kppq_r2::CheckProviders checks; const EndgameRegistry* reg; };
#elif defined(KPPVKQ_USE_QUEEN_PROVIDER)
struct Context { const EndgameRegistry::Entry *capture,*queen; kppq_r2::CheckProviders checks; kppq_r2::UnderProviders under; };
#else
struct Context { const EndgameRegistry::Entry *capture; kppq_r2::CheckProviders checks; kppq_r2::Providers providers; };
#endif
static bool init(void** raw,const char* data_dir,const EndgameRegistry* reg){
    if(!reg||!data::btm::load_syzbin(data_dir))return false;
    bind_tables();
#ifdef KPPVKQ_USE_PROMOTION_PROVIDERS
    auto c=reg->find("KPPvK");
    auto s=reg->find("KQvKP"),b=reg->find("KQPvK");if(!c||!s||!b)return false;
    for(const char* name:{"KQPvKQ","KRPvKQ","KBPvKQ","KNPvKQ","KQPvK","KRPvK","KBPvK","KNPvK"})
        if(!reg->has_material(name))return false;
    *raw=new Context{c,{c,s,b},reg};return true;
#elif defined(KPPVKQ_USE_QUEEN_PROVIDER)
    auto c=reg->find("KPPvK"),s=reg->find("KQvKP"),b=reg->find("KQPvK"),q=reg->find("KQPvKQ");
    auto r=reg->find("KRPvK"),bi=reg->find("KBPvK"),n=reg->find("KNPvK"),qn=reg->find("KQvKN");
    if(!c||!s||!b||!q||!r||!bi||!n||!qn)return false;
    *raw=new Context{c,q,{c,s,b},{r,bi,n,s,qn}};return true;
#else
    auto c=reg->find("KPPvK"),e=reg->find("KQvKQ"),b=reg->find("KQPvK");
    auto s=reg->find("KQvKP"),d=reg->find("KQQvKQ"),db=reg->find("KQQvK");
    if(!c||!e||!b||!s||!d||!db)return false;
    *raw=new Context{c,{c,s,b},{e,b,s,d,db}};return true;
#endif
}
static void destroy(void* raw){delete static_cast<Context*>(raw);}
static size_t ext_bytes(const void*){return data::btm::loaded_bytes();}
static uint8_t eval_white(const Context& c,const Position* p,uint8_t threshold=2);
static uint8_t eval_black(const Context& c,const Position& p){
#ifdef KPPVKQ_USE_GRAPH
    Frame f=frame(p);
    if(data::gate::graph[f.pair]&bit(f.w)){
        auto v=kppq_r2::check_cert(p,c.checks);if(v!=WDL_ABSTAIN)return v;
        uint8_t best=kppq_r3::capture_bound(p,c.checks);if(best==2)return 2;
        if((data::gate::bk[f.pair]&bit(f.k))&&(data::gate::wk[f.pair]&bit(f.w))&&kppq_r3::drawing_escape(p,c.checks,*c.queen))return 1;
        // Exact Bellman maximum over quiet replies. White quiet king moves
        // leave the selected independent set; pawn pushes increase rank sum.
        const auto& bb=BB();int w=p.sq[0],k=p.sq[1],a=p.sq[2],b=p.sq[3],q=p.sq[4];
        uint64_t pa=bb.pawn_att[WHITE][a]|bb.pawn_att[WHITE][b],occ=bit(w)|bit(k)|bit(a)|bit(b)|bit(q);
        auto km=bb.king[k]&~(occ|bb.king[w]|pa),qm=(pa&bit(k))?0:bb.queen_attacks(q,occ)&~occ;
        if(!(km|qm)&&best==0&&!(pa&bit(k))){
            // Distinguish a losing capture from true stalemate.
            uint64_t aa=bb.pawn_att[WHITE][a],ba=bb.pawn_att[WHITE][b],kc=bb.king[k]&~bb.king[w],qc=bb.queen_attacks(q,occ);
            if(!(((kc&bit(a))&&!(ba&bit(a)))||((kc&bit(b))&&!(aa&bit(b)))||((qc&bit(a))&&!(ba&bit(k)))||((qc&bit(b))&&!(aa&bit(k)))))return 1;
        }
        Position z=p;z.white_to_move=true;
        // Checking moves first: they are especially likely to win immediately.
        auto checks=qm&bb.queen_attacks(w,occ^bit(q));
        while(checks){int x=pop_lsb(checks);qm&=~bit(x);z.sq[4]=x;best=std::max(best,uint8_t(2-eval_white(c,&z,2-best)));if(best==2)return 2;}
        z.sq[4]=q;
        while(km){z.sq[1]=pop_lsb(km);best=std::max(best,uint8_t(2-eval_white(c,&z,2-best)));if(best==2)return 2;}
        z.sq[1]=k;
        while(qm){z.sq[4]=pop_lsb(qm);best=std::max(best,uint8_t(2-eval_white(c,&z,2-best)));if(best==2)return 2;}
        return best;
    }
#endif
    auto v=black(p,c.checks
#ifdef KPPVKQ_USE_QUEEN_PROVIDER
    ,*c.queen
#endif
    );
#ifdef KPPVKQ_USE_ANCHOR
    if(v==2){Frame f=frame(p);uint64_t wk=data::anchor_gate::wk[f.pair],w=bit(f.w);
        if(wk&w){unsigned g=data::anchor_gate::base[f.pair]+popcount64(wk&(w-1));
          if(data::anchor_gate::bk[readbits(data::anchor_gate::ids,g,data::anchor_gate::width)]&bit(f.k)){
            auto anchor=[&](const Position& z){return black(z,c.checks,*c.queen)<=1;};
            auto nonloss=[&](const Position& z){auto cert=kppq_r2::check_cert(z,c.checks);if(cert!=WDL_ABSTAIN)return cert>=1;return black_table.get(frame(z))!=2||kppq_r3::capture_bound(z,c.checks)>=1;};
            if(kppq_r4::anchor_draw(p,c.checks,*c.queen,anchor,nonloss))return 1;
          }
        }
    }
#endif
#ifdef KPPVKQ_USE_REVERSE
    if(v==2){Frame f=frame(p);uint64_t wk=data::reverse_gate::wk[f.pair],w=bit(f.w);
        if(wk&w){unsigned g=data::reverse_gate::base[f.pair]+popcount64(wk&(w-1));
          if(data::reverse_gate::bk[readbits(data::reverse_gate::ids,g,data::reverse_gate::width)]&bit(f.k)){
#ifdef KPPVKQ_REVERSE_REFUTE
            // Two common losing White-to-move queen destinations are exact
            // witnesses of a Black win if reachable without a pawn check.
            uint64_t rm=data::refute::mask[g>>6],rb=bit(g&63);
            if(rm&rb){const auto& bb=BB();int a=p.sq[2],b=p.sq[3],k=p.sq[1],q=p.sq[4];
              if(!((bb.pawn_att[WHITE][a]|bb.pawn_att[WHITE][b])&bit(k))){
                unsigned j=2*(data::refute::base[g>>6]+popcount64(rm&(rb-1)));unsigned t=data::refute::squares[j],u=data::refute::squares[j+1];unsigned flip=f.q==unsigned(q)?0:7;
                uint64_t ray=bb.queen_attacks(q,bb.occupancy(p));if((ray&bit(t^flip))||(u<64&&(ray&bit(u^flip))))return 2;
              }
            }
#endif
            auto anchor=[&](const Position& z){return black(z,c.checks,*c.queen)<=1;};
            auto nonloss=[&](const Position& z){auto cert=kppq_r2::check_cert(z,c.checks);if(cert!=WDL_ABSTAIN)return cert>=1;return black_table.get(frame(z))!=2||kppq_r3::capture_bound(z,c.checks)>=1;};
            auto mask=[&](const Position& z)->uint64_t{Frame f=frame(z);uint64_t x=black_table.primary_mask(f);if(f.q==z.sq[4])return x;
              x=((x>>1)&0x5555555555555555ULL)|((x&0x5555555555555555ULL)<<1);
              x=((x>>2)&0x3333333333333333ULL)|((x&0x3333333333333333ULL)<<2);
              return ((x>>4)&0x0f0f0f0f0f0f0f0fULL)|((x&0x0f0f0f0f0f0f0f0fULL)<<4);};
            auto predecessor=[&](int w,int k,int a,int b,int q){return kppq_r5::reverse_witness(w,k,a,b,q,anchor,mask);};
            auto promote=[&](int w,int k,int a,int b,int q,bool win){Position z=p;z.sq[0]=w;z.sq[1]=k;z.sq[2]=a;z.sq[3]=b;z.sq[4]=q;Frame f=frame(z);return kppq_r5::under_exception(f.pair,f.w,f.k,f.q)||kppq_r5::promotion_bound(w,k,a,b,q,c.checks,*c.queen,c.under)>=(win?2:1);};
            if(kppq_r5::anchor_draw(p,c.checks,*c.queen,anchor,nonloss,predecessor,promote))return 1;
          }
        }
    }
#endif
    return v;
}
static uint8_t eval_white(const Context& c,const Position* p,uint8_t threshold){
    auto btm=[&](const Position& z){return eval_black(c,z);};
    bool promo=false;
    uint8_t base=white_baseline(*p,btm,[&](const Position& z){return EndgameRegistry::eval_direct(*c.capture,z);},promo,threshold);
    if(base>=threshold||!promo)return base;
#ifdef KPPVKQ_USE_PROMOTION_PROVIDERS
    // Exact alternative once one-pawn providers are available: Bellman maximum
    // over all legal promotions, including capture promotions and underpromotions.
    for_each_legal_move(*p,[&](const MoveInfo& mi){
        if(!mi.is_promotion)return true;
        const uint8_t v=2-c.reg->eval_subposition(mi.child);
        if(v>base)base=v;
        return base<threshold;
    });
    return base;
#elif defined(KPPVKQ_USE_QUEEN_PROVIDER)
    base=kppq_r2::under_bound(*p,base,c.under);
    if(base>=threshold)return base;
    const auto& bb=BB();int w=p->sq[0],k=p->sq[1],q=p->sq[4];uint64_t occ=bb.occupancy(*p);
    for(int i=2;i<=3;i++){
        int s=p->sq[i],other=p->sq[5-i];if(s<48)continue;
        Position z{};z.n_pieces=4;z.white_to_move=false;z.sq[0]=w;z.sq[1]=k;z.sq[2]=q;z.sq[3]=other;z.piece[0]=6;z.piece[1]=14;z.piece[2]=5;z.piece[3]=1;
        if(bb.pawn_att[WHITE][s]&bit(q)){base=std::max(base,uint8_t(2-EndgameRegistry::eval_direct(*c.checks.promo,z)));if(base>=threshold)return base;}
        int t=s+8;if((occ&bit(t))||(bb.queen_attacks(w,(occ^bit(s))|bit(t))&bit(q)))continue;
        z.n_pieces=5;z.sq[2]=t;z.sq[4]=q;z.piece[4]=13;
        base=std::max(base,uint8_t(2-EndgameRegistry::eval_direct(*c.queen,z)));if(base>=threshold)return base;
    }
    // All 1001 remaining underpromotion differences are exactly +1.
    Frame f=frame(*p);const auto* beg=data::under::keys+data::under::offsets[f.pair];const auto* end=data::under::keys+data::under::offsets[f.pair+1];
    return base+std::binary_search(beg,end,(f.w*64+f.k)*64+f.q);
#else
    uint8_t pred=kppq_r2::predict(*p,base,c.providers,3);
    Frame f=frame(*p);std::swap(f.w,f.k);
    return (pred+promo_table.get(f))%3;
#endif
}
static uint8_t eval(const void* raw,const Position* p){
    auto& c=*static_cast<const Context*>(raw);
    return p->white_to_move?eval_white(c,p):eval_black(c,*p);
}
}
namespace syz {
const DecoderSpec* decoder_kppvkq(){
    static const DecoderSpec spec={"KPPvKQ",WdlMode::UNBOUNDED,kppvkq_detail::init,kppvkq_detail::destroy,kppvkq_detail::eval,kppvkq_detail::ext_bytes};
    return &spec;
}
}

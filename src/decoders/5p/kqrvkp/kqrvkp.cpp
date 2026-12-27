// KQRvKP: rank-decreasing minimax with 19 geometric quiet exceptions.
#include "../../../core/registry.hpp"
#include "../../../core/bitboards.hpp"
#ifdef KQRVKP_USE_GATE
#include "kqrvkp_data.hpp"
#endif
namespace syz { namespace kqrvkp_detail {
static uint8_t wtm(const EndgameRegistry& reg,const Position& s);
static uint8_t btm(const EndgameRegistry& reg,const Position& s);
// Set of black king squares completing the 19 canonical unchecked WTM draws.
static uint64_t quiet_draw_king(int p,int w,int q,int r) noexcept {
    if(p==8 && (r&7)==1) {
        if(w==18 && r==17 && (q==25||q==57)) return bit(0);
        if(w==27 && ((q==41 && r>=17 && r<=33)||(q==57 && r>=17 && r<=49))) return bit(0);
        if(w==36 && q==57 && r>=17 && r<=49) return bit(0);
    }
    if(p==10 && w==0 && q==51 && (r&7)==3 && r>=19 && r<=43) return bit(2);
    return 0;
}
// All same-material nodes are file-canonical after initial reflection.
static uint8_t wtm(const EndgameRegistry& reg,const Position& s) {
    const auto& b=BB(); int p=s.sq[4],w=s.sq[0],k=s.sq[1];
    if(!(b.pawn_att[BLACK][p]&bit(w)))
        return quiet_draw_king(p,w,s.sq[2],s.sq[3])&bit(k)?WDL_DRAW:WDL_WIN;
#ifdef KQRVKP_USE_GATE
    int a=((p/8-1)*4+(p&7))*2+((w&7)>(p&7));
    if(!(support[a]&bit(k)))return WDL_WIN;
#endif
    // Pawn check cannot be interposed: only king evasions and pawn captures.
    int q=s.sq[2],r=s.sq[3];
    uint64_t occ=bit(w)|bit(k)|bit(q)|bit(r)|bit(p);
    uint64_t km=b.king[w]&~(b.king[k]|b.pawn_att[BLACK][p]|bit(q)|bit(r));
    uint8_t best=WDL_LOSS;
    Position c=s; c.white_to_move=false;
    // Capturing the only checking piece always resolves the check.
    for(int i: {0,2,3}) {
        bool can=i==0?(km&bit(p)):i==2?(b.queen_attacks(q,occ)&bit(p)):(b.rook_attacks(r,occ)&bit(p));
        if(!can)continue;
        c=s;c.white_to_move=false;c.n_pieces=4;c.sq[i]=p;
        uint8_t v=2-reg.eval_subposition(c);if(v==WDL_WIN)return v;if(v>best)best=v;
    }
    c=s;c.white_to_move=false;km&=~bit(p);
    while(km){c.sq[0]=pop_lsb(km);uint8_t v=2-btm(reg,c);if(v==WDL_WIN)return v;if(v>best)best=v;}
    return best;
}
// Exact boundary child. Moving black king/pawn captures one white slider,
// or promotes the pawn, or both. Piece order is unchanged by removing one slider.
static uint8_t boundary(const EndgameRegistry& reg,const Position& s,int from,int to,int cap,bool promo) {
    Position c=s; c.white_to_move=true; c.sq[from]=to;
    if(cap>=0){for(int i=cap;i+1<c.n_pieces;i++){c.sq[i]=c.sq[i+1];c.piece[i]=c.piece[i+1];}--c.n_pieces;}
    if(!promo)return 2-reg.eval_subposition(c);
    uint8_t best=WDL_LOSS;
    for(auto pt:{PT_QUEEN,PT_ROOK,PT_BISHOP,PT_KNIGHT}) {
        c.piece[c.n_pieces-1]=make_piece(BLACK,pt);
        uint8_t v=2-reg.eval_subposition(c); if(v>best)best=v;if(best==WDL_WIN)break;
    }
    return best;
}
static uint8_t btm(const EndgameRegistry& reg,const Position& s) {
    const auto& b=BB(); int w=s.sq[0],k=s.sq[1],q=s.sq[2],r=s.sq[3],p=s.sq[4];
    uint64_t sliders=bit(q)|bit(r), occ=bit(w)|bit(k)|sliders|bit(p), no_k=occ^bit(k);
    // An attacked capture square remains in the other slider's attack set;
    // the captured slider itself never attacks its own square.
    uint64_t white_att=b.king[w]|b.queen_attacks(q,no_k)|b.rook_attacks(r,no_k);
    uint64_t km=b.king[k]&~(white_att|bit(p));
    bool legal=km!=0; uint8_t best=WDL_LOSS;
    if(km&quiet_draw_king(p,w,q,r))best=WDL_DRAW;
    if(km&bit(q)){uint8_t v=boundary(reg,s,1,q,2,false);if(v==WDL_WIN)return v;if(v>best)best=v;}
    if(km&bit(r)){uint8_t v=boundary(reg,s,1,r,3,false);if(v==WDL_WIN)return v;if(v>best)best=v;}
    // Pawn captures: only white sliders, and only remaining slider can check BK.
    uint64_t caps=b.pawn_att[BLACK][p]&sliders;
    while(caps){int to=pop_lsb(caps);uint64_t after=occ^bit(p);int cap=to==q?2:3;
        bool safe=cap==2?!(b.rook_attacks(k,after)&bit(r)):!(b.queen_attacks(k,after)&bit(q));
        if(!safe)continue;
        legal=true;uint8_t v=boundary(reg,s,4,to,cap,p<16);
        if(v==WDL_WIN)return v;
        if(v>best)best=v;
    }
    // Pushes are the only quiet Black moves that can give check to White.
    // The second push from rank 7 must not be conditioned on first-push king safety.
    int to=p-8;
    if(!(occ&bit(to))){
        for(int n=1;n<=(p>=48?2:1);n++,to-=8){
            if(occ&bit(to))break;
            uint64_t after=(occ^bit(p))|bit(to);
            if((b.queen_attacks(k,after)&bit(q))||(b.rook_attacks(k,after)&bit(r)))continue;
            legal=true;uint8_t v=WDL_LOSS;
            if(to<8)v=boundary(reg,s,4,to,-1,true);
            else {Position c=s;c.white_to_move=true;c.sq[4]=to;v=2-wtm(reg,c);}
            if(v==WDL_WIN)return v;
            if(v>best)best=v;
        }
    }
    if(!legal)return white_att&bit(k)?WDL_LOSS:WDL_DRAW;
    return best;
}
static bool init(void** ctx,const char*,const EndgameRegistry* reg){*ctx=const_cast<EndgameRegistry*>(reg);return true;}
static uint8_t eval(const void* ctx,const Position* pos){
    const auto& reg=*static_cast<const EndgameRegistry*>(ctx);
    if((pos->sq[4]&7)<4)return pos->white_to_move?wtm(reg,*pos):btm(reg,*pos);
    Position s=*pos;for(int i=0;i<5;i++)s.sq[i]^=7;
    return s.white_to_move?wtm(reg,s):btm(reg,s);
}
} // detail
const DecoderSpec* decoder_kqrvkp(){static const DecoderSpec spec={"KQRvKP",WdlMode::UNBOUNDED,kqrvkp_detail::init,nullptr,kqrvkp_detail::eval,nullptr};return &spec;}
}

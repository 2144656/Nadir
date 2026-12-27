// KRRvKP: exact rank-decreasing minimax with sparse unchecked-WTM seed.
#include "../../../core/bitboards.hpp"
#include "../../../core/registry.hpp"
#include <algorithm>
namespace syz { namespace krrvkp_detail {
#include "quiet_data.hpp"
using U=uint64_t;
static inline bool hit(const Bitboards& bb,int a,int b,U occ){return bb.is_orth(a,b)&&!(bb.between[a][b]&occ);}
static inline bool safe(const Bitboards& bb,int x,int y,int b,U occ){return !hit(bb,x,b,occ)&&!hit(bb,y,b,occ);}
static inline bool quiet_draw(int p,int w,int b,int x,int y){
    if(p>=16)return false;
    if(p&4){p^=7;w^=7;b^=7;x^=7;y^=7;}
    if(!(king_masks[p-8]&bit(b)))return false;
    if(x>y)std::swap(x,y);
    int f=p&7,wf=w&7,wr=w>>3,bf=b&7,br=b>>3,xf=x&7,yf=y&7;
    // A-file corner: a pair of rook barriers confines the white king.
    if(p==8 && b==0){
        if(x>=17 && xf==1 && y>=17 && yf==1 && (wf>=3 || (wf==1 ? w>y : wr>=(x==17?2:(x>>3)+1))))return true;
        if(w==2 && ((x>=17&&xf==1&&y>=16&&yf>=2)||(y>=17&&yf==1&&x>=16&&xf>=2)))return true;
    }
    if(p==10){
        if(w==0 && b==2 && x>=19 && xf==3 && yf==3)return true;
        if(b==0 && x==9 && y==17 && (wf>=5||wr>=3) && w!=49 && w!=57)return true;
    }
    // King on rank four, rook on an adjacent rank-three square.
    if(b==p+16){
        if(p!=8 && (x==p+7||x==p+9) && yf!=f && yf!=xf){
            if(w<8 && w>=f+4 && y>=32)return true;
        }
    }
    if(p!=8 && wf==f){
        // Rank-six to rank-eight king and staggered adjacent-file rooks.
        if(wr==3 && br==5 && (bf==f-1||bf==f+1) && x==48+f && y==56+2*f-bf)return true;
        int d=yf-f;
        if((wr==3||wr==4) && (d==1||d==-1) && xf==f-d && (x>>3)==wr && (bf==f||bf==f+2*d)){
            int rr=y>>3;
            if(!(p==10 && b==48 && ((wr==3&&y==41)||(wr==4&&y==57))) && ((br==5&&wr==3&&rr==6)||(br==6&&((wr==3&&(rr==5||rr==7))||(wr==4&&rr==7)))||(br==7&&rr==6&&(wr==3||bf==f))))return true;
        }
        // Back-rank king and rank-aligned rook barrier.
        if(b<8 && wr>=5 && (x>>3)==wr && (y>>3)==wr && (bf-f>=2||f-bf>=2)){
            int sign=bf>f?1:-1, a=sign==1?xf:yf, c=sign==1?yf:xf;
            if(a==f-sign && (c==f+sign||c==bf-sign||c==bf+sign) && !(p==10&&b==0) && !(p==11&&w==43&&b==7&&y==46))return true;
        }
    }
    // Fixed (pawn, both kings, lower rook) leaves a rank/file fiber for the other rook.
    uint32_t key=(uint32_t(p-8)<<30)|(uint32_t(b)<<24)|(uint32_t(w)<<18)|(uint32_t(x)<<12);
    auto it=std::lower_bound(fibers,fibers+sizeof(fibers)/sizeof(*fibers),key);
    if(it==fibers+sizeof(fibers)/sizeof(*fibers)||(*it>>12)!=(key>>12))return false;
    unsigned i=(*it>>4)&255, end=i+(*it&15);
    unsigned mask=(1u<<(y&7))|(256u<<(y>>3));
    for(;i<end;++i)if((rectangles[i]&mask)==mask)return true;
    return false;
}
static bool init(void** ctx,const char*,const EndgameRegistry* reg){
    if(!reg)return false;
    for(const char* s:{"KRRvK","KRvKP","KRRvKQ","KRRvKR","KRRvKB","KRRvKN","KQvKR","KRvKR","KRvKB","KRvKN"})if(!reg->has_material(s))return false;
    *ctx=const_cast<EndgameRegistry*>(reg);return true;
}
static uint8_t black(const EndgameRegistry&,const Position&);
static uint8_t white(const EndgameRegistry& reg,const Position& pos){
    const auto& bb=BB();int w=pos.sq[0],b=pos.sq[1],x=pos.sq[2],y=pos.sq[3],p=pos.sq[4];
    if(!(bb.pawn_att[BLACK][p]&bit(w)))return quiet_draw(p,w,b,x,y)?1:2;
    U rooks=bit(x)|bit(y),occ=rooks|bit(w)|bit(b)|bit(p); uint8_t best=0;
    Position c=pos;c.white_to_move=false;
    for(int i=2;i<=3;++i)if(hit(bb,pos.sq[i],p,occ)){
        c.n_pieces=4;c.sq[i]=p;best=std::max(best,uint8_t(2-reg.eval_subposition(c)));if(best==2)return 2;c.sq[i]=pos.sq[i];c.n_pieces=5;
    }
    U km=bb.king[w]&~(bb.king[b]|bit(b)|rooks|bb.pawn_att[BLACK][p]);
    while(km){int t=pop_lsb(km);c.sq[0]=t;uint8_t v;
        if(t==p){c.n_pieces=4;v=2-reg.eval_subposition(c);c.n_pieces=5;}
        else v=2-black(reg,c);
        if(v==2)return 2;best=std::max(best,v);
    }return best;
}
static uint8_t promotion(const EndgameRegistry& reg,Position c){
    uint8_t best=0;for(PieceType pt:{PT_QUEEN,PT_ROOK,PT_KNIGHT,PT_BISHOP}){
        c.piece[c.n_pieces-1]=make_piece(BLACK,pt);best=std::max(best,uint8_t(2-reg.eval_subposition(c)));if(best==2)break;
    }return best;
}
static uint8_t black(const EndgameRegistry& reg,const Position& pos){
    const auto& bb=BB();int w=pos.sq[0],b=pos.sq[1],x=pos.sq[2],y=pos.sq[3],p=pos.sq[4];
    U rooks=bit(x)|bit(y),fixed=rooks|bit(w)|bit(p),rest=rooks|bit(w)|bit(b);
    U kdest=bb.king[b]&~(bb.king[w]|bit(w)|bit(p));uint8_t best=0;bool mobile=false;
    Position c=pos;c.white_to_move=true;
    U kc=kdest&rooks;while(kc){int t=pop_lsb(kc),r=t==x?y:x;if(hit(bb,r,t,fixed))continue;
        mobile=true;c.sq[1]=t;c.sq[2]=r;c.sq[3]=p;c.piece[3]=make_piece(BLACK,PT_PAWN);c.n_pieces=4;
        best=std::max(best,uint8_t(2-reg.eval_subposition(c)));if(best==2)return 2;c=pos;c.white_to_move=true;
    }
    U pc=bb.pawn_att[BLACK][p]&rooks;while(pc){int t=pop_lsb(pc),r=t==x?y:x;
        if(hit(bb,r,b,rooks|bit(w)))continue;
        mobile=true;c.n_pieces=4;c.sq[2]=r;c.sq[3]=t;c.piece[3]=make_piece(BLACK,PT_PAWN);
        uint8_t v=t<8?promotion(reg,c):uint8_t(2-reg.eval_subposition(c));if(v==2)return 2;best=std::max(best,v);c=pos;c.white_to_move=true;
    }
    int t=p-8;if(!(rest&bit(t)))for(int z=0;z<2;++z,t-=8){
        if(z&&(p<48||(rest&bit(t))))break;
        if(!safe(bb,x,y,b,rooks|bit(w)|bit(t)))continue;
        mobile=true;c.sq[4]=t;uint8_t v=t<8?promotion(reg,c):uint8_t(2-white(reg,c));if(v==2)return 2;best=std::max(best,v);
    }
    if(best==1)return 1;
    // Quiet king moves preserve pawn rank and cannot create pawn check.
    U km=kdest&~rooks;
    if(p<16){while(km){int d=pop_lsb(km);if(!safe(bb,x,y,d,fixed))continue;mobile=true;if(quiet_draw(p,w,d,x,y))return 1;}}
    else if(!mobile && safe(bb,x,y,b,fixed)){while(km){if(safe(bb,x,y,pop_lsb(km),fixed))return 0;}}
    return mobile||!safe(bb,x,y,b,fixed)?0:1;
}
static uint8_t eval(const void* ctx,const Position* p){const auto& r=*static_cast<const EndgameRegistry*>(ctx);return p->white_to_move?white(r,*p):black(r,*p);}
} // namespace detail
const DecoderSpec* decoder_krrvkp(){static const DecoderSpec s={"KRRvKP",WdlMode::UNBOUNDED,krrvkp_detail::init,nullptr,krrvkp_detail::eval,nullptr};return &s;}
} // namespace syz

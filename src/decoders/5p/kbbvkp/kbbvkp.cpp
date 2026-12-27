#include "../../../core/registry.hpp"
#include "../../../core/bitboards.hpp"

#include "geometry.hpp"
#include "layout.hpp"
#include <algorithm>
#include "../../../core/table_blob.hpp"
#include <vector>
#include <cstring>
namespace syz {
uint64_t kbvkp_wtm_loss_mask(int w,int s,int p) noexcept;
namespace kbbvkp {
using namespace kbbvkp_geometry;
static unsigned u32(const uint8_t*p){return unsigned(p[0])|(unsigned(p[1])<<8)|(unsigned(p[2])<<16)|(unsigned(p[3])<<24);}
static uint64_t u64(const uint8_t*p){return u32(p)|(uint64_t(u32(p+4))<<32);}
struct Level{const uint8_t*data;unsigned w,n;unsigned get(unsigned i)const{uint64_t off=uint64_t(i)*w;return (u32(data+(off>>3))>>(off&7))&((1u<<w)-1);}};
struct Dag{const uint8_t*leaf;unsigned nleaf,nlevel,leafbytes,special;Level lev[9];unsigned id(unsigned i)const{unsigned n=lev[nlevel].get(i>>(2*nlevel));for(int l=int(nlevel)-1;l>=0;l--)n=lev[l].get(n*4+((i>>(2*l))&3));return n;}uint64_t raw(unsigned n)const{const uint8_t*p=leaf+leafbytes*(n-special);return leafbytes==4?u32(p):u64(p);}};
struct Ctx{std::vector<uint8_t> blob;size_t blob_sz=0;const EndgameRegistry*reg;Dag draws[4],veto[4];const uint8_t*fn,*seeds;unsigned nfn,nseeds;const EndgameRegistry::Entry*kbb,*kbp;const EndgameRegistry::Entry*promos[6];};
static bool read_dag(Dag&d,const uint8_t*&p,const uint8_t*end,unsigned rows,unsigned leafbytes,unsigned special,bool conv=false){
 if(end-p<4)return false;d.nleaf=u32(p);p+=4;d.leafbytes=leafbytes;d.special=special;if(!d.nleaf||uint64_t(end-p)<uint64_t(leafbytes)*d.nleaf+4)return false;d.leaf=p;p+=leafbytes*d.nleaf;d.nlevel=u32(p);p+=4;if(d.nlevel>8)return false;unsigned limit=d.nleaf*(conv?2:1)+special;
 for(unsigned j=0;j<=d.nlevel;j++){if(end-p<8)return false;unsigned w=u32(p),n=u32(p+4);p+=8;if(!w||w>24||!n||(j<d.nlevel&&n%4))return false;uint64_t len=(uint64_t(n)*w+7)/8+4;if(uint64_t(end-p)<len)return false;d.lev[j]={p,w,n};for(unsigned i=0;i<n;i++)if(d.lev[j].get(i)>=limit)return false;p+=len;limit=n/4;}
 return (uint64_t(d.lev[d.nlevel].n)<<(2*d.nlevel))==rows;
}
static bool read_keys(const uint8_t*&keys,unsigned&n,const uint8_t*&p,const uint8_t*end){if(end-p<4)return false;n=u32(p);p+=4;if(uint64_t(end-p)<4ULL*n)return false;keys=p;for(unsigned i=1;i<n;i++)if(u32(p+4*i)<=u32(p+4*(i-1)))return false;p+=4*n;return true;}
static bool init(void**out,const char*data_dir,const EndgameRegistry*reg){if(!reg)return false;auto*c=new Ctx{};c->reg=reg;c->kbb=reg->find("KBBvK");c->kbp=reg->find("KBvKP");c->promos[PT_QUEEN]=reg->find("KBBvKQ");c->promos[PT_ROOK]=reg->find("KBBvKR");c->promos[PT_BISHOP]=reg->find("KBBvKB");c->promos[PT_KNIGHT]=reg->find("KBBvKN");if(!load_table_file(data_dir,"KBBvKP.syzbin",c->blob,&c->blob_sz)){delete c;return false;}const uint8_t*p=c->blob.data();size_t sz=c->blob_sz;if(!c->kbb||!c->kbp||!c->promos[PT_QUEEN]||!c->promos[PT_ROOK]||!c->promos[PT_BISHOP]||!c->promos[PT_KNIGHT]||sz<8){delete c;return false;}const uint8_t*end=p+sz;if(u32(p)!=0x3642424b){delete c;return false;}p+=4;
 if(!read_dag(c->draws[0],p,end,4*64*32*32,4,2*nfeatures+1,true)||!read_dag(c->draws[1],p,end,4*64*32*32,4,2*nfeatures+1,true)||!read_dag(c->draws[2],p,end,4*64*64*32,4,2*nfeatures+1,true)||!read_dag(c->draws[3],p,end,16*64*64*32,4,0)||!read_dag(c->veto[0],p,end,4*32*64*64,4,0)||!read_dag(c->veto[2],p,end,4*32*32*64,8,0)||!read_dag(c->veto[3],p,end,4*32*32*64,8,0)||!read_keys(c->fn,c->nfn,p,end)||!read_keys(c->seeds,c->nseeds,p,end)||p!=end){delete c;return false;}*out=c;return true;}
static void destroy(void*p){delete static_cast<Ctx*>(p);}
static size_t ext_bytes(const void*p){return static_cast<const Ctx*>(p)->blob_sz;}
static unsigned lower(const uint8_t*keys,unsigned n,unsigned key){unsigned lo=0,hi=n;while(lo<hi){unsigned m=(lo+hi)/2;if(u32(keys+4*m)<key)lo=m+1;else hi=m;}return lo;}
static bool contains(const uint8_t*keys,unsigned n,unsigned key){unsigned i=lower(keys,n,key);return i<n&&u32(keys+4*i)==key;}
static uint64_t sparse_row(const uint8_t*keys,unsigned n,unsigned idx){unsigned i=lower(keys,n,idx*64);uint64_t out=0;while(i<n){unsigned x=u32(keys+4*i++);if((x>>6)!=idx)break;out|=bit(x&63);}return out;}
struct Geo{
 int p,w,a,b,type,m,ra,rb;unsigned idx,drawbase,da,db;uint64_t occ,att,force;
 Geo(const Position&s){m=(s.sq[4]&4)?7:0;p=s.sq[4]^m;w=s.sq[0]^m;a=s.sq[2]^m;b=s.sq[3]^m;unsigned ca=color(a),cb=color(b);type=ca==cb?1+ca:0;if(type?a>b:ca)std::swap(a,b);unsigned pi=pawn_index(p);idx=(pi*3+type)*65536+w*1024+(a>>1)*32+(b>>1);occ=bit(w)|bit(p)|bit(a)|bit(b);att=BB().bishop_attacks(a,occ)|BB().bishop_attacks(b,occ);if(!type){ra=a;rb=b;roles(p,ra,rb);bool late=p>=24;da=align(ra,p,late)>>1;db=align(rb,p,late)>>1;drawbase=((pi-(late?8:p>=16?4:0))*64+align(w,p,late))*(p<16?32:64)*32;force=force_mask(w,a,b,p);}}
};
static bool same_pawn_nonloss(const Ctx&c,const Geo&g,int k);
static uint64_t loss_mask(const Ctx&c,const Geo&g,uint64_t need){
 if(g.p>=24)return late_loss(g.p,g.w,g.a,g.b)&need;
 int role=loss_role(g.p,g.a,g.b);unsigned pi=pawn_index(g.p),wt,kt,at,bt;
 if(g.p>=16){if(role==0)return rank3_opp_loss(g.p,g.w,g.a,g.b)&need;if(role==1)return rank3_same_pawn_loss(g.p,g.w,g.a,g.b)&need;loss_coords(g.p,g.w,0,g.a,g.b,wt,kt,at,bt);auto&d=c.veto[3];unsigned ix=(((pi-4)*32+at)*32+bt)*64+wt;return unalign_file_mask(d.raw(d.id(ix)),g.p)&need;}
 const auto&bb=BB();uint64_t base=bit(g.w)|bit(g.p);
 uint64_t a=kbvkp_wtm_loss_mask(g.w,g.a,g.p)&~bb.bishop_attacks(g.a,base|bit(g.a));
 uint64_t b=kbvkp_wtm_loss_mask(g.w,g.b,g.p)&~bb.bishop_attacks(g.b,base|bit(g.b));
 uint64_t pred=a&b&need;if(pred){loss_coords(g.p,g.w,0,g.a,g.b,wt,kt,at,bt);auto&d=c.veto[role];if(role==2){unsigned ix=((pi*32+at)*32+bt)*64+wt;pred&=~unalign_file_mask(d.raw(d.id(ix)),g.p);}else{uint64_t x=pred;while(x){int k=pop_lsb(x);kt=align(k,g.p);unsigned ix=role==0?((pi*32+bt)*64+wt)*64+kt:((pi*64+kt)*32+at)*32+bt;if(role==1?same_pawn_nonloss(c,g,k):bool(d.raw(d.id(ix))&bit(at)))pred&=~bit(k);}}}
 if(fn_wk&bit(g.w))pred|=sparse_row(c.fn,c.nfn,g.idx)&need;return pred;
}
static bool same_btm_win(const Ctx&c,int p,int w,int k,int a,int b){if(!same_support(p,k,a))return false;if(same_mate(w,k,a,b,p))return true;return p==48&&contains(c.seeds,c.nseeds,loss_index(p,w,a,b)*64+k);}
static bool same_wtm_win(const Ctx&c,const Geo&g,int k){
 if(!same_support(g.p,k,g.a))return false;const auto&bb=BB();uint64_t pa=bb.pawn_att[BLACK][g.p],kb=bit(k),occ=g.occ|kb;
 uint64_t km=bb.king[g.w]&~(occ|bb.king[k]|pa);while(km){int t=pop_lsb(km);if(same_btm_win(c,g.p,t,k,g.a,g.b))return true;}
 if(pa&bit(g.w))return false;uint64_t am=bb.bishop_attacks(g.a,occ)&~occ,bm=bb.bishop_attacks(g.b,occ)&~occ;
 while(am){int t=pop_lsb(am);if(same_btm_win(c,g.p,g.w,k,t,g.b))return true;}
 while(bm){int t=pop_lsb(bm);if(same_btm_win(c,g.p,g.w,k,g.a,t))return true;}
 return false;
}
// Promotion legality depends only on the occupancy after the pawn move,
// not on the promoted type. Enumerate that geometry once, then evaluate all
// material exits using genuine lower-class/pawnless decoders.
static Position child_pos(int w,int k,int a,int b,int p,bool turn,PieceType pt=PT_PAWN){Position s{};s.white_to_move=turn;s.ep_sq=-1;s.piece[0]=6;s.piece[1]=14;s.piece[2]=3;s.sq[0]=w;s.sq[1]=k;s.sq[2]=a;if(b>=0){s.n_pieces=5;s.sq[2]=std::min(a,b);s.sq[3]=std::max(a,b);s.piece[3]=3;s.sq[4]=p;s.piece[4]=make_piece(BLACK,pt);}else{s.n_pieces=4;s.sq[3]=p;s.piece[3]=make_piece(BLACK,pt);}return s;}
static int black_exits(const Ctx&c,int w,int k,int a,int b,int p,uint64_t occ,uint64_t km,bool&any,int threshold){const auto&bb=BB();uint64_t kb=bit(k),bs=bit(a)|bit(b),pb=bit(p);int best=0;auto test=[&](const Position&s,const EndgameRegistry::Entry*e){any=true;int v=e?EndgameRegistry::eval_direct(*e,s):c.reg->eval_subposition(s);best=std::max(best,2-v);return best>=threshold;};
 uint64_t caps=km&bs;while(caps){int t=pop_lsb(caps);if(test(child_pos(w,t,t==a?b:a,-1,p,true),c.kbp))return best;}
 auto promote=[&](int t,int x,int y){Position s=child_pos(w,k,x,y,t,true,PT_QUEEN);for(PieceType pt:{PT_QUEEN,PT_ROOK,PT_BISHOP,PT_KNIGHT}){s.piece[s.n_pieces-1]=make_piece(BLACK,pt);if(test(s,y>=0?c.promos[pt]:nullptr))return true;}return false;};
 uint64_t pc=bb.pawn_att[BLACK][p]&bs;while(pc){int t=pop_lsb(pc),f=t==a?b:a;uint64_t after=occ^pb;if(bb.bishop_attacks(f,after)&kb)continue;if(p<16){if(promote(t,f,-1))return best;}else if(test(child_pos(w,k,f,-1,t,true),c.kbp))return best;}
 if(p<16&&!((occ|kb)&bit(p-8))){uint64_t after=(occ^pb)|bit(p-8);if(!((bb.bishop_attacks(a,after)|bb.bishop_attacks(b,after))&kb))promote(p-8,a,b);}
 return best;
}
// For each White move, prove a Black conversion with White WDL<=draw,
// or a terminal stalemate. Quiet target moves are not recursively searched.
static uint8_t wtm(const Ctx&c,const Position&s);
static bool black_nonwin(const Ctx&c,int w,int k,int a,int b,int p){const auto&bb=BB();uint64_t bs=bit(a)|bit(b),occ=bit(w)|bs|bit(p),att=bb.bishop_attacks(a,occ)|bb.bishop_attacks(b,occ),kb=bit(k);uint64_t km=bb.king[k]&~(bb.king[w]|bit(w)|bit(p)|att);bool any=(km&~bs)!=0;if(black_exits(c,w,k,a,b,p,occ,km,any,1)>=1)return true;if(p>=16&&!((occ|kb)&bit(p-8))){uint64_t after=(occ^bit(p))|bit(p-8);if(!((bb.bishop_attacks(a,after)|bb.bishop_attacks(b,after))&kb)){any=true;if(wtm(c,child_pos(w,k,a,b,p-8,true))<=WDL_DRAW)return true;}}return !any&&!(att&kb);}
// Rank-two lower bound. A legal quiet king destination cannot block an
// existing bishop ray to the pawn: such a destination is itself attacked.
// Thus the entire set of quiet replies is discharged by a single mask test.
static bool black_nonloss(const Ctx&c,int w,int k,int a,int b,int p,uint64_t occ,uint64_t att){const auto&bb=BB();uint64_t bs=bit(a)|bit(b),pb=bit(p),km=bb.king[k]&~(bb.king[w]|bit(w)|pb|att),quiet=km&~bs;if(quiet&&!(att&pb)&&(!(bb.king[w]&pb)||(quiet&bb.king[p])))return false;bool any=quiet!=0;return black_exits(c,w,k,a,b,p,occ,km,any,2)<2;}
// Both bishops on pawn color: the only nonloss witnesses in the deletion
// intersection are discovered checks, bishop checks, or nonchecking bishop
// moves with BK within four squares of the pawn. The support restrictions
// are audited exhaustively, and all accepted witnesses are exact.
static bool same_pawn_nonloss(const Ctx&c,const Geo&g,int k){const auto&bb=BB();int w=g.w,a=g.a,b=g.b,p=g.p;uint64_t kb=bit(k),pb=bit(p),bs=bit(a)|bit(b),pa=bb.pawn_att[BLACK][p],occ=g.occ|kb;if((color(k)!=color(p)&&k!=p-8)||((bb.king[k]|pa)&bs))return false;
 auto check=[&](int x,int y,int z,bool onlycheck){uint64_t o=bit(x)|bit(y)|bit(z)|pb,at=bb.bishop_attacks(y,o)|bb.bishop_attacks(z,o);return (!onlycheck||(at&kb))&&black_nonloss(c,x,k,y,z,p,o,at);};
 uint64_t km=bb.king[w]&~(bb.king[k]|kb|bs|pa|pb);while(km){int t=pop_lsb(km);if(check(t,a,b,true))return true;}
 if(pa&bit(w))return false;
 bool near=bb.chebyshev[k][p]<=4;for(int s:{a,b}){int f=s==a?b:a;uint64_t moves=bb.bishop_attacks(s,occ)&~occ;if(!near)moves&=bb.bishop_attacks(k,occ^bit(s));while(moves){int t=pop_lsb(moves);if(check(w,t,f,!near))return true;}}
 return false;
}
static bool capture_win(const Ctx&c,const Geo&g,int k);
static bool conversion_nonwin(const Ctx&c,const Geo&g,int k){const auto&bb=BB();int w=g.w,a=g.a,b=g.b,p=g.p;uint64_t kb=bit(k),pb=bit(p),pa=bb.pawn_att[BLACK][p],occ=g.occ|kb; // caller excludes immediate winning captures
 uint64_t km=bb.king[w]&~(bb.king[k]|kb|bit(a)|bit(b)|pa|pb);while(km){int t=pop_lsb(km);if(!black_nonwin(c,t,k,a,b,p))return false;}
 if(pa&bit(w))return true; // remaining legal moves can only capture the sole pawn
 uint64_t am=bb.bishop_attacks(a,occ)&~occ,bm=bb.bishop_attacks(b,occ)&~occ;
 while(am){int t=pop_lsb(am);if(!black_nonwin(c,w,k,t,b,p))return false;}
 while(bm){int t=pop_lsb(bm);if(!black_nonwin(c,w,k,a,t,p))return false;}
 return true;
}
static bool draw_bit(const Ctx&c,const Geo&g,int k){
 if(g.force&bit(k))return true;int which=g.p<16?(color(k)==color(g.p)?0:1):g.p<24?2:3;const auto&d=c.draws[which];unsigned id=d.id(draw_index(pawn_index(g.p),g.w,k,g.ra,g.rb,which));unsigned var=draw_var(g.p,g.ra,g.rb,which);
 if(id<d.special){if(which<3&&id==2*nfeatures)return !capture_win(c,g,k)&&conversion_nonwin(c,g,k);unsigned t=id>>1;int s=which==0?g.ra:g.rb,f=which==0?g.rb:g.ra;bool ll=t==12&&(kbvkp_wtm_loss_mask(g.w,s,g.p)&bit(k));return feature(t,g.w,k,s,f,g.p,ll)==bool(id&1);}
 if(which<3){unsigned raw=id-d.special;if(d.raw(d.special+(raw>>1))&bit(var))return true;return (raw&1)&&!capture_win(c,g,k)&&conversion_nonwin(c,g,k);}return d.raw(id)&bit(var);
}
static bool capture_win(const Ctx&c,const Geo&g,int k){const auto&bb=BB();Position p{};p.n_pieces=4;p.white_to_move=false;p.ep_sq=-1;p.piece[0]=6;p.piece[1]=14;p.piece[2]=p.piece[3]=3;p.sq[0]=g.w;p.sq[1]=k;p.sq[2]=g.a;p.sq[3]=g.b;uint64_t pb=bit(g.p);auto win=[&](){return EndgameRegistry::eval_direct(*c.kbb,p)==WDL_LOSS;};if((bb.king[g.w]&pb)&&!(bb.king[g.p]&bit(k))){p.sq[0]=g.p;if(win())return true;p.sq[0]=g.w;}if(bb.bishop_attacks(g.a,g.occ)&pb){p.sq[2]=g.p;if(win())return true;p.sq[2]=g.a;}if(bb.bishop_attacks(g.b,g.occ)&pb){p.sq[3]=g.p;if(win())return true;}return false;}
static uint8_t wtm(const Ctx&c,const Position&s){Geo g(s);int k=s.sq[1]^g.m;if(loss_mask(c,g,bit(k)))return WDL_LOSS;if(g.type)return same_wtm_win(c,g,k)?WDL_WIN:WDL_DRAW;return draw_bit(c,g,k)&&!capture_win(c,g,k)?WDL_DRAW:WDL_WIN;}
static uint8_t btm(const Ctx&c,const Position&s){
 const auto&bb=BB();Geo g(s);int k=s.sq[1]^g.m;uint64_t kb=bit(k),bs=bit(g.a)|bit(g.b);
 if(g.type&&same_btm_win(c,g.p,g.w,k,g.a,g.b))return WDL_LOSS;
 uint64_t km=bb.king[k]&~(bb.king[g.w]|bit(g.w)|bit(g.p)|g.att),quiet=km&~bs;bool any=quiet!=0;int best=0;
 if(quiet&&(loss_mask(c,g,quiet)))return WDL_WIN;
 // Boundary moves first: a conversion draw makes all quiet draw tests unnecessary.
 best=black_exits(c,g.w,k,g.a,g.b,g.p,g.occ,km,any,2);if(best==2)return 2;
 if(g.p>=16){int to=g.p-8;uint64_t occ=g.occ^bit(g.p);if(!((occ|kb)&bit(to))){auto push=[&](int t){uint64_t o=occ|bit(t);if((bb.bishop_attacks(g.a,o)|bb.bishop_attacks(g.b,o))&kb)return;Position child=s;child.white_to_move=true;child.sq[4]=t^g.m;any=true;Geo h(child);if(loss_mask(c,h,kb)){best=2;return;}if(best==0&&!g.type&&draw_bit(c,h,k)&&!capture_win(c,h,k))best=1;};push(to);if(best==2)return 2;if(g.p>=48&&!((occ|kb)&bit(to-8)))push(to-8);if(best==2)return 2;}}
 if(g.type)return any?WDL_DRAW:((g.att&kb)?WDL_LOSS:WDL_DRAW); // all same-colour BTM losses were checked above
 if(best==1)return WDL_DRAW;
 while(quiet){int t=pop_lsb(quiet);if(draw_bit(c,g,t)&&!capture_win(c,g,t))return WDL_DRAW;}
 return any?WDL_LOSS:((g.att&kb)?WDL_LOSS:WDL_DRAW);
}
static uint8_t eval(const void*raw,const Position*s){const auto&c=*static_cast<const Ctx*>(raw);return s->white_to_move?wtm(c,*s):btm(c,*s);}
}
const DecoderSpec*decoder_kbbvkp(){static const DecoderSpec s={"KBBvKP",WdlMode::UNBOUNDED,kbbvkp::init,kbbvkp::destroy,kbbvkp::eval,kbbvkp::ext_bytes};return &s;}
}

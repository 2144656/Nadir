// KBPvKQ R4: compatible spatial rectangle covers, guarded virtual bishop erasure, five geometric regimes, exact boundary reply certificates,
// projection-join preimages and residual exceptions. No oracle at runtime.
#include "geometry_r2.hpp"
#include "../../../core/registry.hpp"
#include "../../../core/canonical.hpp"
#include "../../../core/table_blob.hpp"
#include <cstring>
#include <vector>
#include <string>
#include <array>
namespace syz::kbpq2 {
static inline unsigned readbits(const uint8_t* p,unsigned i,unsigned w){unsigned off=i*w;return (load_u32_le(p+(off>>3))>>(off&7))&((1u<<w)-1);}
static inline int rank_at(const uint8_t* p,unsigned i){p+=12*(i>>6);U m=load_u64_le(p),b=bit(i&63);if(!(m&b))return -1;return load_u32_le(p+8)+popcount64(m&(b-1));}
static constexpr unsigned perms[24][4]={
 {0,1,2,3},{0,1,3,2},{0,2,1,3},{0,2,3,1},{0,3,1,2},{0,3,2,1},
 {1,0,2,3},{1,0,3,2},{1,2,0,3},{1,2,3,0},{1,3,0,2},{1,3,2,0},
 {2,0,1,3},{2,0,3,1},{2,1,0,3},{2,1,3,0},{2,3,0,1},{2,3,1,0},
 {3,0,1,2},{3,0,2,1},{3,1,0,2},{3,1,2,0},{3,2,0,1},{3,2,1,0}};
struct Plane {
 unsigned axis=0,tier=0,rw=0,hw=0;const uint8_t* parts[7]{};
 bool init(const uint8_t* p,size_t len){if(len<72)return false;axis=load_u32_le(p);tier=load_u32_le(p+4);rw=load_u32_le(p+8);hw=load_u32_le(p+12);if(axis>=24||tier>8||rw<1||rw>24||hw>24)return false;size_t prev=72;for(int j=0;j<7;j++){size_t a=load_u32_le(p+16+4*j),n=load_u32_le(p+44+4*j);if(a!=prev||a>len||n>len-a)return false;parts[j]=p+a;prev=a+n;}return prev==len&&load_u32_le(p+44)==24*64*12;}
 inline bool test(int pi,int b,int k,int w,int q)const{
  int sq[4]={b,k,w,q};auto*a=perms[axis];unsigned g=(pi*64+sq[a[0]])*64+sq[a[1]];int ix=rank_at(parts[0],g);if(ix<0)return false;int row=rank_at(parts[1],unsigned(ix)*64+sq[a[2]]);if(row<0)return false;int z=sq[a[3]];
  unsigned id=readbits(parts[2],row,tier?tier:rw);
  if(tier&&id==((1u<<tier)-1)){int r=rank_at(parts[3],row);id+=readbits(parts[4],r,rw);}
  if(!hw)return (parts[5][8*id+(z>>3)]>>(z&7))&1;
  unsigned h=readbits(parts[5],2*id+(z>>5),hw);return (parts[6][4*h+((z&31)>>3)]>>(z&7))&1;
 }
};
struct RectPlane {
 std::vector<uint16_t> off;std::vector<std::array<U,2>> rect;
 inline bool test(int pi,int b,int k,int w,int q)const{unsigned i=(pi*64+b)*64+w;U K=bit(k),Q=bit(q);for(unsigned j=off[i],end=off[i+1];j<end;j++)if((rect[j][0]&K)&&(rect[j][1]&Q))return true;return false;}
};
struct Core {std::vector<uint8_t> flags;};
struct Ctx {size_t blob_sz=0;const EndgameRegistry::Entry *qb=nullptr,*qp=nullptr,*kbp=nullptr,*prom[2][4]{};std::vector<uint8_t> plane_bytes[6];Core cores[2];RectPlane rectangles[3];Support sup;LossSupport ls;SupportT<3> wins;U rev[5][5][S]{};unsigned keys[4]{};Plane pl[6];};
static constexpr const char* deps[]={"KQvKB","KQvKP","KBPvK","KQBvKQ","KRBvKQ","KBBvKQ","KBNvKQ","KQBvK","KRBvK","KBBvK","KBNvK"};
// Strict raw LZ4 block decoder, used only once for the projection stream.
// No library dependency at runtime; residual bitplanes remain directly indexed.
static bool unpack_support(const uint8_t* in,size_t ilen,uint8_t* out,size_t olen){size_t i=0,o=0;auto extend=[&](size_t& n){if(n!=15)return true;unsigned b;do{if(i>=ilen)return false;b=in[i++];n+=b;}while(b==255);return true;};while(i<ilen){unsigned token=in[i++];size_t lit=token>>4;if(!extend(lit)||lit>ilen-i||lit>olen-o)return false;std::memcpy(out+o,in+i,lit);i+=lit;o+=lit;if(i==ilen)return o==olen;if(ilen-i<2)return false;unsigned off=load_u16_le(in+i);i+=2;if(!off||off>o)return false;size_t match=token&15;if(!extend(match))return false;match+=4;if(match>olen-o)return false;for(size_t j=0;j<match;j++)out[o+j]=out[o+j-off];o+=match;}return o==olen;}
#include "loader_r4.hpp"
static bool init(void** raw,const char* data_dir,const EndgameRegistry* reg){if(!reg)return false;
 auto*c=new Ctx;c->qb=reg->find(deps[0]);c->qp=reg->find(deps[1]);c->kbp=reg->find(deps[2]);if(!c->qb||!c->qp||!c->kbp){delete c;return false;}for(int i=0;i<2;i++)for(int j=0;j<4;j++)if(!(c->prom[i][j]=reg->find(deps[3+4*i+j]))){delete c;return false;}
 std::vector<uint8_t> raw_bin, payload; size_t n=0; if(!load_table_file(data_dir,"KBPvKQ.syzbin",raw_bin,&n)){delete c;return false;} c->blob_sz=n; if(n<276||n>8000000||!expand_container(raw_bin.data(),n,payload)){delete c;return false;}
 const uint8_t* p=payload.data();size_t off[10];off[0]=36;for(int i=0;i<9;i++){size_t len=load_u32_le(p+4*i);if(!len||len>payload.size()-off[i]){delete c;return false;}off[i+1]=off[i]+len;}if(off[9]!=payload.size()){delete c;return false;}
 for(int i=0;i<6;i++){if(i==1||i==3||i==4){if(!init_rect(c->rectangles[i==1?0:i==3?1:2],p+off[i+1],off[i+2]-off[i+1])){delete c;return false;}}else if(!expand_plane(p+off[i+1],off[i+2]-off[i+1],c->plane_bytes[i])||!c->pl[i].init(c->plane_bytes[i].data(),c->plane_bytes[i].size())){delete c;return false;}}
 if(!init_flags(c->cores[0],p+off[7],off[8]-off[7],2)||!init_flags(c->cores[1],p+off[8],off[9]-off[8],5)){delete c;return false;}
 constexpr unsigned ns=54*S;std::vector<uint8_t> projection(ns*8+16);if(!unpack_support(p+off[0],off[1]-off[0],projection.data(),projection.size())){delete c;return false;}const uint8_t*sp=projection.data();for(unsigned i=0;i<30*S;i++)c->sup.x[i/(6*S)][i/S%6][i%S]=load_u64_le(sp+8*i);for(unsigned i=0;i<6*S;i++)c->ls.x[0][i/S][i%S]=load_u64_le(sp+8*(30*S+i));for(int i=0;i<4;i++)c->keys[i]=load_u32_le(sp+36*S*8+4*i);for(unsigned i=0;i<18*S;i++)c->wins.x[i/(6*S)][i/S%6][i%S]=load_u64_le(sp+36*S*8+16+8*i);
 // Reverse the five projections needed to batch legal bishop and king preimages.
 for(int r=0;r<5;r++)for(int j=0;j<5;j++)for(int i=0;i<S;i++){U a=c->sup.x[r][j][i];while(a){int d=pop_lsb(a);c->rev[r][j][(i/64)*64+d]|=bit(i&63);}}
 *raw=c;return true;
}
static void destroy(void* raw){delete static_cast<Ctx*>(raw);}
static size_t ext_bytes(const void* raw){return static_cast<const Ctx*>(raw)->blob_sz;}
static inline uint8_t lower(const Ctx& c,int p,int b,int k,int w,int q){bool pawn=p>=0;int x=pawn?p:b;Position s{};s.n_pieces=4;s.white_to_move=false;s.ep_sq=NO_EP;s.sq[0]=k^56;s.sq[1]=w^56;s.sq[2]=q^56;s.sq[3]=x^56;s.piece[0]=make_piece(WHITE,PT_KING);s.piece[1]=make_piece(BLACK,PT_KING);s.piece[2]=make_piece(WHITE,PT_QUEEN);s.piece[3]=make_piece(BLACK,pawn?PT_PAWN:PT_BISHOP);return EndgameRegistry::eval_direct(*(pawn?c.qp:c.qb),s);}
static inline int boundary(const Ctx& c,int p,int b,int k,int w,int q,int pr){Position s{};s.n_pieces=q<0?4:5;s.white_to_move=false;s.ep_sq=NO_EP;s.sq[0]=w;s.sq[1]=k;s.sq[2]=b;s.sq[3]=p;s.sq[4]=q<0?NO_SQUARE:q;s.piece[0]=make_piece(WHITE,PT_KING);s.piece[1]=make_piece(BLACK,PT_KING);s.piece[2]=make_piece(WHITE,PT_BISHOP);static constexpr PieceType types[]={PT_PAWN,PT_QUEEN,PT_ROOK,PT_BISHOP,PT_KNIGHT};s.piece[3]=make_piece(WHITE,types[pr]);s.piece[4]=q<0?0:make_piece(BLACK,PT_QUEEN);if(pr==1||pr==2||(pr==3&&p<b)){std::swap(s.sq[2],s.sq[3]);std::swap(s.piece[2],s.piece[3]);}return EndgameRegistry::eval_direct(*(pr?c.prom[q<0][pr-1]:c.kbp),s);}
static inline bool mayloss(const Ctx&c,int pi,int b,int k,int w,int q){return c.ls.fixed(0,pi,b,k,w)&&(c.ls.qmask(0,pi,b,k,w)&bit(q));}
static inline bool quietloss(const Ctx& c,int pi,int b,int k,int w,int q){unsigned key=((((pi*64+b)*64+k)*64+w)*64+q);for(auto x:c.keys)if(x==key)return true;return false;}
// Pure positive projection over BK regions, valid only in the original
// R2 cared population. The erasure flags guard the lower-class prediction.
static inline bool erased_nonwin(const Ctx&c,int p,int k,int w,int q){
 if(BB().queen_attacks(q,bit(p)|bit(k)|bit(w))&bit(w))return false;
 Position s{};s.n_pieces=4;s.white_to_move=true;s.ep_sq=NO_EP;s.sq[0]=k^56;s.sq[1]=w^56;s.sq[2]=q^56;s.sq[3]=p^56;s.piece[0]=make_piece(WHITE,PT_KING);s.piece[1]=make_piece(BLACK,PT_KING);s.piece[2]=make_piece(WHITE,PT_QUEEN);s.piece[3]=make_piece(BLACK,PT_PAWN);return EndgameRegistry::eval_direct(*c.qp,s)<=1;
}
static inline bool nonwin_residual(const Ctx&c,int cat,int pi,int p,int b,int k,int w,int q){
 if(cat==1||cat==3||cat==4){
  if(c.rectangles[cat==1?0:cat==3?1:2].test(pi,b,k,w,q))return true;
  if(pi>=16&&cat!=1){auto& r=c.cores[cat==3?0:1];const auto&bb=BB();unsigned i=((pi-16)*64+b)*64+w;
   if(cat==3)i=i*2+(bb.chebyshev[p][k]<=3);else i=i*5+std::max(0,std::min(int(bb.chebyshev[p+8][k]),5)-1);
   if(((r.flags[i>>3]>>(i&7))&1)&&erased_nonwin(c,p,k,w,q))return true;}
  return false;
 }
 return c.pl[cat].test(pi,b,k,w,q);
}
static inline uint8_t black_gated(const Ctx& c,int cat,int pi,int p,int b,int k,int w,int q){
 bool proof=proofmode(cat,p);if(!proof&&c.wins.fixed(cat-2,pi,b,k,w)&&(c.wins.qmask(cat-2,pi,b,k,w)&bit(q))&&!nonwin_residual(c,cat,pi,p,b,k,w,q))return 2;
 auto m=black_moves(p,b,k,w,q);auto lo=[&](int pp,int bb,int kk,int ww,int qq){return lower(c,pp,bb,kk,ww,qq);};auto ch=[&](int pp,int bb,int kk,int ww,int qq,int pr){return boundary(c,pp,bb,kk,ww,qq,pr);};
 int cap=capture_best(m,p,b,k,w,q,lo);if(cap==2)return 2;int low=std::max(cap,int(cat!=4&&!mayloss(c,pi,b,k,w,q)));int u=2;
 if(proof){u=ceiling(m,p,b,k,w,q,low,ch);if(u==0)return 0;if(u==2&&!nonwin_residual(c,cat,pi,p,b,k,w,q))return 2;}
 if(u==2&&cat>=2&&tactical_win(c.sup,p,b,k,w,q,lo,ch))return 2;
 if(cat==4)return quietloss(c,pi,b,k,w,q)?0:1;
 if(low==1)return 1;
 if(!proof&&ceiling(m,p,b,k,w,q,low,ch)==0)return 0;
 return c.pl[5].test(pi,b,k,w,q)?0:1;
}
static inline uint8_t black(const Ctx&c,int p,int b,int k,int w,int q){int pi=(p/8-1)*4+(p&3),cat=regime(p,b,k,w,q);if(!c.sup.fixed(cat,pi,b,k,w)||!(c.sup.qmask(cat,pi,b,k,w)&bit(q)))return 2;return black_gated(c,cat,pi,p,b,k,w,q);}
// Batched geometric preimage of each regime under a bishop move or king move.
static inline U bishop_support(const Ctx&c,int cat,int pi,int k,int w,int q){auto&a=c.sup.x[cat];int z=pi*64;U K=bit(k),Q=bit(q);if(!(a[0][z+w]&K)||!(a[3][z+w]&Q)||!(a[5][z+k]&Q))return 0;return a[1][z+w]&c.rev[cat][2][z+k]&c.rev[cat][4][z+q];}
static inline U king_support(const Ctx&c,int cat,int pi,int b,int k,int q){auto&a=c.sup.x[cat];int z=pi*64;U K=bit(k),Q=bit(q);if(!(a[2][z+b]&K)||!(a[4][z+b]&Q)||!(a[5][z+k]&Q))return 0;return c.rev[cat][0][z+k]&c.rev[cat][1][z+b]&c.rev[cat][3][z+q];}
static inline uint8_t white(const Ctx&c,const Position&s){const auto&bb=BB();int w=s.sq[0],k=s.sq[1],b=s.sq[2],p=s.sq[3],q=s.sq[4];U Q=bit(q),K=bit(k),W=bit(w),P=bit(p);auto m=white_moves(p,b,k,w,q);if(!(m.km|m.bm|m.pm))return m.check?0:1;int best=0;bool promo=p>=48;
 if(m.km&Q){best=std::max(best,2-boundary(c,p,b,k,q,-1,0));if(best==2)return 2;m.km&=~Q;}
 if(m.bm&Q){best=std::max(best,2-boundary(c,p,q,k,w,-1,0));if(best==2)return 2;m.bm&=~Q;}
 if(m.pm&Q){if(!promo)best=std::max(best,2-boundary(c,q,b,k,w,-1,0));else for(int a=1;a<=4&&best<2;a++)best=std::max(best,2-boundary(c,q,b,k,w,-1,a));if(best==2)return 2;m.pm&=~Q;}
 if(promo){if(m.pm)for(int a=1;a<=4&&best<2;a++)best=std::max(best,2-boundary(c,p+8,b,k,w,q,a));if(best==2)return 2;}
 else while(m.pm){int d=pop_lsb(m.pm);best=std::max(best,2-int(black(c,d,b,k,w,q)));if(best==2)return 2;}
 int pi=(p/8-1)*4+(p&3);U pa=bb.pawn_att[WHITE][p];
#ifndef SIMPLE_PREIMAGE
 if(m.bm){U bc=(pa&K)?0:bb.bishop_attacks(k,W|P|Q),pc=(pa&K)?~U(0):0,qa=(pa&Q)?~U(0):0,ba=bb.bishop_attacks(q,W|P|K);U cats[5]={pc,bc&~pc,qa&~(pc|bc),ba&~(pc|bc|qa),~(pc|bc|qa|ba)};for(int cat=0;cat<5;cat++){U a=m.bm&cats[cat];if(!a)continue;a&=bishop_support(c,cat,pi,k,w,q);while(a){int d=pop_lsb(a);if(best==1&&!(cat==4?quietloss(c,pi,d,k,w,q):mayloss(c,pi,d,k,w,q)))continue;best=std::max(best,2-int(black_gated(c,cat,pi,p,d,k,w,q)));if(best==2)return 2;}}}
 if(m.km){U pc=(pa&K)?~U(0):0,bc=0,qa=(pa&Q)?~U(0):0,ba=0;if(bb.is_diag(b,k)&&!(bb.between[b][k]&(P|Q)))bc=~bb.between[b][k];if(bb.is_diag(b,q)&&!(bb.between[b][q]&(P|K)))ba=~bb.between[b][q];U cats[5]={pc,bc&~pc,qa&~(pc|bc),ba&~(pc|bc|qa),~(pc|bc|qa|ba)};for(int cat=0;cat<5;cat++){U a=m.km&cats[cat];if(!a)continue;a&=king_support(c,cat,pi,b,k,q);while(a){int d=pop_lsb(a);if(best==1&&!(cat==4?quietloss(c,pi,b,k,d,q):mayloss(c,pi,b,k,d,q)))continue;best=std::max(best,2-int(black_gated(c,cat,pi,p,b,k,d,q)));if(best==2)return 2;}}}
#else
 while(m.bm){int d=pop_lsb(m.bm);best=std::max(best,2-int(black(c,p,d,k,w,q)));if(best==2)return 2;}
 while(m.km){int d=pop_lsb(m.km);best=std::max(best,2-int(black(c,p,b,k,d,q)));if(best==2)return 2;}
#endif
 return best;
}
static uint8_t eval(const void*raw,const Position*in){const auto&c=*static_cast<const Ctx*>(raw);Position s=*in;if(s.sq[3]&4)for(int j=0;j<5;j++)s.sq[j]^=7;return s.white_to_move?white(c,s):black(c,s.sq[3],s.sq[2],s.sq[1],s.sq[0],s.sq[4]);}
}
namespace syz {const DecoderSpec* decoder_kbpvkq(){static const DecoderSpec d={"KBPvKQ",WdlMode::UNBOUNDED,kbpq2::init,kbpq2::destroy,kbpq2::eval,kbpq2::ext_bytes};return &d;}}

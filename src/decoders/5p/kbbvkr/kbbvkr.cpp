#include "../../../core/lookahead.hpp"
#include "../../../core/registry.hpp"
#include "kbbvkr_data.hpp"
#include <algorithm>
namespace syz { namespace kbbvkr_detail {
using namespace kbbvkr_data;
struct Ctx {const EndgameRegistry::Entry *bbk,*rb;};
struct P {int w,k,a,b,r;};
static inline bool edge(int s){return s<8||s>=56||(s&7)==0||(s&7)==7;}
static inline int color(int s){return (s^(s>>3))&1;}
static inline int tr(int s){return ((s&7)<<3)|(s>>3);}
static inline bool diag(int x,int y){return BB().is_diag(x,y);}
static inline bool orth(int x,int y){return BB().is_orth(x,y);}
static inline bool near(int x,int y){return BB().chebyshev[x][y]<=1;}
static inline uint64_t occ(P p){return bit(p.w)|bit(p.k)|bit(p.a)|bit(p.b)|bit(p.r);}
static inline bool rattack(int x,int y,uint64_t o){return orth(x,y)&&!(BB().between[x][y]&o);}
static inline bool battack(int x,int y,uint64_t o){return diag(x,y)&&!(BB().between[x][y]&o);}
static inline bool stab(P p){return p.w==tr(p.w)&&p.k==tr(p.k);}
static inline void transpose(P& p){p.w=tr(p.w);p.k=tr(p.k);p.a=tr(p.a);p.b=tr(p.b);p.r=tr(p.r);}
static inline int canon(P& p){
 int flip=((p.w&7)>3?7:0)|(p.w>=32?56:0);p.w^=flip;p.k^=flip;p.a^=flip;p.b^=flip;p.r^=flip;
 if((p.w>>3)>(p.w&7)||((p.w>>3)==(p.w&7)&&(p.k>>3)>(p.k&7)))transpose(p);
 if(p.a>p.b)std::swap(p.a,p.b);
 if(stab(p)){
  int x=tr(p.a),y=tr(p.b),z=tr(p.r);if(x>y)std::swap(x,y);
  if(x<p.a||(x==p.a&&(y<p.b||(y==p.b&&z<p.r)))){p.a=x;p.b=y;p.r=z;}
 }
 return SYM().kp_lut[p.w][p.k];
}
static inline unsigned rd16(const uint8_t* p){return p[0]|(unsigned(p[1])<<8);}
// Grouped sparse rows: first-bishop coordinate in the high header bits,
// short run length in the low bits, then sorted 16-bit rook/bishop records.
static unsigned find_group(const uint8_t* p,const uint8_t* end,int a,int b,unsigned bits){
 unsigned mask=(1u<<bits)-1;
 while(p<end){unsigned h=*p++,key=h>>bits;if(key>unsigned(a))return 65535;
  unsigned n=(h&mask)+1;if(n>mask)n=*p++;
  if(key==unsigned(a)){
   unsigned lo=0,hi=n;
   while(lo<hi){unsigned mid=(lo+hi)/2,v=rd16(p+2*mid);int k=v&63;
    if(k<b)lo=mid+1;else if(k>b)hi=mid;else return v>>6;}
   return 65535;
  }
  p+=2*n;
 }
 return 65535;
}
static inline unsigned restorebit(unsigned x,unsigned i){unsigned low=(1u<<i)-1;return (x&low)|((x&~low)<<1);}
static inline uint64_t white_row(P p,int kp){
 unsigned id=find_group(wrecords+woffset[kp],wrecords+woffset[kp+1],p.a,p.b,2);
 if(id==65535)return 0;
 unsigned v=wdict[id];
 if(v&0x8000)return wraw[v&0x3fff];
 if(v&0x4000)return bit(v&63)|bit((v>>6)&63);
 uint64_t r=restorebit(v&127,p.w&7),f=restorebit(v>>7,p.w>>3);
 f=(f|(f<<28))&0x0000000F0000000FULL;
 f=(f|(f<<14))&0x0003000300030003ULL;
 f=(f|(f<<7))&0x0101010101010101ULL;
 return (r<<(p.w&56))|(f<<(p.w&7));
}
static inline uint64_t transpose_mask(uint64_t x){
 uint64_t t=(x^(x>>7))&0x00AA00AA00AA00AAULL;x^=t^(t<<7);
 t=(x^(x>>14))&0x0000CCCC0000CCCCULL;x^=t^(t<<14);
 t=(x^(x>>28))&0x00000000F0F0F0F0ULL;x^=t^(t<<28);return x;
}
static inline bool residual(P p){
 int kp=canon(p);if(kp<0)return false;
 if(color(p.a)!=color(p.k))std::swap(p.a,p.b);
 unsigned id=find_group(brecords+boffset[kp],brecords+boffset[kp+1],p.a>>1,p.r,3);
 return id!=65535&&((bdict[id]>>(p.b>>1))&1u);
}
// Direct calls with already normalized lower-material positions.  The cached
// Entry addresses remain valid because all SDK registrations precede init_all.
static inline uint8_t lower_bb(const Ctx& ctx,P p){
 Position z{};z.n_pieces=4;z.white_to_move=false;
 z.sq[0]=p.w;z.sq[1]=p.k;z.sq[2]=std::min(p.a,p.b);z.sq[3]=std::max(p.a,p.b);
 z.piece[0]=make_piece(WHITE,PT_KING);z.piece[1]=make_piece(BLACK,PT_KING);z.piece[2]=z.piece[3]=make_piece(WHITE,PT_BISHOP);
 return ctx.bbk->spec->eval(ctx.bbk->ctx,&z);
}
static inline uint8_t lower_rb(const Ctx& ctx,P p,int survivor){
 Position z{};z.n_pieces=4;z.white_to_move=false;
 z.sq[0]=p.k^56;z.sq[1]=p.w^56;z.sq[2]=p.r^56;z.sq[3]=survivor^56;
 z.piece[0]=make_piece(WHITE,PT_KING);z.piece[1]=make_piece(BLACK,PT_KING);z.piece[2]=make_piece(WHITE,PT_ROOK);z.piece[3]=make_piece(BLACK,PT_BISHOP);
 return ctx.rb->spec->eval(ctx.rb->ctx,&z);
}
// After capturing the rook only the enemy king remains; a bishop capture
// cannot expose its own king, and a king capture just avoids the enemy king.
static bool white_capture(const Ctx& ctx,P p){
 if(color(p.a)==color(p.b))return false;
 if(near(p.w,p.r)&&!near(p.k,p.r)){P z=p;z.w=p.r;if(lower_bb(ctx,z)==WDL_LOSS)return true;}
 uint64_t o=bit(p.w)|bit(p.k);
 if(battack(p.a,p.r,o|bit(p.b))){P z=p;z.a=p.r;if(lower_bb(ctx,z)==WDL_LOSS)return true;}
 if(battack(p.b,p.r,o|bit(p.a))){P z=p;z.b=p.r;if(lower_bb(ctx,z)==WDL_LOSS)return true;}
 return false;
}
// Black captures, including same-colored bishop positions.  A capture is
// legal exactly when the surviving bishop does not attack the black king.
// Predicate receives lower-material side-to-move result.
template<typename Pred>static bool black_capture(const Ctx& ctx,P p,Pred pred){
 for(int j=0;j<2;j++){
  int a=j?p.b:p.a,b=j?p.a:p.b;
  if(near(p.k,a)&&!near(p.w,a)&&!battack(b,a,bit(p.w)|bit(p.r))){P z=p;z.k=a;if(pred(lower_rb(ctx,z,b)))return true;}
  if(rattack(p.r,a,bit(p.w)|bit(p.k)|bit(b))&&!battack(b,p.k,bit(p.w)|bit(a))){P z=p;z.r=a;if(pred(lower_rb(ctx,z,b)))return true;}
 }
 return false;
}
// Rook trap: no king step or rook capture; every interposition allows
// a winning black material conversion. Check Black king safety for preimages.
static bool rook_trap(const Ctx& ctx,P p){
 const auto& bb=BB();uint64_t o=occ(p),w=bit(p.w),r=bit(p.r);
 if(!rattack(p.r,p.w,o))return false;
 uint64_t km=bb.king[p.w]&~(bb.king[p.k]|bit(p.a)|bit(p.b));
 if(km&r)return false; // undefended adjacent rook is capturable
 if(km&~bb.rook_attacks(p.r,o^w))return false;
 if(battack(p.a,p.k,o)||battack(p.b,p.k,o))return false;
 uint64_t line=bb.between[p.w][p.r];
 for(int j=0;j<2;j++){
  int a=j?p.b:p.a;uint64_t bm=bb.bishop_attacks(a,o);
  if(bm&r)return false; // any legal rook capture refutes the certificate
  bm&=line;
  while(bm){P z=p;int q=pop_lsb(bm);if(j)z.b=q;else z.a=q;
   if(!black_capture(ctx,z,[](uint8_t v){return v==WDL_LOSS;}))return false;
  }
 }
 return true; // checkmate or every legal block loses to a winning capture
}
// Necessary geometry for a rook trap on the rank/file of the white king.
// Every potential king escape off the checking line must be on the
// rook's perpendicular line; two different such lines are impossible.
static uint64_t mate_candidates(P p,uint64_t dest){
 const auto& bb=BB();uint64_t free=bb.king[p.w]&~(bb.king[p.k]|bit(p.a)|bit(p.b));
 uint64_t rank=RANK_1_BB<<(p.w&56),file=FILE_A_BB<<(p.w&7),out=0;
 uint64_t m=free&~rank;
 if(!m)out|=dest&rank;
 else {uint64_t f=FILE_A_BB<<(ctz64(m)&7);if(!(m&~f))out|=dest&rank&f;}
 m=free&~file;
 if(!m)out|=dest&file;
 else {uint64_t r=RANK_1_BB<<(ctz64(m)&56);if(!(m&~r))out|=dest&file&r;}
 return out;
}
static inline bool white_loss(const Ctx& ctx,P p){
 if(!edge(p.w)&&!orth(p.w,p.r))return false;
 if(rook_trap(ctx,p))return true;
 int kp=canon(p);return kp>=0&&(white_row(p,kp)&bit(p.r));
}
// Only called for opposite-colored bishops.  They cannot shield one
// another's rays.  Rook quiet moves must remain on the checking/pinning
// diagonal, if one exists; all other rook moves are king-safe.
static bool tactical_loss(const Ctx& ctx,P p,bool check){
 const auto& bb=BB();uint64_t o=occ(p),wo=bit(p.w),ko=bit(p.k),ro=bit(p.r);
 uint64_t attacks=bb.bishop_attacks(p.a,wo|ro)|bb.bishop_attacks(p.b,wo|ro);
 uint64_t km=bb.king[p.k]&~(bb.king[p.w]|o|attacks);
 uint64_t rm=bb.rook_attacks(p.r,o)&~o;
 int c=color(p.a)==color(p.k)?p.a:p.b;
 if(diag(c,p.k)&&!(bb.between[c][p.k]&wo))rm&=bb.between[c][p.k];
 // Any legal quiet rook move beyond all white capture rays refutes the certificate.
 uint64_t white_reach=bb.king[p.w]|bb.bishop_attacks(p.a,wo|ko)|bb.bishop_attacks(p.b,wo|ko);
 if(rm&~white_reach)return false;
 bool any=km||rm;
 while(km){P z=p;z.k=pop_lsb(km);if(!white_capture(ctx,z))return false;}
 while(rm){P z=p;z.r=pop_lsb(rm);if(!white_capture(ctx,z))return false;}
 bool bad=black_capture(ctx,p,[&](uint8_t v){any=true;return v!=WDL_WIN;});
 return !bad&&(any||check);
}
// The first certificate is a depth-2 material-conversion proof; it never
// consults any five-piece residual data.
static bool basic_loss(const Ctx& ctx,P p){
 const auto& bb=BB();if(color(p.a)==color(p.b)||(!diag(p.k,p.a)&&!diag(p.k,p.b)))return false;
 uint64_t o=occ(p);bool check=battack(p.a,p.k,o)||battack(p.b,p.k,o);
 bool att=near(p.w,p.r)||battack(p.a,p.r,o^bit(p.k))||battack(p.b,p.r,o^bit(p.k));
 if(!att&&!(check&&edge(p.k)&&bb.chebyshev[p.w][p.k]<=3))return false;
 return tactical_loss(ctx,p,check);
}
static bool white_basic(const Ctx& ctx,P p){
 if(white_capture(ctx,p))return true;
 const auto& bb=BB();uint64_t o=occ(p),wo=bit(p.w);
 uint64_t km=bb.king[p.w]&~(o|bb.king[p.k]|bb.rook_attacks(p.r,o^wo));
 while(km){P z=p;z.w=pop_lsb(km);if(basic_loss(ctx,z))return true;}
 uint64_t line=orth(p.w,p.r)?bb.between[p.w][p.r]:0;
 for(int j=0;j<2;j++){
  int a=j?p.b:p.a,b=j?p.a:p.b;uint64_t bm=bb.bishop_attacks(a,o)&~o;
  if(orth(p.w,p.r)&&!(line&(bit(p.k)|bit(b))))bm&=line;
  if(!diag(p.k,b)){if(color(a)!=color(p.k))continue;bm&=bb.bishop_attacks(p.k,0);}
  while(bm){P z=p;int q=pop_lsb(bm);if(j)z.b=q;else z.a=q;if(basic_loss(ctx,z))return true;}
 }
 return false;
}
// Depth-4 certificate, restricted to at most two quiet replies that do not
// allow an immediate winning rook capture. All other replies must already
// be proven by the depth-2 certificate's material conversion condition.
static bool forced_loss(const Ctx& ctx,P p,bool check){
 const auto& bb=BB();uint64_t o=occ(p),wo=bit(p.w),ko=bit(p.k),ro=bit(p.r);
 uint64_t attacks=bb.bishop_attacks(p.a,wo|ro)|bb.bishop_attacks(p.b,wo|ro);
 uint64_t km=bb.king[p.k]&~(bb.king[p.w]|o|attacks);
 uint64_t rm=bb.rook_attacks(p.r,o)&~o;
 int c=color(p.a)==color(p.k)?p.a:p.b;
 if(diag(c,p.k)&&!(bb.between[c][p.k]&wo))rm&=bb.between[c][p.k];
 uint64_t white_reach=bb.king[p.w]|bb.bishop_attacks(p.a,wo|ko)|bb.bishop_attacks(p.b,wo|ko);
 uint64_t escapes=rm&~white_reach;
 if(popcount64(escapes)>2)return false;
 bool any=km||rm;P escape[2];unsigned n=0;
 while(escapes){P z=p;z.r=pop_lsb(escapes);rm^=bit(z.r);escape[n++]=z;}
 while(km){P z=p;z.k=pop_lsb(km);if(!white_capture(ctx,z)){if(n==2)return false;escape[n++]=z;}}
 while(rm){P z=p;z.r=pop_lsb(rm);if(!white_capture(ctx,z)){if(n==2)return false;escape[n++]=z;}}
 if(black_capture(ctx,p,[&](uint8_t v){any=true;return v!=WDL_WIN;}))return false;
 if(!any)return check;
 for(unsigned i=0;i<n;i++)if(!white_basic(ctx,escape[i]))return false;
 return true;
}
static bool black_loss(const Ctx& ctx,P p){
 if(color(p.a)==color(p.b))return false;
 bool align=diag(p.k,p.a)||diag(p.k,p.b),e=edge(p.k);
 if(!align&&!e&&!near(p.w,p.r))return false;
 if(residual(p))return true;
 if(!align)return false;
 uint64_t o=occ(p);bool check=battack(p.a,p.k,o)||battack(p.b,p.k,o);
 bool att=near(p.w,p.r)||battack(p.a,p.r,o^bit(p.k))||battack(p.b,p.r,o^bit(p.k));
 if(!att&&!(check&&e))return false;
 return forced_loss(ctx,p,check);
}
// Exact residual white loss rows: membership proves legality. Intersect
// with quiet rook destinations; add the geometric preimage of rook traps.
static bool black_quiet_win(const Ctx& ctx,P p){
 const auto& bb=BB();int kp=canon(p);uint64_t o=occ(p);
 uint64_t row=white_row(p,kp);
 if(stab(p)&&((tr(p.a)==p.a&&tr(p.b)==p.b)||(tr(p.a)==p.b&&tr(p.b)==p.a)))row|=transpose_mask(row);
 uint64_t rm=bb.rook_attacks(p.r,o)&~o;
 if(row&rm)return true;
 uint64_t mates=mate_candidates(p,rm);
 while(mates){P z=p;z.r=pop_lsb(mates);if(rook_trap(ctx,z))return true;}
 if(!edge(p.w)&&!orth(p.w,p.r))return false;
 uint64_t km=bb.king[p.k]&~(o|bb.king[p.w]);
 while(km){P z=p;z.k=pop_lsb(km);if(white_loss(ctx,z))return true;}
 return false;
}
static bool white_quiet_win(const Ctx& ctx,P p){
 const auto& bb=BB();uint64_t o=occ(p),wo=bit(p.w),ro=bit(p.r);
 uint64_t km=bb.king[p.w]&~(o|bb.king[p.k]|bb.rook_attacks(p.r,o^wo));
 while(km){P z=p;z.w=pop_lsb(km);if(black_loss(ctx,z))return true;}
 uint64_t line=orth(p.w,p.r)?bb.between[p.w][p.r]:0;
 for(int j=0;j<2;j++){
  int a=j?p.b:p.a,b=j?p.a:p.b;
  uint64_t bm=bb.bishop_attacks(a,o)&~o;
  if(orth(p.w,p.r)&&!(line&(bit(p.k)|bit(b))))bm&=line;
  // The opposite-color-to-BK bishop cannot create diagonal alignment.
  // When the stationary bishop is not aligned and the edge/rook exception
  // is absent, only a bishop moving onto a BK diagonal can win.
  if(!edge(p.k)&&!near(p.w,p.r)&&!diag(p.k,b)){
   if(color(a)!=color(p.k))continue;
   bm&=bb.bishop_attacks(p.k,0);
  }
  while(bm){P z=p;int q=pop_lsb(bm);if(j)z.b=q;else z.a=q;if(black_loss(ctx,z))return true;}
 }
 return false;
}
static uint8_t eval(const void* raw,const Position* pp){
 const Ctx& ctx=*static_cast<const Ctx*>(raw);P p{pp->sq[0],pp->sq[1],pp->sq[2],pp->sq[3],pp->sq[4]};
 if(pp->white_to_move){
  if(color(p.a)!=color(p.b)&&(white_capture(ctx,p)||white_quiet_win(ctx,p)))return WDL_WIN;
  return white_loss(ctx,p)?WDL_LOSS:WDL_DRAW;
 }
 if(black_capture(ctx,p,[](uint8_t v){return v==WDL_LOSS;})||black_quiet_win(ctx,p))return WDL_WIN;
 return black_loss(ctx,p)?WDL_LOSS:WDL_DRAW;
}
static bool init(void** p,const char*,const EndgameRegistry* r){auto bb=r->find("KBBvK"),rb=r->find("KRvKB");if(!bb||!rb)return false;*p=new Ctx{bb,rb};return true;}
static void destroy(void* p){delete static_cast<Ctx*>(p);}
} // namespace detail
const DecoderSpec* decoder_kbbvkr(){static const DecoderSpec spec={"KBBvKR",WdlMode::UNBOUNDED,kbbvkr_detail::init,kbbvkr_detail::destroy,kbbvkr_detail::eval,nullptr};return &spec;}
} // namespace syz

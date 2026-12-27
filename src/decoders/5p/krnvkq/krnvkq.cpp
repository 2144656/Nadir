// KRNvKQ: exact loss-plane dual preimages, geometric support + enumerative patches.
#include "../../../core/table_blob.hpp"
#include "lower_batch.hpp"
#include "draw_geom.hpp"
#include "fortress.hpp"
#include "huffman.hpp"
#include "../../../core/registry.hpp"
#include <array>
#include <vector>
#include <cstdio>
#include <cstring>
#include <string>
#include <memory>
namespace syz { namespace krnvkq_detail {
using U=uint64_t;
constexpr unsigned ROWS=462*4096, GROUPS=ROWS/64;
constexpr auto binoms(){std::array<std::array<U,65>,65> t{};for(unsigned n=0;n<=64;n++){t[0][n]=t[n][n]=1;for(unsigned k=1;k<n;k++)t[k][n]=t[k-1][n-1]+t[k][n-1];}return t;}
static constexpr auto C=binoms();
static uint32_t u32(const uint8_t*p){uint32_t x;std::memcpy(&x,p,4);return x;}
static U u64(const uint8_t*p){U x;std::memcpy(&x,p,8);return x;}
struct Record {unsigned id=0;U rank=0;};
struct Plane {
 const uint8_t *masks=nullptr,*prefix=nullptr,*offset=nullptr,*blob=nullptr;
 bool open(const uint8_t*&p,const uint8_t*end){if(size_t(end-p)<8+10*462)return false;unsigned d=u32(p),n=u32(p+4);p+=8;if(n>GROUPS||size_t(end-p)<10*462+4*size_t(n+1)+d)return false;masks=p;prefix=p+8*462;offset=prefix+2*462;blob=offset+4*(n+1);if(u32(offset)!=0||u32(offset+4*n)!=d)return false;p=blob+d;return true;}
 const uint8_t* group(unsigned g)const{U mask=u64(masks+8*(g>>6)),b=bit(g&63);if(!(mask&b))return nullptr;uint16_t pre;std::memcpy(&pre,prefix+2*(g>>6),2);unsigned idx=pre+popcount64(mask&(b-1));return blob+u32(offset+4*idx);}
 Record get(unsigned row)const{
  unsigned k=row&63;auto*p=group(row>>6);if(!p)return {255,0};unsigned flag=*p++;U target=bit(k);
  if(flag&1){if(u64(p)&target)return {1,0};p+=8;}
  if(flag&2){if(u64(p)&target)return {flag&8?17u:16u,0};p+=8;}
  if(!(flag&4))return {255,0};
  U bits=u64(p);if(!(bits&target))return {255,0};
  unsigned i=popcount64(bits&(target-1));const uint8_t*h=p+8;unsigned tag=h[i],len=tag>>5;
  if(!len)return {tag&31,0};
  unsigned off=0,j=0;for(;j+8<=i;j+=8){U x=(u64(h+j)>>5)&0x0707070707070707ULL;off+=unsigned((x*0x0101010101010101ULL)>>56);}for(;j<i;j++)off+=h[j]>>5;
  const uint8_t*payload=h+popcount64(bits);U rank=0;for(j=0;j<len;j++)rank|=U(payload[off+j])<<(8*j);return {tag&31,rank};
 }
};
// Random-access bitstream: the directory still addresses one stationary
// triple. Enumerative masks are queried at a point; no full mask expansion.
struct BitReader {
 const uint8_t*p;unsigned off=0;
 U peek(unsigned n)const{if(!n)return 0;const uint8_t*q=p+(off>>3);unsigned shift=off&7;U x=u64(q)>>shift;if(shift&&n>64-shift)x|=U(q[8])<<(64-shift);return n==64?x:x&(bit(n)-1);}
 U read(unsigned n){U x=peek(n);off+=n;return x;}
 unsigned sym(const uint16_t*table,unsigned width){unsigned v=table[peek(width)];off+=v>>9;unsigned x=v&511;return x==256?unsigned(read(8)):x;}
 // Returns (membership, number of elements below the queried square).
 std::pair<bool,unsigned> mask(unsigned z){if(!read(1)){U m=read(64);return {!!(m&bit(z)),unsigned(popcount64(m&(bit(z)-1)))};}unsigned k=read(6);U lim=C[k][64];unsigned width=lim<=1?0:64-clz64(lim-1);U rank=read(width);int j=63;while(k&&j>=int(z)){while(j>=int(z)&&rank<C[k][j])--j;if(j<int(z))break;if(j==int(z))return {true,k-1};rank-=C[k][j];--j;--k;}return {false,k};}
};
struct WPlane {
 const uint8_t *length=nullptr,*offset=nullptr,*orient=nullptr,*blob=nullptr;
 static constexpr unsigned BLOCKS=TRIPLES/8;
 bool open(const uint8_t*&p,const uint8_t*end){constexpr size_t meta=TRIPLES+4*(BLOCKS+1)+TRIPLES/8;if(size_t(end-p)<4+meta)return false;unsigned d=u32(p);p+=4;length=p;offset=p+TRIPLES;orient=offset+4*(BLOCKS+1);blob=orient+TRIPLES/8;if(size_t(end-blob)<d||u32(offset)!=0||u32(offset+4*BLOCKS)!=d)return false;p=blob+d;return true;}
 bool transpose(unsigned g)const{return (orient[g>>3]>>(g&7))&1;}
 const uint8_t* group(unsigned g)const{if(!length[g])return nullptr;unsigned block=g>>3;U x=u64(length+8*block)&(bit(8*(g&7))-1);x=(x&0x00ff00ff00ff00ffULL)+((x>>8)&0x00ff00ff00ff00ffULL);x=(x&0x0000ffff0000ffffULL)+((x>>16)&0x0000ffff0000ffffULL);unsigned add=unsigned(x)+unsigned(x>>32);return blob+u32(offset+4*block)+add;}
 Record get(const uint8_t*p,unsigned b,unsigned z,U&t,U&t2)const{
  BitReader rd{p};unsigned flag=rd.read(8),def=flag&31;t=0;t2=0;if(flag&32)if(rd.mask(z).first)t=bit(z);if(flag&64)if(rd.mask(z).first)t2=bit(z);
  if(flag&128){unsigned n=rd.read(8);for(unsigned i=0;i<n;i++){unsigned id=rd.read(5);if(rd.mask(b).first)return {id,0};}}
  auto [hit,i]=rd.mask(b);if(!hit)return {def,0};
  for(unsigned j=0;j<=i;j++){unsigned tag=rd.sym(tag_decode,tag_decode_width),len=tag>>5;U rank=0;if(len){rank=rd.read(8*(len-1));rank|=U(rd.sym(rank_decode,rank_decode_width))<<(8*(len-1));}if(j==i)return {tag&31,rank};}return {def,0};
 }
};
struct Context{const EndgameRegistry*reg;const EndgameRegistry::Entry *rn,*qn,*qr;std::vector<uint8_t> data;WPlane w;Plane b;};
struct Key {int w,b,r,n,q;unsigned row;};
static Key key(int w,int b,int r,int n,int q){const auto&s=SYM();int kp=s.kp_lut[w][b];if(kp<0){for(int t=1;t<8;t++){const auto*d=s.d8[t];kp=s.kp_lut[d[w]][d[b]];if(kp>=0){w=d[w];b=d[b];r=d[r];n=d[n];q=d[q];break;}}}for(int i=1;i<s.kp_stab_cnt[kp];i++){const auto*d=s.d8[s.kp_stab[kp][i]];if(d[r]<r||(d[r]==r&&d[n]<n)){r=d[r];n=d[n];q=d[q];break;}}return {w,b,r,n,q,unsigned(kp*4096+r*64+n)};}
static U bbase(unsigned id,U support,const Geometry&g,int w,int b,int r,int n){const auto&bb=BB();U occ=bit(w)|bit(b)|bit(r)|bit(n);U x=0;switch(id&3){case 1:x=bb.rook_attacks(r,occ)|bb.knight[n]|(bb.king[w]&~bb.king[b]);break;case 2:x=g.b;break;case 3:x=g.c;break;}return support&((id&4)?~x:x);}
// A loss plane only needs intersection with legal candidate destinations.
// Rank is a cardinality-ordered combinadic of the XOR patch.
static bool intersects(U targets,U support,U base,U rank){targets&=support;if(!targets)return false;if(!rank)return (targets&base)!=0;
 unsigned n=popcount64(support),k=1;--rank;while(rank>=C[k][n]){rank-=C[k][n];++k;}
 // More base hits than patch bits: no possible correction can remove them all.
 if(unsigned(popcount64(targets&base))>k)return true;
 U hit=base&targets;int j=int(n)-1;while(k){int sq=msb64(support);U b=bit(sq);support^=b;if(rank>=C[k][j]){rank-=C[k][j];hit^=b&targets;--k;}--j; if(!support||!(targets&support))break;}
 return hit!=0;
}
static bool conversion_loss(const Context&,int,int,int,int,int);
static bool black_capture_win(const Context&,int,int,int,int,int);
static bool edge(int s){return !(s&7)||(s&7)==7||s<8||s>=56;}
static bool unchecked_gate(int w,int b){return edge(b)&&BB().chebyshev[w][b]==2;}
static bool check(int w,int b,int r,int n,int q){const auto&bb=BB();return (bb.knight[n]&bit(b))||(bb.is_orth(r,b)&&!(bb.between[r][b]&(bit(w)|bit(n)|bit(q))));}
static bool black_conversion_loss(const Context&,const Key&);
static bool b_hit(const Context&c,const Key&k){auto x=c.b.get(k.row);if(x.id==255){const auto&bb=BB();U o=bit(k.w)|bit(k.b)|bit(k.r)|bit(k.n);if(!check(k.w,k.b,k.r,k.n,k.q)||(bb.queen_attacks(k.w,o)&bit(k.q)))return false;return black_conversion_loss(c,k);}Geometry g(k.w,k.b,k.r,k.n);U occ=bit(k.w)|bit(k.b)|bit(k.r)|bit(k.n);U care=~occ&~g.a;
 if(x.id>=16){if(!(care&bit(k.q))||!check(k.w,k.b,k.r,k.n,k.q))return false;if(x.id==17&&!bbase(1,bit(k.q),g,k.w,k.b,k.r,k.n))return false;return black_conversion_loss(c,k);}const auto&bb=BB();U support=care;if(!(x.id&8)&&!(bb.knight[k.n]&bit(k.b))){support=bb.rook_attacks(k.r,occ)&bit(k.b)?care&~bb.between[k.r][k.b]:0;}U target=bit(k.q);if(!(target&support))return false;support&=~conversion_veto(k.w,k.b,k.r,k.n,g,support,[&](const Position&p){return c.reg->eval_subposition(p);});if(!(target&support))return false;if(intersects(target,support,bbase(x.id,support,g,k.w,k.b,k.r,k.n),x.rank))return true;return check(k.w,k.b,k.r,k.n,k.q)&&black_conversion_loss(c,k);}
static bool b_point(const Context&c,int w,int b,int r,int n,int q){if(!unchecked_gate(w,b)&&!check(w,b,r,n,q))return false;return b_hit(c,key(w,b,r,n,q));}
static uint8_t capture_value(const Context&c,const Position&p,int mover,int victim){Position ch=p;ch.sq[mover]=p.sq[victim];ch.white_to_move=!p.white_to_move;for(int i=victim;i+1<ch.n_pieces;i++){ch.sq[i]=ch.sq[i+1];ch.piece[i]=ch.piece[i+1];}--ch.n_pieces;U occ=BB().occupancy(ch);if(BB().in_check(ch,p.white_to_move?WHITE:BLACK,occ))return WDL_ABSTAIN;normalize_piece_order(ch);if(victim==4)return EndgameRegistry::eval_direct(*c.rn,ch);auto dual=flip_color_dual(ch);return EndgameRegistry::eval_direct(*(victim==2?c.qn:c.qr),dual);}
static bool capture_win(const Context&c,const Position&p,int mover,int victim){return capture_value(c,p,mover,victim)==WDL_LOSS;}
// Every legal White quiet move permits a Black capture into a known win.
// Called only on checked, queen-uncapturable positions in W loss support.
static bool conversion_loss(const Context&c,int w,int b,int r,int n,int q){const auto&bb=BB();U occ=bit(w)|bit(b)|bit(r)|bit(n)|bit(q),empty=~occ;
 auto win=[&](unsigned mover,int d){return black_capture_win(c,mover==0?d:w,b,mover==2?d:r,mover==3?d:n,q);};
 U km=bb.king[w]&empty&~bb.king[b]&~bb.queen_attacks(q,occ^bit(w));while(km)if(!win(0,pop_lsb(km)))return false;
 U block=bb.between[q][w];U rm=bb.rook_attacks(r,occ)&empty&block,nm=bb.knight[n]&empty&block;
 while(rm){if(!win(2,pop_lsb(rm)))return false;}
 while(nm){if(!win(3,pop_lsb(nm)))return false;}
 return true;
}
// Dual two-ply certificate: every legal Black reply either converts to a
// White win immediately, or permits White to capture Q into a known win.
static bool black_conversion_loss(const Context&c,const Key&k){const auto&bb=BB();int w=k.w,b=k.b,r=k.r,n=k.n,q=k.q;U occ=bit(w)|bit(b)|bit(r)|bit(n)|bit(q),empty=~occ;
 Position p{};p.n_pieces=5;p.white_to_move=false;p.sq[0]=w;p.sq[1]=b;p.sq[2]=r;p.sq[3]=n;p.sq[4]=q;p.piece[0]=make_piece(WHITE,PT_KING);p.piece[1]=make_piece(BLACK,PT_KING);p.piece[2]=make_piece(WHITE,PT_ROOK);p.piece[3]=make_piece(WHITE,PT_KNIGHT);p.piece[4]=make_piece(BLACK,PT_QUEEN);
 auto bad_capture=[&](int mover,int victim){auto v=capture_value(c,p,mover,victim);return v!=WDL_ABSTAIN&&v!=WDL_WIN;};
 U qc=bb.queen_attacks(q,occ),kc=bb.king[b];if(((qc&bit(r))&&bad_capture(4,2))||((qc&bit(n))&&bad_capture(4,3))||((kc&bit(r))&&bad_capture(1,2))||((kc&bit(n))&&bad_capture(1,3)))return false;
 p.white_to_move=true;
 auto win=[&](int mover,int d){int old=p.sq[mover];p.sq[mover]=d;int bk=p.sq[1],queen=p.sq[4];U o=(occ^bit(old))|bit(d),qa=bit(queen);bool v=((bb.king[w]&qa)&&!(bb.king[bk]&qa)&&capture_win(c,p,0,4))||((bb.knight[n]&qa)&&capture_win(c,p,3,4))||((bb.rook_attacks(r,o)&qa)&&capture_win(c,p,2,4));p.sq[mover]=old;return v;};
 U km=kc&empty&~(bb.king[w]|bb.knight[n]|bb.rook_attacks(r,occ^bit(b)));while(km){if(!win(1,pop_lsb(km)))return false;}
 if(!(bb.knight[n]&bit(b))){U qm=qc&empty&bb.between[r][b];while(qm){if(!win(4,pop_lsb(qm)))return false;}}
 return true;
}
// Given a checked Black king, every quiet evasion permits a legal White
// capture of Q, and every Black capture is nonwinning. This proves nonwin.
static bool direct_nonwin(const Context&c,int w,int b,int r,int n,int q){
 const auto&bb=BB();if(!check(w,b,r,n,q))return false;U occ=bit(w)|bit(b)|bit(r)|bit(n)|bit(q),empty=~occ;
 auto qcapturable=[&](int b2,int q2,U o){U qa=bit(q2);return ((bb.king[w]&qa)&&!(bb.king[b2]&qa))||(bb.knight[n]&qa)||(bb.rook_attacks(r,o)&qa);};
 U kc=bb.king[b],qc=bb.queen_attacks(q,occ),km=kc&empty&~(bb.king[w]|bb.knight[n]|bb.rook_attacks(r,occ^bit(b)));
 while(km){int z=pop_lsb(km);if(!qcapturable(z,q,(occ^bit(b))|bit(z)))return false;}
 if(!(bb.knight[n]&bit(b))){U m=qc&empty&bb.between[r][b];while(m){int z=pop_lsb(m);if(!qcapturable(b,z,(occ^bit(q))|bit(z)))return false;}}
 // Every caller of b_draw already excluded all immediate winning captures.
 return true;
}
// Canonical stationary White triple. If it has a diagonal stabilizer,
// canonicalize the Black king too; the queen is the free coordinate.
static unsigned white_frame(int&w,int&b,int&r,int&n,int&q){const auto&s=SYM();int x=w&7,y=w>>3;unsigned t=(x>3?1:0)|(y>3?2:0);if(x>3)x=7-x;if(y>3)y=7-y;if(y>x){constexpr unsigned tr[4]={4,7,6,5};t=tr[t];}if(t){const auto*d=s.d8[t];w=d[w];b=d[b];r=d[r];n=d[n];q=d[q];}const auto*d=s.d8[4];if(d[w]==w&&(d[r]<r||(d[r]==r&&(d[n]<n||(d[n]==n&&d[b]<b))))){b=d[b];r=d[r];n=d[n];q=d[q];}return triple(w,r,n).idx;}
// Point-specialized geometry. For rank zero no full fiber is constructed.
static bool draw_base_point(unsigned id,bool tr,int w,int b,int r,int n,int q,U t,U t2){const auto&bb=BB();U occ=bit(w)|bit(b)|bit(r)|bit(n)|bit(q);bool a=t&bit(tr?b:q);auto attacked=[&](int z){return (bb.is_orth(q,z)||bb.is_diag(q,z))&&!(bb.between[q][z]&occ);};auto vuln=[&](){return (bb.knight[n]&bit(q))||((bb.king[w]&bit(q))&&!(bb.king[b]&bit(q)))||(bb.is_orth(r,q)&&!(bb.between[r][q]&occ));};auto checked=[&](){return check(w,b,r,n,q);};auto far=[&](int d){return bb.chebyshev[w][b]>=d&&bb.chebyshev[r][b]>=d&&bb.chebyshev[n][b]>=d;};
 if(tr){switch(id&15){case 0:return false;case 1:return true;case 2:return far(3);case 3:return far(4);case 4:return bb.chebyshev[w][b]>=3;case 5:return bb.chebyshev[r][b]>=3;case 6:return bb.chebyshev[n][b]>=3;case 7:return far(2);case 8:return checked();case 9:return a;case 10:return t2&bit(b);case 11:return a||far(3);case 12:return a&&far(2);case 13:return a&&!checked();case 14:return a||checked();case 15:return a&&far(4);}}
 else{switch(id&15){case 0:return false;case 1:return true;case 2:return attacked(r);case 3:return attacked(n);case 4:return !attacked(r);case 5:return !attacked(n);case 6:return !attacked(r)&&!attacked(n);case 7:return vuln();case 8:return checked();case 9:return a;case 10:return t2&bit(q);case 11:return a||checked();case 12:return a&&!checked();case 13:return a&&!attacked(r);case 14:return a&&!attacked(n);case 15:return a||vuln();}}
 return false;
}
static U draw_care(bool tr,int w,int b,int r,int n,int q){const auto&bb=BB();if(!tr){U o=bit(w)|bit(b)|bit(r)|bit(n);return ~o&~bb.queen_attacks(w,o);}U o=bit(w)|bit(q)|bit(r)|bit(n),m=~o&~bb.king[w];if((bb.is_orth(q,w)||bb.is_diag(q,w))&&!(bb.between[q][w]&o))m&=bb.between[q][w];if((w&7)==(w>>3)&&(r&7)==(r>>3)&&(n&7)==(n>>3))m&=0x80c0e0f0f8fcfeffULL;return m;}
// Exact stationary queen-capture winning-origin mask. Unlike a mere
// don't-care prediction, this is excluded from the combinadic domain itself.
static uint8_t lower_queen_capture(const Context&,int w,int b,int v,int other,bool rook){return lower_nonloss_point(w,b,v,other,rook)?WDL_DRAW:WDL_LOSS;}
static U qcap_veto(const Context&c,bool tr,int w,int b,int r,int n,int q,U care){const auto&bb=BB();U veto=0;
 if(!tr){U o=bit(w)|bit(b)|bit(r)|bit(n);U rc=bb.queen_attacks(r,o)&care,nc=bb.queen_attacks(n,o)&care;if(rc&&!(bb.knight[n]&bit(b))&&lower_queen_capture(c,w,b,r,n,true)==WDL_LOSS)veto|=rc;if(nc&&!(bb.rook_attacks(r,o)&bit(b))&&lower_queen_capture(c,w,b,n,r,false)==WDL_LOSS)veto|=nc;return veto;}
 // In the transposed fiber the king varies. The queen's capture ray can
 // be blocked only by the varying king, and conversion legality is a mask.
 U o=bit(w)|bit(r)|bit(n)|bit(q),qc=bb.queen_attacks(q,o);
 if(qc&bit(r)){U m=care&~bb.between[q][r]&~bb.knight[n];if(!(bb.knight[n]&bit(r))){if(bb.king[w]&bit(r))m&=bb.king[r];veto|=m&~lower_nonloss_mask(w,r,n,true);}}
 if(qc&bit(n)){U m=care&~bb.between[q][n]&~bb.rook_attacks(r,bit(w)|bit(r)|bit(n))&~veto;veto|=m&~lower_nonloss_mask(w,n,r,false);}
 return veto;
}
static bool black_capture_win(const Context&,int w,int b,int r,int n,int q){const auto&bb=BB();U occ=bit(w)|bit(b)|bit(r)|bit(n)|bit(q),qc=bb.queen_attacks(q,occ),kc=bb.king[b];
 if((qc&bit(r))&&!(bb.knight[n]&bit(b))&&!lower_nonloss_point(w,b,r,n,true))return true;
 if((qc&bit(n))&&!(bb.rook_attacks(r,bit(w)|bit(r)|bit(b)|bit(n))&bit(b))&&!lower_nonloss_point(w,b,n,r,false))return true;
 if((kc&bit(r))&&!(bb.king[w]&bit(r))&&!(bb.knight[n]&bit(r))&&!lower_nonloss_point(w,r,q,n,true))return true;
 if((kc&bit(n))&&!(bb.king[w]&bit(n))&&!(bb.rook_attacks(r,bit(w)|bit(r)|bit(q)|bit(n))&bit(n))&&!lower_nonloss_point(w,n,q,r,false))return true;
 return false;
}
// A provisional draw is exact except on certified Black wins and Black
// losses (the latter are separately tested before calling this function).
static bool b_draw(const Context&c,int w,int b,int r,int n,int q){
 const auto&bb=BB();if(safe_formation(w,b,r,n))return true;unsigned idx=white_frame(w,b,r,n,q);auto*p=c.w.group(idx);if(!p)return direct_nonwin(c,w,b,r,n,q);
 U t,t2;bool tr=c.w.transpose(idx);auto rec=c.w.get(p,tr?q:b,tr?b:q,t,t2);U target=bit(tr?b:q);bool hit=draw_base_point(rec.id,tr,w,b,r,n,q,t,t2);if(rec.rank){U care=draw_care(tr,w,b,r,n,q);U support=care&~qcap_veto(c,tr,w,b,r,n,q,care);if(!(target&support))return false;hit=intersects(target,support,hit?target:0,rec.rank);}if(!hit)return direct_nonwin(c,w,b,r,n,q);
 U occ=bit(w)|bit(b)|bit(r)|bit(n)|bit(q),qc=bb.queen_attacks(q,occ);
 if(rec.id&16){Geometry wg(w,b,r,n);U m=qc&wg.support&wg.a&(wg.b|wg.c);while(m){if(conversion_loss(c,w,b,r,n,pop_lsb(m)))return false;}}
 return true;
}
// Threshold-specific WTM queries share exactly the move preimages used by
// the full decoder. A caller that only needs one inequality need not decode
// the other outcome plane (especially important for pawn promotions).
struct WhiteMoves {
 U km,rm,nm;bool capture=false,capture_wins=false;
 WhiteMoves(const Context&c,const Position&p,bool test_capture_win){const auto&bb=BB();int w=p.sq[0],b=p.sq[1],r=p.sq[2],n=p.sq[3],q=p.sq[4];U occ=bit(w)|bit(b)|bit(r)|bit(n)|bit(q),empty=~occ,qa=bit(q);
  if((bb.king[w]&qa)&&!(bb.king[b]&qa)){capture=true;if(test_capture_win&&capture_win(c,p,0,4))capture_wins=true;}
  if(bb.knight[n]&qa){capture=true;if(test_capture_win&&capture_win(c,p,3,4))capture_wins=true;}
  if(bb.rook_attacks(r,occ)&qa){capture=true;if(test_capture_win&&capture_win(c,p,2,4))capture_wins=true;}
  km=bb.king[w]&empty&~bb.king[b]&~bb.queen_attacks(q,occ^bit(w));
  rm=bb.rook_attacks(r,occ)&empty;nm=bb.knight[n]&empty;
  if(bb.queen_attacks(q,occ^bit(r))&bit(w))rm&=bb.between[q][w];
  if(bb.queen_attacks(q,occ^bit(n))&bit(w))nm&=bb.between[q][w];
 }
};
static bool white_win_phase(const Context&c,const Position&p,const WhiteMoves&x){if(x.capture_wins)return true;const auto&bb=BB();int w=p.sq[0],b=p.sq[1],r=p.sq[2],n=p.sq[3],q=p.sq[4];U occ=bit(w)|bit(b)|bit(r)|bit(n)|bit(q);
 U m=x.km&((edge(b)?NEAR[2][b]:0)|((bb.rook_attacks(r,occ^bit(w))&bit(b))?~bb.between[r][b]:0));
 while(m)if(b_point(c,pop_lsb(m),b,r,n,q))return true;
 m=x.nm;if(!unchecked_gate(w,b)){U cand=bb.knight[b];if(bb.rook_attacks(r,occ^bit(n))&bit(b))cand|=~bb.between[r][b];m&=cand;}
 while(m)if(b_point(c,w,b,r,pop_lsb(m),q))return true;
 m=x.rm;if(!unchecked_gate(w,b))m&=bb.rook_attacks(b,occ^bit(r));while(m)if(b_point(c,w,b,pop_lsb(m),n,q))return true;
 return false;
}
static bool white_draw_phase(const Context&c,const Position&p,const WhiteMoves&x){if(x.capture)return true;const auto&bb=BB();int w=p.sq[0],b=p.sq[1],r=p.sq[2],n=p.sq[3],q=p.sq[4];
 auto nonwin=[&](int w2,int r2,int n2){return safe_formation(w2,b,r2,n2)||(!black_capture_win(c,w2,b,r2,n2,q)&&b_draw(c,w2,b,r2,n2,q));};
 U occ0=bit(w)|bit(b)|bit(r)|bit(n)|bit(q),line=bb.between[r][b],block=line&occ0;U checks[3]={block==bit(w)?x.km&~line:0,x.nm&bb.knight[b],x.rm&bb.rook_attacks(b,occ0^bit(r))};if(block==bit(n))checks[1]|=x.nm&~line;U moves[3]={x.km,x.nm,x.rm};
 for(unsigned pass=0;pass<2;pass++)for(unsigned i=0;i<3;i++){U m=pass?moves[i]&~checks[i]:checks[i];while(m){int d=pop_lsb(m);if(nonwin(i==0?d:w,i==2?d:r,i==1?d:n))return true;}}
 U occ=bit(w)|bit(b)|bit(r)|bit(n)|bit(q);return !(x.km|x.rm|x.nm)&&!(bb.queen_attacks(q,occ)&bit(w));
}
static uint8_t eval(const void*raw,const Position*pp){const auto&c=*static_cast<const Context*>(raw);const Position&p=*pp;int w=p.sq[0],b=p.sq[1],r=p.sq[2],n=p.sq[3],q=p.sq[4];
 if(!p.white_to_move){if(black_capture_win(c,w,b,r,n,q))return WDL_WIN;if(b_point(c,w,b,r,n,q))return WDL_LOSS;return b_draw(c,w,b,r,n,q)?WDL_DRAW:WDL_WIN;}
 WhiteMoves x(c,p,true);if(white_win_phase(c,p,x))return WDL_WIN;return white_draw_phase(c,p,x)?WDL_DRAW:WDL_LOSS;
}
static bool init(void**out,const char*data_dir,const EndgameRegistry*reg){auto c=std::make_unique<Context>();c->reg=reg;c->rn=reg->find("KRNvK");c->qn=reg->find("KQvKN");c->qr=reg->find("KQvKR");if(!c->rn||!c->qn||!c->qr)return false;size_t bin_len=0;if(!load_table_file(data_dir,"KRNvKQ.syzbin",c->data,&bin_len)||bin_len<4)return false;const uint8_t*p=c->data.data(),*end=p+bin_len;if(std::memcmp(p,"KR13",4))return false;p+=4;if(!c->w.open(p,end)||!c->b.open(p,end)||p!=end)return false;*out=c.release();return true;}
static void destroy(void*p){delete static_cast<Context*>(p);}static size_t bytes(const void*p){return static_cast<const Context*>(p)->data.size();}
}}
namespace syz {const DecoderSpec* decoder_krnvkq(){static const DecoderSpec s={"KRNvKQ",WdlMode::UNBOUNDED,krnvkq_detail::init,krnvkq_detail::destroy,krnvkq_detail::eval,krnvkq_detail::bytes};return &s;}}

namespace syz {
// Exact for locally legal KRNvKQ White-to-move positions. These functions
// intentionally do not canonicalize material order; callers pass the same
// normalized position and context as decoder_krnvkq()->eval.
bool krnvkq_wtm_win(const void*raw,const Position&p){using namespace krnvkq_detail;const auto&c=*static_cast<const Context*>(raw);WhiteMoves x(c,p,true);return white_win_phase(c,p,x);}
bool krnvkq_wtm_draw_witness(const void*raw,const Position&p){using namespace krnvkq_detail;const auto&c=*static_cast<const Context*>(raw);WhiteMoves x(c,p,false);return white_draw_phase(c,p,x);}
bool krnvkq_wtm_nonloss(const void*raw,const Position&p){using namespace krnvkq_detail;const auto&c=*static_cast<const Context*>(raw);WhiteMoves x(c,p,false);return white_draw_phase(c,p,x)||white_win_phase(c,p,x);}
}

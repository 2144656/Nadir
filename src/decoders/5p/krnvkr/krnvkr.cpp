#include "../../../core/registry.hpp"
#include "../../../core/canonical.hpp"
#include "../../../core/lemmas.hpp"
#include "krnvkr_data.hpp"
namespace syz { namespace krnvkr {
using namespace krn_data;
struct Context{const EndgameRegistry* reg;};
struct Frame {int k,t;};
// King-pair quotient; residuals expanded under the stabilizer at packing time.
inline Frame frame(int a,int b){const auto&s=SYM();int x=a&7,y=a>>3,t=(x>=4)|((y>=4)<<1);x=x>=4?7-x:x;y=y>=4?7-y:y;int u=4|(t^((t&1)<<1));if(y>x||(y==x&&s.d8[u][b]<s.d8[t][b]))t=u;return {s.kp_lut[s.d8[t][a]][s.d8[t][b]],t};}
inline int transform(Frame f,int q){return SYM().d8[f.t][q];}
// Support projections of removed positives, expanded under king stabilizers.
// The gate is only a negative filter for proof invocation, never a WDL label.
template<bool Black> inline bool proof_gate(const Position&p,Frame f){
 int q=transform(f,p.sq[4]);
 if constexpr(Black) return bs_qd[bs_qi[f.k]]&bit(q);
 else return ws_qd[ws_qi[f.k]]&bit(q);
}
static inline bool gate3(const Position&p,Frame f,bool check){
 int r=transform(f,p.sq[2]),n=transform(f,p.sq[3]),q=transform(f,p.sq[4]);
 if(check){return (cs_nd[cs_ni[f.k]]&bit(n))&&(cs_qd[cs_qi[f.k]]&bit(q));}
 return (as_rd[as_ri[f.k]]&bit(r))&&(as_nd[as_ni[f.k]]&bit(n))&&(as_qd[as_qi[f.k]]&bit(q));
}
// Exact dictionary masks represented by one or two parallel rook lines.
inline uint64_t spread_file(uint64_t x){x=(x|(x<<28))&0x0000000f0000000fULL;x=(x|(x<<14))&0x0003000300030003ULL;return (x|(x<<7))&0x0101010101010101ULL;}
inline uint64_t line_mask(unsigned pattern,unsigned line,bool file){return file?spread_file(pattern)<<line:uint64_t(pattern)<<(8*line);}
template<bool Black> inline uint64_t dict_mask(unsigned i){
 constexpr unsigned a=Black?t1_line1:t0_line1,b=Black?t1_line2:t0_line2;
 if(i<a){unsigned v=(Black?t1_dict0:t0_dict0)[i];return line_mask(v&255,(v>>8)&7,v>>11);}
 i-=a;if(i<b){unsigned v=(Black?t1_dict1:t0_dict1)[i];bool f=v>>22;return line_mask(v&255,(v>>16)&7,f)|line_mask((v>>8)&255,(v>>19)&7,f);}
 return (Black?t1_dict2:t0_dict2)[i-b];
}
template<bool Black> inline uint64_t mask(int k,int g,int r){
 const auto*gp=Black?t1_gp:t0_gp;const auto*gb=Black?t1_gb:t0_gb;const auto*rb=Black?t1_rb:t0_rb;const auto*rm=Black?t1_rm:t0_rm;const auto*mi=Black?t1_mi:t0_mi;const auto*ids=Black?t1_ids:t0_ids;
 uint64_t m=gp[k],b=bit(g);if(!(m&b))return 0;unsigned i=gb[k]+popcount64(m&(b-1));
 m=rm[(Black?t1_dictgroup:t0_dictgroup)?mi[i]:i];b=bit(r);if(!(m&b))return 0;unsigned index=rb[i]+popcount64(m&(b-1));
 constexpr unsigned width=Black?t1_width:t0_width;
 unsigned offset=index*width; const uint8_t* src=ids+(offset>>3);
 unsigned code=(unsigned(src[0])|(unsigned(src[1])<<8)|(unsigned(src[2])<<16))>>(offset&7);
 return dict_mask<Black>(code&((1u<<width)-1));
}
inline bool white_loss(Frame f,int r,int n,int q){return mask<false>(f.k,transform(f,r),transform(f,n))&bit(transform(f,q));}
inline bool black_residual(Frame f,int r,int n,int q){return mask<true>(f.k,transform(f,n),transform(f,q))&bit(transform(f,r));}
inline bool white_capture_win(const Position&p){
 const auto&bb=BB();int a=p.sq[0],b=p.sq[1],r=p.sq[2],n=p.sq[3],q=p.sq[4];uint64_t occ=bit(a)|bit(b)|bit(r)|bit(n)|bit(q);
 if((bb.king[a]&bit(q))&&!(bb.king[b]&bit(q))){uint64_t att=bb.king[q]|bb.knight[n]|bb.rook_attacks(r,bit(q)|bit(r)|bit(n));if(lemmas::eval_bare_king_two_attackers_btm(b,att,bit(r))==WDL_LOSS)return true;}
 if(bb.rook_attacks(r,occ)&bit(q)){uint64_t att=bb.king[a]|bb.knight[n]|bb.rook_attacks(q,bit(a)|bit(q)|bit(n));if(lemmas::eval_bare_king_two_attackers_btm(b,att,bit(q))==WDL_LOSS)return true;}
 if(bb.knight[n]&bit(q)){uint64_t att=bb.king[a]|bb.knight[q]|bb.rook_attacks(r,bit(a)|bit(r)|bit(q));if(lemmas::eval_bare_king_two_attackers_btm(b,att,bit(r))==WDL_LOSS)return true;}
 return false;
}
inline uint8_t black_capture_child(const Context&ctx,const Position&p,int idx,int cap){Position c=p;c.white_to_move=true;c.sq[idx]=p.sq[cap];for(int j=cap+1;j<5;j++){c.sq[j-1]=c.sq[j];c.piece[j-1]=c.piece[j];}c.n_pieces=4;normalize_piece_order(c);return ctx.reg->eval_subposition(c);}
// King and rook capture legality: test post-capture attacks, including moving king transparency.
inline bool black_capture_legal(const Position&p,int idx,int cap,uint64_t occ){const auto&bb=BB();int a=p.sq[0],b=idx==1?p.sq[cap]:p.sq[1],r=p.sq[2],n=p.sq[3];uint64_t o=occ^bit(p.sq[idx]);return !(bb.king[a]&bit(b))&&(cap==2||!(bb.rook_attacks(r,o)&bit(b)))&&(cap==3||!(bb.knight[n]&bit(b)));}
inline bool black_capture_win(const Context&ctx,const Position&p,uint64_t occ){const auto&bb=BB();uint64_t targets=bit(p.sq[2])|bit(p.sq[3]);uint64_t m=bb.king[p.sq[1]]&targets;while(m){int q=pop_lsb(m),c=q==p.sq[2]?2:3;if(black_capture_legal(p,1,c,occ)&&black_capture_child(ctx,p,1,c)==WDL_LOSS)return true;}m=bb.rook_attacks(p.sq[4],occ)&targets;while(m){int q=pop_lsb(m),c=q==p.sq[2]?2:3;if(black_capture_legal(p,4,c,occ)&&black_capture_child(ctx,p,4,c)==WDL_LOSS)return true;}return false;}
// Checked-only universal capture certificate. Exact move masks, no quiet minimax recursion.
static bool black_loss_cert(const Context&ctx,const Position&p,uint64_t occ){
 const auto&bb=BB();int a=p.sq[0],b=p.sq[1],r=p.sq[2],n=p.sq[3],q=p.sq[4];uint64_t br=bit(r),bn=bit(n),bq=bit(q),bk=bit(b);
 bool nc=bb.knight[n]&bk,rc=bb.rook_attacks(r,occ)&bk;if(!nc&&!rc)return false;
 uint64_t king=bb.king[b]&~(bb.king[a]|bit(a)|bq|bb.knight[n]|bb.rook_attacks(r,occ^bk));
 // Removing a captured attacker cannot make its own square attacked by itself;
 // hence this mask also handles king captures (rook blockers retained).
 uint64_t quiet=king&~(br|bn);
 if(quiet && !( (bb.king[a]|bb.knight[n]|bb.rook_attacks(r,0))&bq))return false;
 Position c=p;c.white_to_move=true;
 while(quiet){c.sq[1]=pop_lsb(quiet);if(!white_capture_win(c))return false;}
 uint64_t caps=king&(br|bn);while(caps){int x=pop_lsb(caps);int z=x==r?2:3;if(black_capture_child(ctx,p,1,z)!=WDL_WIN)return false;}
 // A knight check cannot be blocked. A rook check can only be captured or interposed.
 uint64_t rm=bb.rook_attacks(q,occ)&~(bk|bit(a));
 if(nc)rm&=bn;
 if(rc)rm&=bb.between[r][b]|br;
 while(rm){int x=pop_lsb(rm);if(x==r||x==n){int z=x==r?2:3;if(!black_capture_legal(p,4,z,occ))continue;if(black_capture_child(ctx,p,4,z)!=WDL_WIN)return false;}
  else{c=p;c.white_to_move=true;c.sq[4]=x;if(!white_capture_win(c))return false;}}
 return true; // Includes checkmate; not stalemate because check is required.
}
template<int Depth> static bool black_deep(const Context&,const Position&,uint64_t);
static bool black_seed_cert(const Context&,const Position&,uint64_t);

template<int Depth> static bool white_check_win(const Context&ctx,const Position&p,uint64_t occ){
 const auto&bb=BB();int a=p.sq[0],b=p.sq[1],r=p.sq[2],n=p.sq[3],q=p.sq[4];
 uint64_t wr=bb.rook_attacks(r,occ)&~occ,kn=bb.knight[n]&~occ,km=bb.king[a]&~(occ|bb.king[b]),z;
 // Only check-giving moves can enter the computed loss region.
 Position c=p;c.white_to_move=false;
 uint64_t checkline=bb.rook_attacks(b,0),seg=bb.between[r][b];bool aligned=bb.is_orth(r,b);
 z=wr&checkline;while(z){int x=pop_lsb(z);uint64_t o=(occ^bit(r))|bit(x);if(bb.rook_attacks(q,o)&bit(a))continue;c.sq[2]=x;if(black_loss_cert(ctx,c,o))return true;if constexpr(Depth>=1){if(black_deep<1>(ctx,c,o))return true;}if constexpr(Depth>=2){if(black_deep<2>(ctx,c,o))return true;}if constexpr(Depth==3){if(((bb.rook_attacks(c.sq[2],o)|bb.knight[c.sq[3]])&bit(b))&&black_seed_cert(ctx,c,o))return true;}}
 c.sq[2]=r;
 z=kn;if(!(aligned&&(seg&bit(n))))z&=bb.knight[b];while(z){int x=pop_lsb(z);uint64_t o=(occ^bit(n))|bit(x);if(bb.rook_attacks(q,o)&bit(a))continue;c.sq[3]=x;if(black_loss_cert(ctx,c,o))return true;if constexpr(Depth>=1){if(black_deep<1>(ctx,c,o))return true;}if constexpr(Depth>=2){if(black_deep<2>(ctx,c,o))return true;}if constexpr(Depth==3){if(((bb.rook_attacks(c.sq[2],o)|bb.knight[c.sq[3]])&bit(b))&&black_seed_cert(ctx,c,o))return true;}}
 c.sq[3]=n;
 if(aligned&&(seg&bit(a))){z=km;while(z){int x=pop_lsb(z);uint64_t o=(occ^bit(a))|bit(x);if(bb.rook_attacks(q,o)&bit(x))continue;c.sq[0]=x;if(black_loss_cert(ctx,c,o))return true;if constexpr(Depth>=1){if(black_deep<1>(ctx,c,o))return true;}if constexpr(Depth>=2){if(black_deep<2>(ctx,c,o))return true;}if constexpr(Depth==3){if(((bb.rook_attacks(c.sq[2],o)|bb.knight[c.sq[3]])&bit(b))&&black_seed_cert(ctx,c,o))return true;}}}
 return false;
}
// Finite depth, no calls back to the residual reconstruction.
// Geometric specialization: use the same exact evasion masks as the base
// certificate, but allow a finite checking conversion after each quiet reply.
template<int Depth> static bool black_deep(const Context&ctx,const Position&p,uint64_t occ){
 const auto&bb=BB();int a=p.sq[0],b=p.sq[1],r=p.sq[2],n=p.sq[3],q=p.sq[4];uint64_t br=bit(r),bn=bit(n),bq=bit(q),bk=bit(b);
 bool nc=bb.knight[n]&bk,rc=bb.rook_attacks(r,occ)&bk;if(!nc&&!rc)return false;if constexpr(Depth==2){if(!gate3(p,frame(a,b),true))return false;}else if(!proof_gate<true>(p,frame(a,b)))return false;
 uint64_t king=bb.king[b]&~(bb.king[a]|bit(a)|bq|bb.knight[n]|bb.rook_attacks(r,occ^bk));
 Position c=p;c.white_to_move=true;
 uint64_t quiet=king&~(br|bn);
 while(quiet){int x=pop_lsb(quiet);c.sq[1]=x;uint64_t o=(occ^bk)|bit(x);if(!white_capture_win(c)&&!white_check_win<Depth-1>(ctx,c,o))return false;}
 uint64_t caps=king&(br|bn);while(caps){int x=pop_lsb(caps),z=x==r?2:3;if(black_capture_child(ctx,p,1,z)!=WDL_WIN)return false;}
 uint64_t rm=bb.rook_attacks(q,occ)&~(bk|bit(a));if(nc)rm&=bn;if(rc)rm&=bb.between[r][b]|br;
 c.sq[1]=b;
 while(rm){int x=pop_lsb(rm);if(x==r||x==n){int z=x==r?2:3;if(black_capture_legal(p,4,z,occ)&&black_capture_child(ctx,p,4,z)!=WDL_WIN)return false;}
  else{c.sq[4]=x;uint64_t o=(occ^bq)|bit(x);if(!white_capture_win(c)&&!white_check_win<Depth-1>(ctx,c,o))return false;}}
 return true;
}
static bool white_seed_win(const Context&ctx,const Position&p,Frame f,uint64_t occ){
 const auto&bb=BB();int a=p.sq[0],b=p.sq[1],r=p.sq[2],n=p.sq[3],q=p.sq[4];
 if(white_capture_win(p))return true;
 uint64_t wr=bb.rook_attacks(r,occ)&~occ,kn=bb.knight[n]&~occ,km=bb.king[a]&~(occ|bb.king[b]);
 int rr=transform(f,r),nn=transform(f,n),qq=transform(f,q);uint64_t lm=mask<true>(f.k,nn,qq);
 uint64_t z=0;if(lm){if(f.t==0){if(lm&wr)return true;}else{z=wr;while(z){int x=pop_lsb(z);if(lm&bit(transform(f,x)))return true;}}}
 z=kn;while(z){int x=pop_lsb(z);if(mask<true>(f.k,transform(f,x),qq)&bit(rr))return true;}
 z=km;while(z){int x=pop_lsb(z);if(black_residual(frame(x,b),r,n,q))return true;}
 return false;
}
static bool black_seed_cert(const Context&ctx,const Position&p,uint64_t occ){
 const auto&bb=BB();int a=p.sq[0],b=p.sq[1],r=p.sq[2],n=p.sq[3],q=p.sq[4];uint64_t br=bit(r),bn=bit(n),bq=bit(q),bk=bit(b);
 bool nc=bb.knight[n]&bk,rc=bb.rook_attacks(r,occ)&bk,check=nc||rc;Frame f=frame(a,b);
 if(check){int rr=transform(f,r),nn=transform(f,n),qq=transform(f,q);if(!(ds_rd[ds_ri[f.k]]&bit(rr))||!(ds_nd[ds_ni[f.k]]&bit(nn))||!(ds_qd[ds_qi[f.k]]&bit(qq)))return false;}
 else if(!gate3(p,f,false))return false;
 uint64_t king=bb.king[b]&~(bb.king[a]|bit(a)|bq|bb.knight[n]|bb.rook_attacks(r,occ^bk));
 uint64_t rm=bb.rook_attacks(q,occ)&~(bk|bit(a));if(nc)rm&=bn;if(rc)rm&=bb.between[r][b]|br;bool any=bool(king);
 Position c=p;c.white_to_move=true;
 uint64_t quiet=king&~(br|bn);
 while(quiet){int x=pop_lsb(quiet);c.sq[1]=x;uint64_t o=(occ^bk)|bit(x);if(!white_seed_win(ctx,c,frame(c.sq[0],c.sq[1]),o)&&!white_check_win<2>(ctx,c,o))return false;}
 uint64_t caps=king&(br|bn);while(caps){int x=pop_lsb(caps),z=x==r?2:3;if(black_capture_child(ctx,p,1,z)!=WDL_WIN)return false;}
 c.sq[1]=b;
 while(rm){int x=pop_lsb(rm);if(x==r||x==n){int z=x==r?2:3;if(black_capture_legal(p,4,z,occ)){any=true;if(black_capture_child(ctx,p,4,z)!=WDL_WIN)return false;}}
 else{c.sq[4]=x;uint64_t o=(occ^bq)|bit(x);if(bb.rook_attacks(r,o)&bk)continue;any=true;if(!white_seed_win(ctx,c,frame(c.sq[0],c.sq[1]),o)&&!white_check_win<2>(ctx,c,o))return false;}}
 return any||check;
}
static bool white_cert(const Context&ctx,const Position&p,uint64_t occ){
 const auto&bb=BB();int a=p.sq[0],b=p.sq[1],r=p.sq[2],n=p.sq[3],q=p.sq[4];uint64_t ba=bit(a),bq=bit(q);
 if(!(bb.rook_attacks(q,occ)&ba)||!proof_gate<false>(p,frame(a,b)))return false;
 // Any legal capture of BR refutes a White loss (a bare king cannot win).
 if((bb.rook_attacks(r,occ)|bb.knight[n]|(bb.king[a]&~bb.king[b]))&bq)return false;
 // King moves cannot leave its old square blocking the checking ray.
 uint64_t km=bb.king[a]&~(occ|bb.king[b]|bb.rook_attacks(q,occ^ba));
 if(km&&!((bb.king[b]|bb.rook_attacks(q,0))&(bit(r)|bit(n))))return false;
 Position c=p;c.white_to_move=false;
 while(km){int x=pop_lsb(km);c.sq[0]=x;if(!black_capture_win(ctx,c,(occ^ba)|bit(x)))return false;}
 c.sq[0]=a;
 // A nonking evasion must interpose on the open segment. All such
 // pseudo-legal interpositions are legal: there is no second enemy slider.
 uint64_t seg=bb.between[q][a];uint64_t z=bb.rook_attacks(r,occ)&seg;
 while(z){int x=pop_lsb(z);c.sq[2]=x;if(!black_capture_win(ctx,c,(occ^bit(r))|bit(x)))return false;}
 c.sq[2]=r;z=bb.knight[n]&seg;
 while(z){int x=pop_lsb(z);c.sq[3]=x;if(!black_capture_win(ctx,c,(occ^bit(n))|bit(x)))return false;}
 return true; // A checked position without evasions is mate.
}
static bool black_check_win(const Context&ctx,const Position&p,uint64_t occ){
 const auto&bb=BB();int a=p.sq[0],b=p.sq[1],r=p.sq[2],n=p.sq[3],q=p.sq[4];
 Position c=p;c.white_to_move=true;
 uint64_t z=bb.rook_attacks(q,occ)&~occ&bb.rook_attacks(a,0);
 while(z){int x=pop_lsb(z);uint64_t o=(occ^bit(q))|bit(x);if((bb.rook_attacks(r,o)|bb.knight[n])&bit(b))continue;c.sq[4]=x;if(white_cert(ctx,c,o))return true;}
 c.sq[4]=q;
 if(bb.is_orth(q,a)&&(bb.between[q][a]&bit(b))){z=bb.king[b]&~(occ|bb.king[a]|bb.knight[n]);while(z){int x=pop_lsb(z);uint64_t o=(occ^bit(b))|bit(x);if(bb.rook_attacks(r,o)&bit(x))continue;c.sq[1]=x;if(white_cert(ctx,c,o))return true;}}
 return false;
}
// Exact pseudo-legal quiet preimages of stored losses: illegal child cells are zero.
// Certificate children require explicit king safety because they are computed, not stored.
static bool white_win(const Context&ctx,const Position&p,Frame f,uint64_t occ){
 const auto&bb=BB();int a=p.sq[0],b=p.sq[1],r=p.sq[2],n=p.sq[3],q=p.sq[4];
 if(white_seed_win(ctx,p,f,occ))return true;
 uint64_t wr=bb.rook_attacks(r,occ)&~occ,kn=bb.knight[n]&~occ,km=bb.king[a]&~(occ|bb.king[b]),z;
 int rr=transform(f,r),nn=transform(f,n),qq=transform(f,q);
 if(white_check_win<3>(ctx,p,occ))return true;
 Position c=p;c.white_to_move=false;
 const uint64_t uq=as_qd[as_qi[f.k]],un=as_nd[as_ni[f.k]],ur=as_rd[as_ri[f.k]];
 if(uq&bit(qq)){
  if(un&bit(nn)){z=wr;while(z){int x=pop_lsb(z);if(!(ur&bit(transform(f,x))))continue;c.sq[2]=x;uint64_t o=(occ^bit(r))|bit(x);if(!(bb.rook_attacks(q,o)&bit(a))&&black_seed_cert(ctx,c,o))return true;}}
  c.sq[2]=r;
  if(ur&bit(rr)){z=kn;while(z){int x=pop_lsb(z);if(!(un&bit(transform(f,x))))continue;c.sq[3]=x;uint64_t o=(occ^bit(n))|bit(x);if(!(bb.rook_attacks(q,o)&bit(a))&&black_seed_cert(ctx,c,o))return true;}}
 }
 c.sq[2]=r;c.sq[3]=n;z=km;while(z){int x=pop_lsb(z);c.sq[0]=x;Frame g=frame(x,b);if(!gate3(c,g,false))continue;uint64_t o=(occ^bit(a))|bit(x);if(!(bb.rook_attacks(q,o)&bit(x))&&black_seed_cert(ctx,c,o))return true;}
 return false;
}
static bool black_win(const Context&ctx,const Position&p,Frame f,uint64_t occ){const auto&bb=BB();int a=p.sq[0],b=p.sq[1],r=p.sq[2],n=p.sq[3],q=p.sq[4];if(black_capture_win(ctx,p,occ))return true;uint64_t lm=mask<false>(f.k,transform(f,r),transform(f,n));if(lm){uint64_t z=bb.rook_attacks(q,occ)&~occ;while(z)if(lm&bit(transform(f,pop_lsb(z))))return true;}uint64_t z=bb.king[b]&~(occ|bb.king[a]);while(z){int x=pop_lsb(z);if(white_loss(frame(a,x),r,n,q))return true;}return black_check_win(ctx,p,occ);}
static uint8_t eval(const void*raw,const Position*p){const auto&ctx=*static_cast<const Context*>(raw);int a=p->sq[0],b=p->sq[1],r=p->sq[2],n=p->sq[3],q=p->sq[4];uint64_t occ=bit(a)|bit(b)|bit(r)|bit(n)|bit(q);Frame f=frame(a,b);if(p->white_to_move){if(white_loss(f,r,n,q)||white_cert(ctx,*p,occ))return WDL_LOSS;return white_win(ctx,*p,f,occ)?WDL_WIN:WDL_DRAW;}if(black_residual(f,r,n,q)||black_loss_cert(ctx,*p,occ)||black_deep<1>(ctx,*p,occ)||black_deep<2>(ctx,*p,occ)||black_seed_cert(ctx,*p,occ))return WDL_LOSS;return black_win(ctx,*p,f,occ)?WDL_WIN:WDL_DRAW;}
static bool init(void**p,const char*,const EndgameRegistry*r){*p=new Context{r};return true;}static void destroy(void*p){delete static_cast<Context*>(p);}
}}
namespace syz {const DecoderSpec* decoder_krnvkr(){static const DecoderSpec s={"KRNvKR",WdlMode::UNBOUNDED,krnvkr::init,krnvkr::destroy,krnvkr::eval,nullptr};return &s;}}

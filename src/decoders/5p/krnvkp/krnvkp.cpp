#include "krnvkp_geom.hpp"
#include "krnvkp_data.hpp"
#include "krnvkp_dominance.hpp"
#include "krnvkp_qgate.hpp"
#include "../../../core/registry.hpp"
#include "../../../core/lemmas.hpp"
#include <cstdint>
namespace syz {bool krnvkq_wtm_win(const void*,const Position&);bool krnvkq_wtm_nonloss(const void*,const Position&);bool krnvkq_wtm_draw_witness(const void*,const Position&);}
namespace syz::krnvkp_detail {
using U=uint64_t;
struct Hit {U labels=0,gate=0;};
// Exact cared XOR of a shared column mask and a union of positive rectangles.
// The optional gate is only a necessary support for the finite safety proof.
struct Plane {
 const U* pres;const uint16_t*pre;const uint32_t*off;const uint8_t*length,*blob;const uint32_t*halves,*pairs;unsigned threshold;bool flip;
 uint32_t half(unsigned id)const{if(flip){uint32_t x=halves[id&32767];if(id&32768)return ((x&0xff)<<24)|((x&0xff00)<<8)|((x&0xff0000)>>8)|(x>>24);return x;}return halves[id];}
 U mask(unsigned id)const{uint32_t z=pairs[id];return U(half(z&65535))|(U(half(z>>16))<<32);}
 unsigned read(const uint8_t*&p)const{unsigned v=*p++;return v<threshold?v:threshold+((v-threshold)<<8)+unsigned(*p++);}
 static unsigned u16(const uint8_t*p){return unsigned(p[0])|(unsigned(p[1])<<8);}
 static U spread8(unsigned x){U z=x;z=(z|(z<<28))&0x0000000f0000000fULL;z=(z|(z<<14))&0x0003000300030003ULL;return (z|(z<<7))&0x0101010101010101ULL;}
 static U expand(unsigned v,bool product){if(product)return spread8(v>>8)*(v&255);U z=v;z=(z|(z<<24))&0x000000ff000000ffULL;z=(z|(z<<12))&0x000f000f000f000fULL;z=(z|(z<<2))&0x0033003300330033ULL;z=(z|(z<<1))&0x0055005500550055ULL;z|=z<<1;return z|(z<<8);}
 static bool gate_has(unsigned v,bool product,unsigned c){return product?((v&(1u<<(c&7)))&&(v&(256u<<(c>>3)))):!!(v&(1u<<((c>>4)*4+((c&7)>>1))));}
 static unsigned count(U x){x=x-((x>>1)&0x5555555555555555ULL);x=(x&0x3333333333333333ULL)+((x>>2)&0x3333333333333333ULL);x=(x+(x>>4))&0x0f0f0f0f0f0f0f0fULL;return unsigned((x*0x0101010101010101ULL)>>56);}
 const uint8_t* group(unsigned g)const{U bits=pres[g>>6],b=bit(g&63);if(!(bits&b))return nullptr;unsigned i=pre[g>>6]+count(bits&(b-1));U x=load_u64_le(length+(i&~7u))&(bit(8*(i&7))-1);x=(x&0x00ff00ff00ff00ffULL)+((x>>8)&0x00ff00ff00ff00ffULL);x=(x&0x0000ffff0000ffffULL)+((x>>16)&0x0000ffff0000ffffULL);return blob+off[i>>3]+uint32_t(x)+uint32_t(x>>32);}
 template<bool WithGate=true> Hit get(unsigned g,unsigned c,U targets=~U(0))const{
  auto*p=group(g);if(!p)return {};unsigned tag=*p++;U base=(tag&128)?mask(read(p)):0,gate=0;
  if(tag&64){if constexpr(gate_mode==0){unsigned x=read(p),y=read(p);if constexpr(WithGate)if(mask(x)&bit(c))gate=mask(y);}
   else {if constexpr(WithGate){unsigned a=u16(p);if(gate_has(a,tag&32,c))gate=expand(u16(p+2),tag&32);}p+=4;}}
  U patch=0;unsigned n=tag&31;for(unsigned i=0;i<n;i++){unsigned x=read(p),y=read(p);if(mask(x)&bit(c)){patch|=mask(y);if((patch&targets)==targets)break;}}
  return {(base^patch)&targets,gate&targets};
 }
};
static Plane NW{};
static Plane LS{};
struct Context{const EndgameRegistry*reg;const EndgameRegistry::Entry*q,*n;};
static bool init(void**out,const char*data_dir,const EndgameRegistry*reg){auto*q=reg->find("KRNvKQ"),*n=reg->find("KRNvKN");if(!q||!n||!reg->find("KRNvK")||!load_syzbin(data_dir))return false;NW=Plane{nw_pres,nw_pre,nw_off,nw_length,nw_blob,nw_halves,nw_pairs,nw_threshold,nw_flip};LS=Plane{loss_pres,loss_pre,loss_off,loss_length,loss_blob,loss_halves,loss_pairs,loss_threshold,loss_flip};*out=new Context{reg,q,n};return true;}
static size_t ext_bytes(const void*){return loaded_bytes();}
static void destroy(void*ctx){delete static_cast<Context*>(ctx);}
static unsigned pi(int p){return ((p>>3)-1)*4+(p&7);}
template<bool Gate=true> static Hit nonwin(int p,int w,int r,int n,U targets=~U(0)){return NW.get<Gate>((pi(p)*64+r)*64+n,w,targets);}
static U loss(int p,int w,int r,int n,U targets){return p>=16?0:LS.get<false>((pi(p)*64+w)*64+n,r,targets).labels;}
static Position captured(const Position&s,int idx,int cap,int to){Position q=s;q.white_to_move=true;q.ep_sq=NO_EP;q.sq[idx]=uint8_t(to);for(int i=cap+1;i<q.n_pieces;i++){q.sq[i-1]=q.sq[i];q.piece[i-1]=q.piece[i];}--q.n_pieces;return q;}
// Exhaustive promotion comparison: Q is optimal except N draws (3246 moves)
// and two R wins. The gate is a necessary projection, not an outcome label.
// Exact White-to-move value after Black's best promotion when need_draw;
// otherwise only loss vs nonloss is significant (Black already has a draw).
// Q on the promotion square can be removed immediately by a legal White
// capture. After removal, the only Black attacker is the king. The lower
// KRNvK result therefore gives an exact sufficient certificate of White win.
static bool rn_win_after_capture(int w,int b,int r,int n){const auto&bb=BB();U rb=bit(r),o=bit(w)|rb|bit(n);return lemmas::eval_bare_king_two_attackers_btm(b,bb.king[w]|bb.rook_attacks(r,o)|bb.knight[n],rb)==WDL_LOSS;}
struct QueenCapture {bool legal=false,win=false;};
static QueenCapture queen_capture(const Position&q,int to,bool need_win){const auto&bb=BB();int w=q.sq[0],b=q.sq[1],r=q.sq[2],n=q.sq[3];U t=bit(to),o=bit(w)|bit(b)|bit(r)|bit(n)|t;bool kcap=(bb.king[w]&t)&&!(bb.king[b]&t),rcap=bb.rook_attacks(r,o)&t,ncap=bb.knight[n]&t;return {kcap||rcap||ncap,need_win&&((kcap&&rn_win_after_capture(to,b,r,n))||(rcap&&rn_win_after_capture(w,b,to,n))||(ncap&&rn_win_after_capture(w,b,r,to))) };}
// Exhaustive support of quiet-queen promotion wins not obtained by an
// immediate winning capture of the new queen. Intersection of three exact
// triplet projections is a necessary, but not sufficient, outcome test.
static bool qwin_gate(int to,int w,int r,int n,int b){return (qwin_w[to*64+w]&qwin_r[to*64+r]&qwin_n[to*64+n]&bit(b))!=0;}
static bool qloss_gate(int to,int w,int r,int n,int b){return (qloss_w[to*64+w]&qloss_r[to*64+r]&qloss_n[to*64+n]&bit(b))!=0;}
static uint8_t promotion(const Context&c,const Position&s,Position q,int to,bool cr,bool cn,bool need_draw){
 q.piece[q.n_pieces-1]=make_piece(BLACK,PT_QUEEN);uint8_t v=WDL_ABSTAIN;
 if(!cr&&!cn){auto h=queen_capture(q,to,need_draw);if(!need_draw&&h.legal)return WDL_DRAW;if(h.win)v=WDL_WIN;else {bool canlose=!h.legal&&qloss_gate(to,q.sq[0],q.sq[2],q.sq[3],q.sq[1]);if(!need_draw&&!canlose)return WDL_DRAW;bool canwin=qwin_gate(to,q.sq[0],q.sq[2],q.sq[3],q.sq[1]);if(!canwin&&!canlose)v=WDL_DRAW;else if(!canwin)v=krnvkq_wtm_draw_witness(c.q->ctx,q)?WDL_DRAW:WDL_LOSS;else if(!canlose)v=krnvkq_wtm_win(c.q->ctx,q)?WDL_WIN:WDL_DRAW;}}
 if(v==WDL_ABSTAIN){if(cr||cn)v=c.reg->eval_subposition(q);else if(!need_draw){return krnvkq_wtm_nonloss(c.q->ctx,q)?WDL_DRAW:WDL_LOSS;}else v=EndgameRegistry::eval_direct(*c.q,q);}
 if(v==WDL_LOSS||cr)return v;
 int w=s.sq[0],b=s.sq[1];
 if(v==WDL_DRAW){if(cn&&to==2&&w==56&&b==50&&s.sq[2]==35){unsigned key=unsigned(((((s.sq[4]-8)*64+w)*64+s.sq[2])*64+s.sq[3])*64+b)|(unsigned(to)<<26);if(key==promotion_rook_keys[0]||key==promotion_rook_keys[1])return WDL_LOSS;}return v;}
 if(need_draw&&(promotion_knight_gate[to*64+w]&bit(b))&&(!cn||(BB().knight[to]&bit(w)))){q.piece[q.n_pieces-1]=make_piece(BLACK,PT_KNIGHT);uint8_t k=cn?c.reg->eval_subposition(q):EndgameRegistry::eval_direct(*c.n,q);if(k<v)return k;}
 return v;
}
// Black nonloss threshold for a quiet promotion. The queen's loss/draw
// distinction is immaterial to the two-ply draw proof, so only the WTM
// win preimage of the KRNvKQ dependency is decoded.
static bool quiet_promotion_nonloss(const Context&c,const Position&s,Position q,int to,bool known_qwin){q.piece[q.n_pieces-1]=make_piece(BLACK,PT_QUEEN);if(!known_qwin&&!krnvkq_wtm_win(c.q->ctx,q))return true;int w=s.sq[0],b=s.sq[1];if(!(promotion_knight_gate[to*64+w]&bit(b)))return false;q.piece[q.n_pieces-1]=make_piece(BLACK,PT_KNIGHT);return EndgameRegistry::eval_direct(*c.n,q)<=WDL_DRAW;}
struct BlackGeom {
 U wb,rb,nb,pb,bk,occ,att,km,quiet,targets;
 BlackGeom(int w,int b,int r,int n,int p){const auto&bb=BB();wb=bit(w);rb=bit(r);nb=bit(n);pb=bit(p);bk=bit(b);occ=wb|rb|nb|pb|bk;att=bb.king[w]|bb.knight[n]|bb.rook_attacks(r,occ^bk);km=bb.king[b]&~(att|pb);quiet=km&~(rb|nb);targets=bb.pawn_att[BLACK][p]&(rb|nb);if(!(occ&bit(p-8))){targets|=bit(p-8);if(p>=48&&!(occ&bit(p-16)))targets|=bit(p-16);}}
 bool pawn_legal(int r,int n,int to,bool cr,bool cn)const{const auto&bb=BB();U o=(occ^pb)|bit(to);return (cn||!(bb.knight[n]&bk))&&(cr||!(bb.rook_attacks(r,o)&bk));}
};
// Finite Black nonloss witness at a rank-2 BTM child. No same-class recursion:
// only quiet moves to stored exact nonwins, conversion, or terminal stalemate.
// Four-valued boundary: 0 refutes the certificate, 1 proves Black
// nonloss, 2 defers the quiet promotion, 3 defers a known queen win
// with a possible knight underpromotion. Every other conversion is
// into at most four pieces and is cheap. A queen capture win rules out the
// quiet promotion too unless the independently exact underpromotion gate hits.
static unsigned rank2_boundary_cheap(const Context&c,const Position&s){int w=s.sq[0],b=s.sq[1],r=s.sq[2],n=s.sq[3],p=s.sq[4];BlackGeom g(w,b,r,n,p);bool legal=g.km!=0;unsigned deferred=0;
 if(g.quiet&&(nonwin<false>(p,w,r,n,g.quiet).labels||loss(p,w,r,n,g.quiet)))return 1;
 U caps=g.km&(g.rb|g.nb);while(caps){int to=pop_lsb(caps);Position q=captured(s,1,to==r?2:3,to);if(c.reg->eval_subposition(q)<=WDL_DRAW)return 1;}
 U targets=g.targets;while(targets){int to=pop_lsb(targets);bool cr=to==r,cn=to==n;if(!g.pawn_legal(r,n,to,cr,cn))continue;legal=true;Position q=s;q.white_to_move=true;q.ep_sq=NO_EP;q.sq[4]=uint8_t(to);if(cr||cn){q=captured(s,4,cr?2:3,to);if(promotion(c,s,q,to,cr,cn,true)<=WDL_DRAW)return 1;continue;}
 auto cap=queen_capture(q,to,true);if(cap.win){if(!(promotion_knight_gate[to*64+w]&bit(b)))continue;deferred=3;}else {if(!qwin_gate(to,w,r,n,b))return 1;deferred=2;}}
 if(deferred)return deferred;return !legal&&!(g.att&g.bk)?1:0;
}
// White only faces leaper checks from the pawn; no line pin can be exposed.
// All legal White moves are partitioned into pawn captures, checking quiets,
// then nonchecking quiets. Checking quiets first are just an early-refutation order.
static bool rank2_proof(const Context&c,const Position&s){const auto&bb=BB();int w=s.sq[0],b=s.sq[1],r=s.sq[2],n=s.sq[3],p=s.sq[4];U wb=bit(w),rb=bit(r),nb=bit(n),pb=bit(p),bk=bit(b),o=wb|rb|nb|pb|bk,pa=bb.pawn_att[BLACK][p];bool check=pa&wb;U km=bb.king[w]&~(bb.king[b]|rb|nb|bk|pa),rm=bb.rook_attacks(r,o)&~(wb|nb|bk),nm=bb.knight[n]&~(wb|rb|bk);if(check){rm&=pb;nm&=pb;}
 U moves[3]={km,rm,nm};int idx[3]={0,2,3};bool any=false;
 for(int i=0;i<3;i++)if(moves[i]&pb){moves[i]^=pb;any=true;if(rn_win_after_capture(i==0?p:w,b,i==1?p:r,i==2?p:n))return false;}
 // Because WTM is locally legal, a rook-line check uncovered by moving W/N
 // occurs exactly when that piece was the only blocker between R and B.
 U line=bb.between[r][b];U blockers=line&o;U checks[3]={blockers==wb?moves[0]&~line:0,moves[1]&bb.rook_attacks(b,o^rb),moves[2]&bb.knight[b]};if(blockers==nb)checks[2]|=moves[2]&~line;
 U deferred[3]={},known_qwin[3]={};
 for(int pass=0;pass<2;pass++)for(int i=0;i<3;i++){U m=pass?(moves[i]&~checks[i]):checks[i];while(m){any=true;int to=pop_lsb(m);Position q=s;q.white_to_move=false;q.sq[idx[i]]=uint8_t(to);unsigned z=rank2_boundary_cheap(c,q);if(!z)return false;if(z>=2){deferred[i]|=bit(to);if(z==3)known_qwin[i]|=bit(to);}}}
 // No repeated king preimage or capture scan: only the single unresolved
 // quiet promotion of each child is probed, after all cheap refutations.
 for(int i=0;i<3;i++)while(deferred[i]){Position q=s;q.white_to_move=false;int to=pop_lsb(deferred[i]);q.sq[idx[i]]=uint8_t(to);Position ch=q;ch.white_to_move=true;ch.ep_sq=NO_EP;ch.sq[4]=uint8_t(p-8);if(!quiet_promotion_nonloss(c,q,ch,p-8,!!(known_qwin[i]&bit(to))))return false;}
 return any||!check;
}
static uint8_t white(const Context&c,const Position&s){int w=s.sq[0],b=s.sq[1],r=s.sq[2],n=s.sq[3],p=s.sq[4];U t=bit(b);
 if(loss(p,w,r,n,t))return WDL_LOSS;auto v=nonwin(p,w,r,n,t);if(v.labels)return WDL_DRAW;
 if constexpr(gate_mode!=0)if(v.gate&&rank2_proof(c,s))return WDL_DRAW;
 if(capture_refutation(s,[&](const Position&q){return c.reg->eval_subposition(q);}))return WDL_DRAW;return WDL_WIN;
}
static uint8_t black(const Context&c,const Position&s){const auto&bb=BB();int w=s.sq[0],b=s.sq[1],r=s.sq[2],n=s.sq[3],p=s.sq[4];BlackGeom g(w,b,r,n,p);bool legal=g.km!=0;uint8_t best=WDL_LOSS;U candidates=0;
 if(g.quiet){if(loss(p,w,r,n,g.quiet))return WDL_WIN;auto v=nonwin(p,w,r,n,g.quiet);if(v.labels)best=WDL_DRAW;candidates=v.gate;}
 U caps=g.km&(g.rb|g.nb);while(caps){int to=pop_lsb(caps);Position q=captured(s,1,to==r?2:3,to);uint8_t v=2-c.reg->eval_subposition(q);if(v==WDL_WIN)return v;if(v>best)best=v;}
 U targets=g.targets;while(targets){int to=pop_lsb(targets);bool cr=to==r,cn=to==n;if(!g.pawn_legal(r,n,to,cr,cn))continue;legal=true;Position q=s;q.white_to_move=true;q.ep_sq=NO_EP;q.sq[4]=uint8_t(to);if(cr||cn)q=captured(s,4,cr?2:3,to);uint8_t v;
  if(to<8)v=2-promotion(c,s,q,to,cr,cn,best==WDL_LOSS);
  else if(cr||cn)v=2-c.reg->eval_subposition(q);
  else if(best==WDL_DRAW)v=loss(to,w,r,n,bit(b))?WDL_WIN:WDL_LOSS;
  else v=2-white(c,q);
  if(v==WDL_WIN)return v;if(v>best)best=v;
 }
 if(best==WDL_LOSS){if constexpr(gate_mode!=0){while(candidates){Position q=s;q.white_to_move=true;q.ep_sq=NO_EP;q.sq[1]=uint8_t(pop_lsb(candidates));if(rank2_proof(c,q))return WDL_DRAW;}}
  if(p>=16&&(bb.pawn_att[BLACK][p]&g.wb)){U x=g.quiet;if(!(bb.pawn_att[BLACK][p]&(g.rb|g.nb)))x&=bb.king[r]|bb.king[n];while(x){Position q=s;q.white_to_move=true;q.ep_sq=NO_EP;q.sq[1]=uint8_t(pop_lsb(x));if(capture_refutation(q,[&](const Position&v){return c.reg->eval_subposition(v);}))return WDL_DRAW;}}
 }
 if(!legal)return (g.att&g.bk)?WDL_LOSS:WDL_DRAW;return best;
}
static uint8_t eval(const void*ctx,const Position*pos){Position s=*pos;if((s.sq[4]&7)>=4)for(int i=0;i<5;i++)s.sq[i]^=7;auto&c=*static_cast<const Context*>(ctx);return s.white_to_move?white(c,s):black(c,s);}
}
namespace syz {const DecoderSpec* decoder_krnvkp(){static const DecoderSpec spec{"KRNvKP",WdlMode::UNBOUNDED,krnvkp_detail::init,krnvkp_detail::destroy,krnvkp_detail::eval,krnvkp_detail::ext_bytes};return &spec;}}

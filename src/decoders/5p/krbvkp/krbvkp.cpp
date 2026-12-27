#include "../../../core/registry.hpp"
#include "../../../core/lookahead.hpp"
#include "../../../core/lemmas.hpp"
#include "../../../core/table_blob.hpp"
#include "win2_gate.hpp"
#include "promotion_rare.hpp"
#include <algorithm>
#include <cstring>
namespace syz { namespace krbvkp {
struct Ctx {std::vector<uint8_t> blob;const EndgameRegistry* reg;const uint8_t* data;size_t data_size;uint32_t off[21];uint8_t width[14];uint32_t poff[16];const uint8_t* leaf[2][4];const EndgameRegistry::Entry *pq,*pn,*rp,*bp;};
static uint32_t u32(const uint8_t* p){return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);}
static uint16_t u16(const uint8_t* p){return uint16_t(p[0])|(uint16_t(p[1])<<8);}
static uint64_t u64(const uint8_t* p){return uint64_t(u32(p))|(uint64_t(u32(p+4))<<32);}
static constexpr unsigned widths[14]={10,13,13,13,13,11,10,13,13,13,12,12,10,9};
static bool init(void** out,const char* data_dir,const EndgameRegistry* reg){
 auto*c=new Ctx{};c->reg=reg;if(!load_table_file(data_dir,"KRBvKP.syzbin",c->blob,&c->data_size)||c->data_size<100){delete c;return false;}c->data=c->blob.data();
 for(int i=0;i<21;i++)c->off[i]=u32(c->data+4*i);
 for(int i=0;i<14;i++){c->width[i]=c->data[84+i];if(c->width[i]!=widths[i]){delete c;return false;}}
 if(c->off[0]!=100||c->off[20]+76>c->data_size||!std::is_sorted(c->off,c->off+21)||c->off[17]-c->off[16]!=2998||c->off[17]!=c->off[20]){delete c;return false;}
 const auto*pd=c->data+c->off[20];static constexpr uint8_t pw[]={8,10,10,8,8,10,10,8,9,9,9,8};
 for(int i=0;i<16;i++)c->poff[i]=u32(pd+4*i);
 if(c->poff[0]!=c->off[20]+76||c->poff[15]!=c->data_size||!std::is_sorted(c->poff,c->poff+16)||memcmp(pd+64,pw,12)){delete c;return false;}
 for(unsigned t=0;t<2;t++){const auto*d=c->data+c->off[8*t];for(unsigned j=0;j<4;j++)c->leaf[t][j]=d+u32(d+4*j);}
 c->pq=reg->find("KRBvKQ");c->pn=reg->find("KRBvKN");c->rp=reg->find("KRvKP");c->bp=reg->find("KBvKP");
 if(!c->pq||!c->pn||!c->rp||!c->bp){delete c;return false;}
 *out=c;return true;
}
static void destroy(void* x){delete static_cast<Ctx*>(x);}
static size_t ext_bytes(const void* x){return static_cast<const Ctx*>(x)->data_size;}
static unsigned row(int p,int a,int r,int b){return ((((p>>3)-1)*4+(p&3))*64+a)*4096+r*64+b;}
// Row templates are ternary: bits outside the legal, non-capture-win domain
// need not agree with the original WTM nonwin mask. Checked rows are separate.
// Fixed packed widths are checked at initialization. Constant multipliers and
// fully unrolled levels avoid variable-width dependent lookups on the hot path.
template<unsigned T,unsigned L> static inline unsigned id(const Ctx& c,unsigned i){const uint8_t*d=c.data+c.off[8*T+L+1];constexpr unsigned w=widths[7*T+L];unsigned q=i*w;return (u32(d+(q>>3))>>(q&7))&((1u<<w)-1);}
template<unsigned T> static uint64_t mask(const Ctx& c,unsigned idx){
 unsigned n=id<T,6>(c,idx>>12);
 n=id<T,5>(c,4*n+((idx>>10)&3));n=id<T,4>(c,4*n+((idx>>8)&3));n=id<T,3>(c,4*n+((idx>>6)&3));
 n=id<T,2>(c,4*n+((idx>>4)&3));n=id<T,1>(c,4*n+((idx>>2)&3));n=id<T,0>(c,4*n+(idx&3));
 const auto*const* d=c.leaf[T];
 if constexpr(T==0){unsigned x=u32(d[0]+3*n);return uint64_t(u16(d[1]+2*(x&255)))|(uint64_t(u16(d[2]+2*((x>>8)&255)))<<16)|(uint64_t(u32(d[3]+4*((x>>16)&31)))<<32);}
 else{unsigned x=u32(d[0]+4*n);return uint64_t(u32(d[1]+4*(x&1023)))|(uint64_t(u16(d[2]+2*((x>>10)&1023)))<<32)|(uint64_t(u16(d[3]+2*((x>>20)&1023)))<<48);}
}
// Relabel coordinates by a cyclic file shift to put the pawn on file b.
// This is only a storage coordinate change, not a chess symmetry.
static unsigned shift_sq(unsigned s,unsigned shift){return (s&56)|((s-shift)&7);}
static uint64_t rotate_files(uint64_t x,unsigned sh){if(!sh)return x;uint64_t lo=FILE_A_BB*((1u<<sh)-1);return ((x&~lo)>>sh)|((x&lo)<<(8-sh));}
static uint64_t near2(int p);
static uint64_t raw_mask(const Ctx&c,int p,int a,int r,int b,uint64_t cand){
 unsigned sh=((p&7)+7)&7;unsigned i=(((p>>3)-1)*4+(p&3))*262144+shift_sq(a,sh)*4096+shift_sq(b,sh)*64+shift_sq(r,sh);
 uint64_t nz=near2(p),res=0;
 if(cand&nz)res|=rotate_files(mask<0>(c,i),(8-sh)&7)&nz;
 if(cand&~nz)res|=rotate_files(mask<1>(c,i),(8-sh)&7)&~nz;
 return res&cand;
}
// Only unchecked rank-2 loss labels remain. Checked WTM is solved by evasions.
static unsigned loss_suffix(const uint8_t*d,unsigned i){unsigned q=18*i;return (u32(d+514+(q>>3))>>(q&7))&0x3ffff;}
static unsigned loss_lb(const uint8_t*d,unsigned lo,unsigned hi,unsigned key){while(lo<hi){unsigned m=(lo+hi)/2;if(loss_suffix(d,m)<key)lo=m+1;else hi=m;}return lo;}
static bool loss(const Ctx&c,unsigned key){unsigned g=key>>18;if(g>=256)return false;
 const uint8_t*d=c.data+c.off[16];unsigned lo=u16(d+2*g),hi=u16(d+2*(g+1)),target=key&0x3ffff;if(lo==hi)return false;lo=loss_lb(d,lo,hi,target);return lo<hi&&loss_suffix(d,lo)==target;
}
static uint64_t near2(int p){uint64_t v=BB().king[p]|bit(p);v|=((v&~FILE_A_BB)>>1)|((v&~FILE_H_BB)<<1);return v|(v<<8)|(v>>8);}
static uint64_t support(int p,int a,int r,int b){const auto&bb=BB();if(p<16||(bb.pawn_att[BLACK][p]&(bit(a)|bit(r)|bit(b))))return ~0ULL;uint64_t s=bb.king[r]|bb.king[b];if(p<24)s|=near2(p);if(p==27&&a==54&&r==10&&b==63)s|=bit(20);return s;}
// Exact win certificate: capture P, then KRBvK Black-to-move is lost.
// An interposing BK would be attacked by the slider, hence illegal in WTM.
static bool capture_win(int p,int a,int k,int r,int b){const auto&bb=BB();uint64_t bp=bit(p),occ=bp|bit(a)|bit(r)|bit(b);
 auto win=[&](int aa,int rr,int bb0){uint64_t o=bit(aa)|bit(rr)|bit(bb0);uint64_t t=bb.king[aa]|bb.rook_attacks(rr,o)|bb.bishop_attacks(bb0,o);return lemmas::eval_bare_king_two_attackers_btm(k,t,bit(rr))==WDL_LOSS;};
 if((bb.king[a]&bp)&&!(bb.king[k]&bp)&&win(p,r,b))return true;
 if(bb.is_orth(r,p)&&(bb.rook_attacks(r,occ)&bp)&&win(a,p,b))return true;
 if(bb.is_diag(b,p)&&(bb.bishop_attacks(b,occ)&bp)&&win(a,r,p))return true;
 return false;
}
// Projection of certified nonwins onto overlapping four-coordinate relations.
// These are necessary gates only, never a WDL assertion.
template<unsigned T,unsigned L> static inline unsigned qid(const Ctx&c,unsigned i){
 constexpr unsigned pw[]={8,10,10,8,8,10,10,8,9,9,9,8};constexpr unsigned w=pw[4*T+L];
 unsigned q=i*w;return (u32(c.data+c.poff[5*T+L+1]+(q>>3))>>(q&7))&((1u<<w)-1);
}
template<unsigned T> static uint64_t qmask(const Ctx&c,unsigned idx){unsigned n=qid<T,3>(c,idx>>6);n=qid<T,2>(c,4*n+((idx>>4)&3));n=qid<T,1>(c,4*n+((idx>>2)&3));n=qid<T,0>(c,4*n+(idx&3));return u64(c.data+c.poff[5*T]+8*n);}
static uint64_t far_gate(const Ctx&c,int p,int a,int r,int b,uint64_t cand){
 if(p>=16)return 0;const auto&bb=BB();cand&=~near2(p);if(!cand)return 0;
 uint64_t pa=bb.pawn_att[BLACK][p];uint64_t g1=(pa&bit(r))?~0ULL:bb.king[r],g2=((pa&bit(b))?~0ULL:bb.king[b])&~g1;
 if(!(cand&(g1|g2)))return 0;
 unsigned sh=((p&7)+7)&7,pi=(p&3)*4096,aa=shift_sq(a,sh),rr=shift_sq(r,sh),bs=shift_sq(b,sh);uint64_t out=0;
 if(cand&g1)out|=g1&rotate_files(qmask<0>(c,pi+bs*64+rr)&qmask<1>(c,pi+aa*64+rr),(8-sh)&7);
 if(cand&g2)out|=g2&rotate_files(qmask<2>(c,pi+aa*64+rr),(8-sh)&7);
 return out&cand;
}
// Queen and checking knight dominate the promotion menu except for 65
// exhaustively enumerated endpoint exceptions. This is a finite-domain fact.
// s is a legal WTM promotion child with queen in its final slot.
static uint8_t promotion(const Ctx&c,Position s){
 const auto&bb=BB();int a=s.sq[0],k=s.sq[1],r=s.sq[2],q=s.sq[s.n_pieces-1],b=s.sq[3];bool full=s.n_pieces==5;
 if(full&&(krb_win2::capture_set(q,a,r,b)&bit(k)))return WDL_LOSS;
 bool kn=(bb.knight[q]&bit(a))!=0;
 if(!kn&&(full||s.piece[2]==4)){
  unsigned m=(q&4)?7:0;unsigned key=(((q^m)*64+(a^m))*64+(k^m))*64+(r^m);if(full)key=key*64+(b^m);key<<=1;
  if(full){auto it=std::lower_bound(std::begin(promo_rare_0),std::end(promo_rare_0),key);if(it!=std::end(promo_rare_0)&&(*it>>1)==(key>>1))return 2-(*it&1);}
  else if((promo_rare_4[0]>>1)==(key>>1))return 2-(promo_rare_4[0]&1);
 }
 uint8_t v=full?EndgameRegistry::eval_direct(*c.pq,s):c.reg->eval_subposition(s);
 if(v&&kn){s.piece[s.n_pieces-1]=10;uint8_t n=full?EndgameRegistry::eval_direct(*c.pn,s):c.reg->eval_subposition(s);v=std::min(v,n);}
 return 2-v;
}
static Position child4(int a,int k,int x,int y,uint8_t whitepiece,uint8_t blackpiece){Position s{};s.n_pieces=4;s.white_to_move=true;s.ep_sq=NO_EP;s.sq[0]=a;s.sq[1]=k;s.sq[2]=x;s.sq[3]=y;s.piece[0]=6;s.piece[1]=14;s.piece[2]=whitepiece;s.piece[3]=blackpiece;return s;}
// Exact legal material exits from rank2 BTM. If cutoff is DRAW, this is
// just an existential nonloss test; if WIN, the complete max is returned.
static uint8_t rank2_exits(const Ctx&c,int p,int a,int k,int r,int b,uint64_t fixed,uint64_t att,bool&legal,uint8_t cutoff){
 const auto&bb=BB();uint8_t best=WDL_LOSS;uint64_t occ=fixed|bit(k);int q=p-8;
 // King captures: K's departing square was already omitted from att.
 uint64_t caps=bb.king[k]&~att&(bit(r)|bit(b));
 while(caps){int t=pop_lsb(caps);legal=true;bool rook=t==r;Position s=child4(a,t,rook?b:r,p,rook?3:4,9);best=std::max(best,uint8_t(2-EndgameRegistry::eval_direct(*(rook?c.bp:c.rp),s)));if(best>=cutoff)return best;}
 if(!(occ&bit(q))){uint64_t o=(fixed^bit(p))|bit(q);if(!(krb_win2::attacks(a,r,b,o)&bit(k))){
  legal=true;Position s{};s.n_pieces=5;s.white_to_move=true;s.ep_sq=NO_EP;uint8_t pc[]={6,14,4,3,13};int sq[]={a,k,r,b,q};for(int i=0;i<5;i++){s.piece[i]=pc[i];s.sq[i]=sq[i];}
  best=std::max(best,promotion(c,s));if(best>=cutoff)return best;
 }}
 caps=bb.pawn_att[BLACK][p]&(bit(r)|bit(b));while(caps){int t=pop_lsb(caps);bool rook=t==r;int x=rook?b:r;uint64_t o=fixed^bit(p);uint64_t at=bb.king[a]|(rook?bb.bishop_attacks(x,o):bb.rook_attacks(x,o));if(at&bit(k))continue;
  legal=true;best=std::max(best,promotion(c,child4(a,k,x,t,rook?3:4,13)));if(best>=cutoff)return best;
 }
 return best;
}
// Exact finite upper certificate: each legal White quiet move has a
// Black nonlosing material exit or stalemate. All captures of P are handled
// by the target-invariant bare-king capture set; no recursive 5p calls.
static bool rank2_cert(const Ctx&c,int p,int a,int k,int r,int b){
 const auto&bb=BB();uint64_t kb=bit(k);if(krb_win2::capture_set(p,a,r,b)&kb)return false;
 auto reply=[&](int aa,int rr,int bs){uint64_t o=bit(p)|bit(aa)|bit(rr)|bit(bs),at=krb_win2::attacks(aa,rr,bs,o);bool legal=(bb.king[k]&~(o|at))!=0;
  uint8_t v=rank2_exits(c,p,aa,k,rr,bs,o,at,legal,WDL_DRAW);return v>=WDL_DRAW||(!legal&&!(at&kb));};
 uint64_t o=bit(p)|bit(a)|bit(r)|bit(b)|kb,pa=bb.pawn_att[BLACK][p];
 // Quiet checking slider moves are often counterexamples, try sliders first.
 if(!(pa&bit(a))){uint64_t m=bb.rook_attacks(r,o)&~o;while(m){if(!reply(a,pop_lsb(m),b))return false;}m=bb.bishop_attacks(b,o)&~o;while(m){if(!reply(a,r,pop_lsb(m)))return false;}}
 uint64_t m=bb.king[a]&~(o|bb.king[k]|pa);while(m){if(!reply(pop_lsb(m),r,b))return false;}
 return true;
}
// Checked WTM: only pawn captures and king evasions are legal. King evasions
// lead to unchecked BTM at the same pawn rank; any subsequent pawn push
// strictly decreases rank. Thus the dependency is acyclic, not recursive search.
static uint8_t black(const Ctx&,int,int,int,int,int);
static uint8_t checked_white(const Ctx&c,int p,int a,int k,int r,int b){
 const auto&bb=BB();uint64_t bp=bit(p),occ=bp|bit(a)|bit(r)|bit(b),kb=bit(k);
 if(capture_win(p,a,k,r,b))return WDL_WIN;
 bool caps=((bb.king[a]&~bb.king[k])&bp)||(bb.rook_attacks(r,occ)&bp)||(bb.bishop_attacks(b,occ)&bp);
 uint8_t best=caps?WDL_DRAW:WDL_LOSS;
 uint64_t m=bb.king[a]&~(occ|kb|bb.king[k]|bb.pawn_att[BLACK][p]);
 while(m){uint8_t v=2-black(c,p,pop_lsb(m),k,r,b);if(v==WDL_WIN)return v;best=std::max(best,v);}
 return best;
}
static uint8_t white(const Ctx& c,int p,int a,int k,int r,int b){unsigned i=row(p,a,r,b),key=(i<<6)|k;uint64_t kb=bit(k);
 if(BB().pawn_att[BLACK][p]&bit(a))return checked_white(c,p,a,k,r,b);
 {
  if(!(support(p,a,r,b)&kb))return WDL_WIN;
  if(raw_mask(c,p,a,r,b,kb)){if(capture_win(p,a,k,r,b)||(p<16&&krb_win2::win_set(p,a,r,b,kb)))return WDL_WIN;}
  else if(!(far_gate(c,p,a,r,b,kb)&kb)||!rank2_cert(c,p,a,k,r,b))return WDL_WIN;
 }
 return loss(c,key)?WDL_LOSS:WDL_DRAW;
}
// Exact loss-key preimage over a whole quiet-king destination row.
static bool quiet_loss(const Ctx&c,unsigned i,uint64_t km){const uint8_t*d=c.data+c.off[16];unsigned g=i>>12,lo=u16(d+2*g),hi=u16(d+2*(g+1));if(lo==hi)return false;unsigned key=(i&4095)<<6;lo=loss_lb(d,lo,hi,key);while(lo<hi){unsigned x=loss_suffix(d,lo++);if((x>>6)!=(i&4095))break;if(km&bit(x&63))return true;}return false;}
static uint8_t black_rank2(const Ctx&c,int p,int a,int k,int r,int b,uint64_t fixed,uint64_t att,uint64_t km){
 bool legal=km!=0;uint8_t best=rank2_exits(c,p,a,k,r,b,fixed,att,legal,WDL_WIN);if(best==WDL_WIN)return best;
 if(km&&quiet_loss(c,row(p,a,r,b),km))return WDL_WIN;
 // If any exit already draws and no quiet king move wins, the exact max is draw.
 if(best==WDL_DRAW)return best;
 if(km){uint64_t raw=raw_mask(c,p,a,r,b,km),cand=raw&~krb_win2::capture_set(p,a,r,b);
  if(cand&~krb_win2::win_set(p,a,r,b,cand))return WDL_DRAW;
  cand=far_gate(c,p,a,r,b,km&~raw);while(cand)if(rank2_cert(c,p,a,pop_lsb(cand),r,b))return WDL_DRAW;
 }
 return legal||(att&bit(k))?WDL_LOSS:WDL_DRAW;
}
static uint8_t black(const Ctx&c,int p,int a,int k,int r,int b){
 // Exact inverse image of WTM nonwin row under quiet king moves.
 const auto&bb=BB();uint64_t fixed=bit(a)|bit(r)|bit(b)|bit(p);uint64_t att=bb.king[a]|bb.rook_attacks(r,fixed)|bb.bishop_attacks(b,fixed);uint64_t km=bb.king[k]&~(fixed|att);if(p<16)return black_rank2(c,p,a,k,r,b,fixed,att,km);bool legal=km!=0;uint8_t best=WDL_LOSS;
 uint64_t cand=km&support(p,a,r,b);if(cand){unsigned i=row(p,a,r,b);cand=raw_mask(c,p,a,r,b,cand);uint64_t tested=cand;while(tested){int t=pop_lsb(tested);if(capture_win(p,a,t,r,b))cand&=~bit(t);}if(p<16&&cand)cand&=~krb_win2::win_set(p,a,r,b,cand);while(cand){int t=pop_lsb(cand);if(loss(c,(i<<6)|t))return WDL_WIN;best=WDL_DRAW;}}
 // Quiet pawn pushes (including double): final occupancy must be legal.
 uint64_t occ=fixed|bit(k);if(!(occ&bit(p-8))){for(int to=p-8;;to-=8){if(to>=8){uint64_t o=(occ^bit(p))|bit(to);if(!((bb.rook_attacks(r,o)|bb.bishop_attacks(b,o))&bit(k))){legal=true;uint8_t v=2-white(c,to,a,k,r,b);if(v==WDL_WIN)return v;if(v>best)best=v;}}if(to!=p-8||p<48||(occ&bit(p-16)))break;}}
 // Every material-changing exit is delegated to previously verified classes.
 if((bb.king[k]&~att&(bit(r)|bit(b)))||(bb.pawn_att[BLACK][p]&(bit(r)|bit(b)))||p<16){
  Position z{};z.n_pieces=5;z.white_to_move=false;z.ep_sq=NO_EP;uint8_t pc[]={6,14,4,3,9};int sq[]={a,k,r,b,p};for(int j=0;j<5;j++){z.piece[j]=pc[j];z.sq[j]=sq[j];}
  for_each_legal_move(z,[&](const MoveInfo& mi){if(!mi.is_capture&&!mi.is_promotion)return true;legal=true;uint8_t v=2-c.reg->eval_subposition(mi.child);if(v>best)best=v;return best!=WDL_WIN;});
 }
 if(!legal)return (att&bit(k))?WDL_LOSS:WDL_DRAW;return best;
}
static uint8_t eval(const void*x,const Position*pos){const auto&c=*static_cast<const Ctx*>(x);int m=(pos->sq[4]&4)?7:0;int a=pos->sq[0]^m,k=pos->sq[1]^m,r=pos->sq[2]^m,b=pos->sq[3]^m,p=pos->sq[4]^m;return pos->white_to_move?white(c,p,a,k,r,b):black(c,p,a,k,r,b);}
} const DecoderSpec* decoder_krbvkp(){static const DecoderSpec s={"KRBvKP",WdlMode::UNBOUNDED,krbvkp::init,krbvkp::destroy,krbvkp::eval,krbvkp::ext_bytes};return &s;} }

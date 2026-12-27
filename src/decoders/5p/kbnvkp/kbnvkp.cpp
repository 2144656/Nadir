// KBNvKP R3: adaptive promotion/capture-payoff geometry, sampled rank-three race, loss support.
#include "../../../core/bitboards.hpp"
#include "../../../core/lookahead.hpp"
#include "../../../core/registry.hpp"
#include "../../../core/table_blob.hpp"
#include <memory>
#include <cstring>
#include <vector>
#include "terminal.hpp"
#include "rank3_sample.hpp"
#include "second_wave.hpp"
#include "capture_dual.hpp"
#include "geo_patterns.hpp"
#include "remote.hpp"
#include "loss_projection.hpp"
namespace syz { namespace kbnvkp_detail {
using U=uint64_t;
struct Ctx {
 std::vector<uint8_t> blob; size_t blob_sz=0;
 const EndgameRegistry* reg; const EndgameRegistry::Entry* lower; const DecoderSpec *bl,*nl;
 const uint8_t* s[19]{}; std::unique_ptr<kbn_net::Terminal> term; kbn_net::FastTerminal fast; unsigned nt,nw,lt,lw;
};
template<class T> static inline T rd(const uint8_t* p,size_t i){T v;std::memcpy(&v,p+i*sizeof(T),sizeof(T));return v;}
static inline unsigned packed(const uint8_t* p,unsigned i,unsigned w){uint64_t off=uint64_t(i)*w;uint32_t v;std::memcpy(&v,p+(off>>3),4);return (v>>(off&7))&((1u<<w)-1);}
static inline unsigned rank(const uint8_t* mask,const uint8_t* base,unsigned i,bool& hit){U m=rd<U>(mask,i>>6),b=bit(i&63);hit=(m&b)!=0;return rd<uint32_t>(base,i>>6)+popcount64(m&(b-1));}
static inline bool test(const Ctx&c,int s,unsigned i,int sq,unsigned t,unsigned w,const kbn_net::Geo&g,int var){bool rare;unsigned r=rank(c.s[s],c.s[s+1],i,rare);unsigned id=rare?((1u<<t)+packed(c.s[s+3],r,w)):packed(c.s[s+2],i-r,t);U m=rd<U>(c.s[s+4],id);if(kbn_net::geom_code(m)){U x=0;if(!kbn_net::geom_decode(m,g,var,x))std::abort();m=x;}return (m&bit(sq))!=0;}
static inline bool capwin(const Ctx&c,int w,int k,int b,int n,int p){
 const auto&t=BB();auto pp=bit(p);auto occ=bit(w)|bit(k)|bit(b)|bit(n)|pp;
 if(!((t.king[w]|t.knight[n]|t.bishop_attacks(b,occ))&pp))return false;
 Position s;s.n_pieces=4;s.white_to_move=false;s.piece[0]=6;s.piece[1]=14;s.piece[2]=3;s.piece[3]=2;s.sq[0]=w;s.sq[1]=k;s.sq[2]=b;s.sq[3]=n;
 if((t.king[w]&pp)&&!(t.king[k]&pp)){s.sq[0]=p;if(EndgameRegistry::eval_direct(*c.lower,s)==0)return true;s.sq[0]=w;}
 if(t.bishop_attacks(b,occ)&pp){s.sq[2]=p;if(EndgameRegistry::eval_direct(*c.lower,s)==0)return true;s.sq[2]=b;}
 if(t.knight[n]&pp){s.sq[3]=p;if(EndgameRegistry::eval_direct(*c.lower,s)==0)return true;}
 return false;
}
static inline bool flag(const uint8_t*p,unsigned i){return (p[i>>3]>>(i&7))&1;}
static inline uint8_t quiet_white(const Ctx&c,int w,int k,int b,int n,int p){
 kbn_net::Geo g{w,k,b,n,p};
 if(kbn_net::remote(g))return kbn_net::remote_draw(g)?1:2;
 if(p>=24&&kbn_net::dual(g,c.lower->spec,c.bl,c.nl))return 1;
 unsigned group=(((p>>3)-1)*4+(p&3))*64+k;
 int m=c.s[4][group],x,y,z,var;
 if(m==0){x=w;y=b;z=n;var=2;}else if(m==1){x=b;y=w;z=n;var=2;}else{x=n;y=w;z=b;var=1;}
 unsigned base_mode=(c.s[17][(group*64+x)>>2]>>(((group*64+x)&3)*2))&3;
 bool bn=false,bl=false;
 if(base_mode==2){unsigned u=p<16?c.fast.bound(g):kbn_net::rank3_sample(g,c.fast,[&](const kbn_net::Geo&h){return quiet_white(c,h.w,h.k,h.b,h.n,h.p);},2);bn=u<2;bl=u==0;}
 else if(base_mode==3){auto u=kbn_net::second_wave(g,c.fast,4);bn=u<2;bl=u==0;}
 else {bl=bn=p<16&&kbn_net::promotion_loss(g);if(base_mode&&!bn){bn=kbn_net::race_nonwin(g);if(base_mode==3&&bn)bl=c.fast.bound(g)==0;}}
 if(bl&&p>=16&&p<24&&!kbn_net::loss_possible(g))bl=false;
 bool found;unsigned f=rank(c.s[0],c.s[1],group*64+x,found);if(!found)return bn?(bl?0:1):2;
 unsigned base=rd<uint16_t>(c.s[3],f);if(base>>15){std::swap(y,z);var=(m==0?1:0);}
 U mask=rd<U>(c.s[2],f),bb=bit(y);if(!(mask&bb))return bn?(bl?0:1):2;
 unsigned i=rd<uint32_t>(c.s[18],group)+(base&0x7fff)+popcount64(mask&(bb-1));
 bool nw=bn^test(c,7,i,z,c.nt,c.nw,g,var);if(!nw)return 2;
 if(!bn&&kbn_net::cap(g,true,c.lower->spec))return 2;
 if(p>=26||(p>=16&&p<24&&!kbn_net::loss_possible(g)))return 1;
 bool hit;unsigned l=rank(c.s[5],c.s[6],i,hit);bool loss=bl^(hit&&test(c,12,l,z,c.lt,c.lw,g,var));
 if(loss&&!bl&&kbn_net::cap(g,false,c.lower->spec))return 1;
 return loss?0:1;
}
static uint8_t eval(const void*,const Position*);
static uint8_t checked_white(const Ctx&c,const Position&pos){
 uint8_t best=0;for_each_legal_move<false>(pos,[&](const MoveInfo&m){unsigned v=2-(m.is_capture?c.reg->eval_subposition(m.child):eval(&c,&m.child));if(v>best)best=v;return best!=2;});return best;
}
static uint8_t eval(const void*raw,const Position*pos){
 const auto&c=*static_cast<const Ctx*>(raw);const auto&t=BB();int w=pos->sq[0],k=pos->sq[1],b=pos->sq[2],n=pos->sq[3],p=pos->sq[4];
 if(p&4){w^=7;k^=7;b^=7;n^=7;p^=7;}
 if(pos->white_to_move){if(t.pawn_att[BLACK][p]&bit(w))return checked_white(c,*pos);return quiet_white(c,w,k,b,n,p);}
 U wk=bit(w),bk=bit(k),wb=bit(b),wn=bit(n),pp=bit(p),occ=wk|bk|wb|wn|pp;
 U kings=t.king[k]&~(t.king[w]|wk|pp|t.knight[n]|t.bishop_attacks(b,occ^bk));
 uint8_t best=0;bool moved=false;
 // Only captures or promotions leave this material class.
 if((kings&(wb|wn))||(t.pawn_att[BLACK][p]&(wb|wn))||(p<16&&!(occ&bit(p-8)))){
  best=2-c.term->reply({w,k,b,n,p},false,&moved);if(best==2)return best;
 }
 kings&=~(wb|wn);
 // Pawn pushes can create a loss on a lower pawn rank; evaluate them before
 // quiet king moves. At p>=26 a quiet WTM child has no losses (oracle census).
 if(p>=16&&!(t.knight[n]&bk)&&!(occ&bit(p-8))){for(int d=p-8;d>=p-16;d-=8){if(d==p-16&&(p<48||(occ&bit(d))))break;U oc=(occ^pp)|bit(d);if(t.bishop_attacks(b,oc)&bk)continue;moved=true;uint8_t v;
  if(t.pawn_att[BLACK][d]&wk){Position child=*pos;child.white_to_move=true;child.sq[4]=(pos->sq[4]&4)?d^7:d;v=2-checked_white(c,child);}else v=2-quiet_white(c,w,k,b,n,d);
  if(v>best)best=v;if(best==2)return best;
 }}
 if(p>=26&&best>=1)return best;
 U loss_dest=(p>=16&&p<24)?kbn_net::loss_kings(p,w,b,n):~U(0);// Any legal White pawn capture has a nonloss payoff in KBNvK.
 // A legal quiet BK destination cannot interpose on the bishop's
 // unblocked pawn-capture ray. The same certificate holds for all N captures.
 if((t.knight[n]|t.bishop_attacks(b,occ^bk))&pp)loss_dest=0;
 else if(t.king[w]&pp)loss_dest&=t.king[p];
 if(best==1)kings&=loss_dest;
 if(p>=40&&kings){moved=true;auto&g=kbn_net::patterns();kings&=g.ball[b][2]|g.ball[n][2]|kbn_net::remote_k[kbn_net::pawn_index(p)-16];}
 // The first king moves to examine are those approaching pawn or minors.
 U priority=kings&(t.king[p]|t.king[b]|t.king[n]);kings^=priority;
 while(priority){moved=true;int d=pop_lsb(priority);uint8_t v=2-quiet_white(c,w,d,b,n,p);if(v>best)best=v;if(best==2||(p>=26&&best==1))return best;if(best==1){priority&=loss_dest;kings&=loss_dest;}}
 while(kings){moved=true;int d=pop_lsb(kings);uint8_t v=2-quiet_white(c,w,d,b,n,p);if(v>best)best=v;if(best==2||(p>=26&&best==1))return best;if(best==1)kings&=loss_dest;}
 if(!moved)return ((t.knight[n]|t.bishop_attacks(b,occ))&bk)?0:1;return best;
}
static bool init(void**ptr,const char*data_dir,const EndgameRegistry*reg){
 if(!reg)return false;for(auto m:{"KBNvK","KBvKP","KNvKP","KBNvKQ","KBNvKR","KBNvKB","KBNvKN","KBvKQ","KBvKR","KBvKB","KBvKN","KNvKQ","KNvKR","KNvKN"})if(!reg->has_material(m))return false;
 auto c=std::make_unique<Ctx>();
 if(!load_table_file(data_dir,"KBNvKP.syzbin",c->blob,&c->blob_sz))return false;
 size_t len=c->blob_sz;if(len!=1923256)return false;const auto*p=c->blob.data();
 if(rd<uint32_t>(p,0)!=0x364e424b||rd<uint32_t>(p,1)!=19)return false;c->reg=reg;c->term=std::make_unique<kbn_net::Terminal>(*reg);c->lower=reg->find("KBNvK");c->bl=reg->find("KBvKP")->spec;c->nl=reg->find("KNvKP")->spec;c->fast={c->lower->spec,c->bl,c->nl};c->nt=rd<uint32_t>(p,6);c->nw=rd<uint32_t>(p,7);c->lt=rd<uint32_t>(p,8);c->lw=rd<uint32_t>(p,9);for(int i=0;i<19;i++){auto o=rd<uint32_t>(p,10+i);if(o>=len)return false;c->s[i]=p+o;}*ptr=c.release();return true;
}
static void destroy(void*p){delete static_cast<Ctx*>(p);}
static size_t ext_bytes(const void*p){return static_cast<const Ctx*>(p)->blob_sz;}
} const DecoderSpec* decoder_kbnvkp(){static const DecoderSpec s={"KBNvKP",WdlMode::UNBOUNDED,kbnvkp_detail::init,kbnvkp_detail::destroy,kbnvkp_detail::eval,kbnvkp_detail::ext_bytes};return &s;}}

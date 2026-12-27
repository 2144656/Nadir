// KNPvKN round 4, UNBOUNDED. See NOTES.md for finite-domain geometric certificates.
#include "../../../core/registry.hpp"
#include "../../../core/bitboards.hpp"
#include "../../../core/lookahead.hpp"
#include "../../../core/table_blob.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
namespace syz { namespace {
using U=uint64_t;
inline uint32_t rd32(const uint8_t*p){return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);}
inline U rd64(const uint8_t*p){return U(rd32(p))|(U(rd32(p+4))<<32);}
struct Ctx{std::vector<uint8_t> blob;size_t blob_sz=0;const EndgameRegistry*reg;const EndgameRegistry::Entry*knpvk;const uint8_t *bases,*offsets,*dict,*patterns,*wins,*bounds,*records;};
static bool init(void** out,const char* data_dir,const EndgameRegistry* reg){if(!reg)return false;auto*c=new Ctx{};c->reg=reg;c->knpvk=reg->find("KNPvK");if(!c->knpvk||!load_table_file(data_dir,"KNPvKN.syzbin",c->blob,&c->blob_sz)){delete c;return false;}size_t n=c->blob_sz;const auto*p=c->blob.data();if(n<16||memcmp(p,"KNP4",4)){delete c;return false;}size_t nd=rd32(p+4),nw=rd32(p+8),nr=rd32(p+12);if(16+4*1536+2*65*1536+8*nd+8192+4*nw+4*1537+nr+8!=size_t(n)){delete c;return false;}c->bases=p+16;c->offsets=c->bases+4*1536;c->dict=c->offsets+2*65*1536;c->patterns=c->dict+8*nd;c->wins=c->patterns+8192;c->bounds=c->wins+4*nw;c->records=c->bounds+4*1537;*out=c;return true;}
static void destroy(void*p){delete static_cast<Ctx*>(p);}
static size_t ext_bytes(const void*p){return static_cast<const Ctx*>(p)->blob_sz;}
static bool rare_win(const Ctx&c,int task,uint32_t key){uint32_t l=rd32(c.bounds+4*task),r=rd32(c.bounds+4*(task+1));while(l<r){uint32_t mid=(l+r)/2,v=rd32(c.wins+4*mid);if(v<key)l=mid+1;else if(v>key)r=mid;else return true;}return false;}
static U expand_parity(uint16_t v,int q){uint32_t x=v;x=(x|(x<<8))&0x00ff00ffu;x=(x|(x<<4))&0x0f0f0f0fu;x=(x|(x<<2))&0x33333333u;x=(x|(x<<1))&0x55555555u;x=q&1?((x&0x00ff00ffu)<<1)|(x&0xff00ff00u):(x&0x00ff00ffu)|((x&0xff00ff00u)<<1);return U(x)<<((q/2)*32);}
inline unsigned rd16(const uint8_t*p){return unsigned(p[0])|(unsigned(p[1])<<8);}
static U literal_mask(const Ctx&c,const uint8_t*q,const unsigned*cnt,unsigned code){
 if(!code)return 0;--code;
 if(code<cnt[0])return rd64(c.dict+8*q[code]);code-=cnt[0];q+=cnt[0];
 if(code<cnt[1])return rd64(c.dict+8*rd16(q+2*code));code-=cnt[1];q+=2*cnt[1];
 if(code<cnt[2]){q+=4*code;U m=0;for(int i=0;i<4;i++)m|=rd64(c.patterns+8*(256*i+q[i]));return m;}code-=cnt[2];q+=4*cnt[2];
 if(code<cnt[3]+cnt[4]){if(code<cnt[3])q+=6*code;else q+=6*cnt[3]+7*(code-cnt[3]);unsigned flag=*q++;U m=0;for(int i=0;i<4;i++){if(flag&(1u<<i)){unsigned v=rd16(q);q+=2;m|=expand_parity(v,i);}else m|=rd64(c.patterns+8*(256*i+*q++));}return m;}code-=cnt[3]+cnt[4];q+=6*cnt[3]+7*cnt[4];return rd64(q+8*code);
}
static U row_mask(const Ctx&c,const uint8_t*p,int row){
 int width=(p[0]>>1)&7,cw=(p[0]&32)?std::min(width,3):width;
 const uint8_t*q=p+1+(7*cw+7)/8;unsigned code;
 if(p[0]&16){unsigned def=*q++,cnt,idx=0;bool hit=false;int sw=width-!!(p[0]&64);
 if(p[0]&128){cnt=*q++;while(idx<cnt&&q[idx]<row)idx++;hit=idx<cnt&&q[idx]==row;q+=cnt;}
 else{U m=rd64(q);q+=8;cnt=popcount64(m);hit=(m&bit(row))!=0;if(hit)idx=popcount64(m&(bit(row)-1));}
 code=def;if(hit){unsigned bitoff=idx*sw;code=sw?((rd32(q+bitoff/8)>>(bitoff%8))&((1u<<sw)-1)):0;if((p[0]&64)&&code>=def)code++;}q+=(cnt*sw+7)/8;
 }else{unsigned bitoff=row*width;code=(rd32(q+bitoff/8)>>(bitoff%8))&((1u<<width)-1);q+=8*width;}
 if(!code)return 0;
 unsigned mask=(1u<<cw)-1,head=rd16(p+1),n0=head&mask,n1=(head>>cw)&mask;
 if(code<=n0)return rd64(c.dict+8*q[code-1]);
 if(code<=n0+n1)return rd64(c.dict+8*rd16(q+n0+2*(code-n0-1)));
 U packed=rd64(p+1)>>(2*cw);unsigned counts[7]={n0,n1},total=n0+n1;
 for(int i=2;i<7;i++){counts[i]=unsigned(packed)&mask;packed>>=cw;if(i<6)total+=counts[i];}
 if(code<=total)return literal_mask(c,q,counts,code);
 const uint8_t*d=q+counts[0]+2*counts[1]+4*counts[2]+6*counts[3]+7*counts[4]+8*counts[5];
 unsigned idx=code-total-1,n=3;uint32_t v;if(idx<counts[6])v=rd32(d+3*idx);else{n=4;v=rd32(d+3*counts[6]+4*(idx-counts[6]));}
 U flips=0;unsigned base=v&63;v>>=6;for(unsigned i=0;i<n;i++){flips|=bit(v&63);v>>=6;}return literal_mask(c,q,counts,base)^flips;
}
static const uint8_t* tile_ptr(const Ctx&c,int tile){int group=tile>>6;const uint8_t*p=c.offsets+2*(65*group+(tile&63));unsigned off=rd16(p);return off==rd16(p+2)?nullptr:c.records+rd32(c.bases+4*group)+off;}
static bool loss_bit(const Ctx&c,int tile,int n,int b){auto*p=tile_ptr(c,tile);if(!p)return false;if(p[0]&1)std::swap(n,b);return (row_mask(c,p,n)>>b)&1;}
inline int task_of(int p,int w){return ((p/8-1)*4+(p&3))*64+w;}
inline bool is_win(const Ctx&c,int w,int k,int n,int p,int b){int task=task_of(p,w);return rare_win(c,task,((task*64u+k)*64+n)*64+b);}
// BTM legal pawn capture: exact no-loss invariant on all canonical positions.
// On a hypothetical WTM node, targets force a pawn capture after every reply.
static U threat_targets(const Bitboards&bb,int w,int k,int n,int p){
 U occ=bit(w)|bit(k)|bit(n)|bit(p),pa=bb.pawn_att[WHITE][p],na=bb.knight[n],ka=bb.king[w];
 U candidates=bb.knight[p]&~(occ|pa|na|ka),fork=candidates&bb.knight[w];
 if((na&bb.knight[k])&~(bit(w)|bit(p)))return fork;
 int a=p+8;if(occ&bit(a))return candidates;if(p>=48)return fork;
 if(!(bb.king[k]&bit(a))||((ka|na)&bit(a)))return fork;
 if(p<16&&!(occ&bit(p+16))){int d=p+16;if(!(bb.king[k]&bit(d))||((ka|na)&bit(d)))candidates&=bb.knight[d];}
 return fork|candidates;
}
static bool nonloss_cert(const Ctx&c,int w,int k,int n,int p,int b){
 auto&bb=BB();U ka=bb.king[w],na=bb.knight[n],pa=bb.pawn_att[WHITE][p],kn=bb.knight[b];
 if(((bb.king[k]&bit(p))&&!((ka|na)&bit(p)))||(!(na&bit(k))&&(kn&bit(p))))return true;
 // Quiet knight move to a forced pawn-capture threat, or quiet king escape
 // from a knight check preserving such a threat. The latter requires BN
 // already attacking the pawn (otherwise threat_targets cannot contain BN).
 if(!((na|pa)&bit(k))&&(kn&bb.knight[p])&&(kn&threat_targets(bb,w,k,n,p)))return true;
 if(kn&bit(p)){U kings=bb.king[k]&~(ka|na|pa|bit(w)|bit(n)|bit(p)|bit(b));while(kings)if(threat_targets(bb,w,pop_lsb(kings),n,p)&bit(b))return true;}
 bool kc=(bb.king[k]&bit(n))&&!((ka|pa)&bit(n));bool nc=!(pa&bit(k))&&(kn&bit(n));if(kc||nc){Position z{};z.n_pieces=4;z.white_to_move=true;z.ep_sq=NO_EP;z.piece[0]=6;z.piece[1]=14;z.piece[2]=1;z.piece[3]=10;z.sq[0]=w;z.sq[2]=p;if(nc){z.sq[1]=k;z.sq[3]=n;if(c.reg->eval_subposition(z)!=WDL_WIN)return true;}if(kc){z.sq[1]=n;z.sq[3]=b;if(c.reg->eval_subposition(z)!=WDL_WIN)return true;}}
 return false;
}
static bool black_loss(const Ctx&c,int w,int k,int n,int p,int b){return loss_bit(c,task_of(p,w)*64+k,n,b)&&!nonloss_cert(c,w,k,n,p,b);}
static uint8_t black(const Ctx&c,const Position&s){int w=s.sq[0],k=s.sq[1],n=s.sq[2],p=s.sq[3],b=s.sq[4];if(p&4){w^=7;k^=7;n^=7;p^=7;b^=7;}if(is_win(c,w,k,n,p,b))return WDL_WIN;return black_loss(c,w,k,n,p,b)?WDL_LOSS:WDL_DRAW;}
static uint8_t white(const Ctx&c,const Position&s){
 int w=s.sq[0],k=s.sq[1],n=s.sq[2],p=s.sq[3],b=s.sq[4];if(p&4){w^=7;k^=7;n^=7;p^=7;b^=7;}
 auto&bb=BB();U occ=bit(w)|bit(k)|bit(n)|bit(p)|bit(b),kn=bb.knight[b];bool check=kn&bit(w);
 U kings=bb.king[w]&~(bb.king[k]|kn|bit(k)|bit(n)|bit(p));U knights=bb.knight[n]&~(bit(w)|bit(k)|bit(p));if(check)knights&=bit(b);
 bool push=!check&&!(occ&bit(p+8));
 // Conversions are legal exactly when a king/knight/pawn reaches BN, or
 // an unchecked pawn advances onto rank 8. No sliding pins exist here.
 bool draw=false,any=false;
 auto conversion=[&](int ww,int nn,int pp,int pt,bool capture){
  Position z{};z.n_pieces=capture?4:5;z.white_to_move=false;z.ep_sq=NO_EP;
  z.piece[0]=6;z.piece[1]=14;z.piece[2]=2;z.piece[3]=pt;z.piece[4]=10;
  z.sq[0]=ww;z.sq[1]=k;z.sq[2]=nn;z.sq[3]=pp;z.sq[4]=b;
  uint8_t v=capture&&pt==1&&c.knpvk?EndgameRegistry::eval_direct(*c.knpvk,z):c.reg->eval_subposition(z);
  any=true;draw|=v==WDL_DRAW;return v==WDL_LOSS;
 };
 auto promote=[&](int pp,bool capture){for(int pt=5;pt>=2;--pt)if(conversion(w,n,pp,pt,capture))return true;return false;};
 if(kings&bit(b)){if(conversion(b,n,p,1,true))return WDL_WIN;kings&=~bit(b);}
 if(knights&bit(b)){if(conversion(w,b,p,1,true))return WDL_WIN;knights&=~bit(b);}
 if(bb.pawn_att[WHITE][p]&bit(b)){if(p>=48?promote(b,true):conversion(w,n,b,1,true))return WDL_WIN;}
 if(push&&p>=48){if(promote(p+8,false))return WDL_WIN;push=false;}
 auto test=[&](int ww,int nn,int pp){any=true;if(black_loss(c,ww,k,nn,pp,b))return true;if(!draw&&!is_win(c,ww,k,nn,pp,b))draw=true;return false;};
 // Pawn advances first, as promotion distance is the dominant outcome variable.
 if(push){if(test(w,n,p+8))return WDL_WIN;if(p<16&&!(occ&bit(p+16))&&test(w,n,p+16))return WDL_WIN;}
 if(knights){auto*tile=tile_ptr(c,task_of(p,w)*64+k);if(tile&&(tile[0]&1)){
  // The transposed tile stores all attacking-knight destinations in one mask.
  U candidates=knights&row_mask(c,tile,b);while(candidates){int nn=pop_lsb(candidates);if(!nonloss_cert(c,w,k,nn,p,b))return WDL_WIN;}
  any=true;while(knights&&!draw){int nn=pop_lsb(knights);if(!is_win(c,w,k,nn,p,b))draw=true;}
 }else{while(knights)if(test(w,pop_lsb(knights),p))return WDL_WIN;}}
 while(kings)if(test(pop_lsb(kings),n,p))return WDL_WIN;
 return draw||(!any&&!check)?WDL_DRAW:WDL_LOSS;
}
static uint8_t eval(const void*raw,const Position*s){auto&c=*static_cast<const Ctx*>(raw);return s->white_to_move?white(c,*s):black(c,*s);}
} const DecoderSpec* decoder_knpvkn(){static const DecoderSpec spec={"KNPvKN",WdlMode::UNBOUNDED,init,destroy,eval,ext_bytes};return &spec;}}

// Exact symbolic WDL decoder for KBNvKN (unbounded).
#include "../../../core/table_blob.hpp"
#include "core/registry.hpp"
#include "core/lookahead.hpp"
#include "core/bits.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <string>
#include <vector>
namespace syz { namespace kbnvkn_detail {
using U=uint64_t;
struct Rect{U a,n;};
struct Context {
 std::vector<U> active,gateactive,gatedict,wgateactive;
 std::vector<uint32_t> prefix,offset,gateprefix,wgateprefix,wins;
 std::vector<uint16_t> gatecodes,wgatecodes;
 std::vector<Rect> rects;
 const EndgameRegistry* reg=nullptr;size_t bytes=0;
};
// Input is locally legal and in KBNvKN slot order. A king-pair orbit can
// have a stabilizer; all its oriented extras were retained, not just one.
inline int canonical(Position& p){
 const auto&s=SYM();int w=p.sq[0],b=p.sq[1];int k=s.kp_lut[w][b];if(k>=0)return k;
 for(int t=1;t<8;t++){k=s.kp_lut[s.d8[t][w]][s.d8[t][b]];if(k>=0){for(int i=0;i<5;i++)p.sq[i]=s.d8[t][p.sq[i]];return k;}}
 std::abort();
}
inline uint32_t rank(const std::vector<U>&m,const std::vector<uint32_t>&pre,unsigned i){return pre[i>>6]+popcount64(m[i>>6]&(bit(i&63)-1));}
inline U radius(int s,int r){int x=s&7,y=s>>3,lo=std::max(0,x-r),hi=std::min(7,x+r);U m=(bit(hi-lo+1)-1)<<lo,out=0;for(int v=std::max(0,y-r);v<=std::min(7,y+r);v++)out|=m<<(v*8);return out;}
inline std::array<U,64> geometry(int k,int d){const auto&s=SYM();const auto&bb=BB();std::array<U,64> g{};g[0]=~U(0);g[1]=UINT64_C(0xaa55aa55aa55aa55);g[2]=UINT64_C(0xff818181818181ff);g[3]=UINT64_C(0x8100000000000081);g[4]=UINT64_C(0x00000000ffffffff);g[5]=UINT64_C(0x0f0f0f0f0f0f0f0f);g[6]=UINT64_C(0x8142241818244281);g[7]=UINT64_C(0x00003c3c3c3c0000);int i=8;for(int z:{int(s.kp_wk[k]),int(s.kp_bk[k]),d}){U k2=0,m=bb.knight[z];while(m)k2|=bb.knight[pop_lsb(m)];g[i++]=bb.king[z];g[i++]=bb.knight[z];g[i++]=bb.bishop_attacks(z,0);g[i++]=bb.rook_attacks(z,0);g[i++]=radius(z,2);g[i++]=radius(z,3);g[i++]=radius(z,4);g[i++]=k2;}for(i=0;i<32;i++)g[i+32]=~g[i];return g;}
inline bool range(const Context&c,int k,int d,unsigned&lo,unsigned&hi){unsigned i=k*64+d;if(!(c.active[i>>6]&bit(i&63)))return false;unsigned j=rank(c.active,c.prefix,i);lo=c.offset[j];hi=c.offset[j+1];return true;}
inline bool seed(const Context&c,int k,int d,int a,int n){unsigned lo,hi;if(!range(c,k,d,lo,hi))return false;U aa=bit(a),nn=bit(n);for(unsigned i=lo;i<hi;i++)if((c.rects[i].a&aa)&&(c.rects[i].n&nn))return true;return false;}
inline bool seed_quiet(const Context&c,int k,int d,int a,int n,U am,U nm){unsigned lo,hi;if(!range(c,k,d,lo,hi))return false;U aa=bit(a),nn=bit(n);for(unsigned i=lo;i<hi;i++){auto r=c.rects[i];if(((r.a&aa)&&(r.n&nm))||((r.a&am)&&(r.n&nn)))return true;}return false;}
inline bool residual(const Context&c,Position p){int k=canonical(p);return seed(c,k,p.sq[4],p.sq[2],p.sq[3]);}
inline uint8_t lower(const Context&c,const Position&p){return c.reg->eval_subposition(p);}
// All direct captures of BN remove the only non-king Black attacker.
// Non-king captures need no pin test; a king capture must avoid BK.
inline bool capture_win(const Context&c,const Position&p){
 const auto& bb=BB();int w=p.sq[0],b=p.sq[1],a=p.sq[2],n=p.sq[3],d=p.sq[4];
 U dest=bit(d),occ=bit(w)|bit(b)|bit(a)|bit(n)|dest;
 Position q=p;q.n_pieces=4;q.white_to_move=false;
 if(bb.king[w]&~bb.king[b]&dest){q.sq[0]=d;if(lower(c,q)==WDL_LOSS)return true;q.sq[0]=w;}
 if(bb.knight[n]&dest){q.sq[3]=d;if(lower(c,q)==WDL_LOSS)return true;q.sq[3]=n;}
 if(bb.bishop_attacks(a,occ)&dest){q.sq[2]=d;if(lower(c,q)==WDL_LOSS)return true;}
 return false;
}
// Exact necessary geometric gate for the finite capture attractor.
// Black king: omit its old square from bishop occupancy. If even this
// transparent ray does not reach BN, a legal quiet king escape refutes net.
// Black knight: omit its old square, and restrict moves to interpositions
// when the bishop ray to BK is otherwise clear; knight check forbids all.
inline bool net_gate(const Position&p){
 const auto&bb=BB();int w=p.sq[0],b=p.sq[1],a=p.sq[2],n=p.sq[3],d=p.sq[4];
 U occ=bit(w)|bit(b)|bit(a)|bit(n)|bit(d),base=bb.king[w]|bb.knight[n];
 U ba=bb.bishop_attacks(a,occ^bit(b));
 if(!((base|ba)&bit(d))&&(bb.king[b]&~(occ|base|ba)))return false;
 U q=bb.knight[d]&~occ;
 if(bb.knight[n]&bit(b))q=0;
 else if(bb.is_diag(a,b)&&!(bb.between[a][b]&(bit(w)|bit(n))))q&=bb.between[a][b];
 if(q&~(base|bb.bishop_attacks(a,occ^bit(d))))return false;
 return true;
}
inline bool net(const Context&c,const Position&p){
 if(!net_gate(p))return false;
 int moves=0;bool all=for_each_legal_move<true>(p,[&](const MoveInfo&m){return m.is_capture?lower(c,m.child)==WDL_WIN:capture_win(c,m.child);},&moves);
 return all&&(moves||BB().in_check(p,BLACK));
}
// Exact residual union: row mask may include proven net states and illegal
// overlaps, but cannot include an oracle nonloss on any legal input.
inline bool loss(const Context&c,const Position&p){return residual(c,p)||net(c,p);}
inline uint8_t white_base(const Context&c,Position p){
 // WTM can only be checked by BN; White's only nonking evasions are
 // captures of BN. Quiet bishop/knight moves are all legal when unchecked.
 if(capture_win(c,p))return WDL_WIN;
 int k=canonical(p);const auto&bb=BB();int w=p.sq[0],b=p.sq[1],a=p.sq[2],n=p.sq[3],d=p.sq[4];
 U occ=bit(w)|bit(b)|bit(a)|bit(n)|bit(d);bool check=bb.knight[d]&bit(w);
 U km=bb.king[w]&~(occ|bb.king[b]|bb.knight[d]);
 U nm=check?0:bb.knight[n]&~occ,am=check?0:bb.bishop_attacks(a,occ)&~occ;
 p.white_to_move=false;
 // Stationary king-pair preimages: an entire knight move class becomes
 // a bitboard intersection, not a sequence of position lookups.
 if(seed_quiet(c,k,d,a,n,am,nm))return WDL_WIN;
 U x;
 x=km;while(x){p.sq[0]=pop_lsb(x);if(residual(c,p))return WDL_WIN;}p.sq[0]=w;
 // Only unresolved move classes reach the finite proof. All quiet
 // successors are legal, so no illegal wildcard bit can enter here.
 x=nm;while(x){p.sq[3]=pop_lsb(x);if(net(c,p))return WDL_WIN;}p.sq[3]=n;
 x=am;while(x){p.sq[2]=pop_lsb(x);if(net(c,p))return WDL_WIN;}p.sq[2]=a;
 x=km;while(x){p.sq[0]=pop_lsb(x);if(net(c,p))return WDL_WIN;}p.sq[0]=w;
 // A direct capture may be drawn (KBNvK cannot be won by bare king).
 // The exact census verifies that all WTM losses are checkmates.
 if(check&&!km&&!(bb.knight[n]&bit(d))&&!(bb.bishop_attacks(a,occ)&bit(d))&&!(bb.king[w]&~bb.king[b]&bit(d)))return WDL_LOSS;
 return WDL_DRAW;
}

// One-sided support gate for omitted losses. Each fixed (WK,BK,BN)
// fiber is enclosed in the product of two coordinate projections.
// Rectangle/dictionary expansion can introduce false positives only.
inline bool gate_square(const Context&c,unsigned code,int s){
 if(code<4096){int x=s&7,y=s>>3;return x>=int(code&7)&&x<=int((code>>3)&7)&&y>=int((code>>6)&7)&&y<=int((code>>9)&7);}
 if(code<8192){code-=4096;return s==int(code&63)||s==int(code>>6);}
 return c.gatedict[code-8192]&bit(s);
}
inline bool gate_at(const Context&c,int k,int d,int a,int n){
 unsigned i=k*64+d;if(!(c.gateactive[i>>6]&bit(i&63)))return false;
 unsigned j=rank(c.gateactive,c.gateprefix,i)*2;return gate_square(c,c.gatecodes[j],a)&&gate_square(c,c.gatecodes[j+1],n);
}
// Universal predecessor of the sound direct White witness predicate. There is no
// recursive call to black(). Captures use the exact lower-material decoder.
// The fast path tries a legal knight escape before king moves; a single
// drawing White child suffices to disprove a Black loss.
inline bool black_witness(const Context&c,Position p){
#ifndef KBNKN_GENERIC_BLACK
 const auto&bb=BB();int w=p.sq[0],b=p.sq[1],a=p.sq[2],n=p.sq[3],d=p.sq[4];
 U occ=bit(w)|bit(b)|bit(a)|bit(n)|bit(d),base=bb.king[w]|bb.knight[n];int captures=0;
 if((bb.king[b]|bb.knight[d])&(bit(a)|bit(n))){
  if(!for_each_legal_move<true>(p,[&](const MoveInfo&m){if(!m.is_capture)return true;++captures;return lower(c,m.child)==WDL_WIN;}))return false;
 }
 U q=bb.knight[d]&~occ;
 if(bb.knight[n]&bit(b))q=0;
 else if(bb.is_diag(a,b)&&!(bb.between[a][b]&(bit(w)|bit(n))))q&=bb.between[a][b];
 U z=bb.king[b]&~(occ|base|bb.bishop_attacks(a,occ^bit(b)));
 if(!(q|z)&&!captures)return bb.in_check(p,BLACK);
 p.white_to_move=true;
 while(q){p.sq[4]=pop_lsb(q);if(white_base(c,p)!=WDL_WIN)return false;}p.sq[4]=d;
 while(z){p.sq[1]=pop_lsb(z);if(white_base(c,p)!=WDL_WIN)return false;}
 return true;
#else
 int moves=0;bool all=for_each_legal_move<true>(p,[&](const MoveInfo&m){return m.is_capture?lower(c,m.child)==WDL_WIN:white_base(c,m.child)==WDL_WIN;},&moves);return all&&(moves||BB().in_check(p,BLACK));
#endif
}
// Closed-neighborhood kernel: all Black losses not in S or A have
// all legal replies certified by white_base. No same-layer recursion.
inline bool inferred_loss(const Context&c,Position p){int k=canonical(p);return gate_at(c,k,p.sq[4],p.sq[2],p.sq[3])&&black_witness(c,p);}
inline bool white_gate(const Context&c,int k,int d,int a,int n){unsigned i=k*64+d;if(!(c.wgateactive[i>>6]&bit(i&63)))return false;unsigned j=rank(c.wgateactive,c.wgateprefix,i)*2;return gate_square(c,c.wgatecodes[j],a)&&gate_square(c,c.wgatecodes[j+1],n);}
inline uint8_t white(const Context&c,Position p){auto v=white_base(c,p);if(v!=WDL_DRAW)return v;int k=canonical(p);if(!white_gate(c,k,p.sq[4],p.sq[2],p.sq[3]))return WDL_DRAW;
 const auto&bb=BB();int w=p.sq[0],b=p.sq[1],a=p.sq[2],n=p.sq[3],d=p.sq[4];U occ=bit(w)|bit(b)|bit(a)|bit(n)|bit(d);if(bb.knight[d]&bit(w))return WDL_DRAW;p.white_to_move=false;
 U x=bb.knight[n]&~occ;
 while(x){p.sq[3]=pop_lsb(x);if(inferred_loss(c,p))return WDL_WIN;}return WDL_DRAW;}
inline uint8_t black(const Context&c,Position p){
 int k=canonical(p);if(seed(c,k,p.sq[4],p.sq[2],p.sq[3]))return WDL_LOSS;
 if(net(c,p))return WDL_LOSS;
 if(gate_at(c,k,p.sq[4],p.sq[2],p.sq[3])&&black_witness(c,p))return WDL_LOSS;
 unsigned key=(((k*64+p.sq[2])*64+p.sq[3])*64+p.sq[4]);
 return std::binary_search(c.wins.begin(),c.wins.end(),key)?WDL_WIN:WDL_DRAW;
}
static uint8_t eval(const void*raw,const Position*p){const auto&c=*static_cast<const Context*>(raw);return p->white_to_move?white(c,*p):black(c,*p);}
static bool init(void**raw,const char*data_dir,const EndgameRegistry*reg){
 auto c=std::make_unique<Context>();c->reg=reg;
 SyzBinContainer sb; if(!sb.load(data_dir,"KBNvKN.syzbin")||sb.sections.size()!=2)return false;
 const uint8_t* ptr=sb.sections[0].data; size_t left=sb.sections[0].size;
 auto read_bytes=[&](void* dst, size_t n)->bool{ if(n>left)return false; std::memcpy(dst,ptr,n); ptr+=n; left-=n; return true; };
 char magic[8];if(!read_bytes(magic,8)||std::string(magic,8)!="KBNREC02")return false;
 auto read_flat=[&](auto&v,unsigned n){using T=typename std::decay_t<decltype(v)>::value_type;if(n>2000000u)return false;v.resize(n);for(auto&z:v){uint8_t a[8]={};if(!read_bytes(a,sizeof(T)))return false;z=0;for(unsigned i=0;i<sizeof(T);i++)z|=T(a[i])<<(8*i);}return true;};
 auto read32=[&](){uint8_t a[4]={};if(!read_bytes(a,4))return 0u;return load_u32_le(a);};
 auto prefix=[](const auto&m,auto&v){v.resize(m.size()+1);for(unsigned i=0;i<m.size();i++)v[i+1]=v[i]+popcount64(m[i]);};
 unsigned nf=read32(),nr=read32(),nc=read32(),ndict=read32(),np=read32(),nw=read32();if(nf>462*64||nr>462*4096||nc>64||ndict>4096||np>2000000||nw>2000000)return false;
 std::vector<uint8_t> counts,payload;std::vector<U> common,dict;if(!read_flat(c->active,462)||!read_flat(counts,nf)||!read_flat(common,nc)||!read_flat(dict,ndict)||!read_flat(payload,np)||!read_flat(c->wins,nw))return false;
 prefix(c->active,c->prefix);if(c->prefix.back()!=nf)return false;c->offset.resize(nf+1);for(unsigned i=0;i<nf;i++){if(!counts[i])return false;c->offset[i+1]=c->offset[i]+counts[i];}if(c->offset.back()!=nr)return false;
 c->rects.reserve(nr);size_t at=0;bool ok=true;
 auto get=[&](unsigned n)->U{if(at+n>payload.size()){ok=false;return 0;}U v=0;for(unsigned i=0;i<n;i++)v|=U(payload[at++])<<(8*i);return v;};
 auto choose=[](int n,int k){U v=1;if(n<k)return U(0);for(int i=1;i<=k;i++)v=v*(n-i+1)/i;return v;};
 auto comb=[&](U v,int k)->U{U m=0;int hi=63;for(int i=k;i>=1;i--){while(hi>=i&&choose(hi,i)>v)--hi;if(hi<i-1){ok=false;return 0;}m|=bit(hi);v-=choose(hi,i);--hi;}if(v)ok=false;return m;};
 auto rectangle=[](unsigned z){int xl=z&7,xh=(z>>3)&7,yl=(z>>6)&7,yh=(z>>9)&7;U m=0;if(xh<xl||yh<yl)return m;for(int y=yl;y<=yh;y++)m|=(bit(xh-xl+1)-1)<<(8*y+xl);return m;};
 auto decode=[&](const std::array<U,64>&g)->U{unsigned z=get(1);if(z<64)return bit(z);if(z<128){if(z-64>=common.size()){ok=false;return 0;}return common[z-64];}if(z<192)return g[z-128];if(z<208){unsigned t=(z-192)*256+get(1);if(t>=4032){ok=false;return 0;}return t<2016?comb(t,2):~comb(t-2016,2);}if(z<224){unsigned t=(z-208)*256+get(1);if(t>=dict.size()){ok=false;return 0;}return dict[t];}if(z<240){unsigned t=(z-224)*256+get(1);return g[t>>6]^bit(t&63);}if(z<246){int k=3+(z-240)/2;U m=comb(get(k==3?2:3),k);return (z&1)?~m:m;}if(z==246){unsigned t=get(1);U v=get(2);if(t>=64||v>=2016){ok=false;return 0;}return g[t]^comb(v,2);}if(z==247)return get(8);if(z==248||z==249){U m=rectangle(get(2));return z==248?m:~m;}if(z==250){unsigned t=get(1);if(t>=64){ok=false;return 0;}return ~bit(t);}if(z==251)return ~U(0);ok=false;return 0;};
 for(unsigned j=0;j<462*64;j++)if(c->active[j>>6]&bit(j&63)){unsigned f=rank(c->active,c->prefix,j);auto g=geometry(j>>6,j&63);for(unsigned i=0;i<counts[f];i++){U a=decode(g),n=decode(g);if(!ok||!a||!n)return false;c->rects.push_back({a,n});}}
 if(at!=payload.size()||c->rects.size()!=nr)return false;
 ptr=sb.sections[1].data; left=sb.sections[1].size;
 if(!read_bytes(magic,8)||std::string(magic,8)!="KBNGAT01")return false;
 unsigned mode=read32(),nd=read32(),ng=read32();if(mode!=4||nd>57344||ng!=2||!read_flat(c->gatedict,nd))return false;
 unsigned n=read32();if(n>462*64||!read_flat(c->gateactive,462)||!read_flat(c->gatecodes,2*n))return false;prefix(c->gateactive,c->gateprefix);if(c->gateprefix.back()!=n)return false;for(auto code:c->gatecodes)if(code>=8192&&code-8192>=nd)return false;
 n=read32();if(n>462*64||!read_flat(c->wgateactive,462)||!read_flat(c->wgatecodes,2*n))return false;prefix(c->wgateactive,c->wgateprefix);if(c->wgateprefix.back()!=n)return false;for(auto code:c->wgatecodes)if(code>=8192&&code-8192>=nd)return false;
 c->bytes=sb.file_bytes;*raw=c.release();return true;
}
static void destroy(void*p){delete static_cast<Context*>(p);}
static size_t bytes(const void*p){return static_cast<const Context*>(p)->bytes;}
} // namespace detail
const DecoderSpec* decoder_kbnvkn(){static const DecoderSpec spec={"KBNvKN",WdlMode::UNBOUNDED,kbnvkn_detail::init,kbnvkn_detail::destroy,kbnvkn_detail::eval,kbnvkn_detail::bytes};return &spec;}
}

// KBPvKN one-sided exact WDL decoder, using geometric knight-square masks.
// Requires little-endian host and the SDK's exact promotion/capture providers.
#include "geometry.hpp"
#include "core/registry.hpp"
#include "../../../core/table_blob.hpp"
#include "core/inflate.hpp"
#include <algorithm>
#include <cstring>
#include <memory>
#include <thread>
#include <vector>
namespace syz { namespace kbpkn_detail {
using U=uint64_t; constexpr int R=64*64*64;
struct Context { size_t blob_sz=0; const EndgameRegistry* reg; std::vector<U> dict,active,gates;std::vector<uint32_t> prefix;std::vector<uint16_t> codes;unsigned offset[24]={};bool trans=false;unsigned proof=0; std::vector<uint32_t> losses; U losswk[24]={}; bool escape=false; };
inline U pred(int choice,const U* a,const U* prev1,const U* prev4,int i,int p){
 int b=i&63,k=(i>>6)&63,w=i>>12;
 switch(choice){
  case 0:return 0;case 1:return ~U(0);
  case 2:return b>=9&&b%8>0?a[i-9]:0;case 3:return b>=8&&b%8<7?a[i-7]:0;
  case 4:return k%8>0?a[i-64]:0;case 5:return k>=8?a[i-512]:0;
  case 6:return w%8>0?a[i-4096]:0;case 7:return w>=8?a[i-32768]:0;
  case 8:return b%8>=2?a[i-2]:0;case 9:return b>=16?a[i-16]:0;
  case 10:return b>=18&&b%8>=2?a[i-18]:0;case 11:return b>=16&&b%8<=5?a[i-14]:0;
  case 12:return k>=9&&k%8>0?a[i-576]:0;case 13:return k>=8&&k%8<7?a[i-448]:0;
  case 14:return w>=9&&w%8>0?a[i-36864]:0;case 15:return w>=8&&w%8<7?a[i-28672]:0;
  case 16:return p>=4?prev4[i]:0;case 17:return p%4?prev1[i]:0;
  case 18:return pred(2,a,prev1,prev4,i,p)|pred(3,a,prev1,prev4,i,p);
  case 19:return pred(2,a,prev1,prev4,i,p)&pred(3,a,prev1,prev4,i,p);
  case 20:return pred(4,a,prev1,prev4,i,p)|pred(5,a,prev1,prev4,i,p);
  case 21:return pred(4,a,prev1,prev4,i,p)&pred(5,a,prev1,prev4,i,p);
  case 22:return pred(6,a,prev1,prev4,i,p)|pred(7,a,prev1,prev4,i,p);
  case 23:return pred(6,a,prev1,prev4,i,p)&pred(7,a,prev1,prev4,i,p);
  case 24:return p>=4&&w>=8&&k>=8&&b>=8?prev4[i-32768-512-8]<<8:0;
  case 25:return p%4&&w%8&&k%8&&b%8?(prev1[i-4096-64-1]&0x7f7f7f7f7f7f7f7fULL)<<1:0;
  case 26:return b%8?a[i-1]:0;case 27:return b>=8?a[i-8]:0;
  default:abort();
 }
}
struct MemReader{const uint8_t*p;size_t n;size_t pos=0;bool read(void*dst,size_t k){if(k>n-pos)return false;if(k)std::memcpy(dst,p+pos,k);pos+=k;return true;}};
struct BlobRef{const uint8_t*ptr=nullptr;uint32_t len=0;};
inline bool take_blob(MemReader& f,BlobRef& out){uint32_t len;if(!f.read(&len,4)||len>f.n-f.pos)return false;out={f.p+f.pos,len};f.pos+=len;return true;}
inline int pi(int p){return ((p>>3)-1)*4+(p&3);}
inline unsigned row(int p,int w,int k,int b){return pi(p)*R+(w*64+k)*64+b;}
inline bool blackwin(const Context&c,int p,int w,unsigned i,int n){return (c.losswk[pi(p)]&bit(w))&&std::binary_search(c.losses.begin(),c.losses.end(),i*64+n);}
// Exact capture exit using the same lower providers as the SDK. No full move enumeration.
inline bool capture_escape(const Context&c,const Position&p){const auto&bb=BB();int w=p.sq[0],k=p.sq[1],b=p.sq[2],s=p.sq[3],n=p.sq[4];U pawn=bb.pawn_att[WHITE][s],occ=bit(w)|bit(k)|bit(b)|bit(s)|bit(n);U attack=bb.king[k]|bb.knight[n];if(!(attack&(bit(b)|bit(s))))return false;Position q=p;q.white_to_move=true;q.n_pieces=4;
 auto lower=[&](const Position&z){return c.reg->eval_subposition(z)<=WDL_DRAW;};
 if(attack&bit(b)){q.sq[2]=s;q.piece[2]=p.piece[3];q.sq[3]=n;q.piece[3]=p.piece[4];if((bb.king[k]&bit(b))&&!((bb.king[w]|pawn)&bit(b))){q.sq[1]=b;if(lower(q))return true;q.sq[1]=k;}if((bb.knight[n]&bit(b))&&!(pawn&bit(k))){q.sq[3]=b;if(lower(q))return true;q.sq[3]=n;}}
 if(attack&bit(s)){q.sq[2]=b;q.piece[2]=p.piece[2];q.sq[3]=n;q.piece[3]=p.piece[4];if((bb.king[k]&bit(s))&&!((bb.king[w]|bb.bishop_attacks(b,occ^bit(k)))&bit(s))){q.sq[1]=s;if(lower(q))return true;q.sq[1]=k;}if((bb.knight[n]&bit(s))&&!(bb.bishop_attacks(b,occ^bit(n))&bit(k))){q.sq[3]=s;if(lower(q))return true;}}
 return false;}
inline U mask(const Context&c,int s,int w,int k,int x){unsigned i=row(s,w,k,x);U a=c.active[i>>6],b=bit(i&63);if(!(a&b))return 0;unsigned j=c.prefix[i>>6]+__builtin_popcountll(a&(b-1));return c.dict[c.offset[pi(s)]+c.codes[j]];}
inline bool predicted(const Context&c,const Position&p){return (mask(c,p.sq[3],p.sq[0],p.sq[1],p.sq[c.trans?4:2])&bit(p.sq[c.trans?2:4]))&&!capture_escape(c,p);}
inline U gate_b(const Context&c,int s,int w,int k,int n){if(!c.proof)return 0;unsigned i=(pi(s)*4096+w*64+k)*2;return (c.gates[i+1]&bit(n))?c.gates[i]:0;}
inline bool proof_win(const Context&c,const Position&p){if(!(gate_b(c,p.sq[3],p.sq[0],p.sq[1],p.sq[4])&bit(p.sq[2])))return false;auto lower=[&](const Position&q){return c.reg->eval_subposition(q);};return net(p,lower,[&](const Position&q){return exit_win(q,lower);});}
inline uint8_t btm(const Context&c,const Position&p){int w=p.sq[0],k=p.sq[1],b=p.sq[2],s=p.sq[3],n=p.sq[4];unsigned i=row(s,w,k,b);if(blackwin(c,s,w,i,n))return WDL_WIN;if(predicted(c,p)||proof_win(c,p))return WDL_LOSS;return WDL_DRAW;}
inline uint8_t white(const Context&c,Position p){const auto&bb=BB();int w=p.sq[0],k=p.sq[1],b=p.sq[2],s=p.sq[3],n=p.sq[4];U occ=bit(w)|bit(k)|bit(b)|bit(s)|bit(n);bool check=bb.knight[n]&bit(w);U bm=check?0:bb.bishop_attacks(b,occ)&~occ,km=bb.king[w]&~(occ|bb.king[k]|bb.knight[n]);int pm=0;if(!check&&s<48&&!(occ&bit(s+8))){pm=1;if(s<16&&!(occ&bit(s+16)))pm=2;}
 auto lower=[&](const Position&q){return c.reg->eval_subposition(q);};if(exit_win(p,lower))return WDL_WIN;
 p.white_to_move=false;U x=c.trans?bm&mask(c,s,w,k,n):bm;while(x){p.sq[2]=pop_lsb(x);if(predicted(c,p))return WDL_WIN;}p.sq[2]=b;
 for(int j=1;j<=pm;j++){p.sq[3]=s+8*j;if(predicted(c,p))return WDL_WIN;}p.sq[3]=s;
 x=km;while(x){p.sq[0]=pop_lsb(x);if(predicted(c,p))return WDL_WIN;}p.sq[0]=w;
 if(c.proof){x=bm&gate_b(c,s,w,k,n);while(x){p.sq[2]=pop_lsb(x);if(proof_win(c,p))return WDL_WIN;}p.sq[2]=b;for(int j=1;j<=pm;j++){p.sq[3]=s+8*j;if(proof_win(c,p))return WDL_WIN;}p.sq[3]=s;x=km;while(x){p.sq[0]=pop_lsb(x);if(proof_win(c,p))return WDL_WIN;}p.sq[0]=w;}
 // All White winning options have been ruled out. A quiet child not in the
 // sparse Black-win relation proves at least a draw, with no lower lookup.
 if(bm|km||pm){x=bm;while(x){int z=pop_lsb(x);if(!blackwin(c,s,w,row(s,w,k,z),n))return WDL_DRAW;}x=km;while(x){int z=pop_lsb(x);if(!blackwin(c,s,z,row(s,z,k,b),n))return WDL_DRAW;}for(int j=1;j<=pm;j++)if(!blackwin(c,s+8*j,w,row(s+8*j,w,k,b),n))return WDL_DRAW;}
 // Rare all-losing/terminal positions use exact SDK move generation.
 p.white_to_move=true;return eval_by_1ply_lookahead(p,*c.reg,[&](const Position&q){return btm(c,q);});}
uint8_t eval(const void*ctx,const Position*pos){const auto&c=*static_cast<const Context*>(ctx);Position p=*pos;if(p.sq[3]&4)for(int i=0;i<5;i++)p.sq[i]^=7;return p.white_to_move?white(c,p):btm(c,p);}
bool init(void**ctx,const char*data_dir,const EndgameRegistry*reg){
 if(!reg||reg->mode!=WdlMode::UNBOUNDED)return false;
 for(auto m:{"KBPvK","KBvKN","KNvKP","KQBvKN","KRBvKN","KBBvKN","KBNvKN","KQBvK","KRBvK","KBBvK","KBNvK"})if(!reg->has_material(m))return false;
 auto c=std::make_unique<Context>();c->reg=reg;
 std::vector<uint8_t> tmp; size_t tmp_sz=0; if(!load_table_file(data_dir,"KBPvKN.syzbin",tmp,&tmp_sz))return false;
 MemReader f{tmp.data(),tmp_sz};
 char magic[4];if(!f.read(magic,4))return false;if(memcmp(magic,"KBD3",4))return false;
 uint32_t nc,tr,pr;if(!f.read(&nc,4)||!f.read(&tr,4)||!f.read(&pr,4)||nc<8||nc>28||tr>1||pr>2)return false;
 c->trans=tr;c->proof=pr;
 struct SliceBlobs{BlobRef sel,delta,box;};
 SliceBlobs blobs[24];
 for(int p=0;p<24;p++){if(!take_blob(f,blobs[p].sel)||!take_blob(f,blobs[p].delta))return false;if(pr&&!take_blob(f,blobs[p].box))return false;}
 uint32_t n;if(!f.read(&n,4)||n!=4388)return false;
 c->losses.resize(n);if(!f.read(c->losses.data(),n*4))return false;
 if(f.pos!=f.n||!std::is_sorted(c->losses.begin(),c->losses.end()))return false;
 for(auto key:c->losses){if(key>=24u*R*64u)return false;c->losswk[key/(R*64u)]|=bit((key/64u)%R/4096u);}

 c->active.resize(24*R/64);c->prefix.resize(24*R/64);if(pr)c->gates.resize(24*8192);
 std::vector<U> diag_buf[2];
 diag_buf[0].resize(4*R);diag_buf[1].resize(4*R);
 constexpr uint32_t HT_SIZE=131072u,HT_MASK=HT_SIZE-1u;
 struct WorkerScratch{
  std::vector<uint8_t> sel;std::vector<U> delta;std::vector<uint16_t> box;
  std::vector<U> ht_key;std::vector<uint16_t> ht_val,ht_gen;uint16_t gen=0;
 };
 WorkerScratch ws[4];
 for(int k=0;k<4;k++){
  ws[k].sel.resize(R);ws[k].delta.resize(R);if(pr)ws[k].box.resize(8192);
  ws[k].ht_key.resize(HT_SIZE);ws[k].ht_val.resize(HT_SIZE);ws[k].ht_gen.assign(HT_SIZE,0);
 }
 std::vector<U> local_dict[24];
 std::vector<uint16_t> local_codes[24];

 for(int d=0;d<=8;d++){
  U* cur_diag=diag_buf[d&1].data();
  const U* prev_diag=diag_buf[(d^1)&1].data();
  struct Task{int r,fl,p;};
  Task tasks[4];int nt=0;
  for(int fl=0;fl<4;fl++){int r=d-fl;if(r>=0&&r<6)tasks[nt++]={r,fl,4*r+fl};}
  uint8_t ok_flags[4]={};
  auto run_slice=[&](int ti){
   int r=tasks[ti].r,fl=tasks[ti].fl,p=tasks[ti].p;
   auto&w=ws[fl];
   if(!syz::inflate_raw(blobs[p].sel.ptr,blobs[p].sel.len,w.sel.data(),R))return;
   if(!syz::inflate_raw(blobs[p].delta.ptr,blobs[p].delta.len,reinterpret_cast<uint8_t*>(w.delta.data()),size_t(R)*8))return;
   if(pr){
    if(!syz::inflate_raw(blobs[p].box.ptr,blobs[p].box.len,reinterpret_cast<uint8_t*>(w.box.data()),8192*2))return;
    for(int b=0;b<8192;b++){unsigned v=w.box[b];if(v==4096)continue;if(v>4095)return;int x0=v&7,x1=(v>>3)&7,y0=(v>>6)&7,y1=(v>>9)&7;if(x0>x1||y0>y1)return;U z=0;for(int y=y0;y<=y1;y++)for(int x=x0;x<=x1;x++)z|=bit(y*8+x);c->gates[p*8192+b]=z;}
   }
   U* a=cur_diag+size_t(fl)*R;
   const U* prev1=(fl>0)?(prev_diag+size_t(fl-1)*R):nullptr;
   const U* prev4=(r>0)?(prev_diag+size_t(fl)*R):nullptr;
   uint16_t gen=++w.gen;
   uint32_t local_id=0;
   auto&ld=local_dict[p];auto&lc=local_codes[p];
   ld.reserve(24000);lc.reserve(160000);
   U* active_p=c->active.data()+size_t(p)*(R/64);
   for(int i=0;i<R;i++){
    uint8_t s_i=w.sel[i];
    if(s_i>=nc)return;
    U val=pred(s_i,a,prev1,prev4,i,p)^w.delta[i];
    a[i]=val;
    if(!val)continue;
    uint32_t h=static_cast<uint32_t>(((val^(val>>33))*0xff51afd7ed558ccdULL)>>47)&HT_MASK;
    while(w.ht_gen[h]==gen&&w.ht_key[h]!=val)h=(h+1u)&HT_MASK;
    uint16_t code;
    if(w.ht_gen[h]!=gen){
     if(local_id>=65536u)return;
     w.ht_gen[h]=gen;w.ht_key[h]=val;code=static_cast<uint16_t>(local_id++);w.ht_val[h]=code;ld.push_back(val);
    }else{code=w.ht_val[h];}
    active_p[i>>6]|=bit(i&63);lc.push_back(code);
   }
   ok_flags[ti]=1;
  };
  std::vector<std::thread> workers;
  for(int ti=1;ti<nt;ti++)workers.emplace_back(run_slice,ti);
  run_slice(0);
  for(auto&th:workers)th.join();
  for(int ti=0;ti<nt;ti++)if(!ok_flags[ti])return false;
 }

 size_t tot_dict=0,tot_codes=0;
 for(int p=0;p<24;p++){tot_dict+=local_dict[p].size();tot_codes+=local_codes[p].size();}
 c->dict.reserve(tot_dict);c->codes.reserve(tot_codes);
 for(int p=0;p<24;p++){
  c->offset[p]=static_cast<unsigned>(c->dict.size());
  c->dict.insert(c->dict.end(),local_dict[p].begin(),local_dict[p].end());
  c->codes.insert(c->codes.end(),local_codes[p].begin(),local_codes[p].end());
 }
 uint32_t sum=0;for(unsigned i=0;i<c->active.size();i++){c->prefix[i]=sum;sum+=__builtin_popcountll(c->active[i]);}
 c->blob_sz=tmp_sz; *ctx=c.release();return true;
}
void destroy(void*ctx){delete static_cast<Context*>(ctx);}
size_t ext_bytes(const void*ctx){return static_cast<const Context*>(ctx)->blob_sz;}
} const DecoderSpec* decoder_kbpvkn(){static const DecoderSpec s={"KBPvKN",WdlMode::UNBOUNDED,kbpkn_detail::init,kbpkn_detail::destroy,kbpkn_detail::eval,kbpkn_detail::ext_bytes};return &s;}}

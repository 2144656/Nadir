#include "kqpvkp_logic.hpp"
#include "kqpvkp_tactics.hpp"
#include "data_r2.hpp"
#include <iterator>
namespace syz { namespace decoders_5p { namespace {
using namespace kqp;
using namespace kqp::data;
struct Ctx { const EndgameRegistry* reg; };
inline int group_index(const uint64_t* pres,const uint16_t* pref,unsigned g){uint64_t w=pres[g>>6],b=bit(g&63);return (w&b)?int(pref[g>>6]+popcount64(w&(b-1))):-1;}
inline unsigned wp_id(const Position& p){return ((p.sq[3]>>3)-1)*4+(p.sq[3]&3);}
inline uint32_t get24(const uint8_t* p){return load_u32_le(p)&0xffffffu;}
inline unsigned getbits(const uint8_t* a,unsigned i,unsigned n){unsigned off=i*n;return (load_u32_le(a+(off>>3))>>(off&7))&((1u<<n)-1);}
inline unsigned transform_sq(unsigned q,unsigned t){if(t&1)q^=7;if(t&2)q^=56;if(t&4)q=((q&7)<<3)|(q>>3);return q;}
inline bool uniform(unsigned plane,unsigned wk){unsigned code=getbits(type_codes,plane,type_bits);if(code<16)return code!=0;return (type_dict[(code>>3)-2]>>transform_sq(wk,code&7))&1;}
inline bool nonloss(const Position& p){
 unsigned plane=((p.sq[4]-8)*64u+p.sq[1])*24u+wp_id(p),si=getbits(support_ids,plane,support_bits),k=transform_sq(p.sq[0],si&7);
 uint64_t m=support_dict[si>>3],b=bit(k);if(!(m&b))return uniform(plane,p.sq[0]);
 unsigned rank=popcount64(m&(b-1)),low=plane_low[plane];
 unsigned start=low+((unsigned(plane_high[plane>>6])+(low<plane_low[plane&~63u]))<<16);
 unsigned off=start,n=rank;
 for(;;){uint64_t v=load_u64_le(huff_stream+(off>>3))>>(off&7);unsigned j=huff_jump[v&255],sym,len;
  if(j&0x8000){sym=(j&0x7fff)>>4;len=j&15;}else{int node=j;len=8;while(node>=0){node=int16_t((v>>len&1)?huff_right[node]:huff_left[node]);++len;}sym=-node-1;}
  unsigned bucket=sym>>3,width=(bucket&&sym<128)?bucket-1:0;
  if(n==0){if(!sym)return uniform(plane,p.sq[0]);if(sym>=128){rank-=sym-127;n=rank;off=start;continue;}unsigned id=(1u<<width)+((v>>len)&((1u<<width)-1));return (d_orbit[id-1]>>transform_sq(p.sq[2],sym&7))&1;}
  --n;off+=len+width;
 }
}
inline bool win(const Position& p){unsigned g=(p.sq[4]-8)*4096u+p.sq[0]*64u+p.sq[1];int i=group_index(w_presence,w_prefix,g);if(i<0)return false;uint64_t m=w_qdict[w_qids[i]],b=bit(p.sq[2]);if(!(m&b))return false;unsigned j=w_base[i]+popcount64(m&(b-1));return (get24(w_masks+3u*w_ids[j])>>wp_id(p))&1;}
bool init(void** raw,const char* data_dir,const EndgameRegistry* reg){if(!reg||!kqp::data::load_syzbin(data_dir))return false;for(auto m:{"KQPvK","KPvKP","KQvKP","KRvKP","KBvKP","KNvKP","KQvKQ","KPvK","KQvK","KQvKR","KQvKB","KQvKN","KQQvK","KQRvK","KQBvK","KQNvK"})if(!reg->has_material(m))return false;*raw=new Ctx{reg};return true;}
void destroy(void* raw){delete static_cast<Ctx*>(raw);}
size_t ext_bytes(const void*){return kqp::data::loaded_bytes();}
uint8_t eval(const void* raw,const Position* pos){const auto* c=static_cast<const Ctx*>(raw);Position p=canonical(*pos);if(p.white_to_move)return grouped_white(p,wrare,wrare_off);auto sub=[&](const Position& ch){return c->reg->eval_subposition(ch);};uint8_t v=base_given_quiet(p,quiet_reconstructed(p,wrare,wrare_off),sub);if(v==WDL_WIN||p.sq[4]>=16)return v;uint64_t occ=BB().occupancy(p);if(!quiet_promo(p,occ)||promo_loses(p,occ,sub))return v;if(win(p))return WDL_WIN;bool draw=v==WDL_DRAW||nonloss(p);unsigned kr=p.sq[3]/8-1,pf=p.sq[3]&3,bp=p.sq[4]-8,wk=p.sq[0],bk=p.sq[1];
 if(draw&&v==WDL_LOSS){if(allow_upper2(kr,pf,bp,wk,bk)&&r2::fork_win(p,sub))return WDL_LOSS;
 }
 if(allow_lower2(kr,pf,bp,wk,bk)){uint8_t t=r2::check_capture(p,sub,draw?WDL_WIN:WDL_DRAW);if(t==WDL_WIN)return WDL_WIN;if(t==WDL_DRAW)draw=true;}
 if(draw)return WDL_DRAW;
 return WDL_LOSS;
}
}} // namespaces
const DecoderSpec* decoder_kqpvkp(){static const DecoderSpec s={"KQPvKP",WdlMode::UNBOUNDED,decoders_5p::init,decoders_5p::destroy,decoders_5p::eval,decoders_5p::ext_bytes};return &s;}
} // syz

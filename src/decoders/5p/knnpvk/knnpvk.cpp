#define KNNP_USE_GATES
#include "knnp_rules.hpp"
#include <algorithm>
namespace syz {
namespace knnp_detail {
static bool white_draw(const Ctx& c,int w,int b,int n,int m,int p){
 uint32_t ds=gate_depths(w,p,b); if(!ds)return false;
 const int pi=(p/8-1)*4+(p&3);const U nn=bit(n)|bit(m);
 while(ds){
  int d=ctz64(ds)/8+1;ds&=ds-1;
  if(d>=3&&(nn&~knight_support[d-3][pi]))continue;
  if(cert(c,d,w,b,n,m,p))return true;
 }
 return false;
}
static uint8_t eval(const void* raw,const Position* pos){
 const auto& c=*static_cast<const Ctx*>(raw);
 int w=pos->sq[0],b=pos->sq[1],n=pos->sq[2],m=pos->sq[3],p=pos->sq[4];
 if(p&4){w^=7;b^=7;n^=7;m^=7;p^=7;}
 if(pos->white_to_move)return white_draw(c,w,b,n,m,p)?WDL_DRAW:WDL_WIN;
 U at=attacks(w,n,m,p),moves=BB().king[b]&~at;
 if(!moves)return (at&bit(b))?WDL_LOSS:WDL_DRAW;
 if((moves&bit(p))&&nn_draw(c,w,p,n,m))return WDL_DRAW;
 if((moves&bit(n))&&np_draw(c,w,n,m,p))return WDL_DRAW;
 if((moves&bit(m))&&np_draw(c,w,m,n,p))return WDL_DRAW;
 moves&=bk_gate[(p/8-1)*4+(p&3)]&~(bit(n)|bit(m)|bit(p));
 // Every quiet legal king move is a legal White-to-move child.
 while(moves){int s=pop_lsb(moves);if(white_draw(c,w,s,n,m,p))return WDL_DRAW;}
 return WDL_LOSS;
}
static bool init(void** ctx,const char*,const EndgameRegistry* reg){
 if(!reg)return false;
 auto nn=reg->find("KNNvK"),np=reg->find("KNPvK");if(!nn||!np)return false;
 *ctx=new Ctx{nn,np};return true;
}
static void destroy(void* ctx){delete static_cast<Ctx*>(ctx);}
}
const DecoderSpec* decoder_knnpvk(){static const DecoderSpec spec={"KNNPvK",WdlMode::UNBOUNDED,knnp_detail::init,knnp_detail::destroy,knnp_detail::eval,nullptr};return &spec;}
}

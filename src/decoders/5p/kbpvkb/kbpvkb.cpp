// KBPvKB, unbounded WDL. No Fathom dependency at runtime.
#include "decoder.hpp"
#include "core/registry.hpp"
#include "../../../core/table_blob.hpp"
#include <new>
#include <string>
#include <cstdio>
#include <memory>
namespace syz { namespace {
struct Ctx { kbp::Decoder dec; const EndgameRegistry* reg=nullptr; size_t blob_sz=0; };
static bool init_fn(void** out,const char* data_dir,const EndgameRegistry* reg){
 if(!reg)return false;
 for(auto name:{"KBvKP","KBPvK","KQBvK","KRBvK","KBBvK","KBNvK","KQBvKB","KRBvKB","KBBvKB","KBNvKB"})if(!reg->has_material(name))return false;
 auto ctx=std::make_unique<Ctx>();ctx->reg=reg;
 std::vector<uint8_t> tmp; if(!load_table_file(data_dir,"KBPvKB.syzbin",tmp,&ctx->blob_sz))return false;
 try{ctx->dec.load_mem(tmp.data(),ctx->blob_sz);}catch(const std::exception&e){fprintf(stderr,"KBPvKB: %s\n",e.what());return false;}
 *out=ctx.release();return true;
}
static void destroy_fn(void* p){delete static_cast<Ctx*>(p);}
static size_t ext_bytes_fn(const void* p){return static_cast<const Ctx*>(p)->blob_sz;}
static uint8_t eval_fn(const void* p,const Position* pos){const auto&c=*static_cast<const Ctx*>(p);return c.dec.eval(*pos,[&](const Position&s){return c.reg->eval_subposition(s);});}
}
const DecoderSpec* decoder_kbpvkb(){static const DecoderSpec spec={"KBPvKB",WdlMode::UNBOUNDED,init_fn,destroy_fn,eval_fn,ext_bytes_fn};return &spec;}
}

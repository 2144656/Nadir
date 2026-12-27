#include "../../../core/table_blob.hpp"
#include "rect5.hpp"
#include <memory>
namespace syz {
namespace {
struct Ctx{SyzBinContainer syzbin;knpq::RectPacked data;const EndgameRegistry*reg;};
bool init(void**out,const char*data_dir,const EndgameRegistry*reg){if(!reg)return false;for(const char* m:{"KNPvK","KQvKP","KQvKN","KQNvKQ","KRNvKQ","KBNvKQ","KNNvKQ","KQNvK","KRNvK","KBNvK","KNNvK"})if(!reg->has_material(m))return false;try{auto c=std::make_unique<Ctx>();c->reg=reg;if(!c->syzbin.load(data_dir,"KNPvKQ.syzbin")||c->syzbin.sections.size()!=2)return false;c->data.load_mem(c->syzbin.sections[1].data,c->syzbin.sections[1].size,c->syzbin.sections[0].data,c->syzbin.sections[0].size);*out=c.release();return true;}catch(...){return false;}}
void destroy(void*ctx){delete static_cast<Ctx*>(ctx);}
size_t ext_bytes(const void*ctx){return static_cast<const Ctx*>(ctx)->syzbin.file_bytes;}
uint8_t eval(const void*ctx,const Position*p){const auto&c=*static_cast<const Ctx*>(ctx);return c.data.eval(*p,[&](const Position&s){return c.reg->eval_subposition(s);});}
}
const DecoderSpec* decoder_knpvkq(){static const DecoderSpec s={"KNPvKQ",WdlMode::UNBOUNDED,init,destroy,eval,ext_bytes};return &s;}
}

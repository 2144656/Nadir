#include "../../../core/registry.hpp"
#include "kbvkn_data.hpp"

namespace syz {
namespace decoders_4p {
namespace {

uint8_t kbvkn_eval(const void*, const Position* p) {
    return kbvkn_detail::eval(p->sq[0], p->sq[1], p->sq[2], p->sq[3], p->white_to_move);
}

}  // namespace
}  // namespace decoders_4p

const DecoderSpec* decoder_kbvkn() {
    static const DecoderSpec spec = {
        "KBvKN", WdlMode::UNBOUNDED, nullptr, nullptr, decoders_4p::kbvkn_eval, nullptr
    };
    return &spec;
}

}  // namespace syz

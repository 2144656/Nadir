#include "../../../core/registry.hpp"
#include "../../../core/types.hpp"

namespace syz {
namespace decoders_3p {

static uint8_t kbvk_eval(const void*, const Position*) {
    return WDL_DRAW;
}

}  // namespace decoders_3p

const DecoderSpec* decoder_kbvk() {
    static const DecoderSpec spec = {
        "KBvK",
        WdlMode::UNBOUNDED,
        nullptr,
        nullptr,
        decoders_3p::kbvk_eval,
        nullptr,
    };
    return &spec;
}

}  // namespace syz

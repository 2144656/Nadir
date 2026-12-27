#include "../../../core/registry.hpp"
#include "../../../core/types.hpp"

namespace syz {
namespace decoders_3p {

static uint8_t knvk_eval(const void*, const Position*) {
    return WDL_DRAW;
}

}  // namespace decoders_3p

const DecoderSpec* decoder_knvk() {
    static const DecoderSpec spec = {
        "KNvK",
        WdlMode::UNBOUNDED,
        nullptr,
        nullptr,
        decoders_3p::knvk_eval,
        nullptr,
    };
    return &spec;
}

}  // namespace syz

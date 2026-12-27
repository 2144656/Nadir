#pragma once

#include "../../core/registry.hpp"

namespace syz {

const DecoderSpec* decoder_kqvk();
const DecoderSpec* decoder_krvk();
const DecoderSpec* decoder_kbvk();
const DecoderSpec* decoder_knvk();
const DecoderSpec* decoder_kpvk();

inline bool register_3p_decoders(EndgameRegistry& reg) {
    return reg.register_decoder(decoder_kqvk()) &&
           reg.register_decoder(decoder_krvk()) &&
           reg.register_decoder(decoder_kbvk()) &&
           reg.register_decoder(decoder_knvk()) &&
           reg.register_decoder(decoder_kpvk());
}

}  // namespace syz

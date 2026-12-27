#pragma once

#include "../../core/registry.hpp"

namespace syz {

// All 20 pawnless 4-piece decoders (4, 0) — registered first so (4, 1) promotion providers exist.
const DecoderSpec* decoder_kqqvk();
const DecoderSpec* decoder_kqrvk();
const DecoderSpec* decoder_kqbvk();
const DecoderSpec* decoder_kqnvk();
const DecoderSpec* decoder_krrvk();
const DecoderSpec* decoder_krbvk();
const DecoderSpec* decoder_krnvk();
const DecoderSpec* decoder_kbbvk();
const DecoderSpec* decoder_kbnvk();
const DecoderSpec* decoder_knnvk();
const DecoderSpec* decoder_kbvkb();
const DecoderSpec* decoder_kbvkn();
const DecoderSpec* decoder_knvkn();
const DecoderSpec* decoder_kqvkb();
const DecoderSpec* decoder_kqvkn();
const DecoderSpec* decoder_kqvkr();
const DecoderSpec* decoder_kqvkq();
const DecoderSpec* decoder_krvkr();
const DecoderSpec* decoder_krvkb();
const DecoderSpec* decoder_krvkn();

// All 8 single-pawn 4-piece decoders (4, 1).
const DecoderSpec* decoder_kqpvk();
const DecoderSpec* decoder_krpvk();
const DecoderSpec* decoder_kbpvk();
const DecoderSpec* decoder_knpvk();
const DecoderSpec* decoder_kqvkp();
const DecoderSpec* decoder_krvkp();
const DecoderSpec* decoder_kbvkp();
const DecoderSpec* decoder_knvkp();

// All 2 two-pawn 4-piece decoders (4, 2) — registered after (4, 1) promotion targets.
const DecoderSpec* decoder_kppvk();
const DecoderSpec* decoder_kpvkp();

inline bool register_4p_decoders(EndgameRegistry& reg) {
    return reg.register_decoder(decoder_kqqvk()) &&
           reg.register_decoder(decoder_kqrvk()) &&
           reg.register_decoder(decoder_kqbvk()) &&
           reg.register_decoder(decoder_kqnvk()) &&
           reg.register_decoder(decoder_krrvk()) &&
           reg.register_decoder(decoder_krbvk()) &&
           reg.register_decoder(decoder_krnvk()) &&
           reg.register_decoder(decoder_kbbvk()) &&
           reg.register_decoder(decoder_kbnvk()) &&
           reg.register_decoder(decoder_knnvk()) &&
           reg.register_decoder(decoder_kbvkb()) &&
           reg.register_decoder(decoder_kbvkn()) &&
           reg.register_decoder(decoder_knvkn()) &&
           reg.register_decoder(decoder_kqvkb()) &&
           reg.register_decoder(decoder_kqvkn()) &&
           reg.register_decoder(decoder_kqvkr()) &&
           reg.register_decoder(decoder_kqvkq()) &&
           reg.register_decoder(decoder_krvkr()) &&
           reg.register_decoder(decoder_krvkb()) &&
           reg.register_decoder(decoder_krvkn()) &&
           reg.register_decoder(decoder_kqpvk()) &&
           reg.register_decoder(decoder_krpvk()) &&
           reg.register_decoder(decoder_kbpvk()) &&
           reg.register_decoder(decoder_knpvk()) &&
           reg.register_decoder(decoder_kqvkp()) &&
           reg.register_decoder(decoder_krvkp()) &&
           reg.register_decoder(decoder_kbvkp()) &&
           reg.register_decoder(decoder_knvkp()) &&
           reg.register_decoder(decoder_kppvk()) &&
           reg.register_decoder(decoder_kpvkp());
}

}  // namespace syz

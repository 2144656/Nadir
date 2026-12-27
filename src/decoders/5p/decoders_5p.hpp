#pragma once

#include "../../core/registry.hpp"

namespace syz {

// -----------------------------------------------------------------------------
// Symbolic 5-piece decoders (93 total: 72 built-in + 21 external .syzbin).
// The remaining 17 five-piece classes (10 multi-pawn + 7 large 3v2 classes) are
// served by dynamically loaded .nndec neural decoders in tables/unbounded/.
// -----------------------------------------------------------------------------

// Pawnless 4v1 (20 built-in)
const DecoderSpec* decoder_kqqqvk();
const DecoderSpec* decoder_kqqrvk();
const DecoderSpec* decoder_kqqbvk();
const DecoderSpec* decoder_kqqnvk();
const DecoderSpec* decoder_kqrrvk();
const DecoderSpec* decoder_kqrbvk();
const DecoderSpec* decoder_kqrnvk();
const DecoderSpec* decoder_kqbbvk();
const DecoderSpec* decoder_kqbnvk();
const DecoderSpec* decoder_kqnnvk();
const DecoderSpec* decoder_krrrvk();
const DecoderSpec* decoder_krrbvk();
const DecoderSpec* decoder_krrnvk();
const DecoderSpec* decoder_krbbvk();
const DecoderSpec* decoder_krbnvk();
const DecoderSpec* decoder_krnnvk();
const DecoderSpec* decoder_kbbbvk();
const DecoderSpec* decoder_kbbnvk();
const DecoderSpec* decoder_kbnnvk();
const DecoderSpec* decoder_knnnvk();

// Pawnless 3v2 (39 symbolic: 32 built-in + 7 external .syzbin; KRBvKQ is neural)
const DecoderSpec* decoder_kqqvkb();
const DecoderSpec* decoder_kqqvkn();
const DecoderSpec* decoder_kqqvkr();
const DecoderSpec* decoder_kqrvkb();
const DecoderSpec* decoder_kqrvkn();
const DecoderSpec* decoder_kqrvkr();
const DecoderSpec* decoder_kqbvkb();
const DecoderSpec* decoder_kqbvkn();
const DecoderSpec* decoder_kqnvkb();
const DecoderSpec* decoder_kqnvkn();
const DecoderSpec* decoder_kqbvkr();
const DecoderSpec* decoder_kqnvkr();
const DecoderSpec* decoder_kqqvkq();
const DecoderSpec* decoder_kqrvkq();
const DecoderSpec* decoder_krbvkb();
const DecoderSpec* decoder_krbvkn();
const DecoderSpec* decoder_krnvkb();
const DecoderSpec* decoder_krnvkn();
const DecoderSpec* decoder_krrvkb();
const DecoderSpec* decoder_krrvkn();
const DecoderSpec* decoder_krrvkr();
const DecoderSpec* decoder_kbbvkb();
const DecoderSpec* decoder_kbbvkn();
const DecoderSpec* decoder_kbbvkq();
const DecoderSpec* decoder_kbbvkr();
const DecoderSpec* decoder_kbnvkb();
const DecoderSpec* decoder_kbnvkn();
const DecoderSpec* decoder_kbnvkq();
const DecoderSpec* decoder_knnvkb();
const DecoderSpec* decoder_knnvkn();
const DecoderSpec* decoder_knnvkq();
const DecoderSpec* decoder_knnvkr();
const DecoderSpec* decoder_kqbvkq();
const DecoderSpec* decoder_krbvkr();
const DecoderSpec* decoder_krnvkq();
const DecoderSpec* decoder_krrvkq();
const DecoderSpec* decoder_kbnvkr();
const DecoderSpec* decoder_kqnvkq();
const DecoderSpec* decoder_krnvkr();

// Pawnful 4v1 (12 built-in; KPPPvK, KBPPvK, KNPPvK are neural)
const DecoderSpec* decoder_kqqpvk();
const DecoderSpec* decoder_kqbpvk();
const DecoderSpec* decoder_kqrpvk();
const DecoderSpec* decoder_kqnpvk();
const DecoderSpec* decoder_kqppvk();
const DecoderSpec* decoder_krppvk();
const DecoderSpec* decoder_krrpvk();
const DecoderSpec* decoder_krnpvk();
const DecoderSpec* decoder_krbpvk();
const DecoderSpec* decoder_kbnpvk();
const DecoderSpec* decoder_knnpvk();
const DecoderSpec* decoder_kbbpvk();

// Pawnful 3v2 (22 symbolic: 8 built-in + 14 external .syzbin; remaining 13 are neural)
const DecoderSpec* decoder_kqqvkp();
const DecoderSpec* decoder_kqrvkp();
const DecoderSpec* decoder_kqbvkp();
const DecoderSpec* decoder_kqnvkp();
const DecoderSpec* decoder_kqpvkb();
const DecoderSpec* decoder_kqpvkn();
const DecoderSpec* decoder_kqpvkr();
const DecoderSpec* decoder_krrvkp();
const DecoderSpec* decoder_krbvkp();
const DecoderSpec* decoder_krnvkp();
const DecoderSpec* decoder_kqpvkp();
const DecoderSpec* decoder_kppvkq();
const DecoderSpec* decoder_kbbvkp();
const DecoderSpec* decoder_knpvkq();
const DecoderSpec* decoder_kbpvkq();
const DecoderSpec* decoder_krpvkb();
const DecoderSpec* decoder_krpvkq();
const DecoderSpec* decoder_kbnvkp();
const DecoderSpec* decoder_krpvkn();
const DecoderSpec* decoder_kbpvkb();
const DecoderSpec* decoder_knpvkn();
const DecoderSpec* decoder_kbpvkn();

inline bool register_5p_decoders(EndgameRegistry& reg) {
    return reg.register_decoder(decoder_kqqqvk()) &&
           reg.register_decoder(decoder_kqqrvk()) &&
           reg.register_decoder(decoder_kqqbvk()) &&
           reg.register_decoder(decoder_kqqnvk()) &&
           reg.register_decoder(decoder_kqrrvk()) &&
           reg.register_decoder(decoder_kqrbvk()) &&
           reg.register_decoder(decoder_kqrnvk()) &&
           reg.register_decoder(decoder_kqbbvk()) &&
           reg.register_decoder(decoder_kqbnvk()) &&
           reg.register_decoder(decoder_kqnnvk()) &&
           reg.register_decoder(decoder_krrrvk()) &&
           reg.register_decoder(decoder_krrbvk()) &&
           reg.register_decoder(decoder_krrnvk()) &&
           reg.register_decoder(decoder_krbbvk()) &&
           reg.register_decoder(decoder_krbnvk()) &&
           reg.register_decoder(decoder_krnnvk()) &&
           reg.register_decoder(decoder_kbbbvk()) &&
           reg.register_decoder(decoder_kbbnvk()) &&
           reg.register_decoder(decoder_kbnnvk()) &&
           reg.register_decoder(decoder_knnnvk()) &&
           reg.register_decoder(decoder_kqqvkb()) &&
           reg.register_decoder(decoder_kqqvkn()) &&
           reg.register_decoder(decoder_kqqvkr()) &&
           reg.register_decoder(decoder_kqrvkb()) &&
           reg.register_decoder(decoder_kqrvkn()) &&
           reg.register_decoder(decoder_kqrvkr()) &&
           reg.register_decoder(decoder_kqbvkb()) &&
           reg.register_decoder(decoder_kqbvkn()) &&
           reg.register_decoder(decoder_kqnvkb()) &&
           reg.register_decoder(decoder_kqnvkn()) &&
           reg.register_decoder(decoder_kqbvkr()) &&
           reg.register_decoder(decoder_kqnvkr()) &&
           reg.register_decoder(decoder_kqqvkq()) &&
           reg.register_decoder(decoder_kqrvkq(), true) &&
           reg.register_decoder(decoder_krbvkb()) &&
           reg.register_decoder(decoder_krbvkn()) &&
           reg.register_decoder(decoder_krnvkb()) &&
           reg.register_decoder(decoder_krnvkn()) &&
           reg.register_decoder(decoder_krrvkb()) &&
           reg.register_decoder(decoder_krrvkn()) &&
           reg.register_decoder(decoder_krrvkr()) &&
           reg.register_decoder(decoder_kbbvkb()) &&
           reg.register_decoder(decoder_kbbvkn()) &&
           reg.register_decoder(decoder_kbbvkq()) &&
           reg.register_decoder(decoder_kbbvkr()) &&
           reg.register_decoder(decoder_kbnvkb()) &&
           reg.register_decoder(decoder_kbnvkn(), true) &&
           reg.register_decoder(decoder_kbnvkq()) &&
           reg.register_decoder(decoder_knnvkb()) &&
           reg.register_decoder(decoder_knnvkn()) &&
           reg.register_decoder(decoder_knnvkq(), true) &&
           reg.register_decoder(decoder_knnvkr()) &&
           reg.register_decoder(decoder_kqbvkq(), true) &&
           reg.register_decoder(decoder_krbvkr()) &&
           reg.register_decoder(decoder_krnvkq(), true) &&
           reg.register_decoder(decoder_krrvkq(), true) &&
           reg.register_decoder(decoder_kbnvkr()) &&
           reg.register_decoder(decoder_kqnvkq(), true) &&
           reg.register_decoder(decoder_krnvkr()) &&
           reg.register_decoder(decoder_kqqpvk()) &&
           reg.register_decoder(decoder_kqbpvk()) &&
           reg.register_decoder(decoder_kqrpvk()) &&
           reg.register_decoder(decoder_kqnpvk()) &&
           reg.register_decoder(decoder_kqppvk()) &&
           reg.register_decoder(decoder_krppvk()) &&
           reg.register_decoder(decoder_krrpvk()) &&
           reg.register_decoder(decoder_krnpvk()) &&
           reg.register_decoder(decoder_krbpvk()) &&
           reg.register_decoder(decoder_kbnpvk()) &&
           reg.register_decoder(decoder_knnpvk()) &&
           reg.register_decoder(decoder_kbbpvk()) &&
           reg.register_decoder(decoder_kqqvkp()) &&
           reg.register_decoder(decoder_kqrvkp()) &&
           reg.register_decoder(decoder_kqbvkp()) &&
           reg.register_decoder(decoder_kqnvkp()) &&
           reg.register_decoder(decoder_kqpvkb()) &&
           reg.register_decoder(decoder_kqpvkn()) &&
           reg.register_decoder(decoder_kqpvkr()) &&
           reg.register_decoder(decoder_krrvkp()) &&
           reg.register_decoder(decoder_krbvkp(), true) &&
           reg.register_decoder(decoder_krnvkp(), true) &&
           reg.register_decoder(decoder_kqpvkp(), true) &&
           reg.register_decoder(decoder_kppvkq(), true) &&
           reg.register_decoder(decoder_kbbvkp(), true) &&
           reg.register_decoder(decoder_knpvkq(), true) &&
           reg.register_decoder(decoder_kbpvkq(), true) &&
           reg.register_decoder(decoder_krpvkb(), true) &&
           reg.register_decoder(decoder_krpvkq(), true) &&
           reg.register_decoder(decoder_kbnvkp(), true) &&
           reg.register_decoder(decoder_krpvkn(), true) &&
           reg.register_decoder(decoder_kbpvkb(), true) &&
           reg.register_decoder(decoder_knpvkn(), true) &&
           reg.register_decoder(decoder_kbpvkn(), true);
}

}  // namespace syz

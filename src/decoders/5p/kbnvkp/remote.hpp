#pragma once
#include <algorithm>
#include "pawn_net.hpp"
namespace syz::kbn_net {
// Exhaustive finite support: rank-6/7 quiet WTM remote draws (BK >2 from both minors).
// All remaining remote states win. Generated from canonical Fathom census.
static constexpr U remote_k[8]={0x0000000000020700ULL,0x0510080000000081ULL,0x0a00000000000000ULL,0x1500000000000080ULL,0x0000000000020700ULL,0x1018100000000000ULL,0x0000080000000080ULL,0x0000000000000000ULL};
static constexpr uint32_t remote_keys[]={0x103881f7u,0x103891f7u,0x1038a1f7u,0x103911f7u,0x11034e31u,0x11074e31u,0x110b4e31u,0x110f4e31u,0x11134e31u,0x11174e31u,0x111b4e31u,0x111f4e31u,0x11234e31u,0x11274e31u,0x11280819u,0x112b4e31u,0x112f4e31u,0x11334e31u,0x11374e31u,0x113b4e31u,0x113f4e31u,0x11434e31u,0x11587819u,0x115878a0u,0x115c7819u,0x115c78a0u,0x115f4e31u,0x116ab460u,0x117f4e31u,0x119f4e31u,0x11bf4e31u,0x11db4e31u,0x11df4e31u,0x11e3a822u,0x11eb8819u,0x11eb8822u,0x11eb88a0u,0x11fb4e31u,0x11ff4e31u,0x12e7b863u,0x12ef98e1u,0x13147922u,0x13347922u,0x13a388a4u,0x13a38922u,0x13a788a4u,0x13a78922u,0x13ebc8a4u,0x13f3a922u,0x143881f7u,0x143891f7u,0x1438a1f7u,0x143911f7u,0x153ac1f9u,0x153b41f9u,0x153bc1f9u,0x158b3668u,0x16147ae9u,0x16347ae9u,0x166ebc38u};
inline bool remote(const Geo&g){return g.p>=40&&BB().chebyshev[g.k][g.b]>2&&BB().chebyshev[g.k][g.n]>2;}
inline unsigned pawn_index(int p){return ((p>>3)-1)*4+(p&3);}
inline bool remote_draw(const Geo&g){unsigned j=pawn_index(g.p);if(!(remote_k[j-16]&bit(g.k)))return false;uint32_t key=(j<<24)|(g.w<<18)|(g.k<<12)|(g.b<<6)|g.n;return std::binary_search(std::begin(remote_keys),std::end(remote_keys),key);}
}

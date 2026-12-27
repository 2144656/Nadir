// Exact symbolic WDL decoder for KQNvKR (unbounded).
#include "../../../core/registry.hpp"
#include "../../../core/bitboards.hpp"
#include "../../../core/canonical.hpp"
#include "../../../core/lemmas.hpp"
#include <algorithm>
namespace syz { namespace kqnvkr_detail {
using U=uint64_t;
struct P {int a,k,q,n,r;};
struct Moves {U km,rm; bool check;};
struct Ctx {const EndgameRegistry::Entry *qvr,*rvn;};
static bool init(void** c,const char*,const EndgameRegistry* reg){auto q=reg->find("KQvKR"),r=reg->find("KRvKN");if(!q||!r)return false;*c=new Ctx{q,r};return true;}
static void destroy(void* c){delete static_cast<Ctx*>(c);}
static int sub(const EndgameRegistry::Entry* e,int a,int k,int q,int n,bool w,PieceType u,PieceType v){Position p{};p.n_pieces=4;p.white_to_move=w;p.ep_sq=NO_EP;p.sq[0]=a;p.sq[1]=k;p.sq[2]=q;p.sq[3]=n;p.piece[0]=make_piece(WHITE,PT_KING);p.piece[1]=make_piece(BLACK,PT_KING);p.piece[2]=make_piece(WHITE,u);p.piece[3]=make_piece(BLACK,v);return EndgameRegistry::eval_direct(*e,p);}
static int capq(const Ctx& c,P p,bool king){if(king)p.k=p.q;else p.r=p.q;return 2-sub(c.rvn,p.k,p.a,p.r,p.n,false,PT_ROOK,PT_KNIGHT);}
static int capn(const Ctx& c,P p,bool king){if(king)p.k=p.n;else p.r=p.n;return 2-sub(c.qvr,p.a,p.k,p.q,p.r,true,PT_QUEEN,PT_ROOK);}
static Moves black_moves(P p){const auto& bb=BB();U a=bit(p.a),k=bit(p.k),q=bit(p.q),n=bit(p.n),r=bit(p.r),occ=a|k|q|n|r;U qa=bb.queen_attacks(p.q,occ^k),na=bb.knight[p.n];U km=bb.king[p.k]&~(a|r|bb.king[p.a]|qa|na);U rm=bb.rook_attacks(p.r,occ)&~(a|k);U bt=bb.between[p.q][p.k];if(bb.line[p.q][p.k]&&!(bt&(a|n)))rm&=bt|q;if(na&k)rm&=n;return {km,rm,bool((qa|na)&k)};}
static int base(const Ctx& c,P p,Moves m){if(!(m.km|m.rm))return m.check?0:1;U q=bit(p.q),n=bit(p.n);int v=0;if(m.km&q)v=capq(c,p,true);if(v<2&&(m.rm&q))v=std::max(v,capq(c,p,false));if(v<2&&(m.km&n))v=std::max(v,capn(c,p,true));if(v<2&&(m.rm&n))v=std::max(v,capn(c,p,false));return v;}
static int capr(P p,int i){if(i==0)p.a=p.r;else if(i==1)p.q=p.r;else p.n=p.r;auto& bb=BB();U q=bit(p.q),n=bit(p.n),a=bit(p.a);return lemmas::eval_bare_king_two_attackers_btm(p.k,bb.king[p.a]|bb.queen_attacks(p.q,a|q|n)|bb.knight[p.n],q);}
struct WM {U km,qm,nm;bool check;};
static WM white_moves(P p){const auto& bb=BB();U a=bit(p.a),k=bit(p.k),q=bit(p.q),n=bit(p.n),r=bit(p.r),occ=a|k|q|n|r;U ra=bb.rook_attacks(p.r,occ^a);U km=bb.king[p.a]&~(bb.king[p.k]|k|q|n|ra);U qm=bb.queen_attacks(p.q,occ)&~(a|k|n),nm=bb.knight[p.n]&~(a|k|q);U bt=bb.between[p.a][p.r];if(bb.is_orth(p.a,p.r)){if(!(bt&(k|n)))qm&=bt|r;if(!(bt&(k|q)))nm&=bt|r;}return {km,qm,nm,bool(ra&a)};}
template<class F> static int upper(P p,F&& lower){auto m=white_moves(p);if(!(m.km|m.qm|m.nm))return m.check?0:1;int v=0;for(int i=0;i<3;i++){U ds=i==0?m.km:i==1?m.qm:m.nm;while(ds){int d=pop_lsb(ds);int w;if(d==p.r)w=2-capr(p,i);else{P c=p;if(i==0)c.a=d;else if(i==1)c.q=d;else c.n=d;w=2-lower(c);}v=std::max(v,w);if(v==2)return v;}}return v;}
static int u1(const Ctx& c,P p){return upper(p,[&](P t){return base(c,t,black_moves(t));});}

}}

namespace syz { namespace kqnvkr_detail {
namespace loss_data {
static constexpr uint64_t q_presence[] = {
 0xf979b9d9e8f10000ULL,0xfffffffff8e0f1f0ULL,0xfffffffffcc0e0e0ULL,0xffffffffec80c0c0ULL,0xffffffdde8008880ULL,0xffffbdffe4001800ULL,0xff7dffffec003800ULL,0x100ULL,
 0xfffffff7d0c0e1e1ULL,0xffffefffd880c1c1ULL,0xffdffffdd8008181ULL,0xbffffdbbd0001101ULL,0xfffd7bf7c8003101ULL,0x200ULL,0xffffffefa181c3c2ULL,0xffffdfffb1018382ULL,
 0xffbffffbb1010302ULL,0x7ffffb77a1012302ULL,0x400ULL,0xffffffdf43038787ULL,0xffffbfff63030707ULL,0xff7ffff763030707ULL,0x903ULL,0xffffffbf87070f0fULL,
 0xffff7fffc7070f0fULL,0x1300ULL,0xffffff7f0f0f1f1fULL,0x0ULL,
};
static constexpr uint32_t rare_losses[] = {
  100697219,117474435,16839811,1631491,1893635,6087939,1897795,16578307,12646531,14744195,16317187,16579395,
  14744643,16317763,16579971,
};
}
namespace nonwin_data {
static constexpr uint16_t prefix[] = {
 0,130,275,324,398,
};
static constexpr uint8_t records[] = {
 72,67,17,224,5,75,80,31,48,129,210,192,
 4,216,131,33,220,91,140,80,55,52,130,242,
 208,8,119,67,51,40,11,206,80,63,56,67,
 178,112,16,119,164,67,228,11,71,33,201,8,
 136,36,48,32,146,192,144,216,151,67,18,23,
 78,137,124,56,37,132,0,152,16,36,104,66,
 144,192,9,70,130,39,204,38,160,88,2,132,
 98,12,18,10,39,3,41,241,29,165,204,133,
 148,82,228,85,138,37,3,44,146,76,176,72,
 0,197,98,20,22,11,8,112,44,145,12,180,
 204,119,213,18,231,85,139,133,0,48,32,130,
 192,72,18,6,3,74,28,204,156,99,49,113,
 154,197,240,0,67,131,11,12,13,5,115,52,
 88,206,209,68,0,131,195,19,16,78,4,48,
 60,17,1,241,72,18,197,19,25,21,15,202,
 16,64,161,1,16,185,147,64,68,81,2,17,
 234,32,68,33,7,24,17,28,104,68,112,192,
 17,198,129,71,135,76,32,161,10,131,4,0,
 33,210,106,36,76,181,0,49,217,2,3,197,
 6,28,22,181,120,88,7,128,113,17,152,112,
 22,1,12,26,182,112,117,37,226,237,65,124,
 168,24,41,161,99,140,240,146,185,192,87,246,
 2,111,185,5,228,104,54,128,167,109,1,158,
 250,92,120,186,80,233,105,197,2,170,13,203,
 174,6,50,250,250,232,232,107,33,195,175,141,
 14,191,170,8,59,251,160,236,108,129,208,179,
 2,74,207,238,2,103,251,10,220,173,42,192,
 183,147,128,223,198,2,191,27,248,252,46,97,
 131,197,186,205,30,3,60,168,60,134,224,178,
 39,135,203,14,8,47,15,32,189,60,128,248,
 178,2,242,203,131,12,62,27,58,253,60,232,
 252,243,128,128,211,3,66,78,203,8,58,61,
 160,252,52,96,242,214,47,216,91,183,2,120,
 61,8,228,245,32,160,215,192,192,94,139,1,
 127,29,37,252,53,65,133,229,0,9,172,3,
 38,119,79,31,16,73,220,64,36,73,193,146,
 212,7,84,162,52,80,73,241,64,37,197,66,
 149,16,13,85,34,76,86,201,176,96,37,196,
 136,149,108,120,95,2,55,20,74,252,80,40,
 201,1,163,212,13,149,162,60,84,10,17,105,
 41,195,165,165,108,120,159,18,47,24,11,252,
 96,44,73,67,179,40,11,214,82,63,88,203,
 17,105,45,194,194,181,108,120,223,98,60,24,
 76,178,112,48,201,131,195,212,11,23,243,142,
 92,204,134,247,49,201,194,211,92,28,1,132,
 110,49,80,218,208,64,228,131,3,45,11,15,
 244,36,0,81,211,1,68,151,140,16,169,13,
 77,100,62,56,17,184,240,68,7,80,32,93,
 8,131,84,9,32,82,249,224,72,223,194,35,
 49,66,152,116,144,9,19,42,64,76,222,194,
 51,193,0,3,117,104,12,148,173,55,80,177,
 200,71,29,142,68,213,229,60,213,161,86,88,
 136,219,97,29,122,198,69,3,8,88,4,132,
 102,132,24,156,17,64,120,6,24,65,26,99,
 4,106,177,149,176,197,148,3,247,3,92,29,
 182,112,117,55,192,217,149,18,135,103,0,228,
 32,129,132,135,6,129,30,54,52,152,8,56,
 97,226,135,133,138,6,0,54,150,0,135,89,
 2,60,166,12,112,153,5,82,142,18,26,88,
 74,74,224,169,83,129,167,38,23,158,10,140,
 120,218,16,232,105,65,161,167,163,5,168,102,
 24,176,186,0,228,234,131,145,171,13,198,174,
 62,42,250,218,168,240,171,42,176,179,133,64,
 207,46,0,124,27,19,28,238,34,209,187,157,
 196,239,6,62,191,187,192,248,175,14,160,195,
 3,192,14,15,0,60,60,0,244,240,0,224,
 195,10,192,15,19,102,96,60,16,240,241,64,
 208,199,3,129,31,43,4,127,156,89,160,50,
 192,130,202,82,0,46,67,17,184,108,192,224,
 242,201,131,203,90,29,46,59,16,188,60,64,
 244,242,0,225,203,10,196,47,15,8,248,108,
 120,244,243,224,225,207,131,199,63,15,2,56,
 45,11,232,244,64,244,211,128,192,91,199,0,
 135,77,216,128,121,101,1,235,0,15,172,191,
 0,119,15,152,220,253,108,128,8,47,192,83,
 112,1,128,178,177,29,141,12,240,59,113,3,
 19,37,5,83,148,28,80,17,124,192,69,74,
 3,23,193,13,141,20,63,52,82,114,64,73,
 117,67,39,41,15,157,20,47,56,83,210,80,
 77,201,131,53,41,11,222,4,63,120,83,242,
 96,81,201,194,69,189,35,31,149,44,92,21,
 33,3,103,16,20,42,110,1,57,186,22,224,
 233,83,129,167,249,6,158,10,112,120,10,24,
 128,234,99,144,171,141,193,174,134,1,191,27,
 248,253,238,0,176,195,58,193,30,95,7,184,
 236,169,225,178,43,135,203,176,32,46,27,46,
 253,60,184,252,243,11,240,214,44,192,95,39,
 38,127,13,176,192,58,32,112,247,60,193,144,
 68,18,128,2,145,0,202,91,3,40,211,22,
 160,164,0,71,243,2,92,77,53,0,68,154,
 12,16,29,18,133,117,6,28,22,226,113,88,
 7,140,113,209,7,84,22,55,80,89,82,176,
 101,240,1,153,41,13,100,6,55,84,90,252,
 80,105,201,1,167,193,13,165,166,60,148,90,
 188,96,109,240,131,181,37,13,221,166,44,152,
 27,252,96,110,241,200,197,37,15,30,151,44,
 124,220,59,114,114,201,194,213,37,11,95,71,
 144,225,33,32,130,137,37,192,97,150,0,143,
 41,3,92,102,129,148,163,214,21,158,146,94,
 120,42,0,226,105,80,160,167,5,133,158,46,
 0,185,186,0,240,109,76,112,184,139,68,239,
 138,18,191,27,48,253,238,2,227,191,14,128,
 14,15,0,60,60,0,244,240,0,224,195,10,
 192,15,15,4,124,60,16,244,241,64,224,199,
 10,193,31,3,6,168,92,209,160,178,20,128,
 203,6,12,46,59,6,188,60,24,244,242,96,
 224,203,138,193,47,39,82,127,29,3,28,54,
 161,129,230,149,1,172,191,0,119,15,0,0,
 0,
};
static constexpr uint64_t n_masks[] = {
 0x8800aa45aa008804ULL,0xa000045aa110800ULL,0xffffff02000240ULL,0xfffffffffffd81feULL,0xffffffffff81f9eeULL,0x101040000c100feULL,0x1010000c00100feULL,0xf9f9fbf0e0e7cefeULL,0x1210101012171c4ULL,0xf9fdfffbfffffffeULL,0xe4e0e0e0e0e4e0f4ULL,0x10002460305f2ULL,
 0x10080040101feULL,0x1010000000100feULL,0xf9f9f1e0e0eae4feULL,0xffffbe000000ULL,0x1010400000100feULL,0x109010000110446ULL,0x8050000000088ULL,0xfffffffaf4f8f1faULL,0xffffffbe000000ULL,0xffffbe0e000000ULL,0xffffbe06000000ULL,0xffffbe02000000ULL,
 0x1014000000f0efeULL,0x1011109030101c4ULL,0xf9f9fbfbf1e831feULL,0xffffff06000000ULL,0xffffbe0c000000ULL,0xffffbe04000000ULL,0xe0f0604400101feULL,0x8ffffff1e0c080cULL,0xffffff0e040004ULL,0xffffba0c040000ULL,0xf8f8faf030f4f200ULL,0xfffefffdb9003800ULL,
 0xf8f8fdf9f830f900ULL,0xa1d0eeffc1c18eULL,0x8088019190aULL,0x200024002000a40ULL,0x1100450000aa00ULL,0x1000450a102810ULL,0x450a002800ULL,0xa00004002000240ULL,0x20002450a000a40ULL,0x4022100010ULL,0x450a00aa44ULL,0x450a00aa54ULL,
 0x508a0100510ULL,
};
static constexpr uint8_t small[] = {
 8,130,32,174,235,186,170,170,170,48,12,195,
 130,32,8,199,113,28,178,44,203,24,134,97,
 158,231,121,117,93,215,176,109,219,40,138,162,
 19,166,105,131,58,207,242,190,239,65,16,4,
 211,52,77,146,36,73,16,4,65,71,130,162,
 80,101,89,3,130,32,144,36,73,7,134,97,
 130,44,203,195,48,12,154,166,105,214,247,125,
 19,166,225,19,87,150,219,184,206,195,52,77,
 144,101,89,82,150,101,92,89,150,131,170,170,
 169,44,203,134,97,24,162,40,138,243,60,207,
 195,129,105,92,56,166,133,91,215,152,231,121,
 35,203,178,176,44,203,235,60,207,69,81,20,
 77,85,85,150,101,89,182,109,219,56,142,227,
 195,100,105,199,132,105,69,133,121,21,230,225,
 13,100,89,5,82,215,176,188,239,5,130,32,
 139,36,73,69,85,85,154,170,170,72,93,215,
 118,223,247,195,60,207,160,104,154,25,104,154,
 73,102,154,166,105,154,89,103,154,73,102,230,
 194,7,138,
};
static constexpr unsigned small_count=73, nbits=7, cbits=7, rbits=26;
static constexpr uint32_t c_masks[] = {
 1,134217728,130,8453,234881024,43059232,279048,4752400,8509,131,220336322,8573,
 8477,128,268427002,286458,16253,220336192,239362049,263683055,8109559,282299,12093,279227,
 8583,264241152,8193,190,28514400,236737,268435325,225376223,268147954,268148084,4963831,263403876,
 263395425,380603,225190279,220344653,220344644,168042887,254,220336256,8525,8452,8576,129,
 134217729,268147962,263389185,222,19009600,262144,33554432,7010271,197140736,278528,3617,558096,
 1116192,205520896,220337752,138699400,264511488,276,16904,260,219,151,48099132,8192,
 2790480,48087064,5029891,3122,171966468,172228608,
};
}
namespace gate_data {
static constexpr uint64_t q_presence[] = {
  0xff7fffdffff3fa10ULL,0xfffffffffef6f3f2ULL,0xfffffffffecdfff6ULL,0xfffffffffcd3ffeeULL,0xfffffffffae79fdeULL,0xfffffffff66f7fbeULL,0xffffffffee163f3eULL,0x223edb0f46c2f101ULL,0xfffffffffccdeff5ULL,0xfffffffffc93dfedULL,0xfffffffdfae79fddULL,0xfffffffff66f7fbdULL,
  0xfffdfff7ee163f3dULL,0x2636d60e06c7af03ULL,0xfffffffff597dfebULL,0xfffffffff367bfdbULL,0xfffffffbf76f7fbbULL,0xfffffbffe797bf7bULL,0x242c4e1c01070707ULL,0xffffffffe3679f97ULL,0xffffffffe76f7fb7ULL,0xfffffff7e7973f37ULL,0x41c5a2802670f0fULL,0xffffffffe76f7f2fULL,
  0xffffffffcf1f3f2fULL,0x647c5b52666f5f1fULL,0xffffffff2f3f3f1fULL,0x243c7bb62e1f3f1eULL,0x2e7fef6f73dafc20ULL,0x263ece4656ccfa05ULL,0x2e3ece0e0ccdf609ULL,0x363ede5412dbee11ULL,0x263eee62226fde21ULL,0x667ecf42666fbe41ULL,0xa4bec7c686fc7e81ULL,0x223eca4642d0f900ULL,
  0x2c3cce0c0c4df508ULL,0x343c5a101053ed11ULL,0x243c6a202267dd21ULL,0x647c4b42666fbd41ULL,0xa4bcc38686f43d81ULL,0x2434c60c0463b300ULL,0x343c5a101053eb10ULL,0x243462202267db23ULL,0x64744342666fbb43ULL,0xa4b4c38686d67b83ULL,0x242c4a0000432700ULL,0x2434622022679720ULL,
  0x64644342666fb746ULL,0xa4a4c38686d73786ULL,0x2434622022c70f00ULL,0x64644342666f2f40ULL,0xa4a4c3868e9f2f8dULL,0x646c4342664f1f00ULL,0xa4acc3868edf1f80ULL,0x243c53260e1f3f00ULL,0x26efe76372186420ULL,0x62ec60645f22504ULL,0xe2ece0c0df62d08ULL,0x163e501211ee1110ULL,
  0x262ca22221de2120ULL,0x466ec34265be4140ULL,0x82a68386a53e8180ULL,0x22ec20241112000ULL,0xc2cce0c0cf52c08ULL,0x143c501011ed1110ULL,0x2424202021dd2120ULL,0x4464414265bd4140ULL,0x80a48386857d8180ULL,0x424c60402232404ULL,0x103c501010eb1010ULL,0x2024202023db2320ULL,
  0x4064414267bb4340ULL,0x80a48386873b8380ULL,0x2c400004470000ULL,0x2024202022972020ULL,0x4064414266b74640ULL,0x80a4838686378680ULL,0x442200a8f0020ULL,0x4064434266af6040ULL,0x80a483868f2f8d80ULL,0x40644342561f2400ULL,0x80a483868e1f8480ULL,0x202443060e3f0400ULL,
  0x2665e74210e26524ULL,0x626c605f2c52604ULL,0xe2cca0df6c90c0cULL,0x16109211eed11010ULL,0x24202221dea12020ULL,0x4240c341be414040ULL,0x828083853e818080ULL,0x226c20001c02600ULL,0xc2cca0cf5c80c0cULL,0x10101011ed511010ULL,0x20202021dd212020ULL,0x40404141bd414040ULL,
  0x808083853d818080ULL,0x424c60003c02404ULL,0x10141010eb503410ULL,0x20202023db232020ULL,0x40404143bb436040ULL,0x808083873b838080ULL,0x24420007402400ULL,0x20206020d7202020ULL,0x40404146b7476040ULL,0x8080c38637878080ULL,0x62000f022400ULL,0x40404342af436040ULL,
  0x8080c38f2f8f8080ULL,0x402443421f432400ULL,0x8084c3861f838480ULL,0x2443063f030400ULL,
};
}
}}
namespace syz { namespace kqnvkr_detail {
static int transpose(int s){return ((s&7)<<3)|(s>>3);}
static bool support(P p){auto&bb=BB();return bb.is_orth(p.a,p.r)&&!(bb.between[p.a][p.r]&(bit(p.k)|bit(p.n)));}
static P rook_frame(P p){if((p.a&7)==(p.r&7))p={transpose(p.a),transpose(p.k),transpose(p.q),transpose(p.n),transpose(p.r)};int f=(p.a>p.r?7:0)^(p.a>=32?56:0);return {p.a^f,p.k^f,p.q^f,p.n^f,p.r^f};}
static unsigned pair_index(P p){unsigned x=p.a&7;return (p.a>>3)*28+x*(15-x)/2+(p.r&7)-x-1;}
static unsigned read24(const uint8_t* p){return unsigned(p[0])|(unsigned(p[1])<<8)|(unsigned(p[2])<<16);}
// A rectangle on (directed rook context, knight square), anchored by Q/BK.
static unsigned rec(unsigned j){const uint8_t* p=nonwin_data::records+(j*26)/8;
 return ((read24(p)|(unsigned(p[3])<<24))>>((j*2)&7))&0x3ffffff;}
static bool lookup(P p){using namespace nonwin_data;unsigned y=p.a>>3,ctx=pair_index(p)-28*y,key=p.q*64+p.k,lo=prefix[y],hi=prefix[y+1],end=hi;
 while(lo<hi){unsigned mid=(lo+hi)/2;if((rec(mid)>>(nbits+cbits))<key)lo=mid+1;else hi=mid;}
 for(;lo<end;++lo){unsigned v=rec(lo);if((v>>(nbits+cbits))!=key)break;
  if(!(c_masks[(v>>nbits)&((1u<<cbits)-1)]&(1u<<ctx)))continue;
  unsigned id=v&((1u<<nbits)-1);unsigned n=((p.n-p.k)&7)|(((p.n>>3)-(p.k>>3))&7)*8; if(id<small_count){unsigned x=read24(small+id*3)^(n*0x41041u);if(((x-0x41041u)&~x&0x820820u)!=0)return true;}
  else if(n_masks[id-small_count]&bit(n))return true;
 }return false;
}
static bool off(P p){ // five canonical exceptions, stationary (a,k,q) frame has trivial stabilizer
 if(BB().chebyshev[p.a][p.k]!=2 || !(BB().king[p.a]&bit(p.q)))return false;
 const auto&s=SYM();for(int t=0;t<8;++t){const auto*d=s.d8[t];if(d[p.a]!=1||d[p.k]!=17||d[p.q]!=0)continue;int n=d[p.n],r=d[p.r];return (n==9&&r==16)||(n==16&&(r==13||r==15))||((n==48||n==56)&&r==15);}return false;
}
static bool loss(const Ctx& c,P p){
 if(!support(p)||(BB().between[p.a][p.r]&bit(p.q)))return false;
 P f=rook_frame(p);unsigned i=pair_index(f);if(f.a<8){if(!(loss_data::q_presence[i]&bit(f.q)))return false;}
 else {unsigned file=f.a&7;if(file<3||file>5||(f.q>>3)!=(f.a>>3)||(f.q&7)>file-3)return false;}
 auto m=white_moves(p);if(!m.check)return false;
 U ds=m.km|m.qm|m.nm;if(ds&bit(p.r))return false;
 if(!ds)return true;
 bool proved=true;
 for(int j=0;j<3&&proved;++j){U moves=j==0?m.km:j==1?m.qm:m.nm;while(moves){int dst=pop_lsb(moves);P z=p;if(j==0)z.a=dst;else if(j==1)z.q=dst;else z.n=dst;if(base(c,z,black_moves(z))!=2){proved=false;break;}}}
 if(proved)return true;
 // Exact remaining fifteen loss orbits. All have normalized WK=d1.
 if(f.a!=3 && f.a!=4)return false;
 const auto&s=SYM();for(int t=0;t<8;++t){const auto*d=s.d8[t];if(d[p.a]!=3)continue;unsigned key=d[p.a]|(d[p.k]<<6)|(d[p.q]<<12)|(d[p.n]<<18)|(d[p.r]<<24);for(auto x:loss_data::rare_losses)if(x==key)return true;}
 return false;
}
static bool potential(P f){unsigned i=pair_index(f);U q=bit(f.q),qm=gate_data::q_presence[i];if(!(qm&q))return false;return true;}
// A single tactical layer using a pre-certified strategic witness basis.
static bool bound2(const Ctx& c,P p){return upper(p,[&](P t){auto m=black_moves(t);if(base(c,t,m)>0)return 1;U cap=bit(t.q)|bit(t.n);U ks=m.km&~cap,rs=m.rm&~cap;bool adjacent=BB().king[t.a]&bit(t.q);if(!adjacent){if(!BB().is_orth(t.a,t.r))ks=0;rs&=BB().rook_attacks(t.a,0);}for(int i=0;i<2;i++){U ds=i==0?ks:rs;while(ds){P z=t;int d=pop_lsb(ds);if(i==0)z.k=d;else z.r=d;if(!support(z)){if(adjacent&&off(z))return 1;continue;}P f=rook_frame(z);if(potential(f)&&(lookup(f)||u1(c,z)<2))return 1;}}return 0;})<2;}
static bool nonwin(const Ctx& c,P p){if(!BB().is_orth(p.a,p.r))return off(p);if(!support(p))return false;P f=rook_frame(p);if(!potential(f))return false;if(lookup(f))return true;return bound2(c,p);}
static uint8_t white(const Ctx&c,P p){if(!nonwin(c,p))return 2;return loss(c,p)?0:1;}
static uint8_t eval(const void*ctx,const Position*pos){const auto&c=*static_cast<const Ctx*>(ctx);P p{pos->sq[0],pos->sq[1],pos->sq[2],pos->sq[3],pos->sq[4]};if(pos->white_to_move)return white(c,p);auto m=black_moves(p);int v=base(c,p,m);if(v==2)return 2;U cap=bit(p.q)|bit(p.n);U km=m.km&~cap,rm=m.rm&~cap;
 // Exact preimage. Only cross squares can be losses. For a fixed rook,
 // removing an intervening king may expose a check; support tests child.
 U cross=BB().rook_attacks(p.a,0);U ks=BB().is_orth(p.a,p.r)?km:0,rs=rm&cross;while(ks){P z=p;z.k=pop_lsb(ks);if(loss(c,z))return 2;}while(rs){P z=p;z.r=pop_lsb(rs);if(loss(c,z))return 2;}
 if(v==1)return 1;
 if(BB().is_orth(p.a,p.r)||(BB().king[p.a]&bit(p.q)))while(km){P z=p;z.k=pop_lsb(km);if(nonwin(c,z))return 1;}
 if(!(BB().king[p.a]&bit(p.q)))rm&=cross;
 while(rm){P z=p;z.r=pop_lsb(rm);if(nonwin(c,z))return 1;}
 return 0;
}
}} // namespaces
namespace syz {const DecoderSpec* decoder_kqnvkr(){static const DecoderSpec spec={"KQNvKR",WdlMode::UNBOUNDED,kqnvkr_detail::init,kqnvkr_detail::destroy,kqnvkr_detail::eval,nullptr};return &spec;}}


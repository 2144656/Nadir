// Exact symbolic WDL decoder for KQvKR (unbounded).
#include "../../../core/registry.hpp"
#include "../../../core/bitboards.hpp"
#include "../../../core/canonical.hpp"
#include <cstdint>
namespace syz { namespace decoders_5p { namespace kqrvkr {
// BEGIN GENERATED DATA
static constexpr unsigned q_bits=7, row_bits=7, chunk_bits=7;
static constexpr uint64_t bk_masks[] = {
    0x100000000000001ULL,0x100000000000081ULL,0x101000000000080ULL,0x300000000000000ULL,0x300000000000001ULL,0x300000000000002ULL,0x300000000000003ULL,0x301000000000000ULL,
    0x301000000000001ULL,0x301000000000003ULL,0x301000000000007ULL,0x4101010000000080ULL,0x8100000000000000ULL,0x8100000000000001ULL,0x8100000000000080ULL,0x8100000000000081ULL,
    0x81000000000000c0ULL,0x8101000000000080ULL,0x8101000000000081ULL,0x8101000000000083ULL,0x81800000000000c0ULL,0x8181000000000080ULL,0x8181000000000081ULL,0x8181000000000091ULL,
    0x81810000000000a1ULL,0x82808000000000c0ULL,0x8300000000000000ULL,0x8300000000000003ULL,0x8300000000000082ULL,0x8300000000000083ULL,0x8300000000000103ULL,0x8300000000000183ULL,
    0x8301000000000000ULL,0x8301000000000001ULL,0x8301000000000003ULL,0x8301000000000007ULL,0x830100000000010fULL,0x83808000000000c0ULL,0x8381000000000000ULL,0x8381000000000001ULL,
    0x8381000000000003ULL,0x8381000000000007ULL,0x8381000000000081ULL,0x8381010100000081ULL,0xc080808080808081ULL,0xc0808080808081c1ULL,0xc100000000000001ULL,0xc100000000000080ULL,
    0xc100000000000081ULL,0xc1000000000000c0ULL,0xc1000000000000c1ULL,0xc1800000000000c0ULL,0xc1808080008080c0ULL,0xc181010000000080ULL,0xc1818080000080f0ULL,0xc2808000008080c0ULL,
    0xc300000000000081ULL,0xc300000000000083ULL,0xc301000000000007ULL,0xc380000000000000ULL,0xc380800000808083ULL,0xc3808000008080c0ULL,0xc3808000008080c3ULL,0xc381000000000003ULL,
    0xc381010000000000ULL,0xc381808000000007ULL,
};
static constexpr uint8_t bk_mask_ids[] = {
    54,25,53,53,11,64,26,37,
    21,21,17,38,32,43,22,18,
    39,33,42,18,40,34,18,40,
    10,63,58,65,52,55,20,51,
    47,59,3,61,21,21,2,38,
    7,23,22,18,39,8,24,18,
    40,9,19,40,9,41,35,36,
    44,60,48,15,46,56,4,60,
    15,14,12,28,5,15,15,0,
    29,6,15,13,29,6,13,29,
    6,31,30,30,45,62,50,49,
    16,57,6,62,15,14,14,28,
    5,15,15,15,29,6,15,1,
    29,6,15,29,6,29,27,27,
};
static constexpr uint16_t bk_base[] = {
    0,12,18,25,32,37,44,47,
    54,59,64,68,73,77,86,92,
    97,103,108,115,120,127,133,138,
    145,151,159,167,178,188,197,202,
    208,212,217,219,229,234,239,242,
    247,250,257,263,268,274,278,285,
    290,297,302,308,315,320,328,335,
    344,354,365,370,374,378,384,387,
    398,402,405,407,412,415,419,423,
    425,431,435,439,442,448,452,455,
    461,465,472,478,484,496,508,514,
    519,523,530,534,546,550,553,556,
    561,564,568,572,576,582,586,590,
    593,599,603,607,613,617,623,628,
};
static constexpr uint16_t q_chunks[] = {
    0,1,2,4,5,8,16,24,
    32,56,63,64,96,128,136,160,
    192,252,256,512,514,516,518,1024,
    1536,2048,2064,2576,3072,4104,4106,5120,
    8192,8256,9216,16128,16384,16416,16448,16480,
    17408,24576,32768,33792,59392,64512,
};
static constexpr uint8_t q_chunk_ids[] = {
    8,0,0,0,11,0,0,0,
    23,0,0,0,25,0,0,0,
    28,0,0,0,31,0,0,0,
    32,0,0,0,33,0,0,0,
    34,0,0,0,35,0,0,0,
    36,0,0,0,40,0,0,0,
    42,0,0,0,43,0,0,0,
    0,1,0,0,0,2,0,0,
    23,2,0,0,0,3,0,0,
    3,3,0,0,0,4,0,0,
    0,8,0,0,0,11,0,0,
    32,11,0,0,35,11,0,0,
    32,12,0,0,0,13,0,0,
    0,15,0,0,0,19,0,0,
    0,21,0,0,8,36,0,0,
    32,36,0,0,0,37,0,0,
    0,0,18,0,0,0,19,0,
    23,22,20,0,0,0,23,0,
    0,0,24,0,0,0,32,0,
    0,0,36,0,32,0,38,0,
    32,12,38,0,0,0,41,0,
    0,38,41,0,0,0,42,0,
    0,22,20,2,23,22,20,2,
    0,0,0,3,0,0,19,3,
    0,0,24,3,0,0,0,5,
    0,0,0,6,0,0,32,6,
    0,0,19,7,0,0,0,8,
    0,0,32,8,0,38,32,8,
    0,0,36,8,0,0,41,8,
    36,0,41,8,0,11,41,8,
    36,11,41,8,0,38,41,8,
    0,0,19,9,0,0,36,10,
    0,0,0,11,32,0,0,11,
    32,12,0,11,0,0,0,13,
    23,0,0,13,44,0,0,13,
    45,0,0,13,45,29,37,13,
    45,30,37,13,42,0,19,14,
    42,0,19,16,42,33,26,17,
    42,33,27,17,23,22,2,19,
    0,22,20,19,23,22,20,19,
    23,22,0,20,0,20,2,20,
    23,20,2,20,0,22,2,20,
    0,2,19,20,0,20,19,20,
    0,20,20,20,0,0,0,23,
    0,0,23,23,0,0,0,32,
    0,0,11,32,0,0,32,32,
    0,0,0,36,0,0,0,37,
    0,36,38,38,0,38,38,38,
    32,38,38,38,32,39,38,38,
};
static constexpr uint8_t plane_ids[] = {
    29,32,39,167,44,107,154,146,
    151,119,60,98,37,164,153,149,
    83,92,165,70,142,147,69,61,
    91,155,72,143,147,69,61,88,
    158,73,144,69,61,68,141,147,
    69,45,61,104,69,45,88,37,
    164,153,149,102,83,101,162,140,
    147,79,95,155,140,147,53,93,
    157,140,53,55,140,147,53,45,
    106,140,53,45,88,134,162,52,
    71,145,147,82,51,95,132,155,
    140,147,77,93,130,157,140,78,
    55,123,140,147,78,45,106,62,
    140,78,45,88,131,155,140,147,
    77,84,93,127,156,140,75,55,
    121,17,140,147,75,45,106,48,
    17,140,75,45,88,127,157,140,
    75,55,122,17,140,147,75,45,
    105,49,17,20,140,75,45,120,
    18,140,147,75,45,85,106,50,
    18,20,140,66,45,85,89,47,
    18,22,54,90,140,152,75,45,
    86,96,37,166,42,1,107,154,
    151,118,60,97,37,161,0,1,
    153,149,83,61,101,37,163,147,
    67,95,37,159,147,67,61,93,
    157,67,61,55,147,67,45,61,
    105,66,45,37,161,0,1,153,
    149,87,83,61,101,163,140,147,
    79,91,160,140,147,46,88,157,
    140,46,140,147,46,45,103,140,
    46,45,139,28,163,140,147,81,
    95,136,160,140,147,75,93,135,
    157,140,75,55,137,140,147,75,
    45,105,138,140,75,45,133,30,
    160,140,147,77,93,128,157,140,
    75,55,124,16,140,147,75,45,
    105,63,16,140,75,45,129,19,
    157,140,75,55,125,18,140,147,
    66,45,105,65,18,140,66,45,
    126,18,22,140,147,75,45,106,
    64,18,22,140,75,45,88,64,
    27,22,25,41,140,75,45,94,
    114,108,0,8,12,107,154,150,
    60,97,111,4,56,0,1,153,
    148,14,83,61,59,5,43,67,
    61,58,6,7,67,55,9,67,
    61,55,13,10,66,45,61,105,
    15,67,45,113,4,56,0,1,
    153,148,116,83,61,101,2,43,
    74,95,7,46,93,46,55,16,
    10,46,45,105,16,46,45,24,
    43,80,95,21,7,75,88,21,
    75,21,16,10,75,45,103,21,
    16,75,45,23,7,75,93,23,
    66,55,23,16,10,66,45,105,
    23,16,66,45,23,75,55,23,
    16,10,75,45,105,23,16,75,
    45,23,16,11,40,75,45,106,
    23,16,40,46,45,88,23,16,
    40,75,45,93,115,38,109,26,
    0,8,12,107,154,150,60,100,
    110,3,37,57,0,1,153,148,
    14,83,61,99,2,37,36,67,
    61,95,37,33,67,61,93,37,
    31,66,55,2,16,34,67,45,
    61,105,2,16,67,45,112,4,
    37,57,0,1,153,148,117,83,
    61,99,2,36,74,58,33,46,
    55,31,46,55,16,34,46,45,
    105,16,46,45,24,36,76,95,
    23,31,66,93,23,31,66,55,
    23,16,34,66,45,105,23,16,
    66,45,23,33,75,93,21,31,
    75,21,16,34,75,45,103,21,
    16,75,45,23,31,75,55,23,
    16,34,46,45,105,23,16,46,
    45,23,16,35,75,45,106,23,
    16,75,45,88,23,16,75,45,
    93,
};
static constexpr uint16_t planes_data[] = {
    2432,42497,1666,1667,22019,1668,1669,2566,
    42503,1672,6665,6921,41994,1675,268,1677,
    1678,25102,43534,45454,2575,41103,44431,40976,
    42768,45585,44050,43539,2836,44820,16149,32789,
    44565,41238,6679,6935,32536,2841,44697,42266,
    1691,43292,43037,41502,2719,41120,35361,18466,
    22050,22818,24354,35363,46115,35364,45733,31654,
    38311,32552,31529,31274,43,32811,1708,29740,
    18477,19373,3630,37422,40366,44334,45102,45358,
    45870,46254,35375,38703,38959,39215,39471,35376,
    37168,37552,37936,561,37425,7858,39987,35764,
    53,40885,44981,34998,34743,31672,40760,31545,
    36793,33722,34234,33211,31932,31293,35774,10303,
    10431,11327,12223,42560,36289,36290,2755,5188,
    4805,9414,4551,1608,35273,35274,3147,76,
    17613,25933,26701,1742,29006,17615,20303,25168,
    23761,23634,1747,28244,1749,28245,1750,27478,
    28246,29014,29782,30550,599,31447,45271,46039,
    46423,39768,43864,89,40409,40665,40282,40538,
    41819,42076,42077,6750,6751,7903,21343,7776,
    8544,13152,14048,14944,15840,16736,21216,5985,
};
static constexpr uint8_t row_bits_data[] = {
    6,65,198,68,48,201,8,4,
    2,129,112,10,4,2,129,64,
    96,178,160,0,0,6,65,198,
    132,56,17,8,4,2,225,20,
    8,4,2,1,202,130,2,0,
    76,1,81,0,128,6,0,0,
    0,0,0,224,1,104,0,0,
    0,0,32,4,0,0,0,128,
    64,32,16,8,4,40,2,129,
    64,32,16,8,46,12,129,64,
    32,16,8,24,2,129,64,32,
    184,60,26,0,23,0,0,120,
    52,22,0,0,0,240,104,60,
    0,0,0,224,225,1,96,0,
    0,192,195,179,0,0,0,0,
    73,41,16,8,4,2,18,85,
    32,16,8,4,36,173,64,32,
    16,8,72,150,129,64,32,16,
    8,121,0,0,0,0,160,64,
    5,2,129,128,162,21,8,4,
    2,146,78,32,16,8,72,106,
    129,64,32,80,233,4,2,129,
    64,133,20,8,4,2,149,82,
    32,16,8,116,2,129,64,32,
    48,10,4,2,129,0,41,16,
    8,4,2,168,64,32,16,8,
    228,2,129,64,32,32,216,8,
    14,6,193,80,176,19,45,0,
    9,12,64,32,56,24,4,130,
    151,72,32,208,137,4,27,129,
    33,83,32,16,96,4,2,33,
    6,232,1,4,135,98,129,16,
    41,16,136,5,130,116,129,1,
    20,16,133,72,33,85,88,21,
    142,135,198,65,115,224,28,88,
    138,193,34,177,88,48,128,14,
    199,227,6,129,72,6,19,0,
    37,96,145,100,120,51,197,7,
    100,195,249,126,65,161,17,153,
    84,50,155,206,39,20,0,0,
};
static constexpr uint16_t draw_chunks[] = {
    0,1,2,3,4,8,10,16,
    25,26,29,31,64,80,96,128,
    192,224,240,248,256,257,512,514,
    515,524,528,544,576,640,764,768,
    776,1024,1025,1028,1536,1799,2048,2056,
    2064,2176,2304,2556,2560,2835,4096,4104,
    4107,4112,4120,4352,6656,7424,7680,7936,
    7999,8000,8192,8224,15676,15677,16384,16448,
    16528,17152,18432,20480,23552,24320,24351,24415,
    24576,30720,30744,31744,32768,32896,34816,36352,
    36864,49152,49168,57344,61440,61442,61680,63488,
    64248,64250,64512,64632,64764,64766,65088,65152,
    65278,65535,
};
static constexpr uint8_t draw_chunk_ids[] = {
    82,0,0,0,2,0,0,0,
    0,128,1,176,0,2,0,64,
    0,3,160,12,168,0,0,0,
    8,96,66,92,0,0,160,0,
    240,1,30,43,10,0,224,2,
    0,0,0,0,35,231,243,61,
    0,0,64,1,48,100,54,155,
    0,19,224,1,0,4,12,44,
    74,165,114,45,0,0,74,0,
    0,160,2,0,0,42,210,104,
    4,0,0,26,78,0,0,0,
    0,0,182,0,64,10,0,0,
    48,17,0,128,201,103,217,0,
    2,190,96,0,112,197,102,13,
    51,211,233,84,244,1,0,0,
    209,75,97,209,0,2,22,14,
    32,192,226,0,0,0,0,96,
    2,238,114,193,150,14,0,96,
    42,0,10,182,47,151,107,2,
    0,10,50,0,224,192,234,0,
    0,66,0,0,80,122,57,0,
    0,128,64,80,67,17,0,225,
    112,56,44,240,0,0,33,0,
    224,65,235,0,0,78,87,44,
    6,213,237,118,80,0,128,97,
    201,0,0,161,151,3,80,130,
    57,0,0,128,214,2,64,182,
    74,81,211,233,4,240,45,124,
    0,64,206,7,0,72,0,0,
    0,21,0,0,0,8,9,0,
    192,128,51,30,15,0,139,196,
    2,0,84,45,128,208,104,244,
    113,197,98,128,27,224,247,244,
    114,185,0,64,4,0,0,76,
    1,0,42,224,2,0,64,0,
    0,64,20,144,92,242,122,86,
    108,214,64,4,0,0,0,0,
};
static constexpr uint64_t g0akd[] = {0x800002023000325bULL,0x80004000020040d3ULL,0x81000000008f9c01ULL,0x30003e8041ULL,0x81000000198d00cdULL,0x1000000470000adULL,0x81000045a008005dULL,0x8100000080fc2033ULL,0x8300000000fb81fdULL,0x10000198c008cffULL,0x100108c008c10d0ULL,0x8100070000000795ULL,0x810000a3810100bfULL,0x8000a0180018a0a0ULL,0x81008181818181ffULL,0x81000984188419a9ULL};
static constexpr uint8_t g0aki[] = {40,34,34,34,34,34,34,51,34,55,119,120,136,135,21,69,100,21,69,100,197,68,119,65,118,100,197,197,12,150,201,1,150,249,193,153,15,156,12,206,230,230,11,251,218,17,251,218,177,175,61,161,61,222,225,225};
static constexpr uint64_t g0kqd[] = {0x0ULL,0x240c0c0880f0f020ULL,0x7e7f7c7c7c7f7f5fULL,0xfefefefefffefffaULL,0x1c0c0000f018001cULL,0x1494d575fdf518f1ULL,0x1a1a1a081cfefa18ULL,0x1a180818fa1c081cULL,0x78787078f8e038f0ULL,0x7878785020f8e078ULL,0xc0c040001840c0c0ULL,0xf4f4f475f6d5e2c4ULL,0x8080808000808080ULL,0xc0c1c2f488000030ULL,0xf8f8f8f8fafee100ULL,0xe0e0e1eac480e0e8ULL};
static constexpr uint8_t g0kqi[] = {83,190,227,46,71,136,223,140,83,179,223,157,22,153,175,140,22,136,175,156,71,68,161,172,0,0,0,0,19,0,0,32};
static constexpr uint64_t g1aqd[] = {0x0ULL,0x7ULL,0x1000f00ULL,0x7009f00ULL,0x102081100f100ULL,0x700070000ULL,0x4040604000ca200ULL,0x212161252115ff00ULL};
static constexpr uint8_t g1aqi[] = {71,68,36,66,68,68,98,50,34,38,34,34,115,114,6,0,0,0,0,0,0,16,17,0,17,0,81,0,0,0,0,0,0,0,0,32,34,0,51,0,3,0,0,0,0,0,0,0,0,80,85,0,85,0,5,85};
static constexpr uint64_t g1kqd[] = {0xf00ULL,0x8307ULL,0x2000210120000f01ULL,0x10502040004ff01ULL,0x401040000010f00ULL,0x21402000070700ULL,0x81700f700ULL,0x701190100ULL};
static constexpr uint8_t g1kqi[] = {5,103,22,48,0,119,119,80,0,22,0,32,3,19,33,80,4,0,0,32,3,84,69,80,4,0,0,32,35,4,0,80};
static constexpr uint64_t g2akd[] = {0x0ULL,0x8000000000000007ULL,0xc000008000000109ULL,0x40010ULL,0x300000100000080ULL,0x100000000000000ULL,0x400000000000088ULL,0x8f010101010484fdULL};
static constexpr uint8_t g2aki[] = {103,84,84,117,85,5,69,0,0,16,0,17,16,34,103,48,51,99,0,0,80,0,0,20,0,1,16,32,103,0,0,96,0,0,0,0,0,0,0,0,3,0,7,0,0,0,0,0,0,0,0,0,48,0,3,3};
static constexpr uint64_t g2aqd[] = {0x0ULL,0x1000008ULL,0x20200000070000ULL,0x4000200400000ULL,0x4060000000000ULL,0x202020200f00000ULL,0x3dfdcff5f440a400ULL,0x7d3ddfcde5f42008ULL};
static constexpr uint8_t g2aqi[] = {55,51,51,83,68,4,68,0,0,32,0,34,32,34,55,16,17,81,0,0,64,0,0,35,0,2,32,32,54,0,0,48,0,0,0,0,0,0,0,0,1,0,6,0,0,0,0,0,0,0,0,0,16,0,1,1};
// END GENERATED DATA

// BEGIN CERTIFICATE
// Exact capture conversion proof, called only for checked WTM states.
static bool conversion(const EndgameRegistry& reg,unsigned wk,unsigned bk,unsigned q,unsigned r,unsigned br,unsigned limit) {
    const auto& bb=BB();uint64_t wb=bit(wk),kb=bit(bk),qb=bit(q),rb=bit(r),sb=bit(br),occ=wb|kb|qb|rb|sb;
    uint64_t rd=bb.rook_attacks(br,occ)&(qb|rb),kd=bb.king[bk]&(qb|rb)&~bb.king[wk];
    if(!(rd|kd))return false;
    for(unsigned i=0;i<2;++i){unsigned target=i?r:q,other=i?q:r;uint64_t tb=bit(target);if(!((rd|kd)&tb))continue;
        Position p{};p.n_pieces=4;p.white_to_move=true;p.ep_sq=NO_EP;
        p.sq[0]=wk;p.sq[2]=other;
        p.piece[0]=make_piece(WHITE,PT_KING);p.piece[1]=make_piece(BLACK,PT_KING);p.piece[2]=make_piece(WHITE,i?PT_QUEEN:PT_ROOK);p.piece[3]=make_piece(BLACK,PT_ROOK);
        const auto* e=reg.find(i?"KQvKR":"KRvKR");
        if(rd&tb){uint64_t post=occ^sb;uint64_t at=i?bb.queen_attacks(other,post):bb.rook_attacks(other,post);if(!(at&kb)){
            p.sq[1]=bk;p.sq[3]=target;if(EndgameRegistry::eval_direct(*e,p)<=limit)return true;
        }}
        if(kd&tb){uint64_t post=occ^kb;uint64_t at=i?bb.queen_attacks(other,post):bb.rook_attacks(other,post);if(!(at&tb)){
            p.sq[1]=target;p.sq[3]=br;if(EndgameRegistry::eval_direct(*e,p)<=limit)return true;
        }}
    }return false;
}
// END CERTIFICATE
// BEGIN EXTENDED CERTIFICATE
// A bounded non-win proof. For a WTM node, all evasions must be covered;
// for BTM, one legal conversion/check suffices (or stalemate).
struct Five {unsigned w,k,q,r,b;};
static bool upper(const EndgameRegistry&,Five,unsigned,uint32_t*,unsigned,unsigned&,unsigned);
static bool terminal_white_capture(Five p,unsigned i){
    const auto& bb=BB(); if(i==0)p.w=p.b;else if(i==2)p.q=p.b;else p.r=p.b;
    uint64_t occ=bit(p.w)|bit(p.q)|bit(p.r);
    uint64_t at=bb.king[p.w]|bb.queen_attacks(p.q,occ)|bb.rook_attacks(p.r,occ);
    return !(at&bit(p.k)) && !(bb.king[p.k]&~(at|bit(p.w)));
}
struct BlackMoves {uint64_t kd,rd;bool check;};
static BlackMoves black_moves(Five p){
    const auto& bb=BB();unsigned w=p.w,k=p.k,q=p.q,r=p.r,b=p.b;
    uint64_t wb=bit(w),kb=bit(k),qb=bit(q),rb=bit(r),brb=bit(b),occ=wb|kb|qb|rb|brb;
    uint64_t wat=bb.king[w]|bb.queen_attacks(q,occ^kb)|bb.rook_attacks(r,occ^kb);
    uint64_t kd=bb.king[k]&~(brb|wat|wb),rd=bb.rook_attacks(b,occ)&~(kb|wb);
    if(bb.is_orth(k,q)||bb.is_diag(k,q)){uint64_t l=bb.between[k][q];if(!(l&(occ^brb)))rd&=l|qb;}
    if(bb.is_orth(k,r)){uint64_t l=bb.between[k][r];if(!(l&(occ^brb)))rd&=l|rb;}
    return {kd,rd,bool(wat&kb)};
}
static bool reply(const EndgameRegistry& reg,Five p,unsigned depth,uint32_t* path,unsigned n,unsigned& budget,unsigned limit){
    const auto& bb=BB();unsigned w=p.w,k=p.k,q=p.q,r=p.r,b=p.b;
    uint64_t wb=bit(w),kb=bit(k),qb=bit(q),rb=bit(r),brb=bit(b),occ=wb|kb|qb|rb|brb;
    if(conversion(reg,w,k,q,r,b,limit))return true;
    auto moves=black_moves(p);uint64_t kd=moves.kd,rd=moves.rd;
    if(!(kd|rd))return limit==WDL_DRAW&&!moves.check;
    if(!depth)return false;
    uint64_t line=bb.between[w][b];
    if(bb.is_orth(w,b)&&(line&occ)==kb){uint64_t t=kd&~(qb|rb|line);while(t){Five c=p;c.k=pop_lsb(t);if(upper(reg,c,depth-1,path,n,budget,limit))return true;}}
    uint64_t t=rd&~(qb|rb)&bb.rook_attacks(w,occ^brb);
    while(t){Five c=p;c.b=pop_lsb(t);if(upper(reg,c,depth-1,path,n,budget,limit))return true;}
    return false;
}
static bool upper(const EndgameRegistry& reg,Five p,unsigned depth,uint32_t* path,unsigned n,unsigned& budget,unsigned limit){
    if(!budget)return false;
    --budget;
    uint32_t key=p.w|(p.k<<6)|(p.q<<12)|(p.r<<18)|(p.b<<24);
    for(unsigned i=0;i<n;++i)if(path[i]==key)return limit==WDL_DRAW;
    path[n++]=key;
    const auto& bb=BB();unsigned w=p.w,k=p.k,q=p.q,r=p.r,b=p.b;
    uint64_t wb=bit(w),kb=bit(k),qb=bit(q),rb=bit(r),brb=bit(b),occ=wb|kb|qb|rb|brb;
    uint64_t km=bb.king[w]&~(kb|bb.king[k]|qb|rb|bb.rook_attacks(b,occ^wb));
    // Rook destination itself is not in its attacks; handle as a capture.
    uint64_t targets=bb.between[w][b]|brb;
    uint64_t qm=bb.queen_attacks(q,occ)&targets,rm=bb.rook_attacks(r,occ)&targets;
    if((km&brb)&&(limit==WDL_LOSS||!terminal_white_capture(p,0)))return false;
    if((qm&brb)&&(limit==WDL_LOSS||!terminal_white_capture(p,2)))return false;
    if((rm&brb)&&(limit==WDL_LOSS||!terminal_white_capture(p,3)))return false;
    km&=~brb;qm&=~brb;rm&=~brb;
    while(km){Five c=p;c.w=pop_lsb(km);if(!reply(reg,c,depth,path,n,budget,limit))return false;}
    while(qm){Five c=p;c.q=pop_lsb(qm);if(!reply(reg,c,depth,path,n,budget,limit))return false;}
    while(rm){Five c=p;c.r=pop_lsb(rm);if(!reply(reg,c,depth,path,n,budget,limit))return false;}
    return true;
}
// END EXTENDED CERTIFICATE
static inline unsigned nibble(const uint8_t* ids,unsigned i){return (ids[i>>1]>>((i&1)*4))&15;}
static uint8_t extended_certificate(const EndgameRegistry& reg,unsigned a,unsigned wk,unsigned bk,unsigned q,unsigned r,unsigned br){
    Five p{wk,bk,q,r,br};
    unsigned budget=64;uint32_t path[5];
    const bool loss_support=wk<8 && (br==wk+1 ? bk==wk+2 : bk>=wk+16 && bk<=wk+18);
    if(loss_support&&upper(reg,p,0,path,0,budget,WDL_LOSS))return WDL_LOSS;
    const bool skewer=q<wk && (q>>3)==(wk>>3);
    budget=64;
    if(skewer&&upper(reg,p,0,path,0,budget,WDL_DRAW))return WDL_DRAW;
    budget=64;
    if((g0akd[nibble(g0aki,a)]&bit(bk))&&(g0kqd[nibble(g0kqi,bk)]&bit(q))&&upper(reg,p,0,path,0,budget,WDL_DRAW))return WDL_DRAW;
    budget=64;
    if((g1aqd[nibble(g1aqi,a)]&bit(q))&&(g1kqd[nibble(g1kqi,bk)]&bit(q))&&upper(reg,p,1,path,0,budget,WDL_DRAW))return WDL_DRAW;
    budget=64;
    if((g2akd[nibble(g2aki,a)]&bit(bk))&&(g2aqd[nibble(g2aqi,a)]&bit(q))){
        // Iterate depth exactly as in the certificate census; budget resets each attempt.
        for(unsigned d=2;d<=4;++d){budget=64;if(upper(reg,p,d,path,0,budget,WDL_DRAW))return WDL_DRAW;}
    }
    return WDL_WIN;
}


static inline unsigned packed(const uint8_t* a,unsigned i,unsigned w) noexcept {
    unsigned x=i*w; a+=x>>3;
    return ((unsigned(a[0])|(unsigned(a[1])<<8)|(unsigned(a[2])<<16))>>(x&7))&((1u<<w)-1);
}
// Requires an actual check by BR, not merely alignment. No stabilizer remains.
static uint8_t checked_white(const EndgameRegistry& reg,unsigned wk,unsigned bk,unsigned q,unsigned r,unsigned br) noexcept {
    unsigned t=0;
    if ((wk>>3)!=(br>>3)) t=4; // transpose vertical to horizontal
    const auto& sym=SYM();
    unsigned x=sym.d8[t][wk], y=sym.d8[t][br];
    if ((x&7)>(y&7)) t^=1;
    if ((x>>3)>=4) t^=2;
    // For transpose, SDK indices are [4=id transpose,5=anti-diag,6=rot,7=rot].
    if(t>=4) { static constexpr unsigned tt[]={4,6,7,5}; t=tt[t-4]; }
    const auto& s=sym.d8[t];
    wk=s[wk];br=s[br];bk=s[bk];q=s[q];r=s[r];
    unsigned f=wk&7;
    unsigned a=(wk>>3)*28+f*(15-f)/2+(br&7)-f-1;
    uint64_t m=bk_masks[bk_mask_ids[a]], b=bit(bk);
    if(m&b){
        unsigned j=bk_base[a]+popcount64(m&(b-1));
        unsigned c=planes_data[plane_ids[j]];
        const uint8_t* qc=q_chunk_ids+4*(c&((1u<<q_bits)-1));
        unsigned qi=q>>4, qb=1u<<(q&15), qm=q_chunks[qc[qi]];
        if(qm&qb){
            unsigned rank=popcount64(qm&(qb-1));
            for(unsigned i=0;i<qi;++i)rank+=popcount64(q_chunks[qc[i]]);
            unsigned id=packed(row_bits_data,(c>>q_bits)+rank,row_bits);
            unsigned chunk=packed(draw_chunk_ids,4*id+(r>>4),chunk_bits);
            if(draw_chunks[chunk]&(1u<<(r&15)))return WDL_DRAW;
        }
    }
    return extended_certificate(reg,a,wk,bk,q,r,br);
}
static uint8_t capture(const EndgameRegistry& reg,const Position& p,unsigned idx,unsigned dest) {
    Position child=p; child.white_to_move=true;child.sq[idx]=dest;
    unsigned cap=p.sq[2]==dest?2:3;
    for(unsigned j=cap;j+1<5;++j){child.sq[j]=child.sq[j+1];child.piece[j]=child.piece[j+1];}
    child.n_pieces=4;child.sq[4]=NO_SQUARE;child.piece[4]=0;
    return 2-reg.eval_subposition(child);
}
static uint8_t eval_fn(const void* ctx,const Position* p) {
    const auto& bb=BB();
    unsigned wk=p->sq[0],bk=p->sq[1],q=p->sq[2],r=p->sq[3],br=p->sq[4];
    uint64_t wkb=bit(wk),bkb=bit(bk),qb=bit(q),rb=bit(r),brb=bit(br);
    uint64_t occ=wkb|bkb|qb|rb|brb;
    const auto& reg=*static_cast<const EndgameRegistry*>(ctx);
    if(p->white_to_move) {
        if(!bb.is_orth(wk,br)||(bb.between[wk][br]&occ))return WDL_WIN;
        return checked_white(reg,wk,bk,q,r,br);
    }
    auto moves=black_moves({wk,bk,q,r,br});
    uint64_t kd=moves.kd,rd=moves.rd;
    if(!(kd|rd))return moves.check?WDL_LOSS:WDL_DRAW;
    uint8_t best=WDL_LOSS;
    uint64_t cap=kd&(qb|rb);
    while(cap){uint8_t v=capture(reg,*p,1,pop_lsb(cap));if(v==WDL_WIN)return v;if(v>best)best=v;}
    cap=rd&(qb|rb);
    while(cap){uint8_t v=capture(reg,*p,4,pop_lsb(cap));if(v==WDL_WIN)return v;if(v>best)best=v;}
    // A quiet king move checks iff BK was the sole obstruction on WK--BR.
    uint64_t line=bb.between[wk][br];
    if(bb.is_orth(wk,br)&&(line&occ)==bkb){
        uint64_t targets=kd&~(qb|rb|line);
        while(targets){uint8_t v=2-checked_white(reg,wk,pop_lsb(targets),q,r,br);if(v==WDL_WIN)return v;if(v>best)best=v;}
    }
    // Quiet rook moves which do not give check have value LOSS by the exhaustively tested WTM invariant.
    uint64_t targets=rd&~(qb|rb)&bb.rook_attacks(wk,occ^brb);
    while(targets){uint8_t v=2-checked_white(reg,wk,bk,q,r,pop_lsb(targets));if(v==WDL_WIN)return v;if(v>best)best=v;}
    return best;
}
static bool init_fn(void** ctx,const char*,const EndgameRegistry* reg){*ctx=const_cast<EndgameRegistry*>(reg);return true;}
}} // namespaces decoders_5p::kqrvkr
const DecoderSpec* decoder_kqrvkr(){static const DecoderSpec s={"KQRvKR",WdlMode::UNBOUNDED,decoders_5p::kqrvkr::init_fn,nullptr,decoders_5p::kqrvkr::eval_fn,nullptr};return &s;}
} // syz

// Exact symbolic WDL decoder for KRBvKB (unbounded).
#include "../../../core/bitboards.hpp"
#include "../../../core/registry.hpp"
#include "../../../core/canonical.hpp"
#include <algorithm>
#include <new>
namespace syz { namespace krbvkb_r3 {
using U=uint64_t;
struct S { int a,k,q,w,z; };
struct Moves { U k,q,b; };
struct Ctx { const EndgameRegistry::Entry *bb,*qb,*qbare; };
static inline bool edge(int x) noexcept {return (bit(x)&0xff818181818181ffULL)!=0;}
static inline bool corner(int x) noexcept {return (bit(x)&0x8100000000000081ULL)!=0;}
static inline bool qhits(const Bitboards& bbref,int q,int k,U occ) noexcept {return bbref.is_orth(q,k)&&!(bbref.between[q][k]&occ);}
static inline bool bhits(const Bitboards& bbref,int q,int k,U occ) noexcept {return bbref.is_diag(q,k)&&!(bbref.between[q][k]&occ);}
static inline U diag(const Bitboards& bbref,int a) noexcept {return bbref.ray[RAY_NE][a]|bbref.ray[RAY_NW][a]|bbref.ray[RAY_SW][a]|bbref.ray[RAY_SE][a];}
// Necessary geometry for the finite D0 certificate; the rare self-cage is
// kept as a broader invariant. No positive outcome is inferred from a gate.
static inline bool near_king(const Bitboards& bbref,const S& s) noexcept {
    return ((bbref.king[s.k]&bit(s.q))&&bbref.same_sq_color(s.k,s.q))||((bbref.king[s.k]&bit(s.w))&&!bbref.same_sq_color(s.k,s.w));
}
static inline bool pin_line(const Bitboards& bbref,const S& s) noexcept {
    return bbref.is_diag(s.a,s.z)&&!(bbref.between[s.a][s.z]&(bit(s.k)|bit(s.w)));
}
static inline bool fortress(const Bitboards& bbref,const S& s) noexcept {
    
    return corner(s.z)&&bbref.manhattan[s.k][s.z]==1&&
        !bbref.same_sq_color(s.w,s.z)&&pin_line(bbref,s)&&(bbref.between[s.a][s.z]&bit(s.q));
}
static inline bool gate0(const Bitboards& bbref,const S& s) noexcept {
    
    bool rz=bbref.is_diag(s.q,s.z),wz=bbref.is_diag(s.w,s.z);
    bool n1=(bbref.king[s.k]&bit(s.q))&&bbref.same_sq_color(s.k,s.q);
    bool n2=(bbref.king[s.k]&bit(s.w))&&!bbref.same_sq_color(s.k,s.w);
    if((rz||wz||edge(s.a)||n1||n2)&&pin_line(bbref,s))return true;
    if(n1&&(n2||wz||edge(s.q)))return true;
    if(n2&&(rz||(bbref.is_diag(s.q,s.w)&&bbref.chebyshev[s.k][s.q]<=2)))return true;
    return (rz&&((bbref.king[s.a]&bit(s.q))||(edge(s.a)&&corner(s.k)&&bbref.is_orth(s.a,s.k))))||
      (edge(s.a)&&corner(s.k)&&corner(s.w)&&(bbref.king[s.a]&bit(s.q)));
}
static inline bool gate1(const Bitboards& bbref,const S& s) noexcept {
    bool p=pin_line(bbref,s);
    if(p&&((bbref.between[s.a][s.z]&bit(s.q))||
        (bbref.chebyshev[s.k][s.q]==2||(bbref.king[s.q]&bit(s.w)))))return true;
    bool n1=(bbref.king[s.k]&bit(s.q))&&bbref.same_sq_color(s.k,s.q);
    bool n2=(bbref.king[s.k]&bit(s.w))&&!bbref.same_sq_color(s.k,s.w);
    if(n1&&(n2||p||bbref.same_sq_color(s.w,s.z)||edge(s.q)))return true;
    return n2&&(p||bbref.is_diag(s.q,s.z)||bbref.is_diag(s.a,s.q)||bbref.chebyshev[s.k][s.q]<=3||
        (bbref.chebyshev[s.a][s.k]==2&&bbref.is_diag(s.a,s.w)));
}
static inline bool gate_any(const Bitboards& bbref,const S& s) noexcept {
    return bbref.is_diag(s.a,s.z)||bbref.is_diag(s.q,s.z)||near_king(bbref,s)||
      (edge(s.a)&&corner(s.k)&&corner(s.w)&&(bbref.king[s.a]&bit(s.q)))||
      (corner(s.a)&&bbref.chebyshev[s.a][s.k]==2&&!bbref.same_sq_color(s.a,s.w)&&(bbref.king[s.a]&bit(s.w)));
}
static inline bool loss_support(const Bitboards& bbref,const S& s) noexcept {
    return edge(s.a)&&bbref.chebyshev[s.a][s.k]==2&&!bbref.same_sq_color(s.a,s.w)&&(bbref.king[s.a]&bit(s.w))&&bbref.is_diag(s.a,s.z);
}
static inline bool white_check(const Bitboards& bbref,const S& s) noexcept {return bhits(bbref,s.z,s.a,bit(s.k)|bit(s.q)|bit(s.w));}
static inline bool black_check(const Bitboards& bbref,const S& s) noexcept {return qhits(bbref,s.q,s.k,bit(s.a)|bit(s.w)|bit(s.z))||bhits(bbref,s.w,s.k,bit(s.a)|bit(s.q)|bit(s.z));}
static Moves white_moves(const Bitboards& bbref,const S& s) noexcept {
    const U A=bit(s.a),K=bit(s.k),Q=bit(s.q),W=bit(s.w),Z=bit(s.z),o=A|K|Q|W|Z;
    Moves m{bbref.king[s.a]&~(bbref.king[s.k]|Q|W|bbref.bishop_attacks(s.z,o^A)),
            bbref.rook_attacks(s.q,o)&~(A|W|K),bbref.bishop_attacks(s.w,o)&~(A|Q|K)};
    if(bbref.is_diag(s.a,s.z)){U line=bbref.between[s.a][s.z];if(!(line&(K|W)))m.q&=line|Z;if(!(line&(K|Q)))m.b&=line|Z;}
    return m;
}
static Moves black_moves(const Bitboards& bbref,const S& s) noexcept {
    const U A=bit(s.a),K=bit(s.k),Q=bit(s.q),W=bit(s.w),Z=bit(s.z),o=A|K|Q|W|Z;
    Moves m{bbref.king[s.k]&~(bbref.king[s.a]|bbref.rook_attacks(s.q,o^K)|bbref.bishop_attacks(s.w,o^K)|Z),0,bbref.bishop_attacks(s.z,o)&~(A|K)};
    if(qhits(bbref,s.q,s.k,A|W))m.b&=bbref.between[s.q][s.k]|Q;
    if(bhits(bbref,s.w,s.k,A|Q))m.b&=bbref.between[s.w][s.k]|W;
    return m;
}
static uint8_t four(const EndgameRegistry::Entry* e,int a,int k,int x,int y,bool wt,int xp,int yp) noexcept {
    Position p{};p.n_pieces=4;p.ep_sq=NO_EP;p.white_to_move=wt;
    p.sq[0]=a;p.sq[1]=k;p.sq[2]=x;p.sq[3]=y;
    p.piece[0]=make_piece(WHITE,PT_KING);p.piece[1]=make_piece(BLACK,PT_KING);p.piece[2]=xp;p.piece[3]=yp;
    return EndgameRegistry::eval_direct(*e,p);
}
static inline uint8_t bb_child(const Ctx& c,const S& s,int k,int z) noexcept {if(!corner(s.a)&&!corner(k))return WDL_DRAW;return four(c.bb,s.a,k,s.w,z,true,make_piece(WHITE,PT_BISHOP),make_piece(BLACK,PT_BISHOP));}
static inline uint8_t qb_child(const Ctx& c,const S& s,int k,int z) noexcept {return four(c.qb,s.a,k,s.q,z,true,make_piece(WHITE,PT_ROOK),make_piece(BLACK,PT_BISHOP));}
static inline uint8_t bare_child(const Ctx& c,const S& s) noexcept {return four(c.qbare,s.a,s.k,s.q,s.w,false,make_piece(WHITE,PT_ROOK),make_piece(WHITE,PT_BISHOP));}
static uint8_t queen_capture(const Bitboards& bbref,const Ctx& c,const S& s,bool nonloss_only=false) noexcept {
    const U A=bit(s.a),K=bit(s.k),Q=bit(s.q),W=bit(s.w),Z=bit(s.z);
    uint8_t v=WDL_LOSS;
    if(bhits(bbref,s.z,s.q,A|K|W)&&!bhits(bbref,s.w,s.k,A|Q)){
        if(nonloss_only&&!corner(s.k))return WDL_DRAW;
        v=2-bb_child(c,s,s.k,s.q);
        if(v==WDL_WIN||(nonloss_only&&v==WDL_DRAW))return v;
    }
    if((bbref.king[s.k]&Q)&&!(bbref.king[s.a]&Q)&&!bhits(bbref,s.w,s.q,A|Z)){
        if(nonloss_only&&!corner(s.q))return WDL_DRAW;
        v=std::max(v,uint8_t(2-bb_child(c,s,s.q,s.z)));
    }
    return v;
}
static uint8_t captures(const Ctx& c,const S& s,Moves m) noexcept {
    const U Q=bit(s.q),W=bit(s.w);uint8_t v=WDL_LOSS;
    if(m.b&Q)v=2-bb_child(c,s,s.k,s.q);
    if(v!=WDL_WIN&&(m.k&Q))v=std::max(v,uint8_t(2-bb_child(c,s,s.q,s.z)));
    if(v!=WDL_WIN&&(m.b&W))v=std::max(v,uint8_t(2-qb_child(c,s,s.k,s.w)));
    if(v!=WDL_WIN&&(m.k&W))v=std::max(v,uint8_t(2-qb_child(c,s,s.w,s.z)));
    return v;
}
static bool white_nonwin(const Bitboards& bbref,const Ctx& c,const S& s,int depth) noexcept;
static void quiet_filter(const Bitboards& bbref,const S& s,U& km,U& bm) noexcept;
static bool black_nonloss(const Bitboards& bbref,const Ctx& c,const S& s,int depth) noexcept {
    if(queen_capture(bbref,c,s,true)!=WDL_LOSS)return true;
     const U A=bit(s.a),K=bit(s.k),Q=bit(s.q),W=bit(s.w),Z=bit(s.z);
    // A bishop capture of W is legal iff neither white rook nor the
    // remaining king attacks K after the move. Kings are already separated.
    bool wc_b=bhits(bbref,s.z,s.w,A|K|Q)&&!qhits(bbref,s.q,s.k,A|W);
    bool wc_k=(bbref.king[s.k]&W)&&!(bbref.king[s.a]&W)&&!qhits(bbref,s.q,s.w,A|Z);
    if(wc_b&&qb_child(c,s,s.k,s.w)!=WDL_WIN)return true;
    if(wc_k&&qb_child(c,s,s.w,s.z)!=WDL_WIN)return true;
    if(!depth){
        // In check, a position cannot be stalemate. If the bishop has
        // an adjacent legal destination with no slider constraint, there
        // is a legal reply regardless of the king's mobility.
        if(black_check(bbref,s))return false;
        if(wc_b||wc_k)return false;
        if(!qhits(bbref,s.q,s.k,A|W)&&!bhits(bbref,s.w,s.k,A|Q)&&
           (bbref.king[s.z]&diag(bbref,s.z)&~(A|K|Q|W)))return false;
        Moves m=black_moves(bbref,s);return !(m.k|m.b);
    }
    Moves m=black_moves(bbref,s);
    if(!(m.k|m.b))return !black_check(bbref,s);
    U km=m.k&~(W|Q),bm=m.b&~(W|Q);quiet_filter(bbref,s,km,bm);
    while(km){S t=s;t.k=pop_lsb(km);if(white_nonwin(bbref,c,t,depth-1))return true;}
    while(bm){S t=s;t.z=pop_lsb(bm);if(white_nonwin(bbref,c,t,depth-1))return true;}
    return false;
}
static bool white_nonwin(const Bitboards& bbref,const Ctx& c,const S& s,int depth) noexcept {
    if(fortress(bbref,s))return true;
    if(!depth&&!gate0(bbref,s))return false;
    if(depth&&!gate_any(bbref,s))return false;
    Moves m=white_moves(bbref,s);const U Z=bit(s.z);
    if(m.k&Z){S t=s;t.a=s.z;if(bare_child(c,t)==WDL_LOSS)return false;}
    if(m.q&Z){S t=s;t.q=s.z;if(bare_child(c,t)==WDL_LOSS)return false;}
    if(m.b&Z){S t=s;t.w=s.z;if(bare_child(c,t)==WDL_LOSS)return false;}
    U qm=m.q&~Z;while(qm){S t=s;t.q=pop_lsb(qm);if(!black_nonloss(bbref,c,t,depth))return false;}
    U km=m.k&~Z;while(km){S t=s;t.a=pop_lsb(km);if(!black_nonloss(bbref,c,t,depth))return false;}
    U bm=m.b&~Z;while(bm){S t=s;t.w=pop_lsb(bm);if(!black_nonloss(bbref,c,t,depth))return false;}
    return true;
}
static constexpr uint16_t res_base[] = {
    0,172,313,452,618,733,860,963,
};
static constexpr uint8_t res_off[] = {
    0,2,3,6,19,24,29,31,31,31,41,62,67,67,67,67,80,87,93,93,
    93,93,97,98,98,99,101,101,102,106,107,110,110,110,110,110,112,121,125,125,
    125,128,137,143,143,144,144,144,144,146,153,154,154,155,155,155,155,156,158,160,
    161,165,172,172,0,0,0,0,0,15,18,26,26,30,34,36,40,46,57,59,
    59,67,73,78,87,91,91,91,91,91,99,104,108,108,108,109,110,110,110,112,
    117,117,118,118,119,119,119,120,123,124,124,125,126,126,126,126,126,126,126,128,
    128,128,130,130,130,131,134,136,0,0,0,2,11,11,16,21,25,27,28,31,
    37,41,46,51,54,54,54,54,58,71,87,93,94,94,95,96,101,105,107,107,
    107,113,114,114,114,118,120,120,120,120,120,120,120,121,121,121,121,121,121,121,
    121,124,124,124,124,128,130,131,131,133,134,135,0,5,8,8,9,14,19,26,
    34,38,38,39,39,41,46,51,51,51,54,59,64,64,64,71,84,89,89,89,
    99,104,108,108,108,108,112,113,113,114,116,116,117,122,123,126,126,127,138,141,
    143,145,145,148,148,149,154,155,155,155,158,166,166,166,166,166,0,0,1,1,
    3,3,3,4,4,4,4,5,5,5,9,13,13,13,21,25,30,34,39,45,
    45,45,52,58,63,67,71,71,71,71,71,78,83,87,89,101,102,102,102,105,
    106,109,109,109,109,110,113,113,113,113,114,114,114,114,114,114,114,114,114,115,
    0,0,0,1,3,4,7,12,14,16,25,25,30,35,39,41,41,42,44,48,
    53,58,58,58,58,58,62,69,69,69,70,70,71,76,76,76,76,78,83,83,
    83,83,86,88,88,90,91,91,92,100,100,100,101,108,108,110,110,110,110,110,
    123,123,126,127,0,3,4,6,7,9,9,14,16,18,20,20,22,22,23,23,
    23,24,25,25,25,25,27,28,29,29,40,43,43,43,53,57,63,65,68,71,
    71,71,76,82,82,82,82,82,86,86,86,86,86,87,87,87,88,90,90,90,
    91,93,94,94,94,97,102,102,0,3,3,3,3,3,3,3,3,5,9,10,
    13,15,16,
};
static constexpr uint8_t res_bits[] = {
    228,219,101,8,40,16,80,187,45,246,182,252,219,210,26,139,109,44,191,177,
    236,6,35,16,80,107,76,191,49,181,205,100,55,211,223,76,219,99,181,143,
    245,63,22,87,53,99,213,168,85,19,87,13,94,53,92,229,140,149,163,86,
    78,92,57,120,229,16,200,6,34,27,54,16,222,64,216,36,241,147,4,54,
    24,139,105,216,27,101,147,212,79,82,189,77,217,15,241,63,196,111,17,222,
    80,96,195,225,13,7,115,30,252,121,124,6,101,63,212,255,80,132,81,17,
    198,197,156,215,219,108,173,193,217,13,103,63,156,109,113,191,197,217,205,199,
    85,214,88,89,106,101,197,149,133,87,214,111,17,118,71,252,29,97,46,140,
    77,50,63,201,188,13,103,111,156,77,114,63,201,45,166,103,55,159,77,125,
    230,242,240,231,99,111,221,79,118,246,246,49,231,199,159,159,100,52,164,209,
    216,70,243,27,77,243,120,191,85,218,22,243,91,140,221,49,127,199,252,164,
    105,111,156,189,117,246,246,205,158,73,127,167,212,211,91,79,123,243,189,9,
    20,253,189,196,247,211,223,239,114,204,205,49,238,193,220,7,51,86,141,90,
    53,113,213,224,85,227,30,148,235,80,183,67,141,149,163,86,78,92,57,120,
    229,120,3,129,49,198,98,26,222,80,220,101,225,13,7,115,30,252,121,220,
    92,117,151,149,127,87,204,121,141,149,165,86,86,92,89,120,101,221,78,119,
    95,93,233,179,230,194,44,166,119,123,197,93,54,230,242,240,231,115,151,29,
    115,126,252,249,221,156,23,133,131,59,81,238,84,185,211,117,95,205,237,53,
    81,56,184,28,118,115,152,203,105,55,167,185,35,118,143,216,173,98,46,151,
    221,92,230,114,219,205,109,81,56,220,42,230,198,216,29,99,110,172,221,177,
    230,170,219,173,110,110,188,13,24,56,99,224,128,193,25,13,115,250,236,234,
    51,157,133,55,55,102,244,236,142,217,61,102,174,154,221,106,118,115,164,175,
    146,247,200,223,42,63,157,222,205,145,179,103,122,51,77,124,39,253,157,196,
    119,123,243,61,249,53,231,215,135,154,58,106,90,169,233,168,166,51,134,14,
    24,62,99,120,200,227,39,143,135,188,238,171,28,135,134,46,26,222,104,120,
    171,164,27,147,116,150,159,124,30,242,251,201,239,183,202,223,28,123,115,252,
    132,104,55,199,206,158,123,115,60,184,243,230,206,207,158,15,238,62,253,189,
    230,222,19,223,79,127,63,184,255,230,254,3,173,155,180,174,212,186,91,235,
    146,173,123,168,49,162,198,138,26,59,106,60,169,113,165,198,163,26,151,106,
    236,170,241,161,202,142,42,87,170,60,170,242,132,104,28,50,114,209,8,180,
    117,210,214,82,91,111,109,77,182,53,208,218,73,107,75,173,189,181,54,217,
    218,80,160,116,54,217,253,164,249,183,111,215,188,79,21,33,68,132,24,17,
    82,68,200,193,156,7,127,30,204,121,117,253,106,254,45,244,153,252,249,48,
    231,199,159,31,100,52,57,44,74,34,33,137,68,14,107,134,216,194,98,219,
    190,54,149,203,102,46,191,185,60,99,96,70,195,146,72,208,89,152,209,115,
    183,211,239,78,207,158,233,205,52,241,157,244,119,182,111,77,124,247,247,222,
    222,124,211,239,78,191,125,251,254,135,154,58,106,90,169,41,167,166,163,154,
    206,24,58,99,120,200,227,39,143,135,188,78,103,249,201,231,33,191,159,252,
    254,202,37,156,179,112,190,130,59,63,123,62,184,251,20,176,81,201,70,127,
    47,241,253,244,247,131,251,15,180,174,212,186,91,235,146,173,123,168,177,163,
    198,149,26,115,106,60,170,241,161,202,142,42,87,170,204,169,242,168,202,29,
    156,154,112,10,228,51,208,214,82,91,111,109,77,182,53,5,108,84,178,117,
    0,217,37,100,39,145,64,107,47,173,13,181,182,212,218,84,107,111,173,221,
    181,54,217,218,39,178,157,72,87,33,166,135,172,58,194,86,200,235,33,239,
    137,204,30,66,159,8,93,33,182,135,236,39,178,123,8,127,34,189,135,252,
    42,134,204,24,194,99,72,229,114,213,205,121,119,25,161,26,134,171,158,207,
    18,32,176,128,192,14,2,4,8,45,32,36,152,198,98,26,117,97,69,151,
    199,159,7,134,171,4,136,236,32,66,128,216,2,98,59,136,121,62,235,97,
    161,96,58,130,233,45,166,135,225,42,127,62,252,249,97,167,123,140,110,60,
    186,248,232,206,24,152,209,112,165,207,167,62,211,89,152,209,179,199,215,179,
    103,70,252,76,127,39,230,215,135,154,58,106,202,169,233,168,166,51,134,214,
    188,58,99,120,200,227,33,175,215,124,74,103,121,200,239,177,222,198,58,11,
    238,188,185,243,179,231,131,187,79,127,175,185,247,244,247,131,251,111,238,127,
    21,112,149,194,1,173,155,180,174,212,186,91,235,146,173,123,168,177,162,198,
    140,26,59,106,204,169,177,167,198,163,26,159,106,124,168,178,163,202,156,42,
    143,170,28,232,116,117,187,97,109,3,109,157,180,181,212,214,91,91,147,109,
    13,180,118,210,218,82,107,111,173,77,182,246,246,88,237,99,253,143,197,85,
    205,88,53,106,213,196,85,131,87,13,87,57,99,229,168,149,19,87,14,94,
    57,222,64,216,36,241,147,4,200,24,139,105,216,36,245,147,148,253,16,255,
    67,252,22,225,13,133,55,28,204,121,240,231,97,63,212,255,80,204,121,217,
    15,103,91,220,111,113,92,101,141,149,165,86,86,92,89,120,101,253,22,97,
    119,196,223,17,230,194,216,36,243,147,12,72,57,54,201,253,36,183,152,158,
    185,60,252,249,252,100,199,156,31,127,126,164,209,216,70,243,27,205,111,149,
    182,197,252,22,99,119,204,223,49,63,105,218,27,103,111,157,189,125,179,103,
    18,223,73,127,231,214,211,196,119,123,243,189,9,20,253,189,196,247,211,223,
    47,180,182,138,56,44,18,249,72,196,34,147,143,76,37,66,185,72,117,35,
    22,139,92,101,32,222,129,140,13,45,54,212,216,208,75,0,35,1,142,4,
    52,18,240,112,245,200,249,99,233,179,139,105,220,101,193,156,7,127,30,119,
    89,49,231,117,95,93,6,49,25,228,44,166,119,123,69,6,53,119,217,100,
    208,195,159,207,93,118,204,249,241,231,135,157,238,125,53,183,215,0,100,194,
    186,245,140,129,25,13,115,250,236,234,51,157,133,133,24,23,226,156,209,243,
    205,145,179,103,178,46,237,205,180,231,218,179,171,207,46,207,186,62,241,157,
    244,119,18,223,237,205,55,231,215,158,107,207,174,62,187,60,235,250,135,154,
    58,106,90,169,233,168,166,51,134,206,24,30,242,248,201,227,33,175,3,109,
    2,252,9,157,229,39,159,135,252,126,242,251,205,177,179,231,222,28,15,238,
    188,185,243,179,231,131,187,79,127,175,185,247,196,247,211,223,15,238,191,185,
    255,64,235,38,173,43,181,238,214,186,100,235,30,106,236,168,113,165,198,163,
    26,31,170,236,168,114,165,202,163,42,115,200,200,69,35,208,214,73,91,75,
    109,189,181,53,217,214,64,107,39,173,45,181,246,214,218,100,107,103,129,210,
    217,100,247,147,230,223,10,239,38,116,127,70,32,32,161,128,132,6,18,94,
    70,160,25,225,102,132,13,18,118,70,224,32,161,103,132,15,18,126,6,139,
    157,77,118,63,105,254,109,6,139,204,121,240,231,193,156,87,246,153,252,249,
    48,231,199,159,159,9,166,65,169,180,175,109,230,242,155,203,51,6,210,89,
    216,237,244,187,211,198,8,3,163,108,140,178,49,210,192,104,27,237,152,237,
    242,236,153,222,76,211,223,9,246,116,251,214,223,123,239,239,237,205,55,253,
    238,244,219,183,239,127,168,169,163,166,149,154,114,106,58,170,233,140,161,51,
    134,135,60,126,242,120,200,235,116,150,159,124,30,242,251,201,239,129,171,20,
    40,51,123,62,253,189,244,247,3,173,155,180,238,214,186,100,235,30,106,236,
    168,113,165,198,156,26,143,106,124,168,178,163,202,149,42,115,170,60,170,50,
    208,214,73,91,111,109,77,182,117,7,144,93,66,118,18,9,180,118,210,218,
    91,107,147,173,77,190,93,25,76,192,99,129,143,213,62,214,255,88,59,97,
    107,8,165,33,22,115,30,252,121,104,72,165,33,23,115,94,252,249,48,231,
    199,159,95,224,42,160,209,132,24,21,98,86,136,93,69,56,89,237,3,126,
    86,215,122,86,251,173,173,43,183,110,215,190,107,75,207,158,73,127,231,211,
    214,93,91,123,243,45,183,185,220,238,107,219,211,223,75,127,191,59,52,229,
    240,184,67,230,14,93,57,164,229,240,150,67,236,14,49,63,212,229,144,187,
    67,238,14,125,57,252,225,208,134,67,29,14,189,41,80,197,67,57,79,21,
    226,106,233,179,11,8,44,32,180,152,6,127,30,33,174,234,88,226,98,75,
    137,57,46,246,148,88,190,128,88,233,179,139,233,133,184,202,159,15,127,126,
    193,205,6,165,31,158,174,138,198,109,178,25,34,149,54,27,235,214,8,235,
    242,168,54,99,32,134,194,25,13,171,168,28,232,115,161,207,174,62,171,40,
    62,163,250,140,242,148,48,82,194,156,209,243,236,153,5,63,163,252,204,186,
    180,55,211,151,107,123,174,61,187,250,236,242,172,235,19,223,73,127,39,241,
    221,222,124,235,46,23,248,181,231,218,179,171,207,46,207,186,190,27,140,119,
    48,206,24,58,99,248,201,227,39,159,83,194,126,242,251,236,185,224,206,155,
    59,63,123,62,184,251,244,247,154,123,79,124,63,253,253,224,254,155,251,15,
    216,82,98,75,6,76,53,48,149,32,83,75,200,201,223,37,191,105,39,93,
    70,0,25,33,100,196,224,13,196,98,26,174,194,121,67,225,13,7,115,30,
    252,121,48,231,181,152,30,127,62,204,249,241,231,231,168,220,236,153,196,119,
    210,223,73,124,183,55,223,16,109,211,223,75,124,63,253,253,70,218,193,198,
    106,164,29,0,0,0,
};
static constexpr unsigned xor_block=22;
static constexpr uint64_t xor_seed=34;
static constexpr uint8_t xor_cells[] = {
    192,216,0,209,42,3,0,0,52,170,113,159,54,32,1,42,0,220,0,54,
    211,140,161,1,233,60,94,198,13,189,2,96,70,0,0,0,14,37,144,102,
    211,0,48,192,1,45,0,228,23,14,0,10,0,164,199,203,2,0,240,105,
    0,160,2,123,4,94,64,140,122,102,13,0,18,32,2,64,3,12,192,44,
    1,85,195,100,64,8,0,192,12,148,61,0,108,192,95,179,81,2,86,3,
    0,80,43,13,148,37,116,46,29,45,1,47,0,24,192,160,118,54,0,0,
    103,86,140,205,12,72,0,96,3,48,48,3,44,192,0,64,92,98,97,12,
    0,203,13,212,235,23,2,225,210,2,0,14,3,48,14,10,134,43,157,19,
    61,2,144,153,147,38,5,0,160,8,0,128,9,72,52,0,128,0,32,161,
    161,166,120,85,180,170,7,0,16,173,41,186,16,48,133,121,8,64,231,1,
    248,133,94,100,0,0,36,0,220,51,14,224,2,36,196,69,13,119,112,188,
    8,152,81,70,236,187,5,1,245,200,85,170,6,184,40,75,136,168,249,141,
    240,11,160,35,176,25,64,159,2,134,67,54,71,56,2,44,80,72,68,67,
    219,58,14,236,184,4,241,192,84,2,0,80,102,149,185,71,21,144,1,192,
    1,152,218,160,53,56,192,0,74,0,164,144,219,145,90,92,115,103,5,0,
    18,128,93,128,145,202,52,208,3,77,67,79,244,144,101,170,2,224,146,52,
    76,133,122,99,0,0,1,0,209,214,247,51,104,0,191,140,44,80,96,53,
    188,48,13,250,211,157,208,73,108,243,68,64,233,34,202,73,2,50,35,52,
    163,3,112,10,51,92,255,134,132,85,55,33,27,48,120,10,16,8,121,35,
    117,0,9,172,4,55,227,37,143,94,205,1,144,203,157,91,210,203,33,26,
    112,25,192,9,108,122,65,99,223,88,56,192,119,92,179,112,8,174,223,2,
    251,15,176,17,197,219,123,30,118,20,206,225,29,170,172,38,106,1,96,10,
    1,70,212,12,140,170,18,155,37,250,101,3,120,50,240,251,161,12,240,230,
    172,237,198,171,156,252,251,234,81,21,2,15,208,201,58,198,69,98,185,219,
    142,125,41,168,32,51,64,105,84,52,160,131,234,14,192,0,174,27,212,128,
    97,43,160,3,5,9,43,40,0,28,92,230,63,41,248,231,215,92,99,191,
    97,135,245,190,185,16,254,252,115,6,236,131,181,115,252,20,62,192,150,198,
    21,124,145,215,129,66,0,236,213,100,231,0,224,203,161,192,63,236,11,33,
    236,98,138,1,128,10,104,224,33,194,49,63,225,116,106,137,17,16,61,77,
    1,220,0,32,1,35,208,20,140,12,32,185,161,31,164,111,169,219,114,53,
    128,8,174,213,81,0,128,93,21,84,169,123,244,54,133,15,32,30,10,47,
    3,62,1,28,241,10,3,115,158,166,192,191,23,217,112,161,192,134,19,185,
    178,225,22,164,208,96,183,101,3,0,228,64,15,248,57,202,206,233,103,1,
    207,6,144,28,41,199,194,221,178,39,16,67,81,164,119,53,76,110,44,152,
    113,229,142,175,54,253,243,174,173,230,237,166,234,100,153,166,32,96,197,137,
    209,107,207,10,2,0,64,89,27,128,221,151,1,236,238,179,162,21,0,124,
    44,76,75,137,46,4,201,195,92,55,26,5,84,13,244,245,8,2,0,112,
    231,20,64,29,225,86,46,186,4,20,11,32,201,231,157,155,195,208,61,232,
    66,190,127,22,223,185,23,19,63,226,3,125,101,142,38,231,32,113,86,2,
    129,14,100,149,72,136,45,96,100,220,137,107,153,116,40,191,34,15,187,83,
    168,206,187,228,102,127,144,23,96,83,192,204,0,117,10,33,158,5,60,0,
    208,155,5,152,128,82,23,254,253,99,106,161,204,84,156,38,2,196,197,3,
    55,54,156,106,72,149,147,80,3,27,96,0,221,74,227,144,169,224,146,53,
    229,6,91,70,202,219,180,0,172,76,0,0,0,150,231,141,0,105,61,18,
    62,250,232,232,154,34,103,212,0,69,178,28,96,183,84,69,134,88,13,248,
    46,83,100,41,52,159,68,233,229,101,237,183,163,8,183,42,110,173,4,0,
    44,137,58,64,246,15,176,159,215,151,169,109,242,192,46,236,206,54,50,157,
    229,247,201,43,0,47,114,169,128,146,120,107,240,179,97,44,2,101,239,60,
    0,145,112,240,109,3,159,27,163,96,158,158,128,203,2,192,162,2,245,224,
    66,100,72,154,173,115,112,17,156,215,12,16,230,26,14,244,205,145,42,153,
    178,103,128,141,161,23,112,212,247,142,216,247,225,185,80,250,175,45,231,140,
    28,160,177,176,13,159,128,230,2,20,0,28,0,224,157,193,76,34,59,192,
    141,10,108,153,117,235,163,8,33,84,240,20,252,1,14,249,98,155,208,192,
    145,21,32,176,193,173,150,167,65,89,225,12,192,65,25,0,228,77,71,2,
    152,191,128,64,87,200,47,19,29,64,11,208,115,6,60,48,5,136,64,171,
    151,128,65,202,192,201,127,192,190,177,29,160,44,203,107,20,141,221,96,182,
    60,244,29,240,113,197,28,78,75,15,40,203,153,3,0,64,179,175,99,186,
    29,96,33,88,40,2,254,81,120,240,186,1,77,209,250,192,9,23,3,96,
    167,43,112,135,36,12,180,0,160,22,195,208,96,51,16,68,16,84,3,62,
    4,188,229,202,220,0,192,38,158,126,241,127,125,0,162,78,149,87,172,133,
    144,225,176,4,73,107,2,7,0,137,149,123,249,202,60,61,130,121,173,145,
    193,112,142,2,42,80,134,210,97,121,182,219,241,192,29,39,54,128,225,8,
    105,1,98,32,229,60,254,97,122,109,201,199,139,193,3,5,252,120,250,3,
    80,172,28,104,108,230,247,177,45,6,9,16,134,129,45,199,131,0,87,186,
    252,172,1,120,101,51,4,155,111,2,56,150,82,109,47,83,55,32,180,0,
    32,131,23,8,50,211,15,52,226,2,88,142,139,93,64,14,0,64,97,211,
    9,87,8,87,3,252,213,240,113,238,231,106,112,66,236,157,43,80,52,13,
    164,123,239,3,132,69,115,30,192,108,86,27,12,240,8,0,188,13,40,131,
    118,2,179,115,232,0,0,68,0,212,107,137,40,2,250,186,3,48,155,237,
    5,0,60,248,199,241,225,13,228,108,3,184,116,8,92,51,184,31,110,68,
    3,131,161,127,0,93,3,209,13,96,22,33,172,81,59,163,233,228,74,36,
    16,41,22,4,144,0,16,85,232,161,156,170,11,0,21,96,45,64,92,3,
    113,8,188,155,55,46,136,40,152,48,176,3,253,23,237,0,161,151,226,237,
    1,41,57,3,0,0,108,30,4,164,177,29,239,30,0,40,102,199,32,176,
    181,140,140,119,116,53,104,252,22,15,56,169,117,114,32,176,3,241,2,92,
    42,39,93,105,7,44,236,251,130,27,183,44,40,142,81,0,207,33,234,78,
    134,64,117,105,89,168,122,161,84,39,171,71,112,36,224,3,12,102,70,61,
    160,123,0,203,2,33,249,240,192,29,167,177,157,61,79,23,249,47,3,244,
    244,35,191,189,246,74,144,182,80,71,53,195,118,95,150,18,208,4,0,224,
    185,169,35,187,25,112,244,157,121,105,134,107,1,224,33,0,7,140,81,147,
    172,239,31,128,70,20,40,132,64,241,237,192,201,250,128,95,232,25,230,19,
    65,46,194,210,125,3,24,0,209,75,155,248,202,153,213,168,197,50,37,124,
    1,64,195,0,136,174,12,91,4,168,118,55,191,145,223,15,3,240,71,157,
    89,8,175,71,59,47,227,164,229,48,10,166,21,3,79,3,64,43,0,136,
    185,18,205,60,144,237,64,73,229,0,164,80,46,249,39,1,193,58,121,201,
    214,8,176,188,142,12,12,88,14,24,237,235,28,18,96,18,66,132,226,206,
    73,237,119,26,19,108,89,22,2,96,39,87,253,189,144,7,197,202,8,60,
    198,237,215,176,14,0,132,11,60,167,51,100,71,189,43,172,6,56,0,218,
    190,64,185,229,110,89,26,80,205,252,119,186,141,38,32,209,50,12,104,42,
    186,59,67,80,105,119,181,3,96,4,92,216,20,147,15,181,34,176,236,201,
    196,136,2,100,208,169,222,51,189,161,68,8,183,236,137,230,209,140,23,219,
    170,254,28,248,163,102,205,134,8,189,193,168,41,21,208,214,253,174,42,39,
    159,2,130,238,14,128,13,148,185,186,100,41,128,226,7,171,23,28,224,3,
    19,178,2,0,164,137,118,3,8,37,11,203,240,117,59,141,131,197,179,230,
    0,62,240,101,25,16,35,184,37,209,0,231,2,192,165,198,128,160,110,63,
    56,137,121,239,3,0,16,178,251,0,36,78,153,84,121,52,51,169,230,176,
    183,5,80,205,109,2,0,92,46,192,58,90,90,132,3,8,160,1,0,204,
    165,93,6,3,185,2,212,253,11,123,67,67,234,229,4,4,0,144,2,35,
    153,89,185,169,38,105,208,186,252,68,191,39,0,224,27,197,14,128,83,1,
    11,128,47,217,1,164,138,128,203,53,208,60,206,13,104,195,165,211,0,224,
    3,100,255,169,164,62,2,0,182,3,237,93,188,64,220,86,223,93,108,128,
    3,183,8,0,0,0,7,200,19,0,68,112,6,0,147,0,0,0,0,80,
    7,0,0,0,122,70,0,0,1,52,0,208,58,48,2,214,63,1,0,64,
    5,53,0,0,192,11,136,53,96,0,14,48,2,0,0,0,157,7,0,0,
    64,154,128,3,225,29,48,73,61,224,0,12,0,3,0,0,0,4,80,2,
    0,80,3,95,62,0,0,13,0,33,15,0,0,
};
static inline uint64_t hash64(uint32_t x,uint64_t seed) noexcept {
    uint64_t h=uint64_t(x)+seed+0x9e3779b97f4a7c15ULL;
    h=(h^(h>>30))*0xbf58476d1ce4e5b9ULL;
    h=(h^(h>>27))*0x94d049bb133111ebULL;
    return h^(h>>31);
}
static inline unsigned reduce32(uint32_t h,unsigned n) noexcept {return (uint64_t(h)*n)>>32;}
// Three consecutive segments: a spatially coupled peelable hypergraph.
// n denotes the number of 128-cell segments, not a per-bank length.
static inline void xor_indices(uint64_t h,unsigned n,unsigned* i) noexcept {
    unsigned base=reduce32(uint32_t(h>>32),n-2)<<7;
    i[0]=base+(h&127);i[1]=base+128+((h>>7)&127);i[2]=base+256+((h>>14)&127);
}
static inline uint32_t prefix_color(uint32_t k) noexcept {return ((k>>6)<<1)|(((k&7)+((k>>3)&7))&1);}
// Fold WK into the lower-left octant; BK and the remaining squares
// resolve the main-diagonal stabilizer without scanning eight maps.
static uint32_t key(const S& s) noexcept {
    const auto& sy=SYM();unsigned f=(s.a&4?7:0)|(s.a&32?56:0);
    unsigned a=s.a^f,k=s.k^f,r=s.q^f,w=s.w^f,z=s.z^f;
    auto tr=[](unsigned x){return ((x&7)<<3)|(x>>3);};
    unsigned ta=tr(a),tk=tr(k);
    if(ta<a||(ta==a&&tk<k)) {a=ta;k=tk;r=tr(r);w=tr(w);z=tr(z);}
    else if(ta==a&&tk==k){unsigned v=(r<<12)|(w<<6)|z,t=(tr(r)<<12)|(tr(w)<<6)|tr(z);if(t<v)return (uint32_t(sy.kp_lut[a][k])<<18)|t;}
    return (uint32_t(sy.kp_lut[a][k])<<18)|(r<<12)|(w<<6)|z;
}
static inline unsigned offset_at(unsigned i) noexcept {
    return res_base[i>>6]+res_off[i];
}
static inline unsigned res_at(unsigned i) noexcept {
    unsigned off=i*18;return (load_u32_le(res_bits+(off>>3))>>(off&7))&0x3ffff;
}
static bool residual(uint32_t k) noexcept {
    unsigned kp=k>>18,v=k&0x3ffff,lo=offset_at(kp),hi=offset_at(kp+1);
    while(lo<hi){unsigned mid=(lo+hi)/2;if(res_at(mid)<v)lo=mid+1;else hi=mid;}
    return lo<offset_at(kp+1)&&res_at(lo)==v;
}
// Six-bit XOR membership gate for (frozen prefix, canonical BB color).
// A hit requests D2; only a successful certificate proves nonwin.
static unsigned budget(uint32_t k) noexcept {
    uint64_t h=hash64(prefix_color(k),xor_seed);unsigned i[3];xor_indices(h,xor_block,i);
    auto six=[](unsigned j){unsigned off=j*6;return unsigned(load_u16_le(xor_cells+(off>>3)))>>(off&7);};
    return ((six(i[0])^six(i[1])^six(i[2])^unsigned(h))&63)==0?2:0;
}
static bool deep_or_residual(const Bitboards& bbref,const Ctx& c,const S& s) noexcept {
    
    bool n1=(bbref.king[s.k]&bit(s.q))&&bbref.same_sq_color(s.k,s.q);
    bool n2=(bbref.king[s.k]&bit(s.w))&&!bbref.same_sq_color(s.k,s.w);
    if(n1&&!n2&&(!bbref.same_sq_color(s.w,s.z)||!(bbref.is_diag(s.w,s.z)||pin_line(bbref,s))))return false;
    if(!n1&&!n2){
        if(!bbref.same_sq_color(s.w,s.z)&&bbref.chebyshev[s.a][s.w]>3&&
           !(edge(s.k)&&bbref.chebyshev[s.k][s.z]==1&&pin_line(bbref,s)))return false;
        if(!gate_any(bbref,s))return false;
    }
    uint32_t k=key(s);if(residual(k))return true;
    unsigned d=budget(k);return d&&white_nonwin(bbref,c,s,d);
}
// Batch the exact residual and the projected depth for all legal BB moves.
// A bishop moves within its square color; canonicalizing the fixed prefix
// once suffices for both depth lookup and the contiguous residual interval.
static bool bishop_deep(const Bitboards& bbref,const Ctx& c,const S& s,U bm) noexcept {
    if(!bm)return false;
    bool same=bbref.same_sq_color(s.w,s.z);
    if(!same&&bbref.chebyshev[s.k][s.w]>2){
        if(!bbref.is_diag(s.a,s.q))return false;
        bm&=diag(bbref,s.a)&diag(bbref,s.q);
        if(!bm)return false;
    }
    uint32_t ky=key(s),kp=ky>>18,base=ky&0x3ffc0;
    unsigned d=budget(ky),lo=offset_at(kp),hi=offset_at(kp+1);
    while(lo<hi){unsigned mid=(lo+hi)/2;if(res_at(mid)<base)lo=mid+1;else hi=mid;}
    if(lo<offset_at(kp+1)&&(res_at(lo)&0x3ffc0)==base){
        const auto& sy=SYM();unsigned r=(base>>12)&63,w=(base>>6)&63;
        // At most two D8 transforms agree on a legal fixed prefix.
        for(int t=0;t<8;++t){const auto& m=sy.d8[t];
            if(sy.kp_lut[m[s.a]][m[s.k]]!=int(kp)||m[s.q]!=r||m[s.w]!=w)continue;
            const auto& inv=sy.d8[sy.d8_inv[t]];
            for(unsigned j=lo;j<offset_at(kp+1);++j){unsigned v=res_at(j);if((v&0x3ffc0)!=base)break;
                if(bm&bit(inv[v&63]))return true;
            }
        }
    }
    if(d)while(bm){S t=s;t.z=pop_lsb(bm);if(white_nonwin(bbref,c,t,d))return true;}
    return false;
}
static void quiet_filter(const Bitboards& bbref,const S& s,U& km,U& bm) noexcept {
    bool cage=corner(s.a)&&!bbref.same_sq_color(s.a,s.w)&&(bbref.king[s.a]&bit(s.w));
    bool rare=edge(s.a)&&corner(s.w)&&(bbref.king[s.a]&bit(s.q));
    if(!cage&&!rare&&!bbref.is_diag(s.a,s.z)&&!bbref.is_diag(s.q,s.z))
        km&=(bbref.king[s.q]&diag(bbref,s.q))|(bbref.king[s.w]&~diag(bbref,s.w));
    if(!cage&&!(rare&&corner(s.k))&&!near_king(bbref,s))bm&=diag(bbref,s.a)|diag(bbref,s.q);
}
static bool white_loss(const Bitboards& bbref,const Ctx& c,const S& s) noexcept {
    if(!loss_support(bbref,s))return false;
    Moves m=white_moves(bbref,s);const U Z=bit(s.z);
    if(!(m.k|m.q|m.b))return white_check(bbref,s);
    if((m.k|m.q|m.b)&Z)return false;
    while(m.q){S t=s;t.q=pop_lsb(m.q);if(queen_capture(bbref,c,t)!=WDL_WIN)return false;}
    while(m.k){S t=s;t.a=pop_lsb(m.k);if(queen_capture(bbref,c,t)!=WDL_WIN)return false;}
    while(m.b){S t=s;t.w=pop_lsb(m.b);if(queen_capture(bbref,c,t)!=WDL_WIN)return false;}
    return true;
}
static bool nonwin(const Bitboards& bbref,const Ctx& c,const S& s) noexcept {
    if(!gate_any(bbref,s))return false;
    if(white_nonwin(bbref,c,s,0))return true;
    if(gate1(bbref,s)&&white_nonwin(bbref,c,s,1))return true;
    return deep_or_residual(bbref,c,s);
}
static uint8_t eval(const void* raw,const Position* p) noexcept {
    const auto& bbref=BB();
    const auto& c=*static_cast<const Ctx*>(raw);S s{p->sq[0],p->sq[1],p->sq[2],p->sq[3],p->sq[4]};
    if(p->white_to_move){if(white_loss(bbref,c,s))return WDL_LOSS;return nonwin(bbref,c,s)?WDL_DRAW:WDL_WIN;}
    // When WK is not on an edge, neither a capture nor a quiet move
    // can yield a Black win: lower KBvKB requires WK in a corner for
    // a White loss, KRvKB WTM has no losses, and loss_support needs edge.
    // A legal nonlosing rook capture is then already the Bellman maximum.
    if(!edge(s.a)&&queen_capture(bbref,c,s,true)!=WDL_LOSS)return WDL_DRAW;
    Moves m=black_moves(bbref,s);if(!(m.k|m.b))return black_check(bbref,s)?WDL_LOSS:WDL_DRAW;
    uint8_t v=captures(c,s,m);if(v==WDL_WIN)return v;
    U W=bit(s.w),Q=bit(s.q),km=m.k&~(W|Q),bm=m.b&~(W|Q);
    if(edge(s.a)&&!bbref.same_sq_color(s.a,s.w)&&(bbref.king[s.a]&W)){
        U x=km;while(x){S t=s;t.k=pop_lsb(x);if(white_loss(bbref,c,t))return WDL_WIN;}
        x=bm;while(x){S t=s;t.z=pop_lsb(x);if(white_loss(bbref,c,t))return WDL_WIN;}
    }
    if(v==WDL_DRAW)return v;
    quiet_filter(bbref,s,km,bm);
    // Shallow certificates first, before spending a deeper proof budget.
    U x=km;while(x){S t=s;t.k=pop_lsb(x);if(white_nonwin(bbref,c,t,0))return WDL_DRAW;}
    x=bm;while(x){S t=s;t.z=pop_lsb(x);if(white_nonwin(bbref,c,t,0))return WDL_DRAW;}
    while(km){S t=s;t.k=pop_lsb(km);if((gate1(bbref,t)&&white_nonwin(bbref,c,t,1))||deep_or_residual(bbref,c,t))return WDL_DRAW;}
    x=bm;while(x){S t=s;t.z=pop_lsb(x);if(gate1(bbref,t)&&white_nonwin(bbref,c,t,1))return WDL_DRAW;}
    if(bishop_deep(bbref,c,s,bm))return WDL_DRAW;
    return WDL_LOSS;
}
static bool init(void** ctx,const char*,const EndgameRegistry* r){
    if(!r)return false;
    auto bb=r->find("KBvKB"),qb=r->find("KRvKB"),qbare=r->find("KRBvK");
    if(!bb||!qb||!qbare)return false;
    *ctx=new(std::nothrow) Ctx{bb,qb,qbare};
    return *ctx!=nullptr;
}
static void destroy(void* p){delete static_cast<Ctx*>(p);}
} // namespace krbvkb_r3
const DecoderSpec* decoder_krbvkb(){static const DecoderSpec spec={"KRBvKB",WdlMode::UNBOUNDED,krbvkb_r3::init,krbvkb_r3::destroy,krbvkb_r3::eval,nullptr};return &spec;}
} // namespace syz


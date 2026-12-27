#pragma once
// Included after Round 1 geometry. All functions assume the caller supplies
// a locally legal five-piece position, except white_rank2 which checks it.
namespace qnq {
inline bool rank1_white_win(int w,int b,int q,int n,int z){
    const auto& bb=BB();uint64_t o=bit(w)|bit(b)|bit(q)|bit(n)|bit(z);
    // Existing immediate conversion; caller has already established legality.
    if(white_queen_conversion(w,b,q,n,z)){
        // White may be in check. A capture of the only checking piece is safe,
        // except king captures; white_queen_conversion checks king separation.
        return true;
    }
    // Intersect destinations with checking geometry AND the legal interposition
    // requirement when White is checked.  Conversion theorem certifies safety.
    uint64_t nd=bb.knight[n]&~o;
    uint64_t qd=queen_fast(bb,q,o)&~o&queen_fast(bb,b,o^bit(q));
    if(ray_check(w,z,o)){uint64_t block=bb.between[w][z];nd&=block;qd&=block;}
    uint64_t nc=nd&bb.knight[b];
    while(nc){int s=pop_lsb(nc);if(white_conversion_certificate(w,b,q,s,z))return true;}
    while(qd){int s=pop_lsb(qd);if(white_conversion_certificate(w,b,s,n,z))return true;}
    if(discovered(b,q,n,o)){
        nd&=~(bb.knight[b]|bb.between[b][q]);
        while(nd){int s=pop_lsb(nd);if(white_conversion_certificate(w,b,q,s,z))return true;}
    }
    if(discovered(b,q,w,o)){
        uint64_t d=bb.king[w]&~(o|bb.king[b]|bb.between[b][q]);
        while(d){int s=pop_lsb(d);if(white_conversion_certificate(s,b,q,n,z))return true;}
    }
    return false;
}
// Restricted rank 2: a Black check loss with every legal evasion followed
// by a white immediate conversion or a quiet move to a rank-1 loss.
// We reject captures of WQ and conservatively handle captures of WN by
// immediate conversion only (no lower table needed).
inline bool white_rank2(int w,int b,int q,int n,int z){
    const auto& bb=BB();uint64_t o=bit(w)|bit(b)|bit(q)|bit(n)|bit(z);
    if(popcount64(o)!=5||bb.chebyshev[w][b]<=1||ray_check(w,z,o))return false;
    bool nc=bb.knight[b]&bit(n),qc=ray_check(b,q,o);
    if(!nc&&!qc)return false;
    uint64_t a=bb.king[w]|queen_fast(bb,q,o^bit(b))|bb.knight[n];
    uint64_t km=bb.king[b]&~(a|bit(z));
    if(km&bit(q))return false;
    uint64_t d=queen_evasions(bb,b,q,n,z,o,nc);
    if(d&bit(q))return false;
    // Cheapest evasions first: captures of knight, then queen interpositions.
    if(km&bit(n)){if(!white_queen_conversion(w,n,q,-1,z))return false;km^=bit(n);}
    if(d&bit(n)){
        if(!nc||!ray_check(b,q,o^bit(z))){
            if(!white_queen_conversion(w,b,q,-1,n))return false;
        }
        d^=bit(n);
    }
    // A queen check interposition cannot leave a knight check outstanding;
    // after a knight capture no other queen replies exist.
    while(d){int s=pop_lsb(d);if(!rank1_white_win(w,b,q,n,s))return false;}
    while(km){int s=pop_lsb(km);if(!rank1_white_win(w,s,q,n,z))return false;}
    return true;
}
}
namespace qnq {
template<class Lower> inline bool rank1_black_win(int w,int b,int q,int n,int z,Lower lower){
    if(black_conversion(w,b,q,n,z,lower))return true;
    const auto& bb=BB();uint64_t o=bit(w)|bit(b)|bit(q)|bit(n)|bit(z);
    uint64_t qd=queen_fast(bb,z,o)&~o&queen_fast(bb,w,o^bit(z));
    if(bb.knight[n]&bit(b))qd=0;
    else if(ray_check(b,q,o))qd&=bb.between[b][q];
    while(qd){int s=pop_lsb(qd);if(black_conversion_certificate(w,b,q,n,s,lower))return true;}
    if(discovered(w,z,b,o)){
        uint64_t d=bb.king[b]&~(o|bb.king[w]|bb.between[w][z]);
        while(d){int s=pop_lsb(d);if(black_conversion_certificate(w,s,q,n,z,lower))return true;}
    }
    return false;
}
template<class Lower> inline bool black_rank2(int w,int b,int q,int n,int z,Lower lower){
    const auto& bb=BB();uint64_t o=bit(w)|bit(b)|bit(q)|bit(n)|bit(z);
    if(popcount64(o)!=5||bb.chebyshev[w][b]<=1||!ray_check(w,z,o)||ray_check(b,q,o)||(bb.knight[n]&bit(b)))return false;
    uint64_t Z=bit(z),block=bb.between[w][z];
    if((bb.king[w]&Z)&&!(bb.king[b]&Z))return false;
    if(ray_check(q,z,o)||(bb.knight[n]&Z))return false;
    uint64_t qd=block?(queen_fast(bb,q,o)&block):0,nd=bb.knight[n]&block;
    if((qd|nd)&Z)return false;
    uint64_t km=bb.king[w]&~(bb.king[b]|o|queen_fast(bb,z,o^bit(w)));
    while(qd){int s=pop_lsb(qd);if(!rank1_black_win(w,b,s,n,z,lower))return false;}
    while(nd){int s=pop_lsb(nd);if(!rank1_black_win(w,b,q,s,z,lower))return false;}
    while(km){int s=pop_lsb(km);if(!rank1_black_win(s,b,q,n,z,lower))return false;}
    return true;
}
// Preimage of rank-2 losses: same geometry as the rank-1 preimage, but a
// predicate parameter makes the proof rank explicit and nonrecursive.
template<class Cert> inline bool white_check_preimage(const Frame& f,Cert cert){
    const auto& bb=BB();uint64_t o=occ(f),nd=bb.knight[f.n]&~o;
    uint64_t qd=queen_fast(bb,f.q,o)&~o&queen_fast(bb,f.b,o^bit(f.q));
    if(ray_check(f.w,f.z,o)){uint64_t block=bb.between[f.w][f.z];nd&=block;qd&=block;}
    uint64_t nc=nd&bb.knight[f.b];
    while(nc){int n=pop_lsb(nc);if(cert(f.w,f.b,f.q,n,f.z))return true;}
    while(qd){int q=pop_lsb(qd);if(cert(f.w,f.b,q,f.n,f.z))return true;}
    if(discovered(f.b,f.q,f.n,o)){
        uint64_t d=nd&~(bb.knight[f.b]|bb.between[f.b][f.q]);
        while(d){int n=pop_lsb(d);if(cert(f.w,f.b,f.q,n,f.z))return true;}
    }
    if(discovered(f.b,f.q,f.w,o)){
        uint64_t d=bb.king[f.w]&~(o|bb.king[f.b]|bb.between[f.b][f.q]);
        while(d){int w=pop_lsb(d);if(cert(w,f.b,f.q,f.n,f.z))return true;}
    }
    return false;
}
template<class Cert> inline bool black_check_preimage(const Frame& f,Cert cert){
    const auto& bb=BB();uint64_t o=occ(f);
    uint64_t qd=queen_fast(bb,f.z,o)&~o&queen_fast(bb,f.w,o^bit(f.z));
    if(bb.knight[f.n]&bit(f.b))qd=0;
    else if(ray_check(f.b,f.q,o))qd&=bb.between[f.b][f.q];
    while(qd){int z=pop_lsb(qd);if(cert(f.w,f.b,f.q,f.n,z))return true;}
    if(discovered(f.w,f.z,f.b,o)){
        uint64_t d=bb.king[f.b]&~(o|bb.king[f.w]|bb.between[f.w][f.z]);
        while(d){int b=pop_lsb(d);if(cert(f.w,b,f.q,f.n,f.z))return true;}
    }
    return false;
}
}

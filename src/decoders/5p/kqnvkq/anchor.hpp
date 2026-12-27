#pragma once
namespace qnq {
// A one-layer anchored proof. `win` may only refer to stored loss masks
// and independently valid lower-rank proofs. It must never call this proof.
// All legal replies are quantified; captures of pieces are conservatively vetoed.
template<class Win> inline bool white_anchor(int w,int b,int q,int n,int z,Win win){
 const auto& bb=BB();uint64_t o=bit(w)|bit(b)|bit(q)|bit(n)|bit(z);
 if(popcount64(o)!=5||bb.chebyshev[w][b]<=1||ray_check(w,z,o))return false;
 bool nc=bb.knight[b]&bit(n),qc=ray_check(b,q,o);if(!nc&&!qc)return false;
 uint64_t km=bb.king[b]&~(bb.king[w]|queen_fast(bb,q,o^bit(b))|bb.knight[n]|bit(z));
 uint64_t d=queen_evasions(bb,b,q,n,z,o,nc);
 if(nc&&d&&ray_check(b,q,o^bit(z)))d=0;
 if((km&bit(q))||(d&bit(q)))return false;
 if(km&bit(n)){if(!white_queen_conversion(w,n,q,-1,z))return false;km^=bit(n);}
 if(d&bit(n)){if(!white_queen_conversion(w,b,q,-1,n))return false;d^=bit(n);}
 while(d){int s=pop_lsb(d);if(!win(w,b,q,n,s))return false;}
 while(km){int s=pop_lsb(km);if(!win(w,s,q,n,z))return false;}
 return true;
}
template<class Win> inline bool black_anchor(int w,int b,int q,int n,int z,Win win){
 const auto& bb=BB();uint64_t o=bit(w)|bit(b)|bit(q)|bit(n)|bit(z);
 if(popcount64(o)!=5||bb.chebyshev[w][b]<=1||!ray_check(w,z,o)||ray_check(b,q,o)||(bb.knight[n]&bit(b)))return false;
 uint64_t Z=bit(z),block=bb.between[w][z];if((bb.king[w]&Z)&&!(bb.king[b]&Z))return false;
 if(ray_check(q,z,o)||(bb.knight[n]&Z))return false;
    uint64_t qd=block?(queen_fast(bb,q,o)&block):0,nd=bb.knight[n]&block;if((qd|nd)&Z)return false;
 uint64_t km=bb.king[w]&~(bb.king[b]|o|queen_fast(bb,z,o^bit(w)));
 while(qd){int s=pop_lsb(qd);if(!win(w,b,s,n,z))return false;}
 while(nd){int s=pop_lsb(nd);if(!win(w,b,q,s,z))return false;}
 while(km){int s=pop_lsb(km);if(!win(s,b,q,n,z))return false;}
 return true;
}
}

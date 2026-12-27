#pragma once
namespace qnq {
// Rank 3 only on checks with at most four legal evasions, none capturing a white piece.
// In every evasion position White must have an immediate conversion or a rank-1/2 checking win.
template<class Rank2> inline bool white_rank3(int w,int b,int q,int n,int z,Rank2 rank2){
 const auto& bb=BB(); uint64_t o=bit(w)|bit(b)|bit(q)|bit(n)|bit(z);
 if(popcount64(o)!=5||bb.chebyshev[w][b]<=1||ray_check(w,z,o))return false;
 bool nc=bb.knight[b]&bit(n),qc=ray_check(b,q,o);if(!nc&&!qc)return false;
 uint64_t km=bb.king[b]&~(bb.king[w]|queen_fast(bb,q,o^bit(b))|bb.knight[n]|bit(z));
 uint64_t d=queen_evasions(bb,b,q,n,z,o,nc);
 if(nc&&qc&&d&&ray_check(b,q,o^bit(z)))d=0;
 if((km&(bit(q)|bit(n)))||(d&(bit(q)|bit(n))))return false;
 if(popcount64(km)+popcount64(d)>4)return false;
 auto win=[&](int bk,int bq){return rank1_white_win(w,bk,q,n,bq)||white_check_preimage(frame(w,bk,q,n,bq),rank2);};
 while(d){int s=pop_lsb(d);if(!win(b,s))return false;}
 while(km){int s=pop_lsb(km);if(!win(s,z))return false;}
 return true;
}
 template<class Lower,class Rank2> inline bool black_rank3(int w,int b,int q,int n,int z,Lower lower,Rank2 rank2){
 const auto& bb=BB();uint64_t o=bit(w)|bit(b)|bit(q)|bit(n)|bit(z);
 if(popcount64(o)!=5||bb.chebyshev[w][b]<=1||!ray_check(w,z,o)||ray_check(b,q,o)||(bb.knight[n]&bit(b)))return false;
 uint64_t Z=bit(z),block=bb.between[w][z];
 if((bb.king[w]&Z)&&!(bb.king[b]&Z))return false;
 if(ray_check(q,z,o)||(bb.knight[n]&Z))return false;
    uint64_t qd=block?(queen_fast(bb,q,o)&block):0,nd=bb.knight[n]&block;if((qd|nd)&Z)return false;
 uint64_t km=bb.king[w]&~(bb.king[b]|o|queen_fast(bb,z,o^bit(w)));
 if(popcount64(qd)+popcount64(nd)+popcount64(km)>4)return false;
 auto win=[&](int wk,int wq,int wn){return rank1_black_win(wk,b,wq,wn,z,lower)||black_check_preimage(frame(wk,b,wq,wn,z),rank2);};
 while(qd){int s=pop_lsb(qd);if(!win(w,s,n))return false;}
 while(nd){int s=pop_lsb(nd);if(!win(w,q,s))return false;}
 while(km){int s=pop_lsb(km);if(!win(s,q,n))return false;}
 return true;
 }
}

// Bounded drawing-strategy certificate. Every recursive call consumes one
// white/black move pair; promotion branches conservatively abstain.
static bool cert(int d,int w,int b,int n,int p);
static bool response(int d,int w,int b,int n,int p){
 U pa=pawn_attack(p),m=A.king[b]&~(A.king[w]|bit(w)|A.knight[n]|pa);
 if(m&bit(p))return true;
 if((m&bit(n))&&kp(w,n,p))return true;
 if(!m)return !((A.knight[n]|pa)&bit(b));
 m&=GU.m[d][pindex(p)]&~bit(n);
 while(m){int s=__builtin_ctzll(m);m&=m-1;if(cert(d,w,s,n,p))return true;}
 return false;
}
static bool cert(int d,int w,int b,int n,int p){
 if(forced_pawn_loss(w,b,n,p,A.king,A.knight)||rook_corner(w,b,n,p,A.knight))return true;
 int pi=pindex(p);while(d&&!(depth_gates[d-1][pi]&bit(b)))--d;if(!d)return false;
 --d;
 U wb=bit(w),bb=bit(b),nb=bit(n),pb=bit(p);
 U m=A.king[w]&~(A.king[b]|bb|nb|pb);
 while(m){int s=__builtin_ctzll(m);m&=m-1;if(!response(d,s,b,n,p))return false;}
 m=A.knight[n]&~(wb|bb|pb);
 while(m){int s=__builtin_ctzll(m);m&=m-1;if(!response(d,w,b,s,p))return false;}
 int s=p+8;U occ=wb|bb|nb;
 if(!(occ&bit(s))){if(s>=56||!response(d,w,b,n,s))return false;
 if(p<16&&!(occ&bit(s+8))&&!response(d,w,b,n,s+8))return false;}
 return true;
}

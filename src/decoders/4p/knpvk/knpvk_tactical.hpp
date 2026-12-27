// Conservative draw certificates for legal inputs. No promotion treated as automatically winning.
// A black reply can capture the pawn, stalemate, or force its loss on the next black turn.
static inline bool black_pawn_trap(int w,int b,int n,int p,const U*K,const U*N){
 U pa=((p&7)?bit(p+7):0)|((p&7)!=7?bit(p+9):0);
 U m=K[b]&~(K[w]|bit(w)|N[n]|pa);
 if(m&bit(p))return true;
 if(!m)return !((N[n]|pa)&bit(b));
 m&=K[p]&~bit(n);
 while(m){int s=__builtin_ctzll(m);m&=m-1;if(forced_pawn_loss(w,s,n,p,K,N))return true;}
 return false;
}
static constexpr bool trap_gate(int b,int p){
 int dx=(b&7)-(p&7); if(dx<0)dx=-dx; int dy=(b>>3)-(p>>3);
 if(p>=48)return dx==0&&dy==1;
 if(dy==2&&dx<=1)return true;
 if(p<16)return (dy==0&&dx==1)||(dx==0&&dy==-1&&(p&7)==0);
 return dx==2&&(dy==0||dy==1);
}
static inline bool two_ply_trap(int w,int b,int n,int p,const U*K,const U*N){
 // King must be able to reach the pawn's neighborhood; guard is optional but reduces work.
 if(!trap_gate(b,p))return false;
 U wb=bit(w),bb=bit(b),nb=bit(n),pb=bit(p);
 U m=K[w]&~(K[b]|bb|nb|pb);
 while(m){int s=__builtin_ctzll(m);m&=m-1;if(!black_pawn_trap(s,b,n,p,K,N))return false;}
 m=N[n]&~(wb|bb|pb);
 while(m){int s=__builtin_ctzll(m);m&=m-1;if(!black_pawn_trap(w,b,s,p,K,N))return false;}
 int s=p+8;U occ=wb|bb|nb;
 if(!(occ&bit(s))){if(s>=56||!black_pawn_trap(w,b,n,s,K,N))return false;
 if(p<16&&!(occ&bit(s+8))&&!black_pawn_trap(w,b,n,s+8,K,N))return false;}
 return true;
}

// A draw certificate on legal white-to-move inputs. K and N are attack masks.
static inline bool forced_pawn_loss(int w,int b,int n,int p,const U*K,const U*N){
 U pb=bit(p),wb=bit(w),bb=bit(b),nb=bit(n);if(!(K[b]&pb))return false;
 // Any king move preserving pawn protection defeats this certificate.
 U km=K[w]&~(K[b]|bb|nb|pb);
 if(km&&((N[n]&pb)||(km&K[p])))return false;
 // Any knight move preserving pawn protection defeats this certificate.
 U nm=N[n]&~(wb|bb|pb);
 if(nm&&((K[w]&pb)||(nm&N[p])))return false;
 // All legal pawn pushes (including every promotion) must remain immediately capturable.
 int s=p+8;U occ=wb|bb|nb;
 if(!(occ&bit(s))){U defend=K[w]|N[n];if(!(K[b]&bit(s))||(defend&bit(s)))return false;
 if(p<16&&!(occ&bit(s+8))&&(!(K[b]&bit(s+8))||(defend&bit(s+8))))return false;}
 return true;
}

// Canonical pawn on a7. Legal-input-only corner certificates.
static inline bool rook_corner(int w,int b,int n,int p,const U*N){
 if(p!=48)return false;
 if(b==56){
  // Black is trapped; with king on a6 or b6 only an immediate knight mate wins.
  if(w!=40&&w!=41)return true;
  return !(N[n]&(bit(50)|(w==40?bit(41):0)));
 }
 if(b==49)return !(N[n]&bit(56));
 // Own king blocks the promotion square; knight parity against the waiting king.
 if(w==56&&(b==50||b==58))return !((n^(n>>3)^b^(b>>3))&1);
 return false;
}

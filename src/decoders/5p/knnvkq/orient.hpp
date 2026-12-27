#pragma once
namespace syz::knnvkq_detail {
// Coordinates for queen masks: all are bijections on the 64 squares.
inline unsigned oriented_q(unsigned w,unsigned b,unsigned n,unsigned m,unsigned q,unsigned mode){
    unsigned a=mode==1||mode==4||mode==7?b:mode==2||mode==5||mode==8?n:mode==3||mode==6||mode==9?m:w;
    if(mode==0)return q;
    if(mode<=3){unsigned flip=((a&7)>3?7:0)|(a>=32?56:0);a^=flip;q^=flip;if((a&7)<(a>>3))q=((q&7)<<3)|(q>>3);return q;}
    if(mode<=6)return (((q-a)&7)|(((q>>3)-(a>>3))&7)<<3);
    if(mode<=9)return q^a;
    return q;
}
}

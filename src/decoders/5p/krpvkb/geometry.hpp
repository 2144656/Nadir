// Geometry of a rook-location row. All slider masks use the four fixed men.
static constexpr int GEO_N=96;
static U geom_base(int i,int p,int w,int k,int b){
 const auto& bb=BB(); U W=bit(w),K=bit(k),P=bit(p),B=bit(b),occ=W|K|P|B;
 switch(i){
 case 0:return 0;
 case 1:return ~U(0);
 case 2:return bb.bishop_attacks(b,occ^B);
 case 3:return bb.bishop_attacks(b,0);
 case 4:return bb.king[k];
 case 5:return bb.king[w];
 case 6:return bb.king[p];
 case 7:return bb.king[b];
 case 8:return bb.rook_attacks(p,occ^P);
 case 9:return bb.rook_attacks(b,occ^B);
 case 10:return bb.rook_attacks(w,occ^W);
 case 11:return bb.rook_attacks(k,occ^K);
 case 12:return bb.rook_attacks(p,0);
 case 13:return bb.rook_attacks(b,0);
 case 14:return bb.rook_attacks(w,0);
 case 15:return bb.rook_attacks(k,0);
 case 16:return bb.between[b][w];
 case 17:return bb.between[b][p];
 case 18:return bb.ray[RAY_N][p];
 case 19:return bb.ray[RAY_S][p];
 case 20:return FILE_A_BB<<(p&7);
 case 21:return RANK_1_BB<<(p&56);
 case 22:return FILE_A_BB<<(b&7);
 case 23:return RANK_1_BB<<(b&56);
 case 24:return bb.bishop_attacks(w,occ^W);
 case 25:return bb.bishop_attacks(p,occ^P);
 case 26:return bb.rook_attacks(p+8,occ);
 case 27:return bb.rook_attacks((p&7)+56,occ);
 case 28:return bb.king[p+8];
 case 29:return bb.king[(p&7)+56];
 case 30:return bb.same_sq_color(b,0)?LIGHT_SQ_BB:DARK_SQ_BB;
 case 31:return bit(p+8);
 default:return 0;
 }
}
// 32 primitives, their complements, and 16 tactical unions and their complements.
static constexpr uint8_t unions[16][2]={{2,4},{3,4},{8,9},{12,13},{8,5},{9,5},{2,8},{2,9},{4,8},{4,9},{16,9},{16,8},{17,8},{18,8},{8,26},{9,26}};
static U geom(int i,int p,int w,int k,int b){
 if(i<64)return geom_base(i&31,p,w,k,b)^(i&32?~U(0):0);
 int j=i-64;return (geom_base(unions[j&15][0],p,w,k,b)|geom_base(unions[j&15][1],p,w,k,b))^(j&16?~U(0):0);
}

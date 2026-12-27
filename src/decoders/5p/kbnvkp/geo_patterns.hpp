#pragma once
#include "pawn_net.hpp"
namespace syz::kbn_net {
// These are geometric *completions*, not assertions of chess outcomes. Each
// selected pattern must contain all cared positives and exclude all cared negatives.
struct GeoPatterns {
 U ball[64][7]{};U race[24][64]{};U knight2[64]{},knight3[64]{},rank_le[64]{},file_le[64]{};
 GeoPatterns(){const auto&t=BB();for(int a=0;a<64;a++)for(int b=0;b<64;b++)for(int r=1;r<=6;r++)if(t.chebyshev[a][b]<=r)ball[a][r]|=bit(b);
  for(int a=0;a<64;a++){U m=t.knight[a];knight2[a]=bit(a)|m;while(m)knight2[a]|=t.knight[pop_lsb(m)];m=knight2[a];knight3[a]=m;while(m)knight3[a]|=t.knight[pop_lsb(m)];for(int b=0;b<64;b++){if((b>>3)<=(a>>3))rank_le[a]|=bit(b);if((b&7)<=(a&7))file_le[a]|=bit(b);}}
  // Reverse king-only interception cone, with fixed hostile king. It models
  // one forward pawn push per ply, with no minor blockers and no BK movement.
  // The mask is a candidate shape only, not a chess win certificate.
  for(int p=8;p<56;p++)if(!(p&4))for(int k=0;k<64;k++){
   U allowed=~(t.king[k]|bit(k));U can=0;
   for(int d=p&7;d<=p;d+=8){U target=bit(d)&allowed;U src=can|target;U q=src;while(q)src|=t.king[pop_lsb(q)];can=src&allowed;}
   race[((p>>3)-1)*4+(p&3)][k]=can;
  }
 }
};
inline const GeoPatterns& patterns(){static const GeoPatterns p;return p;}
constexpr U GEOM_MAGIC=0xd6ac9e347f015c00ULL;
constexpr U GEOM_PAIR_MAGIC=0xa97f51c6d5000000ULL;
inline bool geom_single(U m){return (m&~U(255))==GEOM_MAGIC;}
inline bool geom_pair(U m){return (m&~U(0x1ffff))==GEOM_PAIR_MAGIC;}
inline bool geom_code(U m){return geom_single(m)||geom_pair(m);}
constexpr unsigned PATTERNS=256;
// var=0 WK, 1 bishop, 2 knight. Return false if a code does not apply.
inline bool geom_mask(unsigned code,const Geo&g,int var,U&out){
 const auto&t=BB();const auto&z=patterns();int a[7]={g.p,g.p&7,g.k,g.w,g.b,g.n,g.p-8};int x=var+3;bool inv=code&1;U m=0;unsigned c=code>>1;
 if(c<42){int h=c/6,r=c%6+1;if(h==x)return false;m=z.ball[a[h]][r];}
 else if(c<56){int h=(c-42)/2,kind=(c-42)%2;if(h==x)return false;if(kind==0)m=t.knight[a[h]];else {U occ=0;for(int i=0;i<7;i++)if(i!=x&&(i==0||i==2||i>=3&&i<=5))occ|=bit(a[i]);m=t.bishop_attacks(a[h],occ);}}
 else if(c<76){if(var!=0)return false;U b=z.ball[g.b][1],n=z.ball[g.n][1],b2=z.ball[g.b][2],n2=z.ball[g.n][2],p=z.ball[g.p][1],q=z.ball[g.p&7][1],r=z.race[((g.p>>3)-1)*4+(g.p&3)][g.k],k=z.ball[g.k][2];switch(c-56){
 case 0:m=b|n;break;case 1:m=b&n;break;case 2:m=b2|n2;break;case 3:m=b2&n2;break;case 4:m=p|q;break;case 5:m=p|b|n;break;case 6:m=q|b|n;break;case 7:m=r;break;case 8:m=r|b;break;case 9:m=r|n;break;case 10:m=r|b|n;break;case 11:m=r&~k;break;case 12:m=r|b2;break;case 13:m=r|n2;break;case 14:m=r|b2|n2;break;case 15:m=r&(b|n);break;case 16:m=r&(b2|n2);break;case 17:m=b|n|k;break;case 18:m=b2|n2|k;break;default:m=(b|n)&~k;break;}}
 else if(c<90){int h=(c-76)/2,kind=(c-76)%2;if(h==x)return false;m=kind?z.file_le[a[h]]:z.rank_le[a[h]];}
 else if(c<104){int h=(c-90)/2,kind=(c-90)%2;if(h==x)return false;m=kind?z.knight3[a[h]]:z.knight2[a[h]];}
 else if(c<116){static constexpr int pairs[12][2]={{4,0},{4,1},{4,2},{4,6},{4,5},{4,3},{5,0},{5,1},{5,2},{3,0},{3,2},{2,0}};int h=pairs[c-104][0],j=pairs[c-104][1];if(h==x||j==x)return false;m=t.between[a[h]][a[j]];}
 else if(c<122){switch(c-116){case 0:m=0x55aa55aa55aa55aaULL;break;case 1:m=0xff818181818181ffULL;break;case 2:m=0x00003c3c3c3c0000ULL;break;case 3:m=0x00000000ffffffffULL;break;case 4:m=0x0f0f0f0f0f0f0f0fULL;break;default:m=0x0101010101010101ULL<<(g.p&7);break;}}
 else if(c<128){if(var!=0)return false;int h=(c-122)/2;int a0=h==0?g.b:h==1?g.n:g.p;U allowed=~(t.king[g.k]|bit(g.k)|t.pawn_att[BLACK][g.p]|bit(g.b)|bit(g.n)|bit(g.p));U target=t.king[a0]&allowed;if((c-122)&1)target|=bit(a0)&allowed;m=target;while(target)m|=t.king[pop_lsb(target)];}
 else return false;
 out=inv?~m:m;return true;
}
inline bool geom_decode(U tag,const Geo&g,int var,U&out){
 if(geom_single(tag))return geom_mask(tag&255,g,var,out);
 if(geom_pair(tag)){U a,b;if(!geom_mask(tag&255,g,var,a)||!geom_mask((tag>>8)&255,g,var,b))return false;out=(tag&(1u<<16))?(a&b):(a|b);return true;}return false;
}
}

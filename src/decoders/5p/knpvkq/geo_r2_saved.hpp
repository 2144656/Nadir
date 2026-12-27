#pragma once
#include "packed.hpp"
#include <array>
#include "certfast.hpp"
namespace knpq {
constexpr unsigned PAIR_BASE=64, CONTOUR_BASE=64+2016, RAW_BASE=CONTOUR_BASE+160*65;
inline unsigned pair_code(unsigned a,unsigned b){return PAIR_BASE+(b*(b-1))/2+a;}
inline const std::array<uint64_t,2016>& pair_masks(){static const auto a=[](){std::array<uint64_t,2016> a{};for(unsigned b=1;b<64;b++)for(unsigned c=0;c<b;c++)a[b*(b-1)/2+c]=bit(b)|bit(c);return a;}();return a;}
struct GeoPlane {
 uint64_t top[64]={};uint16_t pref[64]={};std::vector<uint64_t> groups;std::vector<uint32_t> offsets;std::vector<uint16_t> ids;std::vector<uint64_t> dict;
 unsigned code(int w,int n,int q)const{unsigned g=(w<<6)|n;uint64_t m=bit(n);if(!(top[w]&m))return 65536;unsigned j=pref[w]+popcount64(top[w]&(m-1));m=bit(q);uint64_t x=groups[j];if(!(x&m))return 65536;return ids[offsets[j]+popcount64(x&(m-1))];}
 bool draw(int w,int b,int n,int p,int q)const{unsigned id=code(w,n,q);if(id==65536)return false;if(id<64)return id==unsigned(b);if(id<CONTOUR_BASE)return pair_masks()[id-PAIR_BASE]&bit(b);if(id<RAW_BASE){unsigned x=id-CONTOUR_BASE,e=x%65,h=x/65;int a=h/20,c=h/4%5,d=h%4;const auto&g=BB();bool m=g.chebyshev[b][p+8]>=a&&g.chebyshev[b][w]>=c&&g.chebyshev[b][n]>=d;return m^(e==unsigned(b+1));}return dict[id-RAW_BASE]&bit(b);}
 size_t bytes()const{return 12+sizeof(top)+sizeof(pref)+12*groups.size()+2*ids.size()+8*dict.size();}
 void file(std::fstream&f,bool write){uint32_t sz[]={uint32_t(groups.size()),uint32_t(ids.size()),uint32_t(dict.size())};Packed::io(f,sz,3,write);if(!write){if(sz[0]>4096||sz[1]>262144||sz[2]>65536-RAW_BASE)throw std::runtime_error("geo size");groups.resize(sz[0]);offsets.resize(sz[0]);ids.resize(sz[1]);dict.resize(sz[2]);}Packed::io(f,top,64,write);Packed::io(f,pref,64,write);Packed::io(f,groups.data(),sz[0],write);Packed::io(f,offsets.data(),sz[0],write);Packed::io(f,ids.data(),sz[1],write);Packed::io(f,dict.data(),sz[2],write);}
};
struct GeoPacked{
 Packed anchor;GeoPlane late[8];uint64_t support[20][64]={};
 uint64_t quietN[24][64]={},quietK[24][64]={},checkN[24][64]={};
 void file(const std::string& name,bool write){anchor.file(name+".base",write);std::fstream f(name,std::ios::binary|(write?std::ios::out|std::ios::trunc:std::ios::in));if(!f)throw std::runtime_error("geo open");uint32_t magic=0x33414e4b;Packed::io(f,&magic,1,write);if(magic!=0x33414e4b)throw std::runtime_error("geo magic");Packed::io(f,&support[0][0],20*64,write);Packed::io(f,&quietN[0][0],24*64,write);Packed::io(f,&quietK[0][0],24*64,write);Packed::io(f,&checkN[0][0],24*64,write);for(auto&z:late)z.file(f,write);}
 size_t bytes()const{size_t n=anchor.bytes()+4+sizeof(support)+sizeof(quietN)+sizeof(quietK)+sizeof(checkN);for(auto&z:late)n+=z.bytes();return n;}
 template<class Sub> int black(const Position&s,const Sub&sub)const{if(!(s.sq[3]&4))return black_canonical(s,sub);Position c=s;for(int i=0;i<5;i++)c.sq[i]^=7;return black_canonical(c,sub);}
 template<class Sub> int black_canonical(const Position&s,const Sub&sub)const{int p=s.sq[3];int pi=(p/8-1)*4+(p&3),w=s.sq[0],b=s.sq[1],n=s.sq[2],q=s.sq[4];const auto&a=BB();bool ck=(a.knight[n]|a.pawn_att[WHITE][p])&bit(b);if(!ck&&!(quietN[pi][w]&bit(n)))return 2;if(pi<16){int v=anchor.plane[pi].eval(w,b,n,q);if(v!=2)return v;}else{if(late[pi-16].draw(w,b,n,p,q))return 1;if(ck){int v=anchor.plane[pi].eval(w,b,n,q);if(v!=2)return v;}else if(pi==21&&w==41&&b==57&&n==59&&q==39)return 0;}
 if(!ck)return 2;if(pi<20&&!(support[pi][n]&bit(q)))return 2;return black_upper_fast(s,sub);}
 template<class Sub> int eval(const Position&s,const Sub&sub)const{if(!(s.sq[3]&4))return eval_canonical(s,sub);Position c=s;for(int i=0;i<5;i++)c.sq[i]^=7;return eval_canonical(c,sub);}
 template<class Sub> int eval_canonical(const Position&s,const Sub&sub)const{
  if(!s.white_to_move)return black_canonical(s,sub);
  const auto&a=BB();int w=s.sq[0],b=s.sq[1],n=s.sq[2],p=s.sq[3],q=s.sq[4];int pi=(p/8-1)*4+(p&3);uint64_t occ=bit(w)|bit(b)|bit(n)|bit(p)|bit(q);
  bool any=false;int best=white_boundary(s,sub,&any);if(best==2)return 2;Position c=s;c.white_to_move=false;
  auto emit=[&](int slot,int t){any=true;c.sq[slot]=t;int v=2-black_canonical(c,sub);c.sq[slot]=s.sq[slot];if(v>best)best=v;return best==2;};
  bool aligned=a.is_orth(w,q)||a.is_diag(w,q);uint64_t seg=a.between[w][q];auto allowed=[&](int from){return aligned&&!(seg&(occ^bit(from)))?seg:~0ULL;};
  uint64_t nm=a.knight[n]&~occ&allowed(n),checknm=nm&a.knight[b];any|=nm!=0;nm&=~checknm;checknm&=checkN[pi][q];while(checknm)if(emit(2,pop_lsb(checknm)))return 2;
  if(p<48&&!(occ&bit(p+8))){uint64_t am=allowed(p);if((am&bit(p+8))&&emit(3,p+8))return 2;if(p<16&&!(occ&bit(p+16))&&(am&bit(p+16))&&emit(3,p+16))return 2;}
  nm&=quietN[pi][w];while(nm)if(emit(2,pop_lsb(nm)))return 2;uint64_t km=a.king[w]&~(a.king[b]|occ|a.queen_attacks(q,occ^bit(w)));any|=km!=0;km&=quietK[pi][n];while(km)if(emit(0,pop_lsb(km)))return 2;if(!any)return (aligned&&!(seg&occ))?0:1;return best;
 }
};
}

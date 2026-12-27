#pragma once
#include "geo_r2_saved.hpp"
namespace knpq {
// Two possible orientations: Q rows / B columns, or B rows / Q columns.
// Mask codes 0..63 singleton; 64..2079 pair; 2080..12479 distance contours;
// RAY_BASE: geometric ray masks (transposed only); LOCAL_BASE and TRIPLE_BASE:
// first formation template with 0..3 toggles; SECOND_BASE: second template
// with 0..2 toggles; RECT_RAW: ordinary per-plane dictionary.
constexpr unsigned RAY_BASE=RAW_BASE, LOCAL_BASE=RAY_BASE+128, TRIPLE_BASE=LOCAL_BASE+2081, SECOND_BASE=TRIPLE_BASE+4096, REVERSE_BASE=SECOND_BASE+2081, REVERSE_PAIR=REVERSE_BASE+64, REVERSE_TOGGLE=REVERSE_PAIR+2016, REVERSE_MULTI=REVERSE_TOGGLE+4096, RECT_RAW=REVERSE_MULTI+4096;
inline uint64_t raymask(unsigned k,int w,int n,int p,int b){const auto&g=BB();uint64_t occ=bit(w)|bit(n)|bit(p)|bit(b),m=0;switch(k&15){case 0:m=g.queen_attacks(p+8,occ);break;case 1:m=g.queen_attacks(w,occ);break;case 2:m=g.queen_attacks(n,occ);break;case 3:m=g.queen_attacks(p,occ);break;case 4:m=g.queen_attacks(b,occ);break;case 5:m=g.king[w];break;case 6:m=g.knight[n];break;case 7:m=g.pawn_att[WHITE][p];break;case 8:m=g.king[b];break;case 9:m=g.queen_attacks(p+8,0);break;case 10:m=g.queen_attacks(w,0);break;case 11:m=g.queen_attacks(n,0);break;case 12:m=g.queen_attacks(p,0);break;case 13:m=g.queen_attacks(b,0);break;case 14:m=g.king[p+8];break;case 15:m=g.king[p];break;}return (k&16)?~m:m;}
// King blockers of a fixed queen target. Static white blockers make the
// destination unavailable for every black king position.
inline uint64_t blockade(int w,int n,int p,int q,int t){const auto&g=BB();if(t==q||!(g.is_orth(q,t)||g.is_diag(q,t)))return ~0ULL;uint64_t seg=g.between[q][t];if(seg&(bit(w)|bit(n)|bit(p)))return ~0ULL;return seg|bit(t);}
inline unsigned triple_code(uint64_t m){unsigned a=pop_lsb(m),b=pop_lsb(m),c=pop_lsb(m);return 1048576+c*(c-1)*(c-2)/6+b*(b-1)/2+a;}
inline bool triple_has(unsigned k,unsigned col){unsigned lo=2,hi=64;while(lo+1<hi){unsigned m=(lo+hi)/2;if(m*(m-1)*(m-2)/6<=k)lo=m;else hi=m;}unsigned c=lo;k-=c*(c-1)*(c-2)/6;if(c==col)return true;lo=1;hi=c;while(lo+1<hi){unsigned m=(lo+hi)/2;if(m*(m-1)/2<=k)lo=m;else hi=m;}return col==lo||col==k-lo*(lo-1)/2;}
struct RectPlane{
 uint64_t top[64]={};uint16_t pref[64]={};std::vector<uint8_t> buf;std::vector<uint16_t> offset;std::vector<uint32_t> pages;std::vector<uint64_t> dict,selector;std::vector<uint32_t> delta,recipes;std::vector<uint16_t> prefix,triples;uint32_t count=0;
 static unsigned rd16(const uint8_t*p){return p[0]|unsigned(p[1])<<8;}
 static uint64_t rd64(const uint8_t*p){uint64_t v;memcpy(&v,p,8);return v;}
 static unsigned rd24(const uint8_t*p){return p[0]|unsigned(p[1])<<8|unsigned(p[2])<<16;}
 static unsigned width(unsigned count){return count<=2?1:32-__builtin_clz(count-1);}
 static unsigned label(const uint8_t*t,unsigned k,unsigned j){unsigned x=k*j,sh=x&7;unsigned v=t[x>>3];if(sh+k>8)v|=unsigned(t[(x>>3)+1])<<8;return (v>>sh)&((1u<<k)-1);}
 bool dictionary_has(unsigned i,unsigned col)const{uint64_t m=bit(col);if(selector.empty())return dict[i]&m;unsigned j=i>>6;uint64_t s=selector[j],b=bit(i&63);unsigned k=prefix[j]+popcount64(s&(b-1));if(!(s&b))return dict[i-k]&m;unsigned d=delta[k],e=d>>16;return bool(dict[d&65535]&m)^(e<64?e==col:bool(pair_masks()[e-64]&m));}
 static uint64_t flipmask(unsigned e){return e<64?bit(e):pair_masks()[e-64];}
 uint64_t dictionary_mask(unsigned i)const{if(selector.empty())return dict[i];unsigned j=i>>6;uint64_t s=selector[j],b=bit(i&63);unsigned k=prefix[j]+popcount64(s&(b-1));if(!(s&b))return dict[i-k];unsigned d=delta[k];return dict[d&65535]^flipmask(d>>16);}
 static const uint8_t* skipbase(const uint8_t*t,bool compressed){return t+(compressed?(*t==0?9:*t==1?3:5):8);}
 uint64_t readbase(const uint8_t*t,bool compressed)const{if(!t)return 0;if(!compressed)return rd64(t);unsigned mode=*t++;if(mode==0)return rd64(t);if(mode==1)return dictionary_mask(rd16(t));return dict[rd16(t)]^flipmask(rd16(t+2));}
 bool draw(int w,int b,int n,int p,int q)const{
  uint64_t m=bit(n);if(!(top[w]&m))return false;unsigned j=pref[w]+popcount64(top[w]&(m-1));auto t=buf.data()+pages[j>>6]+offset[j];unsigned mode=*t++,kind=(mode>>4)&7;bool tr=mode&1;int row=tr?b:q,col=tr?q:b;uint64_t r=bit(row);const uint8_t*base=nullptr,*base2=nullptr;bool compressed=mode&128;unsigned id=0;
  if(!kind){uint64_t active=rd64(t);t+=8;if(!(active&r))return false;if(mode&4){base=t;t=skipbase(t,compressed);}if(mode&8){base2=t;t=skipbase(t,compressed);}if(mode&2){uint64_t exc=rd64(t);t+=8;id=rd16(t);t+=2;if(exc&r)id=rd16(t+2*popcount64(exc&(r-1)));}else id=rd16(t+2*popcount64(active&(r-1)));}
  else{unsigned count=*t++,cnt=kind==5?*t++:count;if(mode&4){base=t;t=skipbase(t,compressed);}if(mode&8){base2=t;t=skipbase(t,compressed);}
   if(kind==1||kind==5){unsigned k=0;while(k<count&&t[k]<row)k++;if(k==count||t[k]!=row)return false;t+=count;if(kind==1)id=rd16(t+2*k);else id=rd16(t+2*label(t+2*cnt,width(cnt),k));}
   else if(kind==2){uint64_t active=rd64(t);t+=8;if(!(active&r))return false;unsigned k=popcount64(active&(r-1));id=rd16(t+2*label(t+2*cnt,width(cnt),k));}
   else if(kind==3){unsigned k=label(t+2*cnt,width(cnt+1),row);if(!k)return false;id=rd16(t+2*(k-1));}
   else if(kind==4){bool found=false;for(unsigned k=0;k<cnt;k++,t+=10)if(rd64(t)&r){id=rd16(t+8);found=true;break;}if(!found)return false;}
   else return false;
  }
 if(id<64)return id==unsigned(col);if(id<CONTOUR_BASE)return pair_masks()[id-PAIR_BASE]&bit(col);if(id<RAW_BASE){unsigned x=id-CONTOUR_BASE,e=x%65,h=x/65;const auto&g=BB();bool m=g.chebyshev[col][p+8]>=int(h/20)&&g.chebyshev[col][w]>=int(h/4%5)&&g.chebyshev[col][n]>=int(h%4);return m^(e==unsigned(col+1));}if(id<LOCAL_BASE){if(id>=RAY_BASE+32)return blockade(w,n,p,q,id-RAY_BASE-32)&bit(col);return raymask(id-RAY_BASE,w,n,p,b)&bit(col);}if(id<TRIPLE_BASE){unsigned k=id-LOCAL_BASE;uint64_t diff=k==0?0:k<=64?bit(k-1):pair_masks()[k-65];return (readbase(base,compressed)^diff)&bit(col);}if(id<SECOND_BASE)return bool(readbase(base,compressed)&bit(col))^triple_has(triples[id-TRIPLE_BASE],col);if(id<REVERSE_BASE){unsigned k=id-SECOND_BASE;uint64_t diff=k==0?0:k<=64?bit(k-1):pair_masks()[k-65];return (readbase(base2,compressed)^diff)&bit(col);}if(id<RECT_RAW){uint64_t occ=bit(w)|bit(n)|bit(p)|bit(b);const auto&g=BB();if(id<REVERSE_PAIR)return !(g.queen_attacks(id-REVERSE_BASE,occ)&bit(col));if(id<REVERSE_TOGGLE){auto m=pair_masks()[id-REVERSE_PAIR];int a=pop_lsb(m),c=pop_lsb(m);return !((g.queen_attacks(a,occ)|g.queen_attacks(c,occ))&bit(col));}if(id<REVERSE_MULTI){unsigned k=id-REVERSE_TOGGLE;return (!(g.queen_attacks(k/64,occ)&bit(col)))^(k%64==unsigned(col));}unsigned k=recipes[id-REVERSE_MULTI];uint64_t m=bit(col);for(int i=0;i<4;i++,k>>=6)if(g.queen_attacks(k&63,occ)&m)return false;return true;}return dictionary_has(id-RECT_RAW,col);}
 size_t bytes()const{return 32+4*recipes.size()+sizeof(top)+sizeof(pref)+2*offset.size()+4*pages.size()+buf.size()+8*dict.size()+4*delta.size()+8*selector.size()+2*prefix.size()+2*triples.size();}
 template<class Stream> void file(Stream&f,bool write){if(write)throw std::runtime_error("R5 is generated by convert5.py");uint32_t sz[8];Packed::io(f,sz,8,false);if(sz[0]>4096||sz[1]>1000000||sz[2]>65536-RECT_RAW||sz[3]>4096||sz[4]+sz[5]!=sz[2]||(sz[6]&&sz[6]!=(sz[2]+63)/64)||(!sz[6]&&sz[5])||sz[7]>4096)throw std::runtime_error("R5 size");count=sz[0];offset.resize(sz[0]);pages.resize((sz[0]+63)/64);buf.resize(sz[1]);dict.resize(sz[4]);delta.resize(sz[5]);selector.resize(sz[6]);prefix.resize(sz[6]);triples.resize(sz[3]);recipes.resize(sz[7]);Packed::io(f,top,64,false);Packed::io(f,pref,64,false);Packed::io(f,pages.data(),pages.size(),false);Packed::io(f,offset.data(),offset.size(),false);Packed::io(f,buf.data(),buf.size(),false);Packed::io(f,dict.data(),dict.size(),false);Packed::io(f,delta.data(),delta.size(),false);Packed::io(f,selector.data(),selector.size(),false);Packed::io(f,prefix.data(),prefix.size(),false);Packed::io(f,triples.data(),triples.size(),false);Packed::io(f,recipes.data(),recipes.size(),false);}
};
struct RectPacked{
 Packed anchor;RectPlane late[8];uint64_t support[20][64]={};
 uint64_t quietN[24][64]={},quietK[24][64]={},checkN[24][64]={};
 template<class Stream> void stream_io(Stream&f,bool write){uint32_t magic=0x3c414e4b;Packed::io(f,&magic,1,write);if(magic!=0x3c414e4b)throw std::runtime_error("rect magic");Packed::io(f,&support[0][0],20*64,write);Packed::io(f,&quietN[0][0],24*64,write);Packed::io(f,&quietK[0][0],24*64,write);Packed::io(f,&checkN[0][0],24*64,write);for(auto&z:late)z.file(f,write);}
 void file(const std::string& name,bool write){anchor.file(name+".base",write);std::fstream f(name,std::ios::binary|(write?std::ios::out|std::ios::trunc:std::ios::in));if(!f)throw std::runtime_error("rect open");stream_io(f,write);}
 void load_mem(const uint8_t* base_p,size_t base_n,const uint8_t* main_p,size_t main_n){anchor.load_mem(base_p,base_n);Packed::MemBuf mb(main_p,main_n);std::istream in(&mb);stream_io(in,false);}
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

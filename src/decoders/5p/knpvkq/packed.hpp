#pragma once
#include "cert.hpp"
#include <fstream>
#include <istream>
#include <streambuf>
#include <type_traits>
#include <vector>
#include <stdexcept>
#include <string>
namespace knpq {
struct Row {uint64_t d=0,l=0;bool operator==(const Row&b)const{return d==b.d&&l==b.l;}};
struct Group {uint64_t bits;uint32_t offset;};
struct Plane {uint32_t axis=0;uint64_t top[64]={};uint16_t pref[64]={};std::vector<uint64_t> groups;std::vector<uint32_t> offsets;std::vector<uint16_t> ids;std::vector<Row> dict;
 int eval(int w,int b,int n,int q)const{int c[]={w,b,n,q};std::swap(c[axis],c[3]);unsigned ix=(c[0]<<12)|(c[1]<<6)|c[2],g=ix>>6,h=g>>6;uint64_t m=bit(g&63);if(!(top[h]&m))return 2;unsigned j=pref[h]+popcount64(top[h]&(m-1));m=bit(ix&63);uint64_t x=groups[j];if(!(x&m))return 2;unsigned id=ids[offsets[j]+popcount64(x&(m-1))];int f=c[3];if(id<128)return ((id&63)==unsigned(f))?(id<64?1:0):2;auto r=dict[id-128];return (r.l&bit(f))?0:(r.d&bit(f))?1:2;}
 size_t bytes()const{return 4+12+sizeof(top)+sizeof(pref)+12*groups.size()+2*ids.size()+16*dict.size();}
};
struct Packed{uint32_t cert=0;Plane plane[24];
 struct MemBuf : std::streambuf {
  MemBuf(const uint8_t* p, size_t n) {
   char* s = const_cast<char*>(reinterpret_cast<const char*>(p));
   setg(s, s, s + n);
  }
 };
 template<class Stream, class T> static void io(Stream&f,T* a,size_t n,bool write){(void)write;if constexpr (std::is_base_of_v<std::ostream, Stream>){if(write){f.write(reinterpret_cast<const char*>(a),n*sizeof(T));if(!f)throw std::runtime_error("packed I/O");return;}}f.read(reinterpret_cast<char*>(a),n*sizeof(T));if(!f)throw std::runtime_error("packed I/O");}
 template<class Stream> void stream_io(Stream&f,bool write){uint32_t magic=0x31514e4b;io(f,&magic,1,write);if(magic!=0x31514e4b)throw std::runtime_error("bad magic");io(f,&cert,1,write);for(auto&p:plane){io(f,&p.axis,1,write);uint32_t sz[]={uint32_t(p.groups.size()),uint32_t(p.ids.size()),uint32_t(p.dict.size())};io(f,sz,3,write);if(!write){if(p.axis>3||sz[0]>4096||sz[1]>262144||sz[2]>65408)throw std::runtime_error("bad size");p.groups.resize(sz[0]);p.offsets.resize(sz[0]);p.ids.resize(sz[1]);p.dict.resize(sz[2]);}io(f,p.top,64,write);io(f,p.pref,64,write);io(f,p.groups.data(),sz[0],write);io(f,p.offsets.data(),sz[0],write);io(f,p.ids.data(),sz[1],write);io(f,p.dict.data(),sz[2],write);}}
 void file(const std::string&name,bool write){std::fstream f(name,std::ios::binary|(write?std::ios::out|std::ios::trunc:std::ios::in));if(!f)throw std::runtime_error("open "+name);stream_io(f,write);}
 void load_mem(const uint8_t* ptr,size_t len){MemBuf mb(ptr,len);std::istream in(&mb);stream_io(in,false);}
 size_t bytes()const{size_t n=8;for(auto&p:plane)n+=p.bytes();return n;}
 template<class Sub> int black(Position s,const Sub&sub)const{int p=s.sq[3];if(p&4){for(int i=0;i<5;i++)s.sq[i]^=7;p^=7;}int pi=(p/8-1)*4+(p&3);int v=plane[pi].eval(s.sq[0],s.sq[1],s.sq[2],s.sq[4]);if(v!=2||!cert)return v;const auto&a=BB();bool ck=(a.knight[s.sq[2]]|a.pawn_att[WHITE][p])&bit(s.sq[1]);if(ck)return black_upper(s,sub);return 2;}
 // Exact quiet move geometry. For N/P, a queen ray can only be opened or
 // closed by occupancy on the strict Q--WK segment. K moves use the ray
 // attack board with WK removed. Conversion moves are handled first.
 template<class Sub> int eval(const Position&s,const Sub&sub)const{
  if(!s.white_to_move)return black(s,sub);
  const auto&a=BB();int w=s.sq[0],b=s.sq[1],n=s.sq[2],p=s.sq[3],q=s.sq[4];
  uint64_t occ=bit(w)|bit(b)|bit(n)|bit(p)|bit(q);
  bool any=false;int best=white_boundary(s,sub,&any);if(best==2)return 2;
  Position c=s;c.white_to_move=false;
  auto emit=[&](int slot,int t){any=true;c.sq[slot]=t;int v=2-black(c,sub);c.sq[slot]=s.sq[slot];if(v>best)best=v;return best==2;};
  bool aligned=a.is_orth(w,q)||a.is_diag(w,q);uint64_t seg=a.between[w][q];
  auto allowed=[&](int from){return aligned&&!(seg&(occ^bit(from)))?seg:~0ULL;};
  uint64_t nm=a.knight[n]&~occ&allowed(n),checknm=nm&a.knight[b];
  while(checknm){int t=pop_lsb(checknm);nm^=bit(t);if(emit(2,t))return 2;}
  if(p<48&&!(occ&bit(p+8))){uint64_t am=allowed(p);if((am&bit(p+8))&&emit(3,p+8))return 2;if(p<16&&!(occ&bit(p+16))&&(am&bit(p+16))&&emit(3,p+16))return 2;}
  while(nm)if(emit(2,pop_lsb(nm)))return 2;
  uint64_t km=a.king[w]&~(a.king[b]|occ|a.queen_attacks(q,occ^bit(w)));
  while(km)if(emit(0,pop_lsb(km)))return 2;
  if(!any)return (aligned&&!(seg&occ))?0:1;
  return best;
 }

};
}

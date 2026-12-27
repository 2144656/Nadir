#pragma once
// Included inside namespace syz::kbpq2, after the R2 raw LZ4 decoder.
// Canonical MSB-first Huffman stream. This is a load-time codec only.
static bool unpack_huffman(const uint8_t* len,const uint8_t* in,size_t bits,std::vector<uint8_t>& out){
 unsigned counts[25]{},first[25]{},start[25]{},next[25]{},syms[256]{};unsigned active=0;
 for(unsigned i=0;i<256;i++){if(len[i]>24)return false;if(len[i]){counts[len[i]]++;active++;}}
 if(!active)return false;unsigned code=0,pos=0;for(unsigned n=1;n<=24;n++){code=(code+counts[n-1])<<1;if(code+counts[n]>(1u<<n))return false;first[n]=code;start[n]=next[n]=pos;pos+=counts[n];}
 for(unsigned i=0;i<256;i++)if(len[i])syms[next[len[i]]++]=i;
 size_t off=0;for(auto& b:out){unsigned x=0;bool ok=false;for(unsigned n=1;n<=24;n++){if(off>=bits)return false;x=(x<<1)|((in[off>>3]>>(7-(off&7)))&1);off++;if(x>=first[n]&&x-first[n]<counts[n]){b=uint8_t(syms[start[n]+x-first[n]]);ok=true;break;}}if(!ok)return false;}return off==bits;
}
// Expand compact rank records into the identical R2 random-access layout.
// The prefix sum is a mathematical consequence of preceding bitmasks.
static bool expand_plane(const uint8_t* src,size_t len,std::vector<uint8_t>& out){
 if(len<72)return false;size_t n[7],a[7],full=72,compact=72;
 for(int j=0;j<7;j++){a[j]=load_u32_le(src+16+4*j);n[j]=load_u32_le(src+44+4*j);bool rank=(j==0||j==1||j==3);if(a[j]!=full||n[j]>8000000||(rank&&n[j]%12))return false;full+=n[j];compact+=rank?n[j]/12*8:n[j];}
 if(compact!=len||full>8000000)return false;out.resize(full);std::memcpy(out.data(),src,72);size_t off=72;
 for(int j=0;j<7;j++){uint8_t* dst=out.data()+a[j];if(j==0||j==1||j==3){unsigned pref=0;for(size_t z=0;z<n[j];z+=12){U mask=load_u64_le(src+off);off+=8;store_u64_le(dst+z,mask);store_u32_le(dst+z+8,pref);pref+=popcount64(mask);}}else{std::memcpy(dst,src+off,n[j]);off+=n[j];}}
 return off==len;
}
static bool expand_container(const uint8_t* file_data,size_t file_size,std::vector<uint8_t>& raw){
 constexpr size_t header=20+256;if(file_size<header||std::memcmp(file_data,"KBPQ0008",8))return false;const auto*p=file_data;size_t r=load_u32_le(p+8),l=load_u32_le(p+12),bits=load_u32_le(p+16);if(r<36||r>8000000||l==0||l>8000000||bits==0||(bits+7)/8!=file_size-header)return false;std::vector<uint8_t> lz(l);if(!unpack_huffman(p+20,p+header,bits,lz))return false;raw.resize(r);return unpack_support(lz.data(),lz.size(),raw.data(),raw.size());
}
// Rectangle sections use a five-byte envelope, 24*64*64 byte counts,
// then parallel little-endian king and queen mask arrays. The two coordinates
// can share a mask only on a compatible cared domain.
static bool init_rect(RectPlane&c,const uint8_t*p,size_t n){
 constexpr size_t F=24*64*64;if(n<5)return false;size_t raw=load_u32_le(p);unsigned codec=p[4];if(raw<F||raw>F+16*65535||codec>1)return false;
 std::vector<uint8_t> tmp;if(codec){tmp.resize(raw);if(!unpack_support(p+5,n-5,tmp.data(),raw))return false;p=tmp.data();}else{if(n!=raw+5)return false;p+=5;}
 c.off.resize(F+1);unsigned nr=0;for(size_t i=0;i<F;i++){if(nr+p[i]>65535)return false;c.off[i]=uint16_t(nr);nr+=p[i];}c.off[F]=uint16_t(nr);if(raw!=F+16*nr)return false;
 c.rect.resize(nr);for(unsigned i=0;i<nr;i++){c.rect[i][0]=load_u64_le(p+F+8*i);c.rect[i][1]=load_u64_le(p+F+8*nr+8*i);if(!c.rect[i][0]||!c.rect[i][1])return false;}return true;
}
static bool init_flags(Core&c,const uint8_t*p,size_t n,unsigned groups){c.flags.resize(8*64*64*groups/8);return unpack_support(p,n,c.flags.data(),c.flags.size());}

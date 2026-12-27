#pragma once
#include "core/bitboards.hpp"
#include "core/registry.hpp"
namespace syz { namespace kbn_net {
using U=uint64_t;
struct Geo {int w,k,b,n,p;};
inline bool cap(const Geo&g, bool win, const DecoderSpec* lower){
 const auto&t=BB();int w=g.w,k=g.k,b=g.b,n=g.n,p=g.p;U pp=bit(p),occ=bit(w)|bit(k)|bit(b)|bit(n)|pp;
 bool kw=(t.king[w]&pp)&&!(t.king[k]&pp),kn=t.knight[n]&pp,bi=t.is_diag(b,p)&&!(t.between[b][p]&occ);
 if(!win)return kw||kn||bi;
 if(!(kw||kn||bi))return false;
 Position s;s.n_pieces=4;s.white_to_move=false;s.piece[0]=6;s.piece[1]=14;s.piece[2]=3;s.piece[3]=2;s.sq[0]=w;s.sq[1]=k;s.sq[2]=b;s.sq[3]=n;
 if(kw){s.sq[0]=p;if(lower->eval(nullptr,&s)==0)return true;s.sq[0]=w;}
 if(kn){s.sq[3]=p;if(lower->eval(nullptr,&s)==0)return true;s.sq[3]=n;}
 if(bi){s.sq[2]=p;if(lower->eval(nullptr,&s)==0)return true;}
 return false;
}
// Sufficient win: every legal black reply is either absent (mate) or leaves a winning capture of BP.
// Reject any legal material-changing reply, even when it might actually be favorable to White.
inline bool net_after(const Geo&g,const DecoderSpec* lower){
 const auto&t=BB();int w=g.w,k=g.k,b=g.b,n=g.n,p=g.p;U wk=bit(w),bk=bit(k),wb=bit(b),wn=bit(n),pp=bit(p),occ=wk|bk|wb|wn|pp;
 U ka=t.king[w],na=t.knight[n],ba=t.bishop_attacks(b,occ^bk),pa=t.pawn_att[BLACK][p];
 U km=t.king[k]&~(ka|wk|pp|na|ba);if(km&(wb|wn))return false;
 // Black pawn captures (including promotions) are legal iff not leaving own king in check.
 {
  U pc=pa&(wb|wn);while(pc){int d=pop_lsb(pc);if(d==b){if(!(na&bk))return false;}else if(!(t.bishop_attacks(b,occ^pp)&bk))return false;}
 }
 bool moved=km!=0;
 // Test pawn moves first (normally the refutation). A rank-two push changes material.
 if(!(na&bk)&&!(occ&bit(p-8))){for(int d=p-8;d>=p-16;d-=8){if(d==p-16&&(p<48||(occ&bit(d))))break;U oc=(occ^pp)|bit(d);if(t.bishop_attacks(b,oc)&bk)continue;if(p<16)return false;moved=true;if(!cap({w,k,b,n,d},true,lower))return false;}}
 while(km){int d=pop_lsb(km);if(!cap({w,d,b,n,p},true,lower))return false;}
 return moved||((na|ba)&bk);
}
inline bool win(const Geo&g,const DecoderSpec* lower){
 const auto&t=BB();int w=g.w,k=g.k,b=g.b,n=g.n,p=g.p;U wk=bit(w),bk=bit(k),wb=bit(b),wn=bit(n),pp=bit(p),occ=wk|bk|wb|wn|pp;
 U pa=t.pawn_att[BLACK][p],ka=t.king[w],na=t.knight[n],ba=t.bishop_attacks(b,occ);
 // Candidate set: every attempted move must attack or block the pawn, or give check.
 // This is a deliberate sufficient subset, not a claim that other moves cannot win.
 U btarget=t.bishop_attacks(p,0),ntarget=t.knight[p],ktarget=t.king[p],stop=bit(p-8);
 U km=ka&~(occ|t.king[k]|pa);if(!((na|ba)&pp))km&=ktarget|stop|t.between[b][p];
 while(km){int d=pop_lsb(km);if(net_after({d,k,b,n,p},lower))return true;}
 U nm=na&~occ;if(!((ka|ba)&pp))nm&=ntarget|stop|t.knight[k]|t.between[b][p];
 while(nm){int d=pop_lsb(nm);if(net_after({w,k,b,d,p},lower))return true;}
 U bm=ba&~occ;if(!((ka|na)&pp))bm&=btarget|stop|t.bishop_attacks(k,0);
 while(bm){int d=pop_lsb(bm);if(net_after({w,k,d,n,p},lower))return true;}
 return false;
}
}}

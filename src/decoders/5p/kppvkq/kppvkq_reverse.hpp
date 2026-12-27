#pragma once
#include "kppvkq_draw.hpp"
#include "kppvkq_under_rules.hpp"
#include "kppvkq_under.hpp"
namespace syz::kppq_r5 {
// All quiet White children, plus flags for immediate captures/promotions.
// The callbacks may terminate early. A true result means some quiet child
// satisfied the predicate. If no legal move exists, report stalemate separately.
template<class Child> inline bool quiet(int w,int k,int a,int b,int q,Child child,bool& any,bool& promo){
 const auto& bb=BB();uint64_t occ=bit(w)|bit(k)|bit(a)|bit(b)|bit(q);
 Position z{};z.n_pieces=5;z.white_to_move=false;z.piece[0]=6;z.piece[1]=14;z.piece[2]=z.piece[3]=1;z.piece[4]=13;z.sq[0]=w;z.sq[1]=k;z.sq[2]=a;z.sq[3]=b;z.sq[4]=q;
 any=bool(((bb.king[w]&~bb.king[k])|bb.pawn_att[WHITE][a]|bb.pawn_att[WHITE][b])&bit(q));
 promo=bool((a>=48&&(bb.pawn_att[WHITE][a]&bit(q)))||(b>=48&&(bb.pawn_att[WHITE][b]&bit(q))));
 auto km=bb.king[w]&~(occ|bb.king[k]);
 while(km){int t=pop_lsb(km);if(bb.queen_attacks(t,(occ^bit(w))|bit(t))&bit(q))continue;any=true;z.sq[0]=t;if(child(z))return true;}
 z.sq[0]=w;
 for(int i=2;i<=3;i++){int s=z.sq[i],t=s+8;if(occ&bit(t))continue;
  if(!(bb.queen_attacks(w,(occ^bit(s))|bit(t))&bit(q))){any=true;if(s>=48)promo=true;else{z.sq[i]=t;if(child(z))return true;z.sq[i]=s;}}
  if(s<16&&!(occ&bit(t+8))&&!(bb.queen_attacks(w,(occ^bit(s))|bit(t+8))&bit(q))){any=true;z.sq[i]=t+8;if(child(z))return true;z.sq[i]=s;}
 }
 return false;
}

// A known Black nonwin predecessor makes every legal Black child a White
// nonloss. Reverse queen rays and reverse king steps enumerate such witnesses.
// Mask returns a conservative list of possible retained queen anchors in the
// same row, in the original orientation. Each candidate is checked exactly.
template<class Anchor,class Mask> inline bool reverse_witness(int w,int k,int a,int b,int q,Anchor anchor,Mask mask,bool king=true){
 const auto& bb=BB();uint64_t base=bit(w)|bit(k)|bit(a)|bit(b),occ=base|bit(q);
 Position z{};z.n_pieces=5;z.white_to_move=false;z.piece[0]=6;z.piece[1]=14;z.piece[2]=z.piece[3]=1;z.piece[4]=13;z.sq[0]=w;z.sq[1]=k;z.sq[2]=a;z.sq[3]=b;z.sq[4]=q;
 auto aa=bb.pawn_att[WHITE][a],ba=bb.pawn_att[WHITE][b];
 // In a legal WTM child the Black king is not in check. Hence a reverse
 // queen move with legal source square is also a legal forward quiet move.
 auto qm=bb.queen_attacks(q,base)&~(base|bb.queen_attacks(w,base))&mask(z);
 while(qm){z.sq[4]=pop_lsb(qm);if(anchor(z))return true;}
 if(!king)return false;
 z.sq[4]=q;
 auto km=bb.king[k]&~(occ|bb.king[w]|(aa&ba));
 while(km){int t=pop_lsb(km);if(bb.queen_attacks(w,(occ^bit(k))|bit(t))&bit(q))continue;z.sq[1]=t;if(anchor(z))return true;}
 return false;
}


// Exact maximum over the existing queen/knight/capture promotion certificates.
// The 1001 frontier exceptions are handled separately: each is at least a
// draw for White, but for a White nonwin proof we conservatively reject it.
inline uint8_t promotion_bound(int w,int k,int a,int b,int q,const kppq_r2::CheckProviders& d,const EndgameRegistry::Entry& queen,const kppq_r2::UnderProviders& under){
 if(a<48&&b<48)return 0;
 const auto& bb=BB();uint64_t occ=bit(w)|bit(k)|bit(a)|bit(b)|bit(q);
 Position p{};p.n_pieces=5;p.white_to_move=true;p.piece[0]=6;p.piece[1]=14;p.piece[2]=p.piece[3]=1;p.piece[4]=13;p.sq[0]=w;p.sq[1]=k;p.sq[2]=a;p.sq[3]=b;p.sq[4]=q;
 uint8_t best=kppq_r2::under_bound(p,0,under);if(best==2)return best;
 for(int s:{a,b})if(s>=48){int t=s+8,other=s==a?b:a;
  Position z{};z.n_pieces=4;z.white_to_move=false;z.sq[0]=w;z.sq[1]=k;z.sq[2]=q;z.sq[3]=other;z.piece[0]=6;z.piece[1]=14;z.piece[2]=5;z.piece[3]=1;
  if(bb.pawn_att[WHITE][s]&bit(q)){best=std::max(best,uint8_t(2-EndgameRegistry::eval_direct(*d.promo,z)));if(best==2)return best;}
  if((occ&bit(t))||(bb.queen_attacks(w,(occ^bit(s))|bit(t))&bit(q)))continue;
  z.n_pieces=5;z.sq[2]=t;z.sq[4]=q;z.piece[4]=13;
  best=std::max(best,uint8_t(2-EndgameRegistry::eval_direct(queen,z)));if(best==2)return best;
 }
 return best;
}
inline bool under_exception(unsigned pair,unsigned w,unsigned k,unsigned q){
 using namespace syz::kppvkq_detail::data::under;
 return std::binary_search(keys+offsets[pair],keys+offsets[pair+1],(w*64+k)*64+q);
}

template<class Anchor,class Predecessor,class Promote> inline bool reply(int w,int k,int a,int b,int q,const kppq_r2::CheckProviders& d,const EndgameRegistry::Entry& queen,Anchor anchor,Predecessor predecessor,Promote promote){
 if(kppq_r3::white_nonloss(w,k,a,b,q,d,queen))return true;
 bool any,promo;if(quiet(w,k,a,b,q,anchor,any,promo))return true;
 auto occ=bit(w)|bit(k)|bit(a)|bit(b)|bit(q);return (!any&&!(BB().queen_attacks(w,occ)&bit(q)))||predecessor(w,k,a,b,q)|| (promo&&promote(w,k,a,b,q,false));
}
// Lower bound: no White winning immediate capture, no promotion, and no
// White quiet move giving Black a LOSS. Loss predicate is exact even when
// draws are omitted. This also covers White stalemate and checkmate.
template<class Nonloss,class Promote> inline bool black_safe(int w,int k,int a,int b,int q,const kppq_r2::CheckProviders& d,Nonloss nonloss,Promote promote){
 if(d.capture_queen(w,k,a,b,q)==2)return false;
 bool any,promo;bool bad=quiet(w,k,a,b,q,[&](const Position& z){return !nonloss(z);},any,promo);
 return !bad&&(!promo||!promote(w,k,a,b,q,true));
}
// Upper bound uses one retained anchor per quiet Black reply. Lower bound is
// a drawing capture or a quiet move for which White cannot force a win.
// Anchor is a conservative Black nonwin test; nonloss is exact for Black.
template<class Anchor,class Nonloss,class Predecessor,class Promote> inline bool anchor_draw(const Position& p,const kppq_r2::CheckProviders& d,const EndgameRegistry::Entry& queen,Anchor anchor,Nonloss nonloss,Predecessor predecessor,Promote promote,bool allow_no_capture=true){
 auto cap=kppq_r3::capture_bound(p,d);if(cap==2||(!cap&&!allow_no_capture))return false;
 const auto& bb=BB();int w=p.sq[0],k=p.sq[1],a=p.sq[2],b=p.sq[3],q=p.sq[4];
 uint64_t pa=bb.pawn_att[WHITE][a]|bb.pawn_att[WHITE][b],occ=bit(w)|bit(k)|bit(a)|bit(b)|bit(q);
 auto km=bb.king[k]&~(occ|bb.king[w]|pa),qm=(pa&bit(k))?0:bb.queen_attacks(q,occ)&~occ;
 auto checks=qm&bb.queen_attacks(w,occ^bit(q));
 auto cs0=checks,ks0=km,qs0=qm&~checks;
 while(checks){int x=pop_lsb(checks);qm&=~bit(x);if(!reply(w,k,a,b,x,d,queen,anchor,predecessor,promote))return false;}
 while(km){int x=pop_lsb(km);if(!reply(w,x,a,b,q,d,queen,anchor,predecessor,promote))return false;}
 while(qm){int x=pop_lsb(qm);if(!reply(w,k,a,b,x,d,queen,anchor,predecessor,promote))return false;}
 // Only after the White upper-bound proof succeeds, seek the lower bound.
 if(cap==0){bool safe=false;auto cs=cs0,ks=ks0,qs=qs0;
  while(cs&&!safe){int x=pop_lsb(cs);safe=black_safe(w,k,a,b,x,d,nonloss,promote);}
  while(ks&&!safe){int x=pop_lsb(ks);safe=black_safe(w,x,a,b,q,d,nonloss,promote);}
  while(qs&&!safe){int x=pop_lsb(qs);safe=black_safe(w,k,a,b,x,d,nonloss,promote);}
  if(!safe)return false;
 }
 return true;
}
}

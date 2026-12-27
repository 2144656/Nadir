#pragma once
#include "core/lookahead.hpp"
namespace syz { namespace kbpkn_detail {
using U=uint64_t;
// Exact WTM material-transition win, with a geometry gate. Black has no
// sliders, so a nonking capture of its knight always removes the check.
inline U white_capture_targets(const Position&p){const auto&bb=BB();int w=p.sq[0],k=p.sq[1],b=p.sq[2],s=p.sq[3],n=p.sq[4];U occ=bit(w)|bit(k)|bit(b)|bit(s)|bit(n);return (bb.king[w]&~bb.king[k])|bb.bishop_attacks(b,occ)|bb.pawn_att[WHITE][s];}
inline bool exit_gate(const Position&p){int w=p.sq[0],k=p.sq[1],b=p.sq[2],s=p.sq[3],n=p.sq[4];if(s>=48&&s+8!=w&&s+8!=k&&s+8!=b&&s+8!=n&&!(BB().knight[n]&bit(w)))return true;return white_capture_targets(p)&bit(n);}
template<class Lower> bool exit_win(const Position&p,Lower&&lower){if(!exit_gate(p))return false;const auto&bb=BB();int w=p.sq[0],k=p.sq[1],b=p.sq[2],s=p.sq[3],n=p.sq[4];U occ=bit(w)|bit(k)|bit(b)|bit(s)|bit(n);Position q=p;q.white_to_move=false;q.n_pieces=4;
 if(bb.king[w]&~bb.king[k]&bit(n)){q.sq[0]=n;if(lower(q)==WDL_LOSS)return true;q.sq[0]=w;}
 if(bb.bishop_attacks(b,occ)&bit(n)){q.sq[2]=n;if(lower(q)==WDL_LOSS)return true;q.sq[2]=b;}
 auto promote=[&](Position a,int dest){a.sq[3]=dest;for(auto pt:{PT_QUEEN,PT_ROOK,PT_BISHOP,PT_KNIGHT}){Position z=a;z.piece[3]=make_piece(WHITE,pt);normalize_piece_order(z);if(lower(z)==WDL_LOSS)return true;}return false;};
 if(bb.pawn_att[WHITE][s]&bit(n)){if(s>=48){if(promote(q,n))return true;}else{q.sq[3]=n;if(lower(q)==WDL_LOSS)return true;q.sq[3]=s;}}
 if(s>=48&&!(occ&bit(s+8))&&!(bb.knight[n]&bit(w))){q=p;q.white_to_move=false;if(promote(q,s+8))return true;}
 return false;
}
struct BlackMoves{U knight,king;bool captures;};
inline BlackMoves black_moves(const Position&p){const auto&bb=BB();int w=p.sq[0],k=p.sq[1],b=p.sq[2],s=p.sq[3],n=p.sq[4];U occ=bit(w)|bit(k)|bit(b)|bit(s)|bit(n),base=bb.king[w]|bb.pawn_att[WHITE][s];U q=bb.knight[n]&~occ;if(base&bit(k))q=0;else if(bb.is_diag(b,k)&&!(bb.between[b][k]&(bit(w)|bit(s))))q&=bb.between[b][k];U z=bb.king[k]&~(occ|base|bb.bishop_attacks(b,occ^bit(k)));return {q,z,bool((bb.king[k]|bb.knight[n])&(bit(b)|bit(s)))};}
// Necessary support for the universal promotion/capture net. For any
// quiet knight escape, direct capture or unobstructed promotion must be
// geometrically possible. Check the whole knight-move class together.
inline bool net_gate(const Position&p,BlackMoves m){const auto&bb=BB();int w=p.sq[0],k=p.sq[1],b=p.sq[2],s=p.sq[3],n=p.sq[4];U occ=bit(w)|bit(k)|bit(b)|bit(s)|bit(n);U attack=(bb.king[w]&~bb.king[k])|bb.bishop_attacks(b,occ^bit(n))|bb.pawn_att[WHITE][s];U promo=0;if(s>=48&&s+8!=w&&s+8!=k&&s+8!=b)promo=~(bit(s+8)|bb.knight[w]);if(m.knight&~(attack|promo))return false;
 if(m.king){U z=m.king;Position a=p;while(z){a.sq[1]=pop_lsb(z);if(!exit_gate(a))return false;}}
 return true;
}
template<class Lower,class Exit> bool net(const Position&p,Lower&&lower,Exit&&exit){auto m=black_moves(p);if(!net_gate(p,m))return false;int caps=0;if(m.captures&&!for_each_legal_move(p,[&](const MoveInfo&mi){if(!mi.is_capture)return true;++caps;return lower(mi.child)==WDL_WIN;}))return false;Position q=p;q.white_to_move=true;while(m.knight){q.sq[4]=pop_lsb(m.knight);if(!exit(q))return false;}q.sq[4]=p.sq[4];bool any=m.king||caps||black_moves(p).knight;while(m.king){q.sq[1]=pop_lsb(m.king);if(!exit(q))return false;}return any||BB().in_check(p,BLACK);}
}}

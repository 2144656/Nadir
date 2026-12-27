// KRPvKN, one-sided exact WDL with geometric AND/OR nonwin certificates.
#include "../../../core/registry.hpp"
#include "../../../core/row_codec.hpp"
#include "../../../core/lookahead.hpp"
#include "krpvkn_data.hpp"
#include "geometry.hpp"
#include "relative.hpp"
#include <algorithm>
namespace syz { namespace krpvkn_detail {
using namespace krpvkn_data;
using U=uint64_t;
static inline unsigned frame(int p,int k,int n){return ((((p/8)-1)*4+(p&7))*64+k)*64+n;}
static inline unsigned frame(const Position&p){return frame(p.sq[3],p.sq[1],p.sq[4]);}
static inline unsigned count_before(const U* bits,const uint32_t* prefix,unsigned i){return prefix[i>>6]+popcount64(bits[i>>6]&(bit(i&63)-1));}
static inline bool has(const U* bits,unsigned i){return (bits[i>>6]&bit(i&63))!=0;}
static inline U raw_residual(unsigned f,int w){
 const int64_t i=SparsePresence64{frame_bits,frame_prefix,98304}.rank_of(f);if(i<0)return 0;
 const U m=frame_rows[i],b=bit(w);if(!(m&b))return 0;
 const unsigned j=frame_base[i]+popcount64(m&(b-1));
 const unsigned c=count_before(common_bits,common_prefix,j);
 if(has(common_bits,j))return dict[common_code[c]];
 const unsigned r=count_before(rare_bits,rare_prefix,j);
 if(has(rare_bits,j))return rare_mask[r];
 return dict[common_count+mid_code[j-c-r]];
}
static inline bool contains(unsigned f,int w,int r){U x=raw_residual(f,w);if(!x)return false;int i=f>>12,p=8+8*(i/4)+i%4,k=(f>>6)&63,n=f&63;if((x&geo::marker)==geo::marker)return (geo::mask(x&65535,p,k,n,w)&bit(r))!=0;return (x&bit(relative::square(relative::make(relative_mode,p,k,n,w),r)))!=0;}
static inline bool support(const Position&p,int level){
 const unsigned f=frame(p);const int w=p.sq[0];
 if(level==1){if constexpr(mode<1)return false;else{const auto i=SparsePresence64{gate1_bits,gate1_prefix,98304}.rank_of(f);return i>=0&&(gate1_dict[gate1_code[i]]&bit(w));}}
 if(level==2){if constexpr(mode<2)return false;else{const auto i=SparsePresence64{gate2_bits,gate2_prefix,98304}.rank_of(f);return i>=0&&(gate2_dict[gate2_code[i]]&bit(w));}}
 if constexpr(mode<3)return false;else{const auto i=SparsePresence64{gate3_bits,gate3_prefix,98304}.rank_of(f);return i>=0&&(gate3_dict[gate3_code[i]]&bit(w))&&(gate3_rook_dict[gate3_rook_code[i]]&bit(p.sq[2]));}
}
static inline bool edge(int s){return (s&7)==0||(s&7)==7||s<8||s>=56;}
static inline bool white_loss(const Position&p){const int w=p.sq[0];if(!edge(w)||!(BB().knight[p.sq[4]]&bit(w)))return false;const unsigned x=((((((p.sq[3]/8-1)*4+(p.sq[3]&7))*64+w)*64+p.sq[2])*64+p.sq[1])*64+p.sq[4]);return std::binary_search(loss,loss+loss_count,x);}
struct Moves{U king,knight;bool check;};
// Exact black legal destination masks: transparent moving king, rook-ray
// interposition/capture restriction for knight, and pawn-check capture veto.
static inline Moves black_moves(const Position&p){const auto&b=BB();int w=p.sq[0],k=p.sq[1],r=p.sq[2],s=p.sq[3],n=p.sq[4];U occ=bit(w)|bit(k)|bit(r)|bit(s)|bit(n),pa=b.pawn_att[WHITE][s];U kings=b.king[k]&~(b.king[w]|pa|b.rook_attacks(r,occ^bit(k))|bit(w)|bit(n));U knights=b.knight[n]&~(bit(w)|bit(k));if(b.is_orth(k,r)&&!(b.between[k][r]&(occ^bit(n))))knights&=b.between[k][r]|bit(r);if(pa&bit(k))knights&=bit(s);return {kings,knights,bool((pa|b.rook_attacks(r,occ))&bit(k))};}
static inline Position capture(const Position&p,int slot,int target){Position c=p;c.white_to_move=true;c.sq[slot]=target;int i=target==p.sq[2]?2:3;for(;i<4;++i){c.sq[i]=c.sq[i+1];c.piece[i]=c.piece[i+1];}c.n_pieces=4;return c;}
// The only attack on WK in a legal KRPvKN position is by the knight.
// Thus a rook/pawn move during check must capture N, whereas the king
// uses its ordinary safe destination set. Generate forcing pawn moves first.
template<class F> static inline bool white_moves(const Position&p,const F&f){
 const auto&b=BB();int w=p.sq[0],k=p.sq[1],r=p.sq[2],s=p.sq[3],n=p.sq[4];U occ=bit(w)|bit(k)|bit(r)|bit(s)|bit(n);bool checked=b.knight[n]&bit(w);Position q=p;q.white_to_move=false;q.ep_sq=NO_EP;
 auto emit=[&](int slot,int to,bool cap,bool promo){MoveInfo m{};m.child=q;m.child.sq[slot]=to;m.is_capture=cap;m.is_promotion=promo;if(cap){m.child.n_pieces=4;m.child.sq[4]=NO_SQUARE;m.child.piece[4]=0;}if(promo){for(PieceType pt:{PT_QUEEN,PT_ROOK,PT_BISHOP,PT_KNIGHT}){Position c=m.child;m.child.piece[3]=make_piece(WHITE,pt);normalize_piece_order(m.child);if(!f(m))return false;m.child=c;}return true;}return f(m);};
 if(!checked&&!(occ&bit(s+8))){if(!emit(3,s+8,false,s>=48))return false;if(s<16&&!(occ&bit(s+16))&&!emit(3,s+16,false,false))return false;}
 if((b.pawn_att[WHITE][s]&bit(n))&&!emit(3,n,true,s>=48))return false;
 U a=b.rook_attacks(r,occ)&~(bit(w)|bit(s)|bit(k));if(checked)a&=bit(n);while(a){int t=pop_lsb(a);if(!emit(2,t,t==n,false))return false;}
 a=b.king[w]&~(b.king[k]|b.knight[n]|bit(k)|bit(r)|bit(s));while(a){int t=pop_lsb(a);if(!emit(0,t,t==n,false))return false;}return true;
}
// For each legal nonboundary White move there must be a pseudoattack on R/P
// by the stationary Black king or knight. Compute all such failures in bulk.
static inline bool capture_gate(const Position&p){const auto&b=BB();int w=p.sq[0],k=p.sq[1],r=p.sq[2],s=p.sq[3],n=p.sq[4];U threats=b.king[k]|b.knight[n];bool pr=threats&bit(s),rr=threats&bit(r);U occ=bit(w)|bit(k)|bit(r)|bit(s)|bit(n);
 if(!pr&&!rr&&(b.king[w]&~(threats|bit(k)|bit(r)|bit(s)|bit(n))))return false;
 if(b.knight[n]&bit(w))return true;
 if(!pr&&(b.rook_attacks(r,occ)&~(bit(w)|bit(k)|bit(s)|bit(n)|threats)))return false;
 if(!rr&&s<48&&!(occ&bit(s+8))){if(!(threats&bit(s+8)))return false;if(s<16&&!(occ&bit(s+16))&&!(threats&bit(s+16)))return false;}return true;}
struct Game{
 const EndgameRegistry&reg;
 uint8_t lower(const Position&p) const{return reg.eval_subposition(p);}
 // White universal, Black existential. Black may terminate at a safe capture.
 bool boundary_nonloss(const Position&p)const{int r=p.sq[2],s=p.sq[3],n=p.sq[4],k=p.sq[1];const auto&b=BB();const U targets=bit(r)|bit(s);if(!((b.knight[n]|b.king[k])&targets))return false;auto m=black_moves(p);U a=m.king&targets;while(a)if(lower(capture(p,1,pop_lsb(a)))<=WDL_DRAW)return true;a=m.knight&targets;while(a)if(lower(capture(p,4,pop_lsb(a)))<=WDL_DRAW)return true;return false;}
 bool base(const Position&p)const{return white_moves(p,[&](const MoveInfo&m){return (m.is_capture||m.is_promotion)?lower(m.child)>=WDL_DRAW:boundary_nonloss(m.child);});}
 bool deep(const Position&p)const{return white_moves(p,[&](const MoveInfo&m){if(m.is_capture||m.is_promotion)return lower(m.child)>=WDL_DRAW;const Position&c=m.child;if(boundary_nonloss(c))return true;auto moves=black_moves(c);if(!(moves.king|moves.knight))return !moves.check;U a=moves.knight&BB().knight[c.sq[0]]&~(bit(c.sq[2])|bit(c.sq[3]));Position q=c;q.white_to_move=true;while(a){q.sq[4]=pop_lsb(a);if(base(q))return true;}return false;});}
 bool broad(const Position&p)const{return white_moves(p,[&](const MoveInfo&m){if(m.is_capture||m.is_promotion)return lower(m.child)>=WDL_DRAW;const Position&c=m.child;if(boundary_nonloss(c))return true;auto moves=black_moves(c);if(!(moves.king|moves.knight))return !moves.check;const auto&b=BB();const U targets=bit(c.sq[2])|bit(c.sq[3]);Position q=c;q.white_to_move=true;U a=moves.knight&~targets;while(a){q.sq[4]=pop_lsb(a);if(((b.knight[q.sq[4]]&(targets|bit(q.sq[0])))||(b.king[q.sq[1]]&targets))&&base(q))return true;}q.sq[4]=c.sq[4];a=moves.king&~targets;while(a){q.sq[1]=pop_lsb(a);if(((b.knight[q.sq[4]]&(targets|bit(q.sq[0])))||(b.king[q.sq[1]]&targets))&&base(q))return true;}return false;});}
 bool cert(const Position&p)const{if constexpr(mode>=1){if(capture_gate(p)&&base(p))return true;}if constexpr(mode>=2){if(support(p,2)&&deep(p))return true;}if constexpr(mode>=3){if(support(p,3)&&broad(p))return true;}return false;}
 // Acyclic two-ply closure: same-class replies may query only the retained
 // geometric masks and the earlier finite capture/knight-check certificates.
 bool anchor_support(const Position&p)const{const unsigned f=frame(p);const auto i=SparsePresence64{anchor_bits,anchor_prefix,98304}.rank_of(f);return i>=0&&(anchor_dict[anchor_code[i]]&bit(p.sq[0]))&&(anchor_rook_dict[anchor_rook_code[i]]&bit(p.sq[2]));}
 bool anchor(const Position&p)const{
  return white_moves(p,[&](const MoveInfo&m){
   if(m.is_capture||m.is_promotion)return lower(m.child)>=WDL_DRAW;
   const auto&c=m.child;auto moves=black_moves(c);if(!(moves.king|moves.knight))return !moves.check;
   if(boundary_nonloss(c))return true;
   const U targets=bit(c.sq[2])|bit(c.sq[3]);const U ks=moves.king&~targets,ns=moves.knight&~targets;const int w=c.sq[0],r=c.sq[2],s=c.sq[3],k=c.sq[1],n=c.sq[4];
   U a=ks;while(a){int t=pop_lsb(a);if(contains(frame(s,t,n),w,r))return true;}
   a=ns;while(a){int t=pop_lsb(a);if(contains(frame(s,k,t),w,r))return true;}
   Position q=c;q.white_to_move=true;a=ks;while(a){q.sq[1]=pop_lsb(a);if(cert(q))return true;}
   q.sq[1]=k;a=ns;while(a){q.sq[4]=pop_lsb(a);if(cert(q))return true;}
   return false;
  });
 }
 bool nonwin(const Position&p)const{if(cert(p))return true;if constexpr(use_anchor)return anchor_support(p)&&anchor(p);return false;}
 uint8_t white(const Position&p)const{if(white_loss(p))return WDL_LOSS;if(contains(frame(p),p.sq[0],p.sq[2]))return WDL_DRAW;return nonwin(p)?WDL_DRAW:WDL_WIN;}
 uint8_t black(const Position&p)const{
  const int w=p.sq[0],r=p.sq[2],s=p.sq[3],k=p.sq[1],n=p.sq[4];auto moves=black_moves(p);if(!(moves.king|moves.knight))return moves.check?WDL_LOSS:WDL_DRAW;
  const U targets=bit(r)|bit(s);bool draw=false;U a=moves.king&targets;while(a){int v=lower(capture(p,1,pop_lsb(a)));if(v==WDL_LOSS)return WDL_WIN;draw|=v==WDL_DRAW;}a=moves.knight&targets;while(a){int v=lower(capture(p,4,pop_lsb(a)));if(v==WDL_LOSS)return WDL_WIN;draw|=v==WDL_DRAW;}
  U ks=moves.king&~targets,ns=moves.knight&~targets;Position q=p;q.white_to_move=true;
  // All 392 White losses are checked and on the edge. Black king moves
  // cannot give check, so only quiet knight checks can enter this set.
  if(edge(w)){a=ns&BB().knight[w];while(a){q.sq[4]=pop_lsb(a);if(white_loss(q))return WDL_WIN;}}
  if(draw)return WDL_DRAW;
  // First test residual preimages for every legal quiet destination. Only
  // if these fail do we attempt the more expensive exact certificates.
  a=ks;while(a){int t=pop_lsb(a);if(contains(frame(s,t,n),w,r))return WDL_DRAW;}
  a=ns;while(a){int t=pop_lsb(a);if(contains(frame(s,k,t),w,r))return WDL_DRAW;}
  if constexpr(mode>=1){q.sq[4]=n;a=ks;while(a){q.sq[1]=pop_lsb(a);if(nonwin(q))return WDL_DRAW;}q.sq[1]=k;a=ns;while(a){q.sq[4]=pop_lsb(a);if(nonwin(q))return WDL_DRAW;}}
  return WDL_LOSS;
 }
};
static bool init(void**ctx,const char*data_dir,const EndgameRegistry*reg){if(!reg||!krpvkn_data::load_syzbin(data_dir))return false;*ctx=new Game{*reg};return true;}
static size_t ext_bytes(const void*){return krpvkn_data::loaded_bytes();}
static void destroy(void*ctx){delete static_cast<Game*>(ctx);}
static uint8_t eval(const void*ctx,const Position*pos){Position p=*pos;if(p.sq[3]&4)for(int i=0;i<5;++i)p.sq[i]^=7;const auto&g=*static_cast<const Game*>(ctx);return p.white_to_move?g.white(p):g.black(p);}
}}
namespace syz {const DecoderSpec* decoder_krpvkn(){static const DecoderSpec spec{"KRPvKN",WdlMode::UNBOUNDED,krpvkn_detail::init,krpvkn_detail::destroy,krpvkn_detail::eval,krpvkn_detail::ext_bytes};return &spec;}}

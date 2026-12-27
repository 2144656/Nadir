// KQNvKP R2 final: pawn-check rank induction + reverse Bellman elimination.
// Inputs must satisfy SDK local legality. No Fathom/data dependency at runtime.
#include "../../../core/bitboards.hpp"
#include "../../../core/registry.hpp"
#include "../../../core/lookahead.hpp"
#include <algorithm>
#include "../../../core/row_codec.hpp"
#include "kqnvkp_data.hpp"
namespace syz { namespace decoders_5p { namespace kqnvkp_detail {
using namespace kqn_data;
static inline int pawn_index(int p) {return ((p>>3)-1)*4+(p&3);}
static inline int rankbit(uint64_t m,int s){return popcount64(m&(bit(s)-1));}
static inline int windex(int p,int w){int j=pawn_index(p);uint64_t m=wm[j];return (m&bit(w))?wb[j]+rankbit(m,w):-1;}
static inline uint64_t bmask(int i){return bm[bm_id[i]];}
static inline bool mask_test(const uint32_t* rows,const uint16_t* pats,const uint16_t* base,unsigned id,int sq){
    unsigned k=sq>>4;return (pats[base[k]+((rows[id]>>(8*k))&255)]>>(sq&15))&1;
}
static inline uint8_t white_on_fiber(int i,int b,int q,int n) {
    unsigned f=PackedBitArray{fid,10}.get(bb[i]+rankbit(bmask(i),b));
    unsigned end=start[f+1];
    for(unsigned k=start[f];k<end;++k){
        unsigned r=PackedBitArray{rect,19}.get(k);
        if(mask_test(nm_rows,nm_patterns,nm_base,r&1023,n)&&mask_test(qm_rows,qm_patterns,qm_base,r>>10,q)){
            return WDL_DRAW;
        }
    }
    return WDL_WIN;
}
static inline uint8_t white(int p,int w,int b,int q,int n){int i=windex(p,w);return i>=0&&(bmask(i)&bit(b))?white_on_fiber(i,b,q,n):WDL_WIN;}
static bool init(void** ctx,const char*,const EndgameRegistry* reg){
    if(!reg)return false;
    for(const char* m:{"KQNvK","KQvKP","KNvKP","KQNvKQ","KQNvKR","KQNvKB","KQNvKN","KQvKQ","KQvKR","KQvKB","KQvKN","KNvKQ","KNvKR","KNvKB","KNvKN"})if(!reg->has_material(m))return false;
    *ctx=const_cast<EndgameRegistry*>(reg);return true;
}
static uint8_t eval(const void* ctx,const Position* pos);
// Pawn check cannot be interposed. The only evasions are a king move
// or capture of P. Any later pawn check needs a strictly decreasing pawn rank.
static uint8_t checked_white(const EndgameRegistry& reg,int p,int w,int b,int q,int n) {
    int d=w-(p-8);
    if(!(check_bm[2*pawn_index(p)+(d>0)]&bit(b)))return WDL_WIN;
    const auto& t=BB();uint64_t occ=bit(w)|bit(b)|bit(q)|bit(n)|bit(p);
    Position s{};s.n_pieces=5;s.white_to_move=false;
    s.piece[0]=make_piece(WHITE,PT_KING);s.piece[1]=make_piece(BLACK,PT_KING);
    s.piece[2]=make_piece(WHITE,PT_QUEEN);s.piece[3]=make_piece(WHITE,PT_KNIGHT);s.piece[4]=make_piece(BLACK,PT_PAWN);
    s.sq[0]=w;s.sq[1]=b;s.sq[2]=q;s.sq[3]=n;s.sq[4]=p;
    uint8_t best=WDL_LOSS;
    // Capture of checking pawn by Q, N, or a king not adjacent to BK.
    s.n_pieces=4;
    if(!(t.king[b]&bit(p))){s.sq[0]=p;best=2-reg.eval_subposition(s);s.sq[0]=w;if(best==2)return best;}
    if(t.queen_attacks(q,occ)&bit(p)){s.sq[2]=p;best=std::max<uint8_t>(best,2-reg.eval_subposition(s));s.sq[2]=q;if(best==2)return best;}
    if(t.knight[n]&bit(p)){s.sq[3]=p;best=std::max<uint8_t>(best,2-reg.eval_subposition(s));s.sq[3]=n;if(best==2)return best;}
    s.n_pieces=5;
    uint64_t moves=t.king[w]&~(t.king[b]|bit(b)|bit(p)|bit(q)|bit(n)|t.pawn_att[BLACK][p]);
    while(moves){s.sq[0]=pop_lsb(moves);best=std::max<uint8_t>(best,2-eval(&reg,&s));if(best==2)return best;}
    return best;
}
static uint8_t eval(const void* ctx,const Position* pos){
    const auto& reg=*static_cast<const EndgameRegistry*>(ctx);
    const auto& t=BB();int w=pos->sq[0],b=pos->sq[1],q=pos->sq[2],n=pos->sq[3],p=pos->sq[4];
    if(p&4){w^=7;b^=7;q^=7;n^=7;p^=7;}
    if(pos->white_to_move)return (t.pawn_att[BLACK][p]&bit(w))?checked_white(reg,p,w,b,q,n):white(p,w,b,q,n);
    const uint64_t wk=bit(w),bk=bit(b),qq=bit(q),nn=bit(n),pp=bit(p),occ=wk|bk|qq|nn|pp;
    // Exact king attacks after vacating BK. Captured Q/N does not attack its own square.
    uint64_t kings=t.king[b]&~(t.king[w]|wk|pp|t.knight[n]|t.queen_attacks(q,occ^bk));
    uint8_t best=WDL_LOSS;bool moved=false;
    // Only material-changing branches require registry calls; skip generic move generation otherwise.
    if((kings&(qq|nn))||(t.pawn_att[BLACK][p]&(qq|nn))||(p<16 && !(occ&bit(p-8)))){
        for_each_legal_move<false>(*pos,[&](const MoveInfo& m){
            if(m.is_capture||m.is_promotion){moved=true;uint8_t v=2-reg.eval_subposition(m.child);if(v>best)best=v;}
            return best<2;
        });
        if(best==2)return best;
    }
    kings&=~(qq|nn);moved|=kings!=0;
    // Stationary pawn, WK, Q, N: only destinations in the (pawn,WK) BK support need a query.
    int i=windex(p,w);
    if(i>=0){uint64_t targets=kings&bmask(i);while(targets){int d=pop_lsb(targets);uint8_t v=2-white_on_fiber(i,d,q,n);if(v>best)best=v;if(best==2)return best;}}
    // Quiet pawn pushes; neither a knight check nor a queen ray exposed by the move is legal.
    if(p>=16 && !(t.knight[n]&bk) && !(occ&bit(p-8))){
        for(int d=p-8;d>=p-16;d-=8){
            if(d==p-16 && (p<48 || (occ&bit(d))))break;
            uint64_t child=(occ^pp)|bit(d);
            if(t.queen_attacks(q,child)&bk)continue;
            moved=true;uint8_t v=2-((t.pawn_att[BLACK][d]&wk)?checked_white(reg,d,w,b,q,n):white(d,w,b,q,n));if(v>best)best=v;if(best==2)return best;
        }
    }
    if(!moved)return ((t.knight[n]|t.queen_attacks(q,occ))&bk)?WDL_LOSS:WDL_DRAW;
    return best;
}
}} // namespace decoders_5p::kqnvkp_detail
const DecoderSpec* decoder_kqnvkp(){static const DecoderSpec spec={"KQNvKP",WdlMode::UNBOUNDED,decoders_5p::kqnvkp_detail::init,nullptr,decoders_5p::kqnvkp_detail::eval,nullptr};return &spec;}
}

// KRPvKB round 5: conditional boundary pruning and spatial row factoring.
#include "../../../core/registry.hpp"
#include "../../../core/lookahead.hpp"
#include "../../../core/bitboards.hpp"
#include <cstdio>
#include <cstring>
#include "../../../core/table_blob.hpp"
#include <vector>
#include <algorithm>
namespace syz { namespace krpvkb {
using U=uint64_t;
static unsigned u16(const uint8_t* p){return unsigned(p[0])|unsigned(p[1])<<8;}
static uint32_t u32(const uint8_t* p){return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;}
static U u64(const uint8_t* p){return U(u32(p))|(U(u32(p+4))<<32);}
struct Ctx {std::vector<uint8_t> blob;size_t blob_sz=0;const EndgameRegistry* reg;const EndgameRegistry::Entry *rb,*bp,*rp;const uint8_t* sec[6]{};};
static bool init(void** out,const char* data_dir,const EndgameRegistry* reg){
    if(!reg)return false;
    auto* rb=reg->find("KRvKB");auto* bp=reg->find("KBvKP");auto* rp=reg->find("KRPvK");
    if(!rb||!bp||!rp)return false;
    auto* c=new Ctx{}; c->reg=reg; c->rb=rb; c->bp=bp; c->rp=rp;
    if(!load_table_file(data_dir,"KRPvKB.syzbin",c->blob,&c->blob_sz)||c->blob_sz!=1384788){delete c;return false;}
    const auto* h=c->blob.data();
    if(std::memcmp(h,"KRPB8\0\0\0",8)||u32(h+8)!=216363||u32(h+12)!=78916){delete c;return false;}
    const uint32_t sizes[6]={210736,2816,768,2048,16384,1151972};uint32_t off=64;
    for(int i=0;i<6;i++){if(u32(h+16+8*i)!=off||u32(h+20+8*i)!=sizes[i]){delete c;return false;}c->sec[i]=h+off;off+=sizes[i];}
    *out=c;return true;
}
static void destroy(void* c){delete static_cast<Ctx*>(c);}
static size_t ext_bytes(const void* c){return static_cast<const Ctx*>(c)->blob_sz;}
static uint8_t lower(const Ctx& c,const Position& q){
    if(q.n_pieces==4){
        if(q.piece[2]==make_piece(WHITE,PT_ROOK)){
            if(q.piece[3]==make_piece(BLACK,PT_BISHOP))return EndgameRegistry::eval_direct(*c.rb,q);
            if(q.piece[3]==make_piece(WHITE,PT_PAWN))return EndgameRegistry::eval_direct(*c.rp,q);
        }
        if(q.piece[2]==make_piece(WHITE,PT_PAWN)&&q.piece[3]==make_piece(BLACK,PT_BISHOP)){
            Position z=q;z.sq[0]=q.sq[1]^56;z.sq[1]=q.sq[0]^56;z.sq[2]=q.sq[3]^56;z.sq[3]=q.sq[2]^56;
            z.piece[2]=make_piece(WHITE,PT_BISHOP);z.piece[3]=make_piece(BLACK,PT_PAWN);z.white_to_move=!q.white_to_move;
            return EndgameRegistry::eval_direct(*c.bp,z);
        }
    }
    return c.reg->eval_subposition(q);
}
// Empirically exhaustive necessary support for White losses.
static bool mate_support(const Position& s){int w=s.sq[0],p=s.sq[3];return (p&7)==0&&(w&7)==0&&std::abs(w-p)==8;}
#include "cert.hpp"
#include "geometry.hpp"
struct Group{U mask;const uint8_t* len;U cert;U ext;U rook;};
static U rook_gate_geom(unsigned i,unsigned g){const auto& bb=BB();int w=(g>>6)&63,k=g&63,pi=g>>12,p=(pi/4+1)*8+(pi&3);switch(i){case 0:return bb.king[k];case 1:return bb.king[w];case 2:return bb.king[p];case 3:return bb.rook_attacks(p,0);case 4:return bb.rook_attacks(w,0);case 5:return bb.rook_attacks(k,0);case 6:return bb.king[k]|bb.rook_attacks(p,0);case 7:return bb.king[w]|bb.king[p];case 8:return bb.bishop_attacks(w,0);case 9:return bb.bishop_attacks(p,0);case 10:return RANK_1_BB<<(p&56);case 11:return FILE_A_BB<<(p&7);case 12:return RANK_1_BB<<(k&56);case 13:return FILE_A_BB<<(k&7);case 14:return U(0xffffff)<<((p&56)-8);default:return ~U(0);}}
static Group getgroup(const Ctx& c,unsigned group,bool ext_needed=true){
    const uint8_t* block=c.sec[0]+24*(group>>6);U am=u64(block),bk=bit(group&63);if(!(am&bk))return {};
    U bases=u64(block+16);unsigned id=unsigned((bases>>21)&0x1ffff)+popcount64(am&(bk-1));
    const uint8_t* dict=c.sec[0]+36864;const uint8_t* rec=dict+32;
    unsigned x=u16(rec+2*id),code=x>>12,meta;
    if(code<15)meta=u16(dict+2*code);else{U em=u64(block+8);unsigned j=unsigned(bases>>38)+popcount64(em&(bk-1));meta=u16(rec+2*78925+2*j);}
    uint32_t a=(meta<<21)|(unsigned(bases&0x1fffff)+(x&4095));unsigned t=(a>>24)&127,sc=(a>>21)&7;const auto* p=c.sec[5]+(a&0x1fffff);U m=0;
    if(t==63){}
    else if(t>=64)m=bit(t-64);
    else if(t==0){m=u64(p);p+=8;}
    else if(t==8){m=u64(c.sec[1]+8*(*p++));}
    else if(t<8){for(unsigned i=0;i<t;i++)m|=bit(*p++);}
    else {unsigned ranks=*p++;while(ranks){int r=ctz64(ranks);ranks&=ranks-1;m|=U(*p++)<<(8*r);}}
    U cm=0;
    if(sc){
        const auto& bb=BB();int w=(group>>6)&63,pi=group>>12,pawn=(pi/4+1)*8+(pi&3);
        if(sc==1)cm=bb.bishop_attacks(w,0);
        else if(sc==2)cm=bb.bishop_attacks(w,0)|bb.bishop_attacks(pawn,0);
        else if(sc==3)cm=bb.bishop_attacks(w,0)|m;
        else if(sc==4)cm=bb.bishop_attacks(w,0)|bb.bishop_attacks(pawn,0)|m;
        else if(sc==5)cm=m;
        else if(sc==6)cm=~U(0);
        else{
            unsigned v=*p++;
            if(v<64)cm=bit(v);
            else if(v<128)cm=u64(c.sec[1]+8*(256+v-64));
            else if(v==152){unsigned ranks=*p++,files=*p++;while(ranks){int r=ctz64(ranks);ranks&=ranks-1;cm|=U(files)<<(8*r);}}
            else if(v==153){cm=u64(p);p+=8;}
            else if(v==154){unsigned ranks=*p++;while(ranks){int r=ctz64(ranks);ranks&=ranks-1;cm|=U(*p++)<<(8*r);}}
            else {unsigned n;if(v>=163){n=v-162;cm=bb.bishop_attacks(w,0)|m;}else if(v>=145){n=v-144;cm=bb.bishop_attacks(w,0)|bb.bishop_attacks(pawn,0);}else if(v>=137){n=v-136;cm=bb.bishop_attacks(w,0);}else n=v-128;while(n--)cm|=bit(*p++);}
        }
    }
    
    U ex=0,rm=0;
    if(a>>31){unsigned tag=*p++,v=tag&127;
        if(v<64)rm=bit(v);
        else if(v<80){if(ext_needed)rm=rook_gate_geom(v-64,group);}
        else if(v<112)rm=u64(c.sec[1]+8*(320+v-80));
        else if(v<118){unsigned n=v-110;while(n--)rm|=bit(*p++);}
        else if(v==118){unsigned ranks=*p++,files=*p++;while(ranks){int r=ctz64(ranks);ranks&=ranks-1;rm|=U(files)<<(8*r);}}
        else if(v==119){rm=u64(p);p+=8;}
        else {unsigned ranks=*p++;while(ranks){int r=ctz64(ranks);ranks&=ranks-1;rm|=U(*p++)<<(8*r);}}
        if(tag&128){unsigned n=(popcount64(cm)+7)/8;ex=u64(p);p+=n;}else ex=~U(0);
    }return {m,p,cm,ex,rm};
}
static unsigned group(const Position& s);

static bool direct_member(const Ctx& c,const Position& s,Group g);
struct Moves{U king,bishop;};
// Capture-aware legal black move masks. Removing the black king from rook
// blockers is necessary; intersect bishop moves with both check/pin rays.
static Moves black_moves(const Position& s){
    const auto& bb=BB();int w=s.sq[0],k=s.sq[1],r=s.sq[2],p=s.sq[3],b=s.sq[4];
    U W=bit(w),K=bit(k),R=bit(r),P=bit(p),B=bit(b),pa=bb.pawn_att[WHITE][p];
    U km=bb.king[k]&~(W|B|bb.king[w]|pa|bb.rook_attacks(r,W|P|B));
    U bm=bb.bishop_attacks(b,W|K|R|P)&~(W|K);
    if(pa&K)bm&=P;
    if(bb.is_orth(r,k)&&!(bb.between[r][k]&(W|P)))bm&=bb.between[r][k]|R;
    return {km,bm};
}
static int cap_value(const Ctx& c,const Position& s,int mover,int victim){
    Position q=s;q.white_to_move=true;q.sq[mover]=q.sq[victim];
    for(int i=victim;i<4;i++){q.sq[i]=q.sq[i+1];q.piece[i]=q.piece[i+1];}
    q.n_pieces=4;q.sq[4]=NO_SQUARE;q.piece[4]=0;
    return 2-lower(c,q);
}
static bool quiet_reply(const Ctx& c,const Position& s,U bm,U km){
    const auto& bb=BB();int w=s.sq[0],k=s.sq[1],r=s.sq[2],p=s.sq[3],b=s.sq[4];
    U W=bit(w),K=bit(k),R=bit(r),P=bit(p),B=bit(b);
    unsigned g=group(s);Position q=s;q.white_to_move=true;
    auto low=[&](const Position& z){return lower(c,z);};
    Group gr{};if(bm)gr=getgroup(c,g,false);
    // The direct payload is an explicit nonwin subset. It is safe to use
    // it on any child; the offline proof only needs the exact anchor subset.
    U direct=bm&gr.mask;
    while(direct){q.sq[4]=pop_lsb(direct);if(direct_member(c,q,gr))return true;}
    q.sq[4]=b;U ks=km;int kd[8],n=0;
    while(ks){int z=pop_lsb(ks);q.sq[1]=z;Group a=getgroup(c,(g&~63u)+z,false);if((a.mask&B)&&direct_member(c,q,a))return true;if(a.cert&B){kd[n++]=z;}}
    // C0 is independent of the anchor proof and is safe at all ranks.
    q.sq[1]=k;bm&=gr.cert;
    if(!(bb.king[k]&(R|P)))bm&=bb.bishop_attacks(w,K|R|P)|bb.bishop_attacks(r,W|K|P)|bb.bishop_attacks(p,W|K|R);
    while(bm){q.sq[4]=pop_lsb(bm);if(capture_certificate(q,low))return true;}
    q.sq[4]=b;
    for(int i=0;i<n;i++){q.sq[1]=kd[i];if(capture_certificate(q,low))return true;}
    return false;
}
static bool safe_reply(const Ctx& c,const Position& s){
    auto low=[&](const Position& q){return lower(c,q);};
    if(s.n_pieces!=5||piece_type(s.piece[3])!=PT_PAWN)return reply_capture(s,low);
    auto m=black_moves(s);
    if(!(m.king|m.bishop))return !BB().in_check(s,BLACK);
    U caps=bit(s.sq[2])|bit(s.sq[3]);
    if((m.king|m.bishop)&caps){for(int v=2;v<=3;v++){U t=bit(s.sq[v]);if((m.king&t)&&cap_value(c,s,1,v)>=1)return true;if((m.bishop&t)&&cap_value(c,s,4,v)>=1)return true;}}
    return quiet_reply(c,s,m.bishop&~caps,m.king&~caps);
}
static bool deep_certificate(const Ctx& c,const Position& s){
    auto low=[&](const Position& q){return lower(c,q);};
    auto safe=[&](const Position& q){return safe_reply(c,q);};
    const auto& bb=BB();int w=s.sq[0],k=s.sq[1],r=s.sq[2],p=s.sq[3],b=s.sq[4];
    if(p>=48)return for_each_legal_move(s,[&](const MoveInfo& m){return safe(m.child);});
    U W=bit(w),K=bit(k),R=bit(r),P=bit(p),B=bit(b),occ=W|K|R|P|B;
    Position q=s;q.white_to_move=false;
    U rm=bb.rook_attacks(r,W|K|P|B)&~(W|K|P);
    if(bb.is_diag(b,w)&&!(bb.between[b][w]&(K|P)))rm&=bb.between[b][w]|B;
    U km=bb.king[w]&~(K|R|P|bb.king[k]|bb.bishop_attacks(b,K|R|P));
    U pm=bb.pawn_att[WHITE][p]&B;
    if(!(occ&bit(p+8))){pm|=bit(p+8);if(p<16&&!(occ&bit(p+16)))pm|=bit(p+16);}
    if(bb.is_diag(b,w)&&!(bb.between[b][w]&(K|R)))pm&=bb.between[b][w]|B;
    auto moves=[&](int i,U t){while(t){int z=pop_lsb(t);q.sq[i]=z;if(z==b)q.n_pieces=4;if(!safe(q))return false;q.n_pieces=5;}q.sq[i]=s.sq[i];return true;};
    // Captures and checks first: they constrain the defender's reply set.
    if(!moves(0,km&B)||!moves(2,rm&B)||!moves(3,pm&B))return false;
    rm&=~B;km&=~B;pm&=~B;
    U checks=rm&bb.rook_attacks(k,W|P|B);
    if(!moves(2,checks))return false;rm&=~checks;
    U flight=rm&~(bb.king[k]|bb.bishop_attacks(b,W|K|P));
    if(!moves(2,flight))return false;rm&=~flight;
    return moves(0,km)&&moves(3,pm)&&moves(2,rm);
}
static unsigned sumlens(U n){
    U x=n&0x7777777777777777ULL;
    U s=(x&0x0f0f0f0f0f0f0f0fULL)+((x>>4)&0x0f0f0f0f0f0f0f0fULL);
    return unsigned((s*0x0101010101010101ULL)>>56)+popcount64(x&(x>>1)&(x>>2)&0x1111111111111111ULL);
}
static bool member(const Ctx& c,const Position& s,const uint8_t* q,unsigned len){
    if(!len)return false;
    int r=s.sq[2],p=s.sq[3],w=s.sq[0],k=s.sq[1],b=s.sq[4];unsigned a=q[0];
    if(len==1){if(a<96)return (geom(a,p,w,k,b)>>r)&1;if(a<160)return r==int(a-96);return (u64(c.sec[2]+8*(a-160))>>r)&1;}
    if(len==2){
        unsigned code=a*256+q[1];
        if(a<64){unsigned sh=code&63;return unsigned(r)>=sh&&((u64(c.sec[3]+8*(code>>6))>>(r-sh))&1);}
        if(a<128){code-=16384;unsigned f=code&7;int z=r;if(f&1)z^=7;if(f&2)z^=56;if(f&4)z=((z&7)<<3)|(z>>3);return (u64(c.sec[4]+8*(code>>3))>>z)&1;}
        if(a<224)return ((geom(a-128,p,w,k,b)>>r)&1)^(r==q[1]);
        if(a<240){code-=57344;return r==int(code>>6)||r==int(code&63);}
        if(a<248)return (r>>3)==int(a-240)&&((q[1]>>(r&7))&1);
        return (r&7)==int(a-248)&&((q[1]>>(r>>3))&1);
    }
    if(len==7)return (u64(q)>>r)&1; // code 7 represents 8-byte bitboard
    if(a<96){bool v=(geom(a,p,w,k,b)>>r)&1;for(unsigned i=1;i<len;i++)v^=(r==q[i]);return v;}
    if(len==3){if(a==96)return ((q[1]>>(r>>3))&1)&&((q[2]>>(r&7))&1);a-=128;return ((r>>3)==int(a>>3)&&((q[1]>>(r&7))&1))||((r>>3)==int(a&7)&&((q[2]>>(r&7))&1));}
    unsigned rank=1u<<(r>>3);return (q[1]&rank)&&((q[2+popcount64(q[1]&(rank-1))]>>(r&7))&1);
}
static bool direct_member(const Ctx& c,const Position& s,Group g){
    U bitb=bit(s.sq[4]);if(g.mask&bitb){
        unsigned id=popcount64(g.mask&(bitb-1)),j=id&15,n=popcount64(g.mask),block=id>>4;
        const uint8_t* a=g.len;unsigned off=0;
        if((a[0]&15)==8){unsigned count=(a[0]>>4)+1,width=0;while((1u<<width)<count)width++;
            const uint8_t* lens=a+1;const uint8_t* ids=lens+(count+1)/2;unsigned pos=id*width;
            unsigned ci=width?((u16(ids+(pos>>3))>>(pos&7))&((1u<<width)-1)):0;
            U ln=u64(lens);unsigned len=(ln>>(4*ci))&15;unsigned delta=sumlens(ln&((U(1)<<(4*ci))-1));
            return member(c,s,ids+(n*width+7)/8+delta,len);
        }
        for(unsigned i=0;i<block;i++)off+=sumlens(u64(a+8*i));
        U lens=u64(a+8*block);unsigned code=(lens>>(4*j))&15;off+=sumlens(lens&((U(1)<<(4*j))-1));
        if(member(c,s,a+(n+1)/2+off,code))return true;
    }
    return false;
}
static bool nonwin(const Ctx& c,const Position& s,Group g,bool ext=true){
    if(direct_member(c,s,g))return true;
    U bitb=bit(s.sq[4]);if(!(g.cert&bitb))return false;
    auto low=[&](const Position& q){return lower(c,q);};
    if(capture_certificate(s,low))return true;
    return ext&&(g.rook&bit(s.sq[2]))&&((g.ext>>popcount64(g.cert&(bitb-1)))&1)&&deep_certificate(c,s);
}
static unsigned group(const Position& s){int p=s.sq[3];return (((p/8-1)*4+(p&3))*64+s.sq[0])*64+s.sq[1];}
static bool terminal_mate(const Position& s){
    if(!BB().in_check(s,WHITE))return false;
    int n=0;for_each_legal_move(s,[](const MoveInfo&){return false;},&n);return n==0;
}
static bool loss_certificate(const Ctx& c,const Position& s){
    if(!mate_support(s)||!BB().in_check(s,WHITE))return false;
    // Upper bound: every legal evasion permits either an immediate mate
    // or a capture with a winning lower-material child.
    int n=0;bool all=for_each_legal_move(s,[&](const MoveInfo& m){
        if(m.is_capture)return false; // bishop gone, Black cannot win
        bool win=false;
        for_each_legal_move(m.child,[&](const MoveInfo& z){
            if(z.is_capture){
                if(z.child.n_pieces==4 && !m.is_promotion)win=c.reg->eval_subposition(z.child)==WDL_LOSS;
                else win=terminal_mate(z.child);
            }else win=terminal_mate(z.child);
            return !win;
        });
        return win;
    },&n);
    return all;
}
static uint8_t white(const Ctx& c,const Position& s){
    if(!nonwin(c,s,getgroup(c,group(s))))return WDL_WIN;
    return loss_certificate(c,s)?WDL_LOSS:WDL_DRAW;
}
static uint8_t black(const Ctx& c,const Position& s){
    auto m=black_moves(s);if(!(m.king|m.bishop))return BB().in_check(s,BLACK)?WDL_LOSS:WDL_DRAW;
    bool possible_mate=mate_support(s);int best=0;
    for(int v=2;v<=3;v++){
        U t=bit(s.sq[v]);if(m.king&t){best=std::max(best,cap_value(c,s,1,v));if(best==2)return 2;}
        if(m.bishop&t){best=std::max(best,cap_value(c,s,4,v));if(best==2)return 2;}
    }
    if(best==1&&!possible_mate)return 1;
    const U captures=bit(s.sq[2])|bit(s.sq[3]);U bm=m.bishop&~captures,km=m.king&~captures;
    Position child=s;child.white_to_move=true;unsigned g=group(s);Group gr{};if(bm)gr=getgroup(c,g);
    U t=bm&gr.mask;
    while(t){child.sq[4]=pop_lsb(t);if(!direct_member(c,child,gr))continue;best=1;if(!possible_mate)return 1;if(loss_certificate(c,child))return 2;}
    child.sq[4]=s.sq[4];Group kg[8];int kd[8],n=0;t=km;
    while(t){int k=pop_lsb(t);child.sq[1]=k;auto a=getgroup(c,(g&~63u)+k);if(direct_member(c,child,a)){best=1;if(!possible_mate)return 1;if(loss_certificate(c,child))return 2;}kg[n]=a;kd[n++]=k;}
    auto low=[&](const Position& q){return lower(c,q);};
    child.sq[1]=s.sq[1];t=bm&gr.cert;
    while(t){child.sq[4]=pop_lsb(t);if(!capture_certificate(child,low))continue;best=1;if(!possible_mate)return 1;if(loss_certificate(c,child))return 2;}
    child.sq[4]=s.sq[4];U B=bit(s.sq[4]);
    for(int i=0;i<n;i++){if(!(kg[i].cert&B))continue;child.sq[1]=kd[i];if(!capture_certificate(child,low))continue;best=1;if(!possible_mate)return 1;if(loss_certificate(c,child))return 2;}
    // The remaining quiet children need a finite two-ply certificate.
    auto ext_only=[&](const Position& q,Group a){U B=bit(q.sq[4]);return (a.rook&bit(q.sq[2]))&&(a.cert&B)&&((a.ext>>popcount64(a.cert&(B-1)))&1)&&deep_certificate(c,q);};
    child=s;child.white_to_move=true;t=bm&gr.cert;
    while(t){child.sq[4]=pop_lsb(t);if(!ext_only(child,gr))continue;best=1;if(!possible_mate)return 1;if(loss_certificate(c,child))return 2;}
    child.sq[4]=s.sq[4];for(int i=0;i<n;i++){child.sq[1]=kd[i];if(!ext_only(child,kg[i]))continue;best=1;if(!possible_mate)return 1;if(loss_certificate(c,child))return 2;}
    return uint8_t(best);
}
static uint8_t eval(const void* raw,const Position* in){
    const auto& c=*static_cast<const Ctx*>(raw);Position s=*in;
    if(s.sq[3]&4)for(int i=0;i<5;i++)s.sq[i]^=7;
    return s.white_to_move?white(c,s):black(c,s);
}
} const DecoderSpec* decoder_krpvkb(){static const DecoderSpec d={"KRPvKB",WdlMode::UNBOUNDED,krpvkb::init,krpvkb::destroy,krpvkb::eval,krpvkb::ext_bytes};return &d;}}

// Exact symbolic WDL decoder for KRBvKN (unbounded).
#include "../../../core/registry.hpp"
#include "../../../core/bitboards.hpp"
#include "../../../core/canonical.hpp"
#include <algorithm>
#include <cstdint>
namespace syz { namespace {
using U=uint64_t;
struct Context {
    const EndgameRegistry::Entry *rb,*rn,*bn;
    uint8_t t[64], alt[64];
};
static bool init(void** raw,const char*,const EndgameRegistry* reg) {
    if(!reg)return false;
    auto rb=reg->find("KRBvK"),rn=reg->find("KRvKN"),bn=reg->find("KBvKN");
    if(!rb||!rn||!bn)return false;
    auto c=new Context{}; c->rb=rb;c->rn=rn;c->bn=bn;
    auto& s=SYM();
    for(int k=0;k<64;++k){int best=64;for(int t=0;t<8;++t){int z=s.d8[t][k];if(z<best){best=z;c->t[k]=t;c->alt[k]=t;}else if(z==best)c->alt[k]=t;}}
    *raw=c;return true;
}
static void destroy(void*raw){delete static_cast<Context*>(raw);}
struct BlackMoves {U kings, knights; bool check;};
struct Edges {U next;uint8_t base;};
static bool draw_support(const Context&,int k,int r,int b,int n);
struct PathNode {uint32_t key;const PathNode* parent;};
struct Game {
    const Context& ctx;
    const Bitboards& bb;
    int k,r,b;
    U fixed;
    uint8_t black_capture(int w,int n,int target,bool knight) const {
        Position p{};p.n_pieces=4;p.white_to_move=true;p.ep_sq=NO_EP;
        p.sq[0]=w;p.sq[1]=knight?k:target;p.sq[2]=target==r?b:r;p.sq[3]=knight?target:n;
        p.piece[0]=make_piece(WHITE,PT_KING);p.piece[1]=make_piece(BLACK,PT_KING);
        p.piece[2]=make_piece(WHITE,target==r?PT_BISHOP:PT_ROOK);p.piece[3]=make_piece(BLACK,PT_KNIGHT);
        return 2-EndgameRegistry::eval_direct(target==r?*ctx.bn:*ctx.rn,p);
    }
    uint8_t white_capture(int w,int n,int slot) const {
        Position p{};p.n_pieces=4;p.white_to_move=false;p.ep_sq=NO_EP;
        p.sq[0]=slot==0?n:w;p.sq[1]=k;p.sq[2]=slot==2?n:r;p.sq[3]=slot==3?n:b;
        p.piece[0]=make_piece(WHITE,PT_KING);p.piece[1]=make_piece(BLACK,PT_KING);
        p.piece[2]=make_piece(WHITE,PT_ROOK);p.piece[3]=make_piece(WHITE,PT_BISHOP);
        return 2-EndgameRegistry::eval_direct(*ctx.rb,p);
    }
    BlackMoves black_moves(int w,int n) const {
        U occ=fixed|bit(w)|bit(n),nok=occ^bit(k);
        U att=bb.king[w]|bb.rook_attacks(r,nok)|bb.bishop_attacks(b,nok);
        U kings=bb.king[k]&~(att|bit(n)|bit(w));
        U non=occ^bit(n),knights=bb.knight[n]&~(bit(k)|bit(w));
        if(bb.rook_attacks(k,non)&bit(r))knights&=bb.between[k][r]|bit(r);
        if(bb.bishop_attacks(k,non)&bit(b))knights&=bb.between[k][b]|bit(b);
        return {kings,knights,(att&bit(k))!=0};
    }
    uint8_t capture_bound(int w,int n,const BlackMoves& m,bool nonloss_only=false) const {
        if(!(m.kings|m.knights))return m.check?0:1;
        uint8_t base=0;
        if(m.kings&bit(r))base=black_capture(w,n,r,false);
        if(base<(nonloss_only?1:2)&&(m.knights&bit(r)))base=std::max(base,black_capture(w,n,r,true));
        if(base<(nonloss_only?1:2)&&(m.kings&bit(b)))base=std::max(base,black_capture(w,n,b,false));
        if(base<(nonloss_only?1:2)&&(m.knights&bit(b)))base=std::max(base,black_capture(w,n,b,true));
        return base;
    }
    // A nonloss-only certificate for Black: any legal nonlosing capture or stalemate.
    bool direct_black(int w,int n) const {
        auto m=black_moves(w,n);return capture_bound(w,n,m,true)>0;
    }
    uint32_t state_key(int w,int n) const {return (((((k<<6)|r)<<6)|b)<<6|w)<<6|n;}
    bool direct_checked(int w,int n,int depth=0,const PathNode* path=nullptr) const {
        PathNode here{state_key(w,n),path};for(auto p=path;p;p=p->parent)if(p->key==here.key)return true;
        U occ=fixed|bit(w)|bit(n);
        if((bb.rook_attacks(r,occ)&bit(n))&&white_capture(w,n,2)==2)return false;
        if((bb.bishop_attacks(b,occ)&bit(n))&&white_capture(w,n,3)==2)return false;
        U wk=bb.king[w]&~(fixed|bit(n)|bb.king[k]|bb.knight[n]);
        while(wk){int t=pop_lsb(wk);if(!(depth?tactical_black(t,n,depth-1,&here):direct_black(t,n)))return false;}
        return true;
    }
    bool tactical_black(int w,int n,int depth=0,const PathNode* path=nullptr) const {
        auto m=black_moves(w,n);if(capture_bound(w,n,m,true)>0)return true;
        U checks=m.knights&bb.knight[w]&~(bit(r)|bit(b));
        while(checks)if(direct_checked(w,pop_lsb(checks),depth,path))return true;
        if(depth){
            U kings=m.kings&~(bit(r)|bit(b)),kn=m.knights&~(bit(r)|bit(b)|bb.knight[w]);
            if(!exceptional_shape(w)){
                if(!(bb.knight[n]&(bit(r)|bit(b))))kings&=bb.king[r]|bb.king[b];
                if(!(bb.king[k]&(bit(r)|bit(b))))kn&=bb.knight[r]|bb.knight[b];
            }
            while(kings){int s=pop_lsb(kings);Game g{ctx,bb,s,r,b,bit(s)|bit(r)|bit(b)};if(g.direct_white(w,n,depth-1,true,path))return true;}
            while(kn)if(direct_white(w,pop_lsb(kn),depth-1,true,path))return true;
        }
        return false;
    }
    // For unchecked White, all legal moves have a Black nonloss reply.
    bool direct_white(int w,int n,int depth=0,bool gate=true,const PathNode* path=nullptr) const {
        PathNode here{state_key(w,n),path};for(auto p=path;p;p=p->parent)if(p->key==here.key)return true;
        if(!((bb.king[k]|bb.knight[n])&(bit(r)|bit(b)))&&!exceptional_shape(w))return false;
        if(gate&&!draw_support(ctx,k,r,b,n))return false;
        U occ=fixed|bit(w)|bit(n),kn=bb.knight[n],wk=bb.king[w]&~(fixed|bb.king[k]|kn);
        U rs=bb.rook_attacks(r,occ)&~(bit(w)|bit(k)|bit(b));
        U bs=bb.bishop_attacks(b,occ)&~(bit(w)|bit(k)|bit(r));
        if((wk&bit(n))&&white_capture(w,n,0)==2)return false;
        if((rs&bit(n))&&white_capture(w,n,2)==2)return false;
        if((bs&bit(n))&&white_capture(w,n,3)==2)return false;
        // Try slider moves first; they often refute the certificate rapidly.
        rs&=~bit(n);bs&=~bit(n);wk&=~bit(n);
        while(rs){int s=pop_lsb(rs);Game g{ctx,bb,k,s,b,bit(k)|bit(s)|bit(b)};if(!g.tactical_black(w,n,depth,&here))return false;}
        while(bs){int s=pop_lsb(bs);Game g{ctx,bb,k,r,s,bit(k)|bit(r)|bit(s)};if(!g.tactical_black(w,n,depth,&here))return false;}
        while(wk)if(!tactical_black(pop_lsb(wk),n,depth,&here))return false;
        return true;
    }
    // The unique unchecked draw without a currently attacked white piece
    // has this necessary fixed geometry. Other draws require a direct threat.
    bool exceptional_shape(int w) const {
        return bb.chebyshev[w][b]==1 && bb.chebyshev[w][r]==4 &&
               bb.is_orth(r,b) && bb.chebyshev[r][b]==3;
    }
    uint8_t quiet(int w,int n) const;
    Edges white(int w,int n) const {
        if(!(bb.knight[n]&bit(w)))return {0,quiet(w,n)};
        U occ=fixed|bit(w)|bit(n), escapes=bb.king[w]&~(fixed|bit(n)|bb.king[k]|bb.knight[n]);
        bool rc=bb.rook_attacks(r,occ)&bit(n),bc=bb.bishop_attacks(b,occ)&bit(n);
        if(!escapes&&!rc&&!bc)return {0,0};
        // Exhaustively audited: every White loss is immediate mate.
        // Nonterminal checked White can guarantee a draw.
        uint8_t base=1;
        if(rc)base=std::max(base,white_capture(w,n,2));
        if(base!=2&&bc)base=std::max(base,white_capture(w,n,3));
        return {escapes,base};
    }
    Edges black(int w,int n) const {
        auto m=black_moves(w,n);uint8_t base=capture_bound(w,n,m);
        U kn=m.knights&~(bit(r)|bit(b));U checks=kn&bb.knight[w];
        if(base==0 && (m.kings|m.knights)){
            U kings=m.kings&~(bit(r)|bit(b));
            if(!exceptional_shape(w)) {
                // Filter nonchecking exits before calling quiet().
                if(!(bb.knight[n]&(bit(r)|bit(b))))kings&=bb.king[r]|bb.king[b];
                if(!(bb.king[k]&(bit(r)|bit(b))))kn&=bb.knight[r]|bb.knight[b];
            }
            while(kings){int s=pop_lsb(kings);Game g{ctx,bb,s,r,b,bit(s)|bit(r)|bit(b)};if(g.quiet(w,n)==1){base=1;break;}}
            if(base==0){kn&=~checks;while(kn)if(quiet(w,pop_lsb(kn))==1){base=1;break;}}
        }
        if(base==2)return {0,2};
        if(checks){
            // Resolve every possible quiet knight mate before exposing graph
            // edges: nonterminal White loss is impossible.
            U mates=checks;while(mates){int s=pop_lsb(mates);
                if(bb.king[w]&~(fixed|bit(s)|bb.king[k]|bb.knight[s]))continue;
                U occ=fixed|bit(w)|bit(s);
                if(!((bb.rook_attacks(r,occ)|bb.bishop_attacks(b,occ))&bit(s)))return {0,2};
            }
        }
        if(base==1)return {0,1};
        return {checks,base};
    }
    Edges edges(int id)const{int w=(id>>6)&63,n=id&63;return id&4096?white(w,n):black(w,n);}
    static int child(int id,int sq){return id&4096?(sq<<6)|(id&63):4096|(id&4032)|sq;}
    uint8_t bounded(int id,int depth)const{
        auto e=edges(id);int lo=e.base,hi=e.base;
        if(lo==2||!e.next)return 4*lo;
        if(!depth)return 3*lo+2;
        while(e.next){int v=bounded(child(id,pop_lsb(e.next)),depth-1);lo=std::max(lo,2-v%3);hi=std::max(hi,2-v/3);if(lo==2)return 8;}
        return 3*lo+hi;
    }
    uint8_t exact(int root)const{
        // Single White-win attractor. All Black wins have been resolved
        // by edges(): winning capture or immediate knight mate.
        U seen[128]={}, win[128]={}, active[128]={};
        uint16_t todo[3025];int count=0;
        auto add=[&](int id){U m=bit(id&63);if(!(seen[id>>6]&m)){seen[id>>6]|=m;todo[count++]=id;}};
        add(root);
        for(int i=0;i<count;++i){int id=todo[i];auto e=edges(id);U m=bit(id&63);bool wt=id&4096;
            if(e.base==2||!e.next){if(id==root)return e.base;
                if(wt?e.base==2:e.base==0)win[id>>6]|=m;
            }else{active[id>>6]|=m;while(e.next)add(child(id,pop_lsb(e.next)));}
        }
        // Every active edge is a king evasion or a legal knight check.
        // Recreate these cheap masks instead of storing per-node edges.
        bool changed;do{changed=false;
            for(int i=count-1;i>=0;--i){int id=todo[i];U m=bit(id&63);if(!(active[id>>6]&m))continue;
                int w=(id>>6)&63,n=id&63;bool wt=id&4096,yes=!wt;
                U next=wt?bb.king[w]&~(fixed|bit(n)|bb.king[k]|bb.knight[n]):black_moves(w,n).knights&bb.knight[w]&~(bit(r)|bit(b));
                while(next){int c=child(id,pop_lsb(next));bool v=win[c>>6]&bit(c&63);if(v==wt){yes=wt;break;}}
                if(yes){win[id>>6]|=m;active[id>>6]&=~m;changed=true;}
            }
            if(win[root>>6]&bit(root&63))return root&4096?2:0;
        }while(changed);return 1;
    }
};
// BEGIN GENERATED DATA
static constexpr uint64_t bloom[] = {
    0x1befff95d8168dfdULL,0x81ee7d2a6c77dfd6ULL,0xf33ec4c6f7285effULL,0x6e6d8efcb73efec4ULL,
    0xcedff743ebf73b55ULL,0xf5f7d7ebed7bcef5ULL,0xed69efc943cb1773ULL,0x1fc3a9aefe477fd4ULL,
    0x8fcbb7efef4a81ffULL,0xb6ea69c961a5d4ceULL,0x6b7ceee4af6fefaeULL,0xc95f8078afe3f87fULL,
    0x9b3f58f6f909fb7dULL,0xbab5bbf6be7eff35ULL,0xf5dbd3fb57affb6aULL,0x4fbfdb3aedebf6beULL,
    0x32da7dcccfce0dfdULL,0xf593dbbfd077ff75ULL,0xb9dc9bb361b41bbfULL,0xc2d76a7edf56774fULL,
    0xcd3b6f7f5e07cedfULL,0xedf0b7772ddfcf37ULL,0xfd69b9f7fbbff3dfULL,0xf26f82a127d52cb8ULL,
    0xdbc7edff774e8473ULL,0x77ba2c37dafe717fULL,0x5ff5d6f27dbbee70ULL,0xfb7dfefd7af7eb61ULL,
    0xaddfef7ef1ae2cffULL,0xbbd57bffbbe7ccfcULL,0xa3fea2f47568753bULL,0xeb2ff7da799afd99ULL,
    0xb57577c5dfeaff1eULL,0xfedbff9d4fb1624fULL,0x3b5487ef9f9eafbeULL,0xbab3ca77ec1d7fdeULL,
    0xffbfb7dbefcff9abULL,0xdeafcbbdd7abd56dULL,0x2a4179bff9ffb7ffULL,0x7afbceb9ffcf289bULL,
    0x7ffe7fdf07d3f5ceULL,0x59df766daafac9f5ULL,0xdbb3cb7ba5f399f3ULL,0x7fffd579e4845beeULL,
    0xb17e2eba97f57abfULL,0xdf788773c2fbb2fbULL,0xdaee6c85dffac7faULL,0xeb0753ba7dfdfcfbULL,
    0xfe3cae75fef3fbdeULL,0x98ae0fafeaddbafbULL,0x66bf7fff7dff57e9ULL,0xab8fff74cedc7f52ULL,
    0xffeff7b97a7e4adeULL,0xf3dc7c6f7b6fa3f3ULL,0xfffeffffbbfba4bbULL,0xdf7ffbf1ef91dfb0ULL,
    0xd5d4e935fdf7afcbULL,0xafdf5e309de5dd6dULL,0x5498feeeecf7fbe4ULL,0xf333babc26afd7eaULL,
    0x52f17d3c3d7fa8c1ULL,0xdb77ff63f6fea787ULL,0x77fdfff9f6f75e3fULL,0xbfc4ffb53af7ff4dULL,
    0xf66bbfdfd0d99d35ULL,0x5a55d54c9f77f65bULL,0x5c56fef776fecf5bULL,0xfbeeef9ea8f29fbfULL,
    0xbf6bfb4fc367fd29ULL,0xbf5f6d67fc58751cULL,0x02ebeb4fd13e3affULL,0x4ab19fb5fef3c217ULL,
    0xfacdbd4f8fa8d7efULL,0x6c75c8efe9bffe5fULL,0xdf7acbe93eb5eff3ULL,0x7bbd3a7f43f5e7b5ULL,
    0xba77f83fbf725deeULL,0x1d93d72752ffdd70ULL,0xdafa71a8ded83ffaULL,0xa66278bf1e8f8d39ULL,
    0x5b6e53bffe3e5ee5ULL,0xdceed7b9fc1fc717ULL,0xbf378fff7fb0a61eULL,0xd22bbef5a2ea3a16ULL,
    0x7b76fffa97fdcafeULL,0xfe7f7ddedef8635bULL,0x7ffffef9bce7dbf9ULL,0xfae4937723fb6abdULL,
    0xfcd0dedd67cbd769ULL,0xe0f4abb84b32eeb7ULL,0xe7c5fc7b4ef7f4ffULL,0x5f2befba2cd3b576ULL,
    0x8071eef5f16e7becULL,0x7ff7f8bfbf77ffbcULL,0xfb3bbbff7dfdfb8bULL,0x3d635871e1730fdeULL,
    0xffe96639ff1b96dfULL,0xedd7fd67dc7dfa9cULL,0xdc2b7fe76efd65ffULL,0xdaea5313dba2bc1fULL,
    0x6fbf1e7efda35b9eULL,0xdfb87ab6b4b7976aULL,0xefd57beb7ff2eebfULL,0x99c6fdafc9f2c197ULL,
    0xebd6d2df63fbdcf9ULL,0xd8fbe4fdcf1ffe97ULL,0xfe6b4893dedd0482ULL,0xaedbbea7dd6cd88fULL,
    0xe77bdf6eeffda6e9ULL,0xb17be9979cfd9fffULL,0xde9d22edf6f07bddULL,0xcfb8fa84bc73fcdfULL,
    0xfffffe597fe55e7dULL,0xe5ef746b6d3fccf9ULL,0x179aad5976ed5c9dULL,0xe97ef77fd8fbd895ULL,
    0xe75ecfae7bde5eb2ULL,0x3edffffc2afedf3eULL,0xebdf21389c7f5a93ULL,0x13ff6e5ffa93cd1fULL,
    0xf6c9d35e6dfffaabULL,0xea0feeda3d7fa95fULL,0x0dedf7cbe3dee797ULL,0xd37cedb2ebdfbf9aULL,
    0x0fc2aaeedf4ffe7bULL,0xc63f7fe9aaabb6a1ULL,0x7f3fcdf9d64ff8e8ULL,0xfdff5f7dfb4beb7aULL,
    0x5d1fcaea2fe9de72ULL,0x72bfe79dfc7bb40cULL,0x0fe9a1d5f1fdddbaULL,0xa7eee3763f99cbf4ULL,
    0xf2fb3ffffdbef8feULL,0x8bb3ae9deefe6a55ULL,0x3ddf93f7ffcb7f8eULL,0xdb3dfd5837eff671ULL,
    0x4ba69bef27fbb7feULL,0x62495ddfafe857b3ULL,0xd5fffb88fea5d5d6ULL,0xf8c27e7ffbedae2aULL,
    0x6de7bd3db64cd776ULL,0xd6f1dd6f57ff69afULL,0xf8ef7db32b7f77aeULL,0x5d95d2ffcd45fa75ULL,
    0xc1b4feb3f69fddfdULL,0xb67df97967ef7ff7ULL,0xfd6f76fe8b7b57b8ULL,0xfd72fbf7fbe0bfbfULL,
    0x3fea66bc73b0df67ULL,0x7bfbfe77bffb4c2fULL,0x70ad749fa577964eULL,0xdbbebf7d995fbfefULL,
    0xfab9dba7e99d9af4ULL,0xffe9b9cbc95bff59ULL,0xef47dd9eec52e5f7ULL,0xf8fb2b7ee18f5eefULL,
    0xb747a1e63ff3fffeULL,0x7f1a9ffe0f79ba3aULL,0x5a2b72b3fbfc9963ULL,0xd6df635fbcef7facULL,
    0xe369643f8ef4dabfULL,0x95947ed77f57efddULL,0xe7bdb3e6ee7dfdfcULL,0xad6feeff99eceffdULL,
    0x777796ee878ce3ffULL,0xa1ffe3faf7dcec2aULL,0x7dbb33fbfff711deULL,0xdd9effae2f633fd6ULL,
    0xd1f7dc63b7b72e6aULL,0x2ffd2cf67f7ee11dULL,0x6ffef9f68bfaef7bULL,0xfbad7fb9fd62b96aULL,
    0x3d37f7a3d3eb43faULL,0xf35bf7bdbff988ffULL,0x6fbdacdfbd193ff1ULL,0xb9afababed7778fbULL,
    0x6bae6efddad748e6ULL,0xcbdf5b7d579d299aULL,0x54d72d8fdede6c7fULL,0x3ebf19e5f587f5fbULL,
    0x3b76dd7efd3b7977ULL,0x44b9d72c7e455b73ULL,0x6d1defbb57a5de56ULL,0xf77eed3efad7f999ULL,
    0xffbfff4ef9fbb790ULL,0xe66bdfdb70dffae7ULL,0xcb73efe21bf67c8fULL,0x9bf71bf73ec5edeeULL,
    0x7bf3eefde5c3f77fULL,0x9b1f69efb53bee76ULL,0x7f5cde6df6be3ddfULL,0xadcf2efeedff6869ULL,
    0x2bb3fbceaa7f3abfULL,0x5b772fe776f6c79cULL,0x115fffd7ebec7c81ULL,0xbbffbfabb33bf61fULL,
    0x6affde671e0c2394ULL,0xfbbe0d8b97e2feefULL,0xdfeeffefd41a9bf7ULL,0xdbdbded92ebdfe8bULL,
    0xe15e07f8163cff75ULL,0x7fc7ae2bfd9a43fbULL,0x3f768fceefa6af79ULL,0x8475eb7fe2dafdfeULL,
    0x5cadcf5df7aeb7f7ULL,0x43cced73b9d79ffaULL,0x59f5fbfff6e3879bULL,0x87beadfedb0868e0ULL,
    0xec8ddfbdffedffdbULL,0xffd2ecef6a5f46fdULL,0xe57edc6777fd5fafULL,0x2fb70e64e41b366cULL,
    0x76f8bdf91c46cc1eULL,0xeea5fbbbdbbf3f1fULL,0xaabbf7bd5fd81b7bULL,0xfb7e8fd8cfe68dabULL,
    0xcbd17bdfbabcffffULL,0xafc7aeb4d8b9fe0eULL,0x1aead08bf0feef7bULL,0x68daaa7d9b662cffULL,
    0x7feffdeef59f825eULL,0x26b71bffb2dfedfaULL,0xbda4fdfbdeebf97dULL,0x9b3add9cd8dafc9fULL,
    0xeed63ebfdf73dbddULL,0x9de1d27774f72f7dULL,0x7758773dcaf77ea7ULL,0x7c2a2efdfdffef97ULL,
    0x8dbff7697bb7bb77ULL,0xf335ff90ed0be70cULL,0x77b79b77bdff892bULL,0xff0923cf90ef9f8cULL,
    0xbdef5de097f5ddb7ULL,0xddfbee11ffef6d6fULL,0xca7b6e2afcbb95baULL,0x767da0feb5aa17fdULL,
    0xaeedfbe3dee6fcdaULL,0xe7bdfb13ff3b2a7fULL,0x61cebe5bf3d2ff2aULL,0xb9bef90f5dc73d1eULL,
    0x97f77c6adf4e9f27ULL,0xdef66de6c9db35a5ULL,0xfbbe3cf33d3e0ebeULL,0xa1f5febef6a6abacULL,
    0x6f8b79932bdd4667ULL,0xefe6dbfbd93bf30dULL,0xb4e3ddb5f3de6d33ULL,0xe5ffd3f9e8dd94b6ULL,
    0x3ef9bee9ff88418fULL,0xffd8ef275ebff665ULL,0x70ffe7fd7f7f779fULL,0x8dfb303c747ff54bULL,
    0xffe5fea963ff5a6fULL,0xfbeff99fbb903e54ULL,0xcbdaba2f5ad8d817ULL,0xbfeb29c89feb9ffcULL,
};
static constexpr uint64_t deep1[] = {
    0x042162801b2c2222ULL,0x0ca013405400c034ULL,0x427f04b021400802ULL,0x490e616e06808b5cULL,
    0x9809808800d89082ULL,0x830a604546e60396ULL,0x818336f2d5c4a014ULL,0x0866a0df418522d0ULL,
    0x4025463c53083a20ULL,0x1b0bd9b342c41a17ULL,0xa495239534643084ULL,0x83115c22192ae4c3ULL,
    0x01660d1050b63024ULL,0xfb89583d2d886908ULL,0x302e49a28824102cULL,0x1278e390128c2003ULL,
    0xb45024114a28a560ULL,0xc489239654143094ULL,0x000871002637925cULL,0x0e0a68286046e248ULL,
    0x4aae88a927261140ULL,0x7aa188ca85a04c01ULL,0xa40005d40a261810ULL,0xe2040f00a5013283ULL,
    0x213351108404a152ULL,0x0880b02106644c80ULL,0x5e8133002bddf41aULL,0xc7d5c4844ead1580ULL,
    0x34746cb292d06488ULL,0x440c020d203488d8ULL,0x5120cc230cc67d81ULL,0x229846600c140a16ULL,
    0x82ca9ed160698060ULL,0x48f020aba2018695ULL,0xe2114410678881f4ULL,0x1050200000390203ULL,
    0x2482a3c94190b0caULL,0x9c5e8454812246c5ULL,0x4dd71c8420024d08ULL,0x106541a4870c4845ULL,
    0x230120004e07762dULL,0x07484901c7943022ULL,0x0e48c80530301630ULL,0x341601fecb40e01cULL,
    0x0cf48490c809a3b8ULL,0x20824945c1e014cbULL,0x756539d20049ca02ULL,0x01044d17713e2851ULL,
    0xb563e0c01000109aULL,0x1104d00105d84a77ULL,0x58072d41af4ac176ULL,0xc9820811a4195da7ULL,
    0xc50b358e868b4881ULL,0xb061228b1085bb01ULL,0x48ce285b853018c0ULL,0x2c90e4e03e188400ULL,
    0x1a4252a24f040006ULL,0xd393828a39400705ULL,0x39c820b053865848ULL,0x1c51812071062b08ULL,
    0x91c004780801b685ULL,0x5684f10d2a6a4d53ULL,0x05002040096629e8ULL,0x8b1511285291592cULL,
    0x1043a00232a323b0ULL,0x009230862c870800ULL,0x8d806729cd62a704ULL,0x0480068122c81859ULL,
    0xc02a4a4c18aa191cULL,0x402e444550d0aa88ULL,0x85e326804d142038ULL,0xc49202846a640394ULL,
    0x42541a359ce987b9ULL,0xc48110f7686c1d10ULL,0x6d8ea2014562c089ULL,0x9074d551812d4118ULL,
    0x3042205141be4a5cULL,0xc17e8089b9ac0008ULL,0x7022300251824134ULL,0x8950485061843081ULL,
    0x0671e19a9083a2a5ULL,0x6b43683e91191442ULL,0x834f9a611450221fULL,0xe286442cc70cde07ULL,
    0x6e23ca128d419118ULL,0xe5540c19a580181bULL,0x514c708147005300ULL,0x2368910c07207270ULL,
    0x2a4fb600434588a2ULL,0x4740e14284409ae8ULL,0x08122b601440b001ULL,0x7aa4e9c226f92d94ULL,
    0x4129c229fa301890ULL,0x11136a2e0cf408a2ULL,0x110915a280188152ULL,0x4b3eef211242a638ULL,
    0x0423d512408a0640ULL,0xa82915f70b98c801ULL,0x4a3b084502302040ULL,0x83c826d081f8825cULL,
    0x2901c402860002f4ULL,0x068b598d771030a2ULL,0x00081b16802395c8ULL,0x103510406e478910ULL,
    0x416faf21a232b400ULL,0x39200552a1018021ULL,0x87482071081000a4ULL,0xdc9ab9020e150211ULL,
    0xa128c6e0982302c9ULL,0x0db73a6a28c0c480ULL,0x6f1f4a1849aec102ULL,0x468420c1006dc903ULL,
    0x081105306c46e0d3ULL,0x002ca06520820588ULL,0x1000406281c6645bULL,0x6252ca4834090f20ULL,
    0x01410a831a9c24adULL,0x5a44000a94844404ULL,0x90b0d66100d0260cULL,0x4630584248b4c113ULL,
    0x4849b700b8071016ULL,0x96a0f5305168600aULL,0xce0087505b006205ULL,0x6058c607cd245220ULL,
    0x0aa521e858556003ULL,0x2c0087100ad02292ULL,0xa7c61c50c1e28546ULL,0x0e1044a690447081ULL,
};
static constexpr uint64_t deep2[] = {
    0x5390e287085390c4ULL,0x6dd8940222532878ULL,0xd252002078511582ULL,0x107f183008a8f2cdULL,
    0x13701709f32a1997ULL,0xd204705c4e069459ULL,0xe64a6ad600f81c03ULL,0xc90a4000ad53f696ULL,
    0x220cb955d8784c08ULL,0xaf0101b85781c64eULL,0xbd02480a6a448b09ULL,0x50f00976c5b18681ULL,
    0x5a6c37b494660ee4ULL,0xcf4c85024bc0f102ULL,0x7c100c3190258105ULL,0xc4582e9577380811ULL,
    0xc76b0847ec308524ULL,0xe4a9112b9e48c95cULL,0x11306bf2939409a3ULL,0x4911182111961570ULL,
    0x0b1847684408499dULL,0x8a0cb5ba83c184a8ULL,0x9521a6123016ce0cULL,0x4861c360625b2214ULL,
    0x9585c06052201498ULL,0x2ce0822568a34251ULL,0x98e0a134b95026b1ULL,0x4f194323294ced33ULL,
    0x08b854469a13a041ULL,0x101d3291d326009aULL,0x578940319141437cULL,0x77a5609d05180a05ULL,
    0x68421bb0b5144464ULL,0x465a900c0c8da3b1ULL,0x997d8c4f95651045ULL,0xa342252106032d56ULL,
    0x6486d358bbb1a05bULL,0x68102a84f7894225ULL,0xc411cd07280c0032ULL,0x15be5136cc66100fULL,
    0x5802f88bac17c171ULL,0x9c463016ac908a00ULL,0x98904c7220beb2d1ULL,0x4541542094c249b0ULL,
    0x621b9686505f0582ULL,0x410ae40019189836ULL,0x2e9024614111fd84ULL,0xddb6641b1c8bfb8aULL,
    0x47d91b78236810e2ULL,0x712ac02674488f10ULL,0x00a46515ce0b9611ULL,0x145021a151bc357cULL,
    0x000201bbd181682cULL,0x06288a48c5fc8d04ULL,0x6a01c1b416c8d621ULL,0x40815c06028295a4ULL,
    0x835ba372347bf934ULL,0x4134804480d8648aULL,0x1307186c94d40062ULL,0x8895258534111478ULL,
    0x80d662a74001728dULL,0x16888e3642288113ULL,0x60629601cb38aec0ULL,0xd8260819db46fca9ULL,
};
static constexpr uint64_t deep3[] = {
    0x012090300000250dULL,0x4810c62002509800ULL,0x0200050110008009ULL,0x00001208043c2420ULL,
    0x000d1c0a408801aaULL,0x8008011019405640ULL,0x2058052020240282ULL,0x22040000060a5020ULL,
    0x6001a2c000000000ULL,0x20c88408c1a07908ULL,0x04a12492002a6110ULL,0x0081422060800148ULL,
    0x482044000228a089ULL,0xc058060010404002ULL,0x20000049c0001141ULL,0x0100010318042400ULL,
    0x8a02010281804018ULL,0x00480021000b0000ULL,0x89862c0092300402ULL,0x608403841aa000a9ULL,
    0x430b404190200102ULL,0x0180504382702808ULL,0x089000800b001400ULL,0x1190819085351008ULL,
    0x403021001214868aULL,0x4000411b50900402ULL,0x0048816001900028ULL,0x0000060868605084ULL,
    0x0048200001202001ULL,0x202a206000200180ULL,0x08008c0023802db0ULL,0x02302000040b6500ULL,
};
static constexpr uint32_t rare[] = {
    0x0120a2d4u,0x0906871du,0x09102364u,0x10029774u,0x10429764u,0x19208ae4u,0x1930a564u,0x19608ad4u,
    0x1962289cu,0x1966871cu,0x196a351cu,0x1a8014d4u,0x2004a29cu,0x2010232du,0x202140e4u,0x2022972du,
    0x202d129cu,0x202d12e4u,0x202d489cu,0x202d48e4u,0x2034b574u,0x2092272du,0x22048294u,0x222140d4u,
    0x2224309cu,0x2228489cu,0x2234b564u,0x2262969du,0x2266029cu,0x280122a4u,0x280122ecu,0x28012334u,
    0x2822972du,0x28251694u,0x2825169cu,0x28651294u,0x2865129cu,0x288814a4u,0x288814ccu,0x288814d4u,
    0x288814dcu,0x288814ecu,0x28881514u,0x28a516acu,0x2921009cu,0x2926a72du,0x292a14e4u,0x292a4a9cu,
    0x292a4ae4u,0x2961089cu,0x2961ca9cu,0x296814e4u,0x2968151cu,0x2996372du,0x2c8126a4u,0x2c8126ccu,
    0x2c8126d4u,0x2c8126dcu,0x2c812714u,0x3140a29cu,0x31410ce4u,0x314200d4u,0x31512764u,0x31810cd4u,
    0x318200e4u,0x3182aa9cu,0x31922764u,0x322296ceu,0x32a096d4u,0x32a09714u,0x3830a52du,0x38553774u,
    0x38963774u,0x38b2a92du,0x3a553764u,0x3a963764u,0x400594acu,0x40459894u,0x4045989cu,0x40859494u,
    0x4085949cu,0x40c598acu,0x4134b52du,0x4141409cu,0x4141829cu,0x414a96e4u,0x414acc9cu,0x414acce4u,
    0x4155372du,0x41818a9cu,0x41824c9cu,0x418896e4u,0x4188971cu,0x4188c09cu,0x4188c0e4u,0x4196372du,
    0x41b6b92du,0x4421a4a4u,0x4421a4ccu,0x4421a4d4u,0x4421a4dcu,0x4421a4ecu,0x4421a514u,0x44a1a8a4u,
    0x44a1a8ccu,0x44a1a8d4u,0x44a1a8dcu,0x44a1a8ecu,0x44a1a914u,
};
// END GENERATED DATA
static uint32_t quartet_key(const Context& ctx,int k,int r,int b,int n){
    auto& sym=SYM();auto make=[&](int t){auto d=sym.d8[t];return (uint32_t(d[k])<<18)|(uint32_t(d[r])<<12)|(uint32_t(d[b])<<6)|d[n];};
    uint32_t z=make(ctx.t[k]);if(ctx.alt[k]!=ctx.t[k])z=std::min(z,make(ctx.alt[k]));
    int ck=z>>18,f=ck&7,g=ck>>3;return (uint32_t(f*(f+1)/2+g)<<18)|(z&0x3ffffu);
}
static bool filter(const U* a,uint32_t key,int shift){
    uint32_t h1=(key*0x9e3779b1u)>>shift,h2=(key*0x85ebca6bu)>>shift,h3=(key*0xc2b2ae35u)>>shift;
    return (a[h1>>6]&bit(h1&63))&&(a[h2>>6]&bit(h2&63))&&(a[h3>>6]&bit(h3&63));
}
static bool support(uint32_t key){return filter(bloom,key,18);}
static bool draw_support(const Context& ctx,int k,int r,int b,int n){return support(quartet_key(ctx,k,r,b,n));}

uint8_t Game::quiet(int w,int n) const {
    U att=bb.king[k]|bb.knight[n];
    if(!(att&(bit(r)|bit(b)))) {
        if(!exceptional_shape(w)||bb.chebyshev[k][n]!=1||bb.chebyshev[r][n]!=1||bb.chebyshev[w][k]!=4)return 2;
    }
    uint32_t key=quartet_key(ctx,k,r,b,n);
    if(!support(key))return 2;
    if(direct_white(w,n,0,false))return 1;
    if(filter(deep1,key,19)&&direct_white(w,n,1,false))return 1;
    if(filter(deep2,key,20)&&direct_white(w,n,2,false))return 1;
    if(filter(deep3,key,21)&&direct_white(w,n,3,false))return 1;
    // Very deep searches are permitted only for known quartet support;
    // this is not an outcome test: every accepted state must prove nonloss.
    uint32_t signature=(key<<6)|(uint32_t(bb.chebyshev[w][k])<<3)|bb.chebyshev[w][r];
    auto it=std::lower_bound(rare,rare+sizeof(rare)/sizeof(*rare),signature<<3);
    while(it!=rare+sizeof(rare)/sizeof(*rare)&&(*it>>3)==signature){
        if(direct_white(w,n,*it&7,false))return 1;
        ++it;
    }
    return 2;
}

static uint8_t eval(const void*raw,const Position*p){auto&bb=BB();int w=p->sq[0],k=p->sq[1],r=p->sq[2],b=p->sq[3],n=p->sq[4];Game g{*static_cast<const Context*>(raw),bb,k,r,b,bit(k)|bit(r)|bit(b)};if(p->white_to_move&&!(bb.knight[n]&bit(w)))return g.quiet(w,n);int id=(p->white_to_move?4096:0)|(w<<6)|n;int v=g.bounded(id,3);if(v/3==v%3)return v/3;return g.exact(id);}
} // namespace
const DecoderSpec* decoder_krbvkn(){static const DecoderSpec spec={"KRBvKN",WdlMode::UNBOUNDED,init,destroy,eval,nullptr};return &spec;}
} // namespace syz

/*
BEGIN KRBVKN PACKER PYTHON
# Standard-library Python 3; deterministic regardless of extraction order.
from pathlib import Path
from collections import Counter
import sys
source=Path(sys.argv[1] if len(sys.argv)>1 else 'decoders/5p/krbvkn/krbvkn.cpp')
raw=Path(sys.argv[2] if len(sys.argv)>2 else 'krbvkn_draws.bin').read_bytes()
assert len(raw)==6*70269
T=[tuple(fn(s) for s in range(64)) for fn in (
    lambda s:s,lambda s:s^7,lambda s:s^56,lambda s:s^63,
    lambda s:s//8+s%8*8,lambda s:63-(s//8+s%8*8),
    lambda s:7-s//8+s%8*8,lambda s:s//8+(7-s%8)*8)]
sets=[set() for _ in range(7)]
counts=Counter(); seen=set(); rarekeys=set()
def dist(a,b):return max(abs(a%8-b%8),abs(a//8-b//8))
for i in range(0,len(raw),6):
    w,k,r,b,n,d=raw[i:i+6]
    assert d<=6
    z=min((t[k]<<24)|(t[r]<<18)|(t[b]<<12)|(t[n]<<6)|t[w] for t in T)
    assert z not in seen
    seen.add(z);counts[d]+=1
    ck=z>>24;f=ck%8;g=ck//8
    key=((f*(f+1)//2+g)<<18)|((z>>6)&0x3ffff)
    sets[d].add(key)
    if d>=4:rarekeys.add((key<<9)|(dist(w,k)<<6)|(dist(w,r)<<3)|d)
assert [counts[d] for d in range(7)]==[58243,9413,2171,304,123,14,1]
assert [len(x) for x in sets]==[4805,1174,670,145,61,14,1]
assert len(set.union(*sets))==5960
lines=[]
def emit(typ,name,vals,fmt,n=4):
    lines.append('static constexpr '+typ+' '+name+'[] = {')
    for i in range(0,len(vals),n):lines.append('    '+','.join(fmt(z) for z in vals[i:i+n])+',')
    lines.append('};')
def bloom(name,keys,shift):
    vals=[0]*(1<<(26-shift))
    for key in keys:
        for mul in (0x9e3779b1,0x85ebca6b,0xc2b2ae35):
            h=((key*mul)&0xffffffff)>>shift;vals[h//64]|=1<<(h%64)
    emit('uint64_t',name,vals,lambda z:f'0x{z:016x}ULL')
bloom('bloom',set.union(*sets),18)
for d in range(1,4):bloom('deep'+str(d),sets[d],18+d)
emit('uint32_t','rare',sorted(rarekeys),lambda z:f'0x{z:08x}u',8)
new='\n'.join(lines)+'\n'
start='// BEGIN GENERATED DATA\n';end='// END GENERATED DATA\n'
a,b=source.read_text().split(start,1);old,c=b.split(end,1)
source.write_text(a+start+new+end+c)
print('depth counts',dict(sorted(counts.items())), 'support bytes',2048+1024+512+256+4*len(rarekeys), 'identical',old==new)
END KRBVKN PACKER PYTHON
*/

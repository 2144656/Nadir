// Included inside syz::krpvkb or a compatible namespace.
// For every White move, Black has a nonlosing 4-piece capture or stalemate.
// Lower callback returns WDL from side to move.
template<class Lower> static bool reply_capture(const Position& s, Lower&& lower){
    const auto& bb=BB();
    if(s.n_pieces<5)return lower(s)>=WDL_DRAW;
    if(piece_type(s.piece[3])!=PT_PAWN){
        bool safe=false;int n=0;
        for_each_legal_move(s,[&](const MoveInfo& m){if(m.is_capture&&lower(m.child)<=WDL_DRAW)safe=true;return !safe;},&n);
        return safe||(!n&&!bb.in_check(s,BLACK));
    }
    int w=s.sq[0],k=s.sq[1],r=s.sq[2],p=s.sq[3],b=s.sq[4];
    U W=bit(w),K=bit(k),R=bit(r),P=bit(p),B=bit(b),pa=bb.pawn_att[WHITE][p];
    U km=bb.king[k]&~(W|B|bb.king[w]|pa|bb.rook_attacks(r,W|P|B));
    U bm=bb.bishop_attacks(b,W|K|R|P)&~(W|K);
    if(pa&K)bm&=P;
    if(bb.is_orth(r,k)&&!(bb.between[r][k]&(W|P)))bm&=bb.between[r][k]|R;
    for(int v=2;v<=3;v++)for(int mover:{1,4})if((mover==1?km:bm)&bit(s.sq[v])){
        Position q=s;q.white_to_move=true;q.sq[mover]=q.sq[v];
        for(int i=v;i<4;i++){q.sq[i]=q.sq[i+1];q.piece[i]=q.piece[i+1];}
        q.n_pieces=4;q.sq[4]=NO_SQUARE;q.piece[4]=0;
        if(lower(q)<=WDL_DRAW)return true;
    }
    return !(km|bm)&&!bb.in_check(s,BLACK);
}
// Exact geometric White move generator, specialized to KRPvKB.
// In an unobstructed bishop-king alignment, a nonking move must retain
// an interposer or capture the bishop; no other piece can check White.
template<class Lower> static bool capture_certificate(const Position& s,Lower&& lower){
    const auto& bb=BB();int w=s.sq[0],k=s.sq[1],r=s.sq[2],p=s.sq[3],b=s.sq[4];
    U W=bit(w),K=bit(k),R=bit(r),P=bit(p),B=bit(b),occ=W|K|R|P|B;
    // Conservative gate; fifteen contact-free certificates from the initial
    // scan are retained in the residual rather than special-cased.
    if(!(bb.king[k]&(R|P))&&!(bb.bishop_attacks(b,occ^B)&(W|R|P)))return false;
    // Promotion moves are rare and use the fully generic path, including all underpromotions.
    if(p>=48)return for_each_legal_move(s,[&](const MoveInfo& m){return reply_capture(m.child,lower);});
    Position q=s;q.white_to_move=false;
    U rm=bb.rook_attacks(r,W|K|P|B)&~(W|K|P);
    if(bb.is_diag(b,w)&&!(bb.between[b][w]&(K|P)))rm&=bb.between[b][w]|B;
    U km=bb.king[w]&~(K|R|P|bb.king[k]|bb.bishop_attacks(b,K|R|P));
    // Fast existential veto: try a legal rook flight to a square unattacked
    // by both Black pieces, also keeping the pawn unattacked. Such a move
    // defeats the capture certificate unless it causes stalemate.
    if(!(bb.king[k]&P)){
        U flight=rm&~(B|bb.king[k]|bb.bishop_attacks(b,W|K|P));
        if(bb.is_diag(b,p)&&!(bb.between[b][p]&(W|K)))flight&=bb.between[b][p];
        if(flight){q.sq[2]=pop_lsb(flight);if(!reply_capture(q,lower))return false;q.sq[2]=r;}
    }
    auto moves=[&](int i,U t){while(t){int z=pop_lsb(t);q.sq[i]=z;
        if(z==b){q.n_pieces=4;if(!reply_capture(q,lower))return false;q.n_pieces=5;}
        else if(!reply_capture(q,lower))return false;
    }q.sq[i]=s.sq[i];return true;};
    if(!moves(0,km))return false;
    if(!moves(2,rm))return false;
    U pm=bb.pawn_att[WHITE][p]&B;
    if(!(occ&bit(p+8))){pm|=bit(p+8);if(p<16&&!(occ&bit(p+16)))pm|=bit(p+16);}
    if(bb.is_diag(b,w)&&!(bb.between[b][w]&(K|R)))pm&=bb.between[b][w]|B;
    return moves(3,pm);
}

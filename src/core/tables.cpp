#include "bitboards.hpp"
#include "canonical.hpp"

namespace syz {

void Bitboards::init() noexcept {
    static constexpr int kDirs[8][2] = {
        {0, 1}, {1, 0}, {1, 1}, {-1, 1},
        {0, -1}, {-1, 0}, {-1, -1}, {1, -1}
    };
    static constexpr int kKnight[8][2] = {
        {1, 2}, {2, 1}, {2, -1}, {1, -2}, {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2}
    };

    for (int s = 0; s < 64; ++s) {
        int f = sq_file(s), r = sq_rank(s);
        uint64_t km = 0, nm = 0;
        for (int df = -1; df <= 1; ++df) {
            for (int dr = -1; dr <= 1; ++dr) {
                if (df == 0 && dr == 0) continue;
                int nf = f + df, nr = r + dr;
                if (nf >= 0 && nf < 8 && nr >= 0 && nr < 8) km |= bit(make_sq(nf, nr));
            }
        }
        for (const auto& d : kKnight) {
            int nf = f + d[0], nr = r + d[1];
            if (nf >= 0 && nf < 8 && nr >= 0 && nr < 8) nm |= bit(make_sq(nf, nr));
        }
        king[s] = km;
        knight[s] = nm;

        uint64_t wp = 0, bp = 0;
        if (r < 7) {
            if (f > 0) wp |= bit(make_sq(f - 1, r + 1));
            if (f < 7) wp |= bit(make_sq(f + 1, r + 1));
        }
        if (r > 0) {
            if (f > 0) bp |= bit(make_sq(f - 1, r - 1));
            if (f < 7) bp |= bit(make_sq(f + 1, r - 1));
        }
        pawn_att[WHITE][s] = wp;
        pawn_att[BLACK][s] = bp;

        for (int d = 0; d < 8; ++d) {
            uint64_t rm = 0;
            int cf = f + kDirs[d][0], cr = r + kDirs[d][1];
            while (cf >= 0 && cf < 8 && cr >= 0 && cr < 8) {
                rm |= bit(make_sq(cf, cr));
                cf += kDirs[d][0];
                cr += kDirs[d][1];
            }
            ray[d][s] = rm;
        }
    }

    for (int a = 0; a < 64; ++a) {
        int fa = sq_file(a), ra = sq_rank(a);
        for (int b = 0; b < 64; ++b) {
            int fb = sq_file(b), rb = sq_rank(b);
            int df = fb - fa, dr = rb - ra;
            int adf = std::abs(df), adr = std::abs(dr);
            chebyshev[a][b] = static_cast<uint8_t>(adf > adr ? adf : adr);
            manhattan[a][b] = static_cast<uint8_t>(adf + adr);

            uint64_t bt = 0, ln = 0;
            if (a != b && (df == 0 || dr == 0 || adf == adr)) {
                int sf = (df > 0) - (df < 0);
                int sr = (dr > 0) - (dr < 0);
                int cf = fa + sf, cr = ra + sr;
                while (cf != fb || cr != rb) {
                    bt |= bit(make_sq(cf, cr));
                    cf += sf; cr += sr;
                }
                cf = fa; cr = ra;
                while (cf >= 0 && cf < 8 && cr >= 0 && cr < 8) {
                    ln |= bit(make_sq(cf, cr));
                    cf += sf; cr += sr;
                }
                cf = fa - sf; cr = ra - sr;
                while (cf >= 0 && cf < 8 && cr >= 0 && cr < 8) {
                    ln |= bit(make_sq(cf, cr));
                    cf -= sf; cr -= sr;
                }
            }
            between[a][b] = bt;
            line[a][b] = ln;
        }
    }
}

void SymmetryTables::init() noexcept {
    for (int s = 0; s < 64; ++s) {
        int x = s & 7, y = s >> 3;
        int xx[8] = {x, 7 - x, x, 7 - x, y, 7 - y, 7 - y, y};
        int yy[8] = {y, y, 7 - y, 7 - y, x, 7 - x, x, 7 - x};
        for (int t = 0; t < 8; ++t) {
            d8[t][s] = static_cast<uint8_t>(yy[t] * 8 + xx[t]);
        }
    }
    for (int t = 0; t < 8; ++t) {
        for (int u = 0; u < 8; ++u) {
            bool ok = true;
            for (int s = 0; s < 64; ++s) {
                if (d8[u][d8[t][s]] != s) { ok = false; break; }
            }
            if (ok) { d8_inv[t] = static_cast<uint8_t>(u); break; }
        }
    }

    for (int a = 0; a < 64; ++a)
        for (int b = 0; b < 64; ++b)
            kp_lut[a][b] = -1;

    int nkp = 0;
    for (int a = 0; a < 64; ++a) {
        for (int b = 0; b < 64; ++b) {
            int dx = std::abs((a & 7) - (b & 7));
            int dy = std::abs((a >> 3) - (b >> 3));
            if ((dx > dy ? dx : dy) <= 1) continue;
            bool is_canon = true;
            for (int t = 0; t < 8; ++t) {
                int ta = d8[t][a], tb = d8[t][b];
                if (ta < a || (ta == a && tb < b)) { is_canon = false; break; }
            }
            if (is_canon) {
                kp_lut[a][b] = static_cast<int16_t>(nkp);
                kp_wk[nkp] = static_cast<uint8_t>(a);
                kp_bk[nkp] = static_cast<uint8_t>(b);
                uint8_t sc = 0;
                for (int t = 0; t < 8; ++t) {
                    if (d8[t][a] == a && d8[t][b] == b) kp_stab[nkp][sc++] = static_cast<uint8_t>(t);
                }
                kp_stab_cnt[nkp] = sc;
                ++nkp;
            }
        }
    }
}

const Bitboards& BB() noexcept {
    static const Bitboards instance{};
    return instance;
}

const SymmetryTables& SYM() noexcept {
    static const SymmetryTables instance{};
    return instance;
}

}  // namespace syz

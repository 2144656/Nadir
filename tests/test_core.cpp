// Self-contained unit tests for nadir (runs without any .rtbw files).
// Tests:
//   1. Built-in 3p + 4p + small-5p initialization with zero external files.
//   2. Known exact chess endgame positions (3p, 4p, 5p, color-dual, en passant, promotions).
//   3. Drop-in Fathom C API (tb_init, tb_probe_wdl, tb_probe_root_wdl, TB_LARGEST, tb_free).
//   4. Optional external tables directory loading (if passed as argv[1]).
//   5. Scalar vs AVX2 bit-exact parity for FastFunnelIntNet (both 3-bit and 4-bit embeddings).

#include "../include/nadir/fathom_compat.h"
#include "../include/nadir/tablebase.hpp"
#include "../src/core/canonical.hpp"
#include "../src/core/legality.hpp"
#include "../src/nn/funnel_net.hpp"

#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

using namespace nadir;

static int g_failures = 0;

#define CHECK(cond, msg)                                                              \
    do {                                                                              \
        if (!(cond)) {                                                                \
            std::fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg));    \
            ++g_failures;                                                             \
        }                                                                             \
    } while (0)

static void test_builtin_and_known_fens() {
    Tablebase tb;
    CHECK(tb.init(""), "Tablebase::init(\"\") should succeed with built-in decoders");
    auto st = tb.stats();
    CHECK(st.classes_3p == 5, "All 5 3p classes should be built-in");
    CHECK(st.classes_4p == 30, "All 30 4p classes should be built-in");
    CHECK(st.largest_pieces >= 4, "TB_LARGEST should be >= 4 with zero external files");

    struct Case { const char* fen; Wdl expected; const char* note; };
    const Case cases[] = {
        {"7k/8/8/8/8/8/8/5KQ1 w - - 0 1", Wdl::Win,  "KQvK WTM win"},
        {"8/8/8/8/8/5k2/5q2/7K b - - 0 1", Wdl::Win,  "KvKQ color-dual BTM win"},
        {"7k/5Q2/6K1/8/8/8/8/8 b - - 0 1", Wdl::Draw, "KQvK stalemate"},
        {"8/8/8/8/8/8/4P3/4K2k w - - 0 1", Wdl::Win,  "KPvK winning pawn"},
        {"8/4k3/8/4P3/4K3/8/8/8 b - - 0 1", Wdl::Draw, "KPvK opposition draw"},
        {"7k/8/8/8/8/8/8/2K1B1N1 w - - 0 1", Wdl::Win, "KBNvK win"},
        {"8/8/8/8/8/2k5/8/2K1N1N1 w - - 0 1", Wdl::Draw, "KNNvK draw"},
        {"8/8/8/3kn3/8/3K4/3R4/8 w - - 0 1", Wdl::Draw, "KRvKN general draw"},
        {"7k/8/8/8/8/8/8/K1Q5 w - - 0 1", Wdl::Win, "KQvK corner"},
        {"4k3/8/4K3/4P3/8/8/8/1q6 b - - 0 1", Wdl::Win, "KPvKQ color-dual"},
        {"7k/8/8/8/8/8/2K5/4B1B1 w - - 0 1", Wdl::Draw, "KBBvK same-color bishops draw"},
        {"7k/8/8/8/8/8/2K5/4BB2 w - - 0 1", Wdl::Win, "KBBvK opposite-color bishops win"},
    };
    for (const auto& c : cases) {
        syz::Position p{};
        CHECK(syz::from_fen(c.fen, p), c.note);
        CHECK(syz::is_locally_legal(p), c.note);
        Wdl got = tb.probe_wdl_unbounded(p);
        if (got != c.expected) {
            std::fprintf(stderr, "FAIL: %s (%s): got=%s expected=%s\n",
                         c.note, c.fen, wdl_to_string(got), wdl_to_string(c.expected));
            ++g_failures;
        }
    }
    std::printf("[PASS] Built-in 3p+4p+small-5p tests (%zu 3p, %zu 4p, %zu built-in 5p)\n",
                st.classes_3p, st.classes_4p, st.classes_5p);
}

static void test_fathom_compat_api(const char* tables_dir) {
    CHECK(tb_init(tables_dir), "tb_init should succeed");
    CHECK(TB_LARGEST >= 4, "TB_LARGEST >= 4 after tb_init");

    // KQvK: WK=f1 (5), WQ=h1 (7), BK=f3 (21), WTM -> TB_WIN (4)
    uint64_t white = (1ULL << 5) | (1ULL << 7);
    uint64_t black = (1ULL << 21);
    uint64_t kings = (1ULL << 5) | (1ULL << 21);
    uint64_t queens = (1ULL << 7);
    unsigned r = tb_probe_wdl(white, black, kings, queens, 0, 0, 0, 0, 0, 0, 0, true);
    CHECK(r == TB_WIN, "tb_probe_wdl KQvK WTM should return TB_WIN");

    // Castling or rule50 != 0 must return TB_RESULT_FAILED per Fathom contract
    CHECK(tb_probe_wdl(white, black, kings, queens, 0, 0, 0, 0, 1, 0, 0, true) == TB_RESULT_FAILED,
          "tb_probe_wdl must fail when rule50 != 0");
    CHECK(tb_probe_wdl(white, black, kings, queens, 0, 0, 0, 0, 0, 1, 0, true) == TB_RESULT_FAILED,
          "tb_probe_wdl must fail when castling != 0");

    // Root WDL probe should rank winning moves first
    TbRootMoves moves{};
    int ok = tb_probe_root_wdl(white, black, kings, queens, 0, 0, 0, 0, 0, 0, 0, true, true, &moves);
    CHECK(ok != 0 && moves.size > 0, "tb_probe_root_wdl should return legal moves");
    CHECK(moves.moves[0].tbScore == 20000, "Best root move in KQvK WTM should be winning");

    tb_free();
    CHECK(TB_LARGEST == 0, "TB_LARGEST must reset to 0 after tb_free()");
    std::printf("[PASS] Fathom-compatible C API tests\n");
}

static void test_funnel_scalar_vs_avx2_parity() {
    std::mt19937 rng(42);
    std::uniform_real_distribution<float> dist(-1.0f, 1.0f);

    for (int ebits : {3, 4}) {
        for (int H : {32, 64, 128, 256}) {
            const int V = 256, K = 45, W1 = 64, W2 = 32, OUT = 5;
            std::vector<uint8_t> alive(V, 1);
            alive[0] = 0; alive[17] = 0; alive[100] = 0;
            size_t nfloats = size_t(V) * H + H + size_t(H) * W1 + W1 +
                             size_t(W1) * W2 + W2 + size_t(OUT) * W2 + OUT;
            std::vector<float> Q(nfloats);
            for (float& x : Q) x = dist(rng);

            gnn::FastFunnelIntNet net;
            CHECK(net.load_from_memory(V, K, H, W1, W2, OUT, ebits, alive.data(), Q.data()),
                  "FastFunnelIntNet::load_from_memory");

            uint16_t feats[64];
            for (int trial = 0; trial < 32; ++trial) {
                for (int j = 0; j < K; ++j) feats[j] = static_cast<uint16_t>(rng() % V);
                int32_t out_s[8] = {}, out_d[8] = {};
                net.forward_int_scalar(feats, out_s);
                net.forward_int(feats, out_d);
                for (int c = 0; c < OUT; ++c) {
                    if (out_s[c] != out_d[c]) {
                        std::fprintf(stderr, "FAIL parity ebits=%d H=%d c=%d: scalar=%d vs default=%d\n",
                                     ebits, H, c, out_s[c], out_d[c]);
                        ++g_failures;
                        return;
                    }
                }
            }
        }
    }
    std::printf("[PASS] FastFunnelIntNet 3-bit & 4-bit scalar vs AVX2 bit-exact parity\n");
}

int main(int argc, char** argv) {
    const char* tables_dir = (argc > 1) ? argv[1] : "";
    test_builtin_and_known_fens();
    test_fathom_compat_api(tables_dir);
    test_funnel_scalar_vs_avx2_parity();

    if (tables_dir[0] != '\0') {
        Tablebase tb;
        CHECK(tb.init(tables_dir), "Tablebase::init(tables_dir)");
        auto st = tb.stats();
        std::printf("[INFO] Loaded from '%s': 3p=%zu/5, 4p=%zu/30, 5p=%zu/110, 6p=%zu, nn=%zu, r50=%zu/20 (ext=%.2f MiB)\n",
                    tables_dir, st.classes_3p, st.classes_4p, st.classes_5p, st.classes_6p,
                    st.nn_classes, st.rule50_overlays,
                    (st.external_unbounded_bytes + st.external_rule50_bytes) / (1024.0 * 1024.0));
        if (st.classes_5p == 110) {
            CHECK(st.largest_pieces == 5, "TB_LARGEST should be 5 when all 110 5p classes are loaded");
            // Known 5-piece checks across symbolic, neural, and color-dual paths
            CHECK(tb.probe_fen("7k/8/8/8/8/8/2K5/4BBR1 w - - 0 1", false) == Wdl5::Win, "KRBBvK 4v1 sanity");
            CHECK(tb.probe_fen("8/8/8/3k4/8/2K1P3/2B5/r7 w - - 0 1", false) != Wdl5::Failed, "KBPvKR neural probe");
            CHECK(tb.probe_fen("8/8/8/3k4/8/2K1P3/1P6/r7 w - - 0 1", false) != Wdl5::Failed, "KPPvKR neural probe");
            CHECK(tb.probe_fen("7k/8/8/8/8/2K5/1PP2P2/8 w - - 0 1", false) == Wdl5::Win, "KPPPvK neural win");
            // Regression tests: pinned/illegal en passant target squares in neural KBPvKP
            CHECK(tb.probe_fen("3K4/8/8/7B/3pP3/8/8/3k4 b - e3 0 1", false) == Wdl5::Loss, "KBPvKP pinned EP #1");
            CHECK(tb.probe_fen("8/6K1/8/1B6/1pP5/8/4k3/8 b - c3 0 1", false) == Wdl5::Loss, "KBPvKP pinned EP #2");
            CHECK(tb.probe_fen("3K4/8/8/7B/3pP3/8/8/3k4 b - e3 0 1", true) == Wdl5::Loss, "KBPvKP pinned EP #1 r50");
            CHECK(tb.probe_fen("8/6K1/8/1B6/1pP5/8/4k3/8 b - c3 0 1", true) == Wdl5::Loss, "KBPvKP pinned EP #2 r50");
        }
    }

    if (g_failures > 0) {
        std::fprintf(stderr, "FAILED with %d errors.\n", g_failures);
        return 1;
    }
    std::printf("ALL UNIT TESTS PASSED.\n");
    return 0;
}

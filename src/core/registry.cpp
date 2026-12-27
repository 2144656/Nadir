#include "registry.hpp"
#include "bitboards.hpp"
#include "canonical.hpp"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

namespace syz {

namespace {
thread_local std::vector<size_t> g_tls_init_stack;
}  // namespace

EndgameRegistry::~EndgameRegistry() {
    destroy_all();
}

bool EndgameRegistry::register_decoder(const DecoderSpec* spec, bool optional_external) {
    if (!spec || !spec->material || !spec->eval) return false;
    std::string mat(spec->material);
    if (by_material.find(mat) != by_material.end()) {
        std::fprintf(stderr, "[EndgameRegistry] Duplicate decoder registration: %s\n", mat.c_str());
        return false;
    }
    by_material[mat] = entries.size();
    entries.push_back(Entry{spec, nullptr, optional_external});
    init_states.emplace_back(0);
    return true;
}

bool EndgameRegistry::register_or_replace(const DecoderSpec* spec, bool optional_external) {
    if (!spec || !spec->material || !spec->eval) return false;
    std::string mat(spec->material);
    auto it = by_material.find(mat);
    if (it != by_material.end()) {
        size_t idx = it->second;
        if (entries[idx].spec && entries[idx].spec->destroy && entries[idx].ctx) {
            entries[idx].spec->destroy(entries[idx].ctx);
            entries[idx].ctx = nullptr;
        }
        entries[idx] = Entry{spec, nullptr, optional_external};
        init_states[idx].store(0, std::memory_order_release);
        return true;
    }
    return register_decoder(spec, optional_external);
}

bool EndgameRegistry::ensure_initialized_idx(size_t idx) const {
    if (idx >= entries.size()) return false;
    uint8_t cur = init_states[idx].load(std::memory_order_acquire);
    if (cur == 2) return true;
    if (cur == 3) return false;
    for (size_t active : g_tls_init_stack) {
        if (active == idx) return true;
    }
    const Entry& e = entries[idx];
    std::unique_lock<std::mutex> lk(init_mu);
    while (init_states[idx].load(std::memory_order_acquire) == 1) {
        init_cv.wait(lk);
    }
    uint8_t st = init_states[idx].load(std::memory_order_acquire);
    if (st == 2) return true;
    if (st == 3) return false;
    if (!e.spec->init) {
        init_states[idx].store(2, std::memory_order_release);
        init_cv.notify_all();
        return true;
    }
    init_states[idx].store(1, std::memory_order_release);
    lk.unlock();

    g_tls_init_stack.push_back(idx);
    bool ok = e.spec->init(&const_cast<Entry&>(e).ctx, init_data_dir.c_str(), this);
    g_tls_init_stack.pop_back();

    lk.lock();
    init_states[idx].store(ok ? 2 : 3, std::memory_order_release);
    init_cv.notify_all();
    if (!ok && !e.optional_external) {
        std::fprintf(stderr, "[EndgameRegistry] init failed for %s\n", e.spec->material);
    }
    return ok;
}

bool EndgameRegistry::ensure_initialized(const Entry& e) const {
    if (entries.empty()) return false;
    size_t idx = static_cast<size_t>(&e - entries.data());
    return ensure_initialized_idx(idx);
}

void EndgameRegistry::ensure_all_initialized() const {
    for (size_t i = 0; i < entries.size(); ++i) {
        if (!ensure_initialized_idx(i) && !entries[i].optional_external) {
            std::fprintf(stderr, "[EndgameRegistry] FATAL: lazy init failed for %s\n",
                         entries[i].spec->material);
            std::abort();
        }
    }
}

bool EndgameRegistry::init_all(const char* data_dir, WdlMode expected_mode,
                               bool allow_missing_optional) {
    mode = expected_mode;
    init_data_dir = data_dir ? data_dir : "";
    (void)BB();
    (void)SYM();
    for (size_t i = 0; i < entries.size(); ++i) {
        const auto& e = entries[i];
        if (e.spec->supported_mode != expected_mode) {
            std::fprintf(stderr, "[EndgameRegistry] WdlMode mismatch for %s (expected %s, got %s)\n",
                         e.spec->material, wdl_mode_name(expected_mode),
                         wdl_mode_name(e.spec->supported_mode));
            return false;
        }
    }

    auto piece_count = [](const char* mat) {
        int n = 0;
        for (const char* p = mat; *p; ++p) {
            if (*p != 'v') ++n;
        }
        return n;
    };

    // Wave 1: 3p + 4p decoders sequentially (~4 ms total)
    lazy_mode = false;
    std::vector<size_t> wave2;
    for (size_t i = 0; i < entries.size(); ++i) {
        if (piece_count(entries[i].spec->material) <= 4) {
            if (!ensure_initialized_idx(i)) {
                if (!(allow_missing_optional && entries[i].optional_external)) return false;
            }
        } else {
            wave2.push_back(i);
        }
    }

    // Wave 2: 5p+ decoders in parallel (heaviest init first)
    auto priority_rank = [&](size_t idx) -> int {
        std::string m(entries[idx].spec->material);
        if (m == "KBPvKN") return 0;
        if (m == "KBPvKB") return 1;
        if (m == "KBNvKN") return 2;
        if (m == "KNNvKP") return 3;
        if (m == "KBPvKQ") return 4;
        if (m.find('P') == std::string::npos) return 5;
        return 6;
    };
    std::stable_sort(wave2.begin(), wave2.end(),
                     [&](size_t a, size_t b) { return priority_rank(a) < priority_rank(b); });

    if (!wave2.empty()) {
        lazy_mode = true;
        std::atomic<size_t> next{0};
        std::atomic<bool> ok{true};
        unsigned nthreads = std::min<unsigned>(
            8u, std::max<unsigned>(1u, std::thread::hardware_concurrency()));
        nthreads = std::min<unsigned>(nthreads, static_cast<unsigned>(wave2.size()));
        auto worker = [&]() {
            for (;;) {
                size_t k = next.fetch_add(1, std::memory_order_relaxed);
                if (k >= wave2.size() || !ok.load(std::memory_order_relaxed)) break;
                size_t idx = wave2[k];
                if (!ensure_initialized_idx(idx)) {
                    if (!(allow_missing_optional && entries[idx].optional_external)) {
                        ok.store(false, std::memory_order_relaxed);
                    }
                }
            }
        };
        std::vector<std::thread> threads;
        for (unsigned t = 1; t < nthreads; ++t) threads.emplace_back(worker);
        worker();
        for (auto& th : threads) th.join();
        lazy_mode = false;
        if (!ok.load()) return false;
    }
    return true;
}

bool EndgameRegistry::init_lazy(const char* data_dir, WdlMode expected_mode) {
    mode = expected_mode;
    init_data_dir = data_dir ? data_dir : "";
    (void)BB();
    (void)SYM();
    lazy_mode = true;
    for (size_t i = 0; i < entries.size(); ++i) {
        const auto& e = entries[i];
        if (e.spec->supported_mode != expected_mode) {
            std::fprintf(stderr, "[EndgameRegistry] WdlMode mismatch for %s (expected %s, got %s)\n",
                         e.spec->material, wdl_mode_name(expected_mode),
                         wdl_mode_name(e.spec->supported_mode));
            return false;
        }
        if (!e.spec->init) {
            init_states[i].store(2, std::memory_order_relaxed);
        }
    }
    return true;
}

void EndgameRegistry::destroy_all() {
    for (size_t k = entries.size(); k-- > 0;) {
        auto& e = entries[k];
        if (e.spec && e.spec->destroy && e.ctx) {
            e.spec->destroy(e.ctx);
            e.ctx = nullptr;
        }
        init_states[k].store(0, std::memory_order_relaxed);
    }
}

bool EndgameRegistry::has_material(const std::string& mat) const {
    if (mat == "KvK") return true;
    if (by_material.find(mat) != by_material.end()) return true;
    std::string dual = MaterialClass::color_dual_name(mat);
    return by_material.find(dual) != by_material.end();
}

bool EndgameRegistry::is_ready(const std::string& mat) const {
    if (mat == "KvK") return true;
    auto check = [&](const std::string& m) -> bool {
        auto it = by_material.find(m);
        if (it == by_material.end()) return false;
        size_t idx = it->second;
        uint8_t st = init_states[idx].load(std::memory_order_acquire);
        if (st == 2) return true;
        if (st == 3) return false;
        return lazy_mode && ensure_initialized_idx(idx);
    };
    return check(mat) || check(MaterialClass::color_dual_name(mat));
}

const EndgameRegistry::Entry* EndgameRegistry::find(const std::string& mat) const {
    auto it = by_material.find(mat);
    if (it != by_material.end()) {
        size_t idx = it->second;
        uint8_t st = init_states[idx].load(std::memory_order_acquire);
        if (st == 3) return nullptr;
        if (st != 2) {
            if (!lazy_mode || !ensure_initialized_idx(idx)) return nullptr;
        }
        return &entries[idx];
    }
    return nullptr;
}

uint8_t EndgameRegistry::try_eval_position(const Position& pos) const {
    if (pos.n_pieces == 2) return WDL_DRAW;

    std::string mat = MaterialClass::material_string_of(pos);
    auto it = by_material.find(mat);
    if (it != by_material.end()) {
        size_t idx = it->second;
        uint8_t st = init_states[idx].load(std::memory_order_acquire);
        if (st == 3) return WDL_ABSTAIN;
        if (st != 2) {
            if (!lazy_mode || !ensure_initialized_idx(idx)) return WDL_ABSTAIN;
        }
        const Entry& e = entries[idx];
        Position norm = pos;
        normalize_piece_order(norm);
        uint8_t v = e.spec->eval(e.ctx, &norm);
        return (v <= WDL_WIN) ? v : WDL_ABSTAIN;
    }

    std::string dual = MaterialClass::color_dual_name(mat);
    auto it_dual = by_material.find(dual);
    if (it_dual != by_material.end()) {
        size_t idx = it_dual->second;
        uint8_t st = init_states[idx].load(std::memory_order_acquire);
        if (st == 3) return WDL_ABSTAIN;
        if (st != 2) {
            if (!lazy_mode || !ensure_initialized_idx(idx)) return WDL_ABSTAIN;
        }
        const Entry& e = entries[idx];
        Position flipped = flip_color_dual(pos);
        uint8_t v = e.spec->eval(e.ctx, &flipped);
        return (v <= WDL_WIN) ? v : WDL_ABSTAIN;
    }

    return WDL_ABSTAIN;
}

uint8_t EndgameRegistry::eval_position(const Position& pos) const {
    uint8_t v = try_eval_position(pos);
    if (v > WDL_WIN) {
        std::string mat = MaterialClass::material_string_of(pos);
        std::fprintf(stderr, "[EndgameRegistry] FATAL: failed evaluating material %s (FEN=%s)\n",
                     mat.c_str(), to_fen(pos).c_str());
        std::abort();
    }
    return v;
}

size_t EndgameRegistry::total_external_bytes() const {
    size_t tot = 0;
    for (size_t i = 0; i < entries.size(); ++i) {
        const auto& e = entries[i];
        if (e.spec && e.spec->external_data_bytes &&
            init_states[i].load(std::memory_order_acquire) == 2) {
            tot += e.spec->external_data_bytes(e.ctx);
        }
    }
    return tot;
}

size_t EndgameRegistry::ready_count() const {
    size_t n = 0;
    for (size_t i = 0; i < entries.size(); ++i) {
        if (init_states[i].load(std::memory_order_acquire) == 2) ++n;
    }
    return n;
}

}  // namespace syz

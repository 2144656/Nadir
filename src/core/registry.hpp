#pragma once

#include "types.hpp"
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace syz {

struct EndgameRegistry;

// Uniform Decoder C ABI.
// - eval returns 0 (Loss), 1 (Draw), or 2 (Win) from side-to-move perspective.
// - Final decoders must NEVER return WDL_ABSTAIN (255).
struct DecoderSpec {
    const char* material;                          // Canonical material string, e.g. "KBNvKR"
    WdlMode supported_mode;                        // UNBOUNDED or FIFTY_MOVE
    bool (*init)(void** ctx, const char* data_dir, const EndgameRegistry* reg);
    void (*destroy)(void* ctx);
    uint8_t (*eval)(const void* ctx, const Position* pos);
    size_t (*external_data_bytes)(const void* ctx); // optional (may be nullptr)
};

// Thread-safe registry holding initialized endgame decoders with automatic
// color-dual lookup for captures, promotions, and sub-endgame transitions.
struct EndgameRegistry {
    struct Entry {
        const DecoderSpec* spec = nullptr;
        void* ctx = nullptr;
        bool optional_external = false;
    };

    WdlMode mode = WdlMode::UNBOUNDED;
    std::string init_data_dir;
    bool lazy_mode = false;
    mutable std::mutex init_mu;
    mutable std::condition_variable init_cv;
    std::vector<Entry> entries;
    // 0 = uninitialized, 1 = initializing, 2 = ready, 3 = failed/unavailable (parallel to entries)
    mutable std::deque<std::atomic<uint8_t>> init_states;
    std::unordered_map<std::string, size_t> by_material;

    EndgameRegistry() = default;
    ~EndgameRegistry();

    EndgameRegistry(const EndgameRegistry&) = delete;
    EndgameRegistry& operator=(const EndgameRegistry&) = delete;

    // Register a decoder specification. Fails if material already exists.
    bool register_decoder(const DecoderSpec* spec, bool optional_external = false);

    // Register or replace an existing decoder for the same material (before init).
    bool register_or_replace(const DecoderSpec* spec, bool optional_external = false);

    // Initialize all registered decoders eagerly.
    // If allow_missing_optional is true, entries marked optional_external whose data files
    // are not found in data_dir are skipped cleanly instead of failing init_all.
    bool init_all(const char* data_dir, WdlMode expected_mode = WdlMode::UNBOUNDED,
                  bool allow_missing_optional = false);

    // Configure thread-safe per-class lazy initialization.
    bool init_lazy(const char* data_dir, WdlMode expected_mode = WdlMode::UNBOUNDED);

    bool ensure_initialized_idx(size_t idx) const;
    bool ensure_initialized(const Entry& e) const;
    void ensure_all_initialized() const;
    void destroy_all();

    bool has_material(const std::string& mat) const;
    bool is_ready(const std::string& mat) const;
    const Entry* find(const std::string& mat) const;

    // Non-aborting probe: returns WDL_LOSS/DRAW/WIN, or WDL_ABSTAIN if material is unavailable.
    uint8_t try_eval_position(const Position& pos) const;

    // Strict probe for internal sub-endgame calls (aborts if missing or invalid).
    uint8_t eval_position(const Position& pos) const;
    uint8_t eval_subposition(const Position& pos) const { return eval_position(pos); }

    static inline uint8_t eval_direct(const Entry& e, const Position& pos) noexcept {
        return e.spec->eval(e.ctx, &pos);
    }

    size_t total_external_bytes() const;
    size_t ready_count() const;
};

}  // namespace syz

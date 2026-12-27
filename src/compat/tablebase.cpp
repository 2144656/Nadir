#include "../../include/nadir/tablebase.hpp"

#include "../core/bitboards.hpp"
#include "../core/bits.hpp"
#include "../core/canonical.hpp"
#include "../core/legality.hpp"
#include "../core/registry.hpp"
#include "../nn/nndec_decoder.hpp"
#include "../nn/r50_overlay.hpp"
#include "../decoders/3p/decoders_3p.hpp"
#include "../decoders/4p/decoders_4p.hpp"
#include "../decoders/5p/decoders_5p.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace fs = std::filesystem;

namespace nadir {

namespace {

static inline uint32_t make_mat_sig(const syz::Position& p) noexcept {
    uint32_t s = static_cast<uint32_t>(p.n_pieces) << 24;
    for (int i = 2; i < p.n_pieces; ++i) {
        s |= static_cast<uint32_t>(p.piece[i] & 0xFu) << (4 * (i - 2));
    }
    return s;
}

static uint32_t make_mat_sig_from_mc(const syz::MaterialClass& mc) noexcept {
    syz::Position p{};
    p.n_pieces = mc.n_pieces;
    for (int i = 0; i < mc.n_pieces; ++i) {
        p.piece[i] = mc.piece[i];
        p.sq[i] = static_cast<uint8_t>(i);
    }
    syz::normalize_piece_order(p);
    return make_mat_sig(p);
}

static bool bitboards_to_position(uint64_t white, uint64_t black,
                                  uint64_t kings, uint64_t queens, uint64_t rooks,
                                  uint64_t bishops, uint64_t knights, uint64_t pawns,
                                  unsigned ep, bool white_to_move,
                                  syz::Position& out) noexcept {
    uint64_t occ = white | black;
    int n = syz::popcount64(occ);
    if (n < 2 || n > syz::MAX_PIECES) return false;
    uint64_t wk = white & kings;
    uint64_t bk = black & kings;
    if (syz::popcount64(wk) != 1 || syz::popcount64(bk) != 1) return false;

    out = syz::Position{};
    out.n_pieces = static_cast<uint8_t>(n);
    out.white_to_move = white_to_move;
    out.ep_sq = (ep > 0 && ep < 64) ? static_cast<int8_t>(ep) : syz::NO_EP;

    out.sq[0] = static_cast<uint8_t>(syz::ctz64(wk));
    out.piece[0] = syz::make_piece(syz::WHITE, syz::PT_KING);
    out.sq[1] = static_cast<uint8_t>(syz::ctz64(bk));
    out.piece[1] = syz::make_piece(syz::BLACK, syz::PT_KING);

    int idx = 2;
    auto push_bb = [&](uint64_t bb, syz::Color c, syz::PieceType pt) {
        uint8_t pc = syz::make_piece(c, pt);
        while (bb) {
            out.sq[idx] = static_cast<uint8_t>(syz::pop_lsb(bb));
            out.piece[idx] = pc;
            ++idx;
        }
    };
    push_bb(white & queens,  syz::WHITE, syz::PT_QUEEN);
    push_bb(white & rooks,   syz::WHITE, syz::PT_ROOK);
    push_bb(white & bishops, syz::WHITE, syz::PT_BISHOP);
    push_bb(white & knights, syz::WHITE, syz::PT_KNIGHT);
    push_bb(white & pawns,   syz::WHITE, syz::PT_PAWN);
    push_bb(black & queens,  syz::BLACK, syz::PT_QUEEN);
    push_bb(black & rooks,   syz::BLACK, syz::PT_ROOK);
    push_bb(black & bishops, syz::BLACK, syz::PT_BISHOP);
    push_bb(black & knights, syz::BLACK, syz::PT_KNIGHT);
    push_bb(black & pawns,   syz::BLACK, syz::PT_PAWN);

    return idx == n;
}

// The exact 20 five-piece endgames with non-zero 50-move divergence (verified by census).
static const std::array<const char*, 20> kRule50Classes5p = {
    "KBBvKN", "KBBvKQ", "KBNvKN", "KNNvKQ", "KRBvKR", "KQRvKQ",
    "KNNvKP", "KBBvKP", "KRPvKQ", "KQPvKQ", "KRPvKP", "KPPvKP",
    "KQPvKP", "KPPvKQ", "KBPvKN", "KBNvKP", "KNPvKN", "KRPvKB",
    "KQRvKP", "KNPvKQ",
};

static bool is_valid_material_stem(const std::string& stem, syz::MaterialClass& mc) {
    if (stem.size() < 4 || stem.size() > 7) return false;
    return syz::MaterialClass::parse(stem, mc);
}

}  // namespace

struct Tablebase::Impl {
    syz::EndgameRegistry reg;
    std::vector<std::unique_ptr<gnn::DynamicNNDecSpec>> dyn_nn_specs;
    std::unordered_set<std::string> nn_materials;

    struct R50Entry {
        std::unique_ptr<gnn::R50Overlay> overlay;
        gnn::SubDecoderCache sub3;
    };
    std::unordered_map<std::string, R50Entry> r50_by_mat;

    struct FastSlot {
        const syz::EndgameRegistry::Entry* unb_entry = nullptr;
        const R50Entry* r50_entry = nullptr;
        bool flip_unb = false;
        bool flip_r50 = false;
    };
    std::unordered_map<uint32_t, FastSlot> fast_slots;

    bool rule50_enabled = false;
    TablebaseStats cached_stats{};

    static uint8_t sub5_trampoline(const void* ctx, const syz::Position& pos) {
        const auto* self = static_cast<const Impl*>(ctx);
        Wdl5 r = self->probe_wdl5_impl(pos);
        return (r == Wdl5::Failed) ? 2u : static_cast<uint8_t>(r);
    }

    static uint8_t unb_trampoline(const void* ctx, const syz::Position& pos) {
        const auto* self = static_cast<const Impl*>(ctx);
        Wdl r = self->probe_wdl_unbounded_impl(pos);
        return (r == Wdl::Failed) ? syz::WDL_DRAW : static_cast<uint8_t>(r);
    }

    Wdl probe_wdl_unbounded_impl(const syz::Position& pos) const noexcept {
        if (pos.n_pieces == 2) return Wdl::Draw;
        syz::Position norm = pos;
        syz::normalize_piece_order(norm);
        const uint32_t sig = make_mat_sig(norm);
        auto it = fast_slots.find(sig);
        if (it != fast_slots.end() && it->second.unb_entry) {
            const auto& slot = it->second;
            if (!slot.flip_unb) {
                return static_cast<Wdl>(syz::EndgameRegistry::eval_direct(*slot.unb_entry, norm));
            }
            syz::Position flipped = syz::flip_color_dual(norm);
            return static_cast<Wdl>(syz::EndgameRegistry::eval_direct(*slot.unb_entry, flipped));
        }
        uint8_t v = reg.try_eval_position(norm);
        return (v <= syz::WDL_WIN) ? static_cast<Wdl>(v) : Wdl::Failed;
    }

    Wdl5 probe_wdl5_impl(const syz::Position& pos) const noexcept {
        if (pos.n_pieces == 2) return Wdl5::Draw;
        syz::Position norm = pos;
        syz::normalize_piece_order(norm);
        const uint32_t sig = make_mat_sig(norm);
        auto it = fast_slots.find(sig);
        if (it != fast_slots.end()) {
            const auto& slot = it->second;
            if (rule50_enabled && slot.r50_entry) {
                const auto& r50 = *slot.r50_entry;
                uint8_t w5;
                if (!slot.flip_r50) {
                    w5 = r50.overlay->eval(norm, &sub5_trampoline, this,
                                           &unb_trampoline, this, &reg, &r50.sub3);
                } else {
                    syz::Position flipped = syz::flip_color_dual(norm);
                    w5 = r50.overlay->eval(flipped, &sub5_trampoline, this,
                                           &unb_trampoline, this, &reg, &r50.sub3);
                }
                return (w5 <= 4u) ? static_cast<Wdl5>(w5) : Wdl5::Failed;
            }
            if (slot.unb_entry) {
                uint8_t w3;
                if (!slot.flip_unb) {
                    w3 = syz::EndgameRegistry::eval_direct(*slot.unb_entry, norm);
                } else {
                    syz::Position flipped = syz::flip_color_dual(norm);
                    w3 = syz::EndgameRegistry::eval_direct(*slot.unb_entry, flipped);
                }
                return (w3 <= syz::WDL_WIN) ? static_cast<Wdl5>(w3 << 1) : Wdl5::Failed;
            }
        }
        uint8_t v = reg.try_eval_position(norm);
        return (v <= syz::WDL_WIN) ? static_cast<Wdl5>(v << 1) : Wdl5::Failed;
    }

    void discover_dir(const fs::path& dir,
                      std::unordered_map<std::string, std::string>& nndec_files,
                      std::unordered_map<std::string, std::string>& r50_files) {
        std::error_code ec;
        if (!fs::exists(dir, ec) || !fs::is_directory(dir, ec)) return;
        for (const auto& ent : fs::directory_iterator(dir, ec)) {
            if (!ent.is_regular_file(ec)) continue;
            fs::path p = ent.path();
            std::string ext = p.extension().string();
            std::string stem = p.stem().string();
            syz::MaterialClass mc;
            if (ext == ".nndec" && is_valid_material_stem(stem, mc)) {
                nndec_files[mc.name] = p.string();
            } else if ((ext == ".r50" || ext == ".nndec5") && is_valid_material_stem(stem, mc)) {
                // Prefer .r50 if both exist
                if (ext == ".r50" || r50_files.find(mc.name) == r50_files.end()) {
                    r50_files[mc.name] = p.string();
                }
            }
        }
    }

    void rebuild_fast_slots_and_stats() {
        fast_slots.clear();
        cached_stats = TablebaseStats{};

        for (size_t i = 0; i < reg.entries.size(); ++i) {
            if (reg.init_states[i].load(std::memory_order_acquire) != 2) continue;
            const auto& e = reg.entries[i];
            syz::MaterialClass mc;
            if (!syz::MaterialClass::parse(e.spec->material, mc)) continue;

            if (mc.n_pieces == 3) ++cached_stats.classes_3p;
            else if (mc.n_pieces == 4) ++cached_stats.classes_4p;
            else if (mc.n_pieces == 5) ++cached_stats.classes_5p;
            else if (mc.n_pieces == 6) ++cached_stats.classes_6p;

            if (nn_materials.count(mc.name)) ++cached_stats.nn_classes;

            uint32_t sig = make_mat_sig_from_mc(mc);
            fast_slots[sig].unb_entry = &e;
            fast_slots[sig].flip_unb = false;

            std::string dual_name = syz::MaterialClass::color_dual_name(mc.name);
            if (dual_name != mc.name) {
                syz::MaterialClass dmc;
                if (syz::MaterialClass::parse(dual_name, dmc)) {
                    uint32_t dsig = make_mat_sig_from_mc(dmc);
                    fast_slots[dsig].unb_entry = &e;
                    fast_slots[dsig].flip_unb = true;
                }
            }
        }

        for (const auto& kv : r50_by_mat) {
            const std::string& mat = kv.first;
            const R50Entry& r50 = kv.second;
            cached_stats.external_rule50_bytes += r50.overlay->file_bytes;
            ++cached_stats.rule50_overlays;

            syz::MaterialClass mc;
            if (!syz::MaterialClass::parse(mat, mc)) continue;
            uint32_t sig = make_mat_sig_from_mc(mc);
            fast_slots[sig].r50_entry = &r50;
            fast_slots[sig].flip_r50 = false;

            std::string dual_name = syz::MaterialClass::color_dual_name(mc.name);
            if (dual_name != mc.name) {
                syz::MaterialClass dmc;
                if (syz::MaterialClass::parse(dual_name, dmc)) {
                    uint32_t dsig = make_mat_sig_from_mc(dmc);
                    fast_slots[dsig].r50_entry = &r50;
                    fast_slots[dsig].flip_r50 = true;
                }
            }
        }

        cached_stats.external_unbounded_bytes = reg.total_external_bytes();

        if (cached_stats.classes_3p == 5) {
            cached_stats.largest_pieces = 3;
            if (cached_stats.classes_4p == 30) {
                cached_stats.largest_pieces = 4;
                if (cached_stats.classes_5p == 110) {
                    cached_stats.largest_pieces = 5;
                }
            }
        } else {
            cached_stats.largest_pieces = 2;
        }

        bool all_r50 = true;
        for (const char* mat : kRule50Classes5p) {
            if (r50_by_mat.find(mat) == r50_by_mat.end()) {
                all_r50 = false;
                break;
            }
        }
        cached_stats.rule50_complete_5p = (rule50_enabled && all_r50);
    }
};

Tablebase::Tablebase() : impl_(std::make_unique<Impl>()) {}
Tablebase::~Tablebase() = default;

void Tablebase::reset() {
    impl_ = std::make_unique<Impl>();
}

bool Tablebase::init(const std::string& tables_dir, const InitOptions& opts) {
    reset();
    auto& d = *impl_;
    d.rule50_enabled = opts.load_rule50;

    if (!syz::register_3p_decoders(d.reg)) return false;
    if (!syz::register_4p_decoders(d.reg)) return false;
    if (!syz::register_5p_decoders(d.reg)) return false;

    // Discover external .nndec and .r50/.nndec5 files in tables_dir (flat or structured subdirs).
    std::unordered_map<std::string, std::string> nndec_files;
    std::unordered_map<std::string, std::string> r50_files;
    if (!tables_dir.empty()) {
        fs::path root(tables_dir);
        d.discover_dir(root, nndec_files, r50_files);
        d.discover_dir(root / "unbounded", nndec_files, r50_files);
        if (opts.load_rule50) {
            d.discover_dir(root / "rule50", nndec_files, r50_files);
        }
    }

    // Dynamically register or replace any class that has an external .nndec file.
    for (const auto& kv : nndec_files) {
        auto holder = gnn::DynamicNNDecSpec::create(kv.first, kv.second);
        if (!holder) return false;
        d.reg.register_or_replace(&holder->spec, /*optional_external=*/true);
        d.nn_materials.insert(kv.first);
        d.dyn_nn_specs.push_back(std::move(holder));
    }

    const char* dir_cstr = tables_dir.empty() ? nullptr : tables_dir.c_str();
    if (!d.reg.init_all(dir_cstr, syz::WdlMode::UNBOUNDED, opts.allow_partial_5p)) return false;

    // Load Rule-50 overlays (only after base registry is initialized so SubDecoderCache builds cleanly).
    if (opts.load_rule50 && !r50_files.empty()) {
        for (const auto& kv : r50_files) {
            auto ov = std::make_unique<gnn::R50Overlay>();
            if (!ov->load_file(kv.first, kv.second)) {
                std::fprintf(stderr, "[Tablebase] Failed loading Rule-50 overlay %s from %s\n",
                             kv.first.c_str(), kv.second.c_str());
                return false;
            }
            Impl::R50Entry entry;
            entry.sub3 = gnn::SubDecoderCache::build(ov->mc, d.reg);
            entry.overlay = std::move(ov);
            d.r50_by_mat[kv.first] = std::move(entry);
        }
    }

    d.rebuild_fast_slots_and_stats();
    return true;
}

Wdl Tablebase::probe_wdl_unbounded(const syz::Position& pos) const noexcept {
    return impl_->probe_wdl_unbounded_impl(pos);
}

Wdl5 Tablebase::probe_wdl5(const syz::Position& pos) const noexcept {
    return impl_->probe_wdl5_impl(pos);
}

Wdl5 Tablebase::probe_bitboards(uint64_t white, uint64_t black,
                                uint64_t kings, uint64_t queens, uint64_t rooks,
                                uint64_t bishops, uint64_t knights, uint64_t pawns,
                                unsigned rule50, unsigned castling, unsigned ep,
                                bool white_to_move, bool use_rule50) const noexcept {
    if (castling != 0u || rule50 != 0u) return Wdl5::Failed;
    syz::Position pos{};
    if (!bitboards_to_position(white, black, kings, queens, rooks, bishops, knights, pawns,
                               ep, white_to_move, pos)) {
        return Wdl5::Failed;
    }
    if (use_rule50 && impl_->rule50_enabled) {
        return impl_->probe_wdl5_impl(pos);
    }
    Wdl w3 = impl_->probe_wdl_unbounded_impl(pos);
    return (w3 == Wdl::Failed) ? Wdl5::Failed : static_cast<Wdl5>(static_cast<uint8_t>(w3) << 1);
}

Wdl5 Tablebase::probe_fen(const std::string& fen, bool use_rule50) const {
    syz::Position pos{};
    if (!syz::from_fen(fen, pos) || !syz::is_locally_legal(pos)) return Wdl5::Failed;
    if (use_rule50 && impl_->rule50_enabled) {
        return impl_->probe_wdl5_impl(pos);
    }
    Wdl w3 = impl_->probe_wdl_unbounded_impl(pos);
    return (w3 == Wdl::Failed) ? Wdl5::Failed : static_cast<Wdl5>(static_cast<uint8_t>(w3) << 1);
}

unsigned Tablebase::largest_pieces() const noexcept {
    return impl_->cached_stats.largest_pieces;
}

bool Tablebase::has_material(const std::string& mat) const {
    return impl_->reg.is_ready(mat);
}

bool Tablebase::has_rule50_overlay(const std::string& mat) const {
    if (impl_->r50_by_mat.count(mat)) return true;
    return impl_->r50_by_mat.count(syz::MaterialClass::color_dual_name(mat)) != 0;
}

bool Tablebase::is_rule50_enabled() const noexcept {
    return impl_->rule50_enabled;
}

TablebaseStats Tablebase::stats() const {
    return impl_->cached_stats;
}

std::vector<std::string> Tablebase::loaded_materials() const {
    std::vector<std::string> out;
    for (size_t i = 0; i < impl_->reg.entries.size(); ++i) {
        if (impl_->reg.init_states[i].load(std::memory_order_acquire) == 2) {
            out.emplace_back(impl_->reg.entries[i].spec->material);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

const syz::EndgameRegistry& Tablebase::registry() const noexcept {
    return impl_->reg;
}

}  // namespace nadir

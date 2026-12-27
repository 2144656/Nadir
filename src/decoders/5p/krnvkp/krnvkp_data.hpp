#pragma once
#include "../../../core/table_blob.hpp"
#include <cstddef>
#include <cstdint>
#include <mutex>
namespace syz::krnvkp_detail {
inline constexpr unsigned nw_threshold=135;
inline constexpr bool nw_flip=true;
inline constexpr unsigned loss_threshold=245;
inline constexpr bool loss_flip=true;
inline constexpr unsigned gate_mode=16;
inline syz::SyzBinContainer& container() { static syz::SyzBinContainer c; return c; }
inline size_t loaded_bytes() noexcept { return container().file_bytes; }
inline const uint64_t* nw_pres = nullptr;
inline size_t nw_pres_count = 0;
inline const uint16_t* nw_pre = nullptr;
inline size_t nw_pre_count = 0;
inline const uint32_t* nw_off = nullptr;
inline size_t nw_off_count = 0;
inline const uint8_t* nw_length = nullptr;
inline size_t nw_length_count = 0;
inline const uint8_t* nw_blob = nullptr;
inline size_t nw_blob_count = 0;
inline const uint32_t* nw_halves = nullptr;
inline size_t nw_halves_count = 0;
inline const uint32_t* nw_pairs = nullptr;
inline size_t nw_pairs_count = 0;
inline const uint64_t* loss_pres = nullptr;
inline size_t loss_pres_count = 0;
inline const uint16_t* loss_pre = nullptr;
inline size_t loss_pre_count = 0;
inline const uint32_t* loss_off = nullptr;
inline size_t loss_off_count = 0;
inline const uint8_t* loss_length = nullptr;
inline size_t loss_length_count = 0;
inline const uint8_t* loss_blob = nullptr;
inline size_t loss_blob_count = 0;
inline const uint32_t* loss_halves = nullptr;
inline size_t loss_halves_count = 0;
inline const uint32_t* loss_pairs = nullptr;
inline size_t loss_pairs_count = 0;
inline bool load_syzbin(const char* data_dir) {
    static std::mutex mu; std::lock_guard<std::mutex> lk(mu);
    auto& c = container();
    if (c.sections.size() == 14) return true;
    if (!c.load(data_dir, "KRNvKP.syzbin") || c.sections.size() != 14) return false;
    nw_pres = c.section_as<uint64_t>(0, &nw_pres_count);
    nw_pre = c.section_as<uint16_t>(1, &nw_pre_count);
    nw_off = c.section_as<uint32_t>(2, &nw_off_count);
    nw_length = c.section_as<uint8_t>(3, &nw_length_count);
    nw_blob = c.section_as<uint8_t>(4, &nw_blob_count);
    nw_halves = c.section_as<uint32_t>(5, &nw_halves_count);
    nw_pairs = c.section_as<uint32_t>(6, &nw_pairs_count);
    loss_pres = c.section_as<uint64_t>(7, &loss_pres_count);
    loss_pre = c.section_as<uint16_t>(8, &loss_pre_count);
    loss_off = c.section_as<uint32_t>(9, &loss_off_count);
    loss_length = c.section_as<uint8_t>(10, &loss_length_count);
    loss_blob = c.section_as<uint8_t>(11, &loss_blob_count);
    loss_halves = c.section_as<uint32_t>(12, &loss_halves_count);
    loss_pairs = c.section_as<uint32_t>(13, &loss_pairs_count);
    return true;
}
}  // namespace syz::krnvkp_detail

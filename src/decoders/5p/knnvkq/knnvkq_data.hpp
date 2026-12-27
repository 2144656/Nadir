#pragma once
#include "../../../core/table_blob.hpp"
#include <cstddef>
#include <cstdint>
#include <mutex>
namespace syz::knnvkq_data {
inline constexpr bool use_fork=true, nibble_dict=true;
inline constexpr unsigned mask_cut=1795;
#define KNNVKQ_NIBBLE 1
inline syz::SyzBinContainer& container() { static syz::SyzBinContainer c; return c; }
inline size_t loaded_bytes() noexcept { return container().file_bytes; }
inline const uint8_t* lengths = nullptr;
inline size_t lengths_count = 0;
inline const uint8_t* base8 = nullptr;
inline size_t base8_count = 0;
inline const uint8_t* row_blob = nullptr;
inline size_t row_blob_count = 0;
inline const uint64_t* mask_presence = nullptr;
inline size_t mask_presence_count = 0;
inline const uint16_t* mask_base = nullptr;
inline size_t mask_base_count = 0;
inline const uint8_t* mask_nibbles = nullptr;
inline size_t mask_nibbles_count = 0;
inline const uint32_t* loss_keys = nullptr;
inline size_t loss_keys_count = 0;
inline const uint64_t* support = nullptr;
inline size_t support_count = 0;
inline const uint16_t* support_prefix = nullptr;
inline size_t support_prefix_count = 0;
inline bool load_syzbin(const char* data_dir) {
    static std::mutex mu; std::lock_guard<std::mutex> lk(mu);
    auto& c = container();
    if (c.sections.size() == 9) return true;
    if (!c.load(data_dir, "KNNvKQ.syzbin") || c.sections.size() != 9) return false;
    lengths = c.section_as<uint8_t>(0, &lengths_count);
    base8 = c.section_as<uint8_t>(1, &base8_count);
    row_blob = c.section_as<uint8_t>(2, &row_blob_count);
    mask_presence = c.section_as<uint64_t>(3, &mask_presence_count);
    mask_base = c.section_as<uint16_t>(4, &mask_base_count);
    mask_nibbles = c.section_as<uint8_t>(5, &mask_nibbles_count);
    loss_keys = c.section_as<uint32_t>(6, &loss_keys_count);
    support = c.section_as<uint64_t>(7, &support_count);
    support_prefix = c.section_as<uint16_t>(8, &support_prefix_count);
    return true;
}
}  // namespace syz::knnvkq_data

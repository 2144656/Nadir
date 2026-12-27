#pragma once
#include "../../../core/table_blob.hpp"
#include <cstddef>
#include <cstdint>
#include <mutex>
namespace krpvkn_data {
inline constexpr int mode=2;
inline constexpr bool use_anchor=false;
inline constexpr int relative_mode=5;
inline constexpr unsigned common_count=256;
inline syz::SyzBinContainer& container() { static syz::SyzBinContainer c; return c; }
inline size_t loaded_bytes() noexcept { return container().file_bytes; }
inline const uint64_t* frame_bits = nullptr;
inline size_t frame_bits_count = 0;
inline const uint32_t* frame_prefix = nullptr;
inline size_t frame_prefix_count = 0;
inline const uint64_t* frame_rows = nullptr;
inline size_t frame_rows_count = 0;
inline const uint32_t* frame_base = nullptr;
inline size_t frame_base_count = 0;
inline const uint64_t* common_bits = nullptr;
inline size_t common_bits_count = 0;
inline const uint32_t* common_prefix = nullptr;
inline size_t common_prefix_count = 0;
inline const uint64_t* rare_bits = nullptr;
inline size_t rare_bits_count = 0;
inline const uint32_t* rare_prefix = nullptr;
inline size_t rare_prefix_count = 0;
inline const uint64_t* dict = nullptr;
inline size_t dict_count = 0;
inline const uint8_t* common_code = nullptr;
inline size_t common_code_count = 0;
inline const uint16_t* mid_code = nullptr;
inline size_t mid_code_count = 0;
inline const uint64_t* rare_mask = nullptr;
inline size_t rare_mask_count = 0;
inline const uint64_t* gate1_bits = nullptr;
inline size_t gate1_bits_count = 0;
inline const uint32_t* gate1_prefix = nullptr;
inline size_t gate1_prefix_count = 0;
inline const uint64_t* gate1_dict = nullptr;
inline size_t gate1_dict_count = 0;
inline const uint16_t* gate1_code = nullptr;
inline size_t gate1_code_count = 0;
inline const uint64_t* gate2_bits = nullptr;
inline size_t gate2_bits_count = 0;
inline const uint32_t* gate2_prefix = nullptr;
inline size_t gate2_prefix_count = 0;
inline const uint64_t* gate2_dict = nullptr;
inline size_t gate2_dict_count = 0;
inline const uint16_t* gate2_code = nullptr;
inline size_t gate2_code_count = 0;
inline const uint64_t* anchor_bits = nullptr;
inline size_t anchor_bits_count = 0;
inline const uint32_t* anchor_prefix = nullptr;
inline size_t anchor_prefix_count = 0;
inline const uint64_t* anchor_dict = nullptr;
inline size_t anchor_dict_count = 0;
inline const uint16_t* anchor_code = nullptr;
inline size_t anchor_code_count = 0;
inline const uint64_t* anchor_rook_dict = nullptr;
inline size_t anchor_rook_dict_count = 0;
inline const uint16_t* anchor_rook_code = nullptr;
inline size_t anchor_rook_code_count = 0;
inline const uint32_t* loss = nullptr;
inline size_t loss_count = 0;
inline const uint64_t* gate3_rook_dict = nullptr;
inline size_t gate3_rook_dict_count = 0;
inline const uint16_t* gate3_rook_code = nullptr;
inline size_t gate3_rook_code_count = 0;
inline const uint64_t* gate3_bits = nullptr;
inline size_t gate3_bits_count = 0;
inline const uint32_t* gate3_prefix = nullptr;
inline size_t gate3_prefix_count = 0;
inline const uint64_t* gate3_dict = nullptr;
inline size_t gate3_dict_count = 0;
inline const uint16_t* gate3_code = nullptr;
inline size_t gate3_code_count = 0;
inline bool load_syzbin(const char* data_dir) {
    static std::mutex mu; std::lock_guard<std::mutex> lk(mu);
    auto& c = container();
    if (c.sections.size() == 33) return true;
    if (!c.load(data_dir, "KRPvKN.syzbin") || c.sections.size() != 33) return false;
    frame_bits = c.section_as<uint64_t>(0, &frame_bits_count);
    frame_prefix = c.section_as<uint32_t>(1, &frame_prefix_count);
    frame_rows = c.section_as<uint64_t>(2, &frame_rows_count);
    frame_base = c.section_as<uint32_t>(3, &frame_base_count);
    common_bits = c.section_as<uint64_t>(4, &common_bits_count);
    common_prefix = c.section_as<uint32_t>(5, &common_prefix_count);
    rare_bits = c.section_as<uint64_t>(6, &rare_bits_count);
    rare_prefix = c.section_as<uint32_t>(7, &rare_prefix_count);
    dict = c.section_as<uint64_t>(8, &dict_count);
    common_code = c.section_as<uint8_t>(9, &common_code_count);
    mid_code = c.section_as<uint16_t>(10, &mid_code_count);
    rare_mask = c.section_as<uint64_t>(11, &rare_mask_count);
    gate1_bits = c.section_as<uint64_t>(12, &gate1_bits_count);
    gate1_prefix = c.section_as<uint32_t>(13, &gate1_prefix_count);
    gate1_dict = c.section_as<uint64_t>(14, &gate1_dict_count);
    gate1_code = c.section_as<uint16_t>(15, &gate1_code_count);
    gate2_bits = c.section_as<uint64_t>(16, &gate2_bits_count);
    gate2_prefix = c.section_as<uint32_t>(17, &gate2_prefix_count);
    gate2_dict = c.section_as<uint64_t>(18, &gate2_dict_count);
    gate2_code = c.section_as<uint16_t>(19, &gate2_code_count);
    anchor_bits = c.section_as<uint64_t>(20, &anchor_bits_count);
    anchor_prefix = c.section_as<uint32_t>(21, &anchor_prefix_count);
    anchor_dict = c.section_as<uint64_t>(22, &anchor_dict_count);
    anchor_code = c.section_as<uint16_t>(23, &anchor_code_count);
    anchor_rook_dict = c.section_as<uint64_t>(24, &anchor_rook_dict_count);
    anchor_rook_code = c.section_as<uint16_t>(25, &anchor_rook_code_count);
    loss = c.section_as<uint32_t>(26, &loss_count);
    gate3_rook_dict = c.section_as<uint64_t>(27, &gate3_rook_dict_count);
    gate3_rook_code = c.section_as<uint16_t>(28, &gate3_rook_code_count);
    gate3_bits = c.section_as<uint64_t>(29, &gate3_bits_count);
    gate3_prefix = c.section_as<uint32_t>(30, &gate3_prefix_count);
    gate3_dict = c.section_as<uint64_t>(31, &gate3_dict_count);
    gate3_code = c.section_as<uint16_t>(32, &gate3_code_count);
    return true;
}
}  // namespace krpvkn_data

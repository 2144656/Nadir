#pragma once
#include "../../../core/table_blob.hpp"
#include <cstddef>
#include <cstdint>
#include <mutex>
namespace kqp::data {
inline constexpr unsigned care_level=2;
inline constexpr unsigned type_bits=11;
inline constexpr unsigned support_bits=14;
inline syz::SyzBinContainer& container() { static syz::SyzBinContainer c; return c; }
inline size_t loaded_bytes() noexcept { return container().file_bytes; }
inline const uint16_t* wrare_off = nullptr;
inline size_t wrare_off_count = 0;
inline const uint8_t* wrare = nullptr;
inline size_t wrare_count = 0;
inline const uint64_t* d_orbit = nullptr;
inline size_t d_orbit_count = 0;
inline const uint64_t* type_dict = nullptr;
inline size_t type_dict_count = 0;
inline const uint8_t* type_codes = nullptr;
inline size_t type_codes_count = 0;
inline const uint8_t* support_ids = nullptr;
inline size_t support_ids_count = 0;
inline const uint64_t* support_dict = nullptr;
inline size_t support_dict_count = 0;
inline const uint16_t* plane_low = nullptr;
inline size_t plane_low_count = 0;
inline const uint8_t* plane_high = nullptr;
inline size_t plane_high_count = 0;
inline const uint8_t* huff_stream = nullptr;
inline size_t huff_stream_count = 0;
inline const uint16_t* huff_left = nullptr;
inline size_t huff_left_count = 0;
inline const uint16_t* huff_right = nullptr;
inline size_t huff_right_count = 0;
inline const uint16_t* huff_jump = nullptr;
inline size_t huff_jump_count = 0;
inline const uint8_t* gate_upper2_a = nullptr;
inline size_t gate_upper2_a_count = 0;
inline const uint8_t* gate_upper2_b = nullptr;
inline size_t gate_upper2_b_count = 0;
inline const uint8_t* gate_lower2_a = nullptr;
inline size_t gate_lower2_a_count = 0;
inline const uint8_t* gate_lower2_b = nullptr;
inline size_t gate_lower2_b_count = 0;
inline const uint64_t* w_presence = nullptr;
inline size_t w_presence_count = 0;
inline const uint16_t* w_prefix = nullptr;
inline size_t w_prefix_count = 0;
inline const uint64_t* w_qdict = nullptr;
inline size_t w_qdict_count = 0;
inline const uint16_t* w_qids = nullptr;
inline size_t w_qids_count = 0;
inline const uint16_t* w_base = nullptr;
inline size_t w_base_count = 0;
inline const uint8_t* w_masks = nullptr;
inline size_t w_masks_count = 0;
inline const uint16_t* w_ids = nullptr;
inline size_t w_ids_count = 0;
inline bool load_syzbin(const char* data_dir) {
    static std::mutex mu; std::lock_guard<std::mutex> lk(mu);
    auto& c = container();
    if (c.sections.size() == 24) return true;
    if (!c.load(data_dir, "KQPvKP.syzbin") || c.sections.size() != 24) return false;
    wrare_off = c.section_as<uint16_t>(0, &wrare_off_count);
    wrare = c.section_as<uint8_t>(1, &wrare_count);
    d_orbit = c.section_as<uint64_t>(2, &d_orbit_count);
    type_dict = c.section_as<uint64_t>(3, &type_dict_count);
    type_codes = c.section_as<uint8_t>(4, &type_codes_count);
    support_ids = c.section_as<uint8_t>(5, &support_ids_count);
    support_dict = c.section_as<uint64_t>(6, &support_dict_count);
    plane_low = c.section_as<uint16_t>(7, &plane_low_count);
    plane_high = c.section_as<uint8_t>(8, &plane_high_count);
    huff_stream = c.section_as<uint8_t>(9, &huff_stream_count);
    huff_left = c.section_as<uint16_t>(10, &huff_left_count);
    huff_right = c.section_as<uint16_t>(11, &huff_right_count);
    huff_jump = c.section_as<uint16_t>(12, &huff_jump_count);
    gate_upper2_a = c.section_as<uint8_t>(13, &gate_upper2_a_count);
    gate_upper2_b = c.section_as<uint8_t>(14, &gate_upper2_b_count);
    gate_lower2_a = c.section_as<uint8_t>(15, &gate_lower2_a_count);
    gate_lower2_b = c.section_as<uint8_t>(16, &gate_lower2_b_count);
    w_presence = c.section_as<uint64_t>(17, &w_presence_count);
    w_prefix = c.section_as<uint16_t>(18, &w_prefix_count);
    w_qdict = c.section_as<uint64_t>(19, &w_qdict_count);
    w_qids = c.section_as<uint16_t>(20, &w_qids_count);
    w_base = c.section_as<uint16_t>(21, &w_base_count);
    w_masks = c.section_as<uint8_t>(22, &w_masks_count);
    w_ids = c.section_as<uint16_t>(23, &w_ids_count);
    return true;
}
inline bool allow_upper2(unsigned kr,unsigned,unsigned bp,unsigned wk,unsigned bk){return (((gate_upper2_a[((bp*64+wk)*64+bk)>>3]>>(((bp*64+wk)*64+bk)&7))&1)!=0)&&(((gate_upper2_b[((kr*64+wk)*64+bk)>>3]>>(((kr*64+wk)*64+bk)&7))&1)!=0);}
inline bool allow_lower2(unsigned kr,unsigned,unsigned bp,unsigned wk,unsigned bk){return (((gate_lower2_a[((bp*64+wk)*64+bk)>>3]>>(((bp*64+wk)*64+bk)&7))&1)!=0)&&(((gate_lower2_b[((kr*64+wk)*64+bk)>>3]>>(((kr*64+wk)*64+bk)&7))&1)!=0);}
}  // namespace kqp::data

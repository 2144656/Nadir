#pragma once
#include "../../../core/table_blob.hpp"
#include <cstddef>
#include <cstdint>
#include <mutex>
namespace syz::kppvkq_detail::data::btm {
inline constexpr unsigned aw=13, bw=9, cw=0;
inline syz::SyzBinContainer& container() { static syz::SyzBinContainer c; return c; }
inline size_t loaded_bytes() noexcept { return container().file_bytes; }
inline const uint64_t* pairmask = nullptr;
inline size_t pairmask_count = 0;
inline const uint32_t* pairbase = nullptr;
inline size_t pairbase_count = 0;
inline const uint64_t* groupmask = nullptr;
inline size_t groupmask_count = 0;
inline const uint32_t* groupbase = nullptr;
inline size_t groupbase_count = 0;
inline const uint64_t* primary = nullptr;
inline size_t primary_count = 0;
inline const uint8_t* primary_ids = nullptr;
inline size_t primary_ids_count = 0;
inline const uint64_t* secondary_presence = nullptr;
inline size_t secondary_presence_count = 0;
inline const uint32_t* secondary_base = nullptr;
inline size_t secondary_base_count = 0;
inline const uint64_t* secondary = nullptr;
inline size_t secondary_count = 0;
inline const uint8_t* secondary_ids = nullptr;
inline size_t secondary_ids_count = 0;
inline bool load_syzbin(const char* data_dir) {
    static std::mutex mu; std::lock_guard<std::mutex> lk(mu);
    auto& c = container();
    if (c.sections.size() == 10) return true;
    if (!c.load(data_dir, "KPPvKQ.syzbin") || c.sections.size() != 10) return false;
    pairmask = c.section_as<uint64_t>(0, &pairmask_count);
    pairbase = c.section_as<uint32_t>(1, &pairbase_count);
    groupmask = c.section_as<uint64_t>(2, &groupmask_count);
    groupbase = c.section_as<uint32_t>(3, &groupbase_count);
    primary = c.section_as<uint64_t>(4, &primary_count);
    primary_ids = c.section_as<uint8_t>(5, &primary_ids_count);
    secondary_presence = c.section_as<uint64_t>(6, &secondary_presence_count);
    secondary_base = c.section_as<uint32_t>(7, &secondary_base_count);
    secondary = c.section_as<uint64_t>(8, &secondary_count);
    secondary_ids = c.section_as<uint8_t>(9, &secondary_ids_count);
    return true;
}
}  // namespace syz::kppvkq_detail::data::btm

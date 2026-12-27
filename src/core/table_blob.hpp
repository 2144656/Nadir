#pragma once
// Clean runtime external table loader & SYZBIN01 multi-section container reader.
// Replaces compile-time .incbin / multi-MB hex-array headers so large binary tables
// live in an external Syzygy-style tables/ directory instead of bloating git or compile time.

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace syz {

inline bool file_readable(const std::string& path) noexcept {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::fclose(f);
    return true;
}

// Search for a table file in Syzygy-style flat directory or structured subdirectories:
//   1) <data_dir>/<filename>
//   2) <data_dir>/unbounded/<filename>
//   3) <data_dir>/rule50/<filename>
inline std::string resolve_table_path(const char* data_dir, const std::string& filename) {
    if (!data_dir || data_dir[0] == '\0') {
        if (file_readable(filename)) return filename;
        return {};
    }
    std::string base(data_dir);
    while (!base.empty() && (base.back() == '/' || base.back() == '\\')) base.pop_back();
    const std::string candidates[3] = {
        base + "/" + filename,
        base + "/unbounded/" + filename,
        base + "/rule50/" + filename,
    };
    for (const auto& c : candidates) {
        if (file_readable(c)) return c;
    }
    return {};
}

// Load an external binary table into `out` with `trailing_pad` trailing zero bytes
// (default 8 B so unaligned little-endian 64-bit bit-readers never overread).
// `logical_size_out` (if non-null) receives the exact on-disk file size without padding.
inline bool load_table_file(const char* data_dir, const std::string& filename,
                            std::vector<uint8_t>& out, size_t* logical_size_out = nullptr,
                            size_t trailing_pad = 8) {
    std::string path = resolve_table_path(data_dir, filename);
    if (path.empty()) return false;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    if (std::fseek(f, 0, SEEK_END) != 0) {
        std::fclose(f);
        return false;
    }
    long long fsz = std::ftell(f);
    if (fsz < 0 || std::fseek(f, 0, SEEK_SET) != 0) {
        std::fclose(f);
        return false;
    }
    const size_t sz = static_cast<size_t>(fsz);
    out.assign(sz + trailing_pad, 0u);
    if (sz > 0 && std::fread(out.data(), 1, sz, f) != sz) {
        std::fclose(f);
        out.clear();
        return false;
    }
    std::fclose(f);
    if (logical_size_out) *logical_size_out = sz;
    return true;
}

// Multi-section binary container ("SYZBIN01") for externalizing static typed arrays.
// Layout (little-endian):
//   [0..7]   char magic[8] = "SYZBIN01"
//   [8..11]  uint32_t num_sections
//   [12..15] uint32_t reserved (0)
//   [16..]   num_sections * { uint64_t offset; uint64_t byte_len; }
//   payloads aligned to 8 bytes.
struct SyzBinContainer {
    std::vector<uint8_t> raw;
    size_t file_bytes = 0;

    struct Section {
        const uint8_t* data = nullptr;
        size_t size = 0;
    };
    std::vector<Section> sections;

    bool load(const char* data_dir, const std::string& filename) {
        sections.clear();
        if (!load_table_file(data_dir, filename, raw, &file_bytes, 8)) return false;
        if (file_bytes < 16 || std::memcmp(raw.data(), "SYZBIN01", 8) != 0) return false;
        uint32_t nsec = 0;
        std::memcpy(&nsec, raw.data() + 8, 4);
        if (file_bytes < 16 + static_cast<size_t>(nsec) * 16) return false;
        sections.resize(nsec);
        for (uint32_t i = 0; i < nsec; ++i) {
            uint64_t off = 0, len = 0;
            std::memcpy(&off, raw.data() + 16 + static_cast<size_t>(i) * 16, 8);
            std::memcpy(&len, raw.data() + 16 + static_cast<size_t>(i) * 16 + 8, 8);
            if (off > file_bytes || len > file_bytes - off) return false;
            sections[i] = Section{raw.data() + off, static_cast<size_t>(len)};
        }
        return true;
    }

    template <typename T>
    const T* section_as(size_t idx, size_t* count_out = nullptr) const noexcept {
        if (idx >= sections.size()) return nullptr;
        if (count_out) *count_out = sections[idx].size / sizeof(T);
        return reinterpret_cast<const T*>(sections[idx].data);
    }

    size_t section_bytes(size_t idx) const noexcept {
        return idx < sections.size() ? sections[idx].size : 0;
    }
};

}  // namespace syz

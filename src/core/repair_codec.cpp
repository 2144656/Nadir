#include "repair_codec.hpp"
#include "bits.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <queue>
#include <utility>
#include <vector>

namespace {

constexpr int MAX_HUFF_BITS = 24;

inline void write_u16_le(std::vector<uint8_t>& out, uint16_t v) {
    out.push_back(static_cast<uint8_t>(v & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
}
inline void write_u64_le(std::vector<uint8_t>& out, uint64_t v) {
    for (int i = 0; i < 8; ++i) out.push_back(static_cast<uint8_t>((v >> (8 * i)) & 0xFFu));
}
inline void write_uvar64(std::vector<uint8_t>& out, uint64_t v) {
    while (v >= 0x80u) {
        out.push_back(static_cast<uint8_t>((v & 0x7Fu) | 0x80u));
        v >>= 7;
    }
    out.push_back(static_cast<uint8_t>(v));
}
inline bool read_uvar64(const uint8_t* p, size_t len, size_t& off, uint64_t& out) {
    uint64_t res = 0;
    int shift = 0;
    while (off < len && shift <= 63) {
        uint8_t b = p[off++];
        res |= static_cast<uint64_t>(b & 0x7Fu) << shift;
        if ((b & 0x80u) == 0u) {
            out = res;
            return true;
        }
        shift += 7;
    }
    return false;
}

struct RulePair {
    uint16_t left;
    uint16_t right;
    uint64_t span;
};

struct RePairResult {
    std::vector<uint16_t> seq;
    std::vector<RulePair> rules;
};

// Exact O(N) Larsson-Moffat indexed doubly-linked Re-Pair with 64-bit-safe indices.
RePairResult run_repair(const uint8_t* data, size_t n, uint8_t base_alpha,
                        uint16_t max_rules, int min_freq, uint32_t max_sym_span) {
    RePairResult res;
    if (n == 0) return res;
    if (n == 1) {
        res.seq.push_back(data[0]);
        return res;
    }

    const int64_t N = static_cast<int64_t>(n);
    std::vector<int32_t> sym(n);
    std::vector<int64_t> prev_pos(n), next_pos(n), prev_occ(n, -1), next_occ(n, -1);
    std::vector<uint64_t> sym_span(static_cast<size_t>(base_alpha) + max_rules + 4, 1);

    for (int64_t i = 0; i < N; ++i) {
        sym[static_cast<size_t>(i)] = data[i];
        prev_pos[static_cast<size_t>(i)] = i - 1;
        next_pos[static_cast<size_t>(i)] = (i + 1 < N) ? (i + 1) : -1;
    }

    struct PairRec {
        uint32_t key;
        int64_t freq;
        int64_t head;
        int64_t tail;
    };

    size_t cap = 1u << 16;
    while (cap < n / 2u && cap < (1u << 22)) cap <<= 1;
    std::vector<uint32_t> ht_keys(cap, 0xFFFFFFFFu);
    std::vector<int32_t> ht_vals(cap, -1);
    std::vector<PairRec> pairs;
    pairs.reserve(1u << 16);

    auto ht_hash = [&](uint32_t k) -> size_t {
        uint32_t x = k;
        x ^= x >> 16; x *= 0x7feb352du;
        x ^= x >> 15; x *= 0x846ca68bu;
        x ^= x >> 16;
        return static_cast<size_t>(x) & (cap - 1);
    };

    auto grow_ht = [&]() {
        size_t ncap = cap * 2;
        std::vector<uint32_t> nk(ncap, 0xFFFFFFFFu);
        std::vector<int32_t> nv(ncap, -1);
        for (size_t i = 0; i < cap; ++i) {
            if (ht_vals[i] >= 0) {
                uint32_t k = ht_keys[i];
                uint32_t x = k;
                x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
                size_t idx = static_cast<size_t>(x) & (ncap - 1);
                while (nv[idx] >= 0) idx = (idx + 1) & (ncap - 1);
                nk[idx] = k;
                nv[idx] = ht_vals[i];
            }
        }
        cap = ncap;
        ht_keys.swap(nk);
        ht_vals.swap(nv);
    };

    auto find_or_insert = [&](uint16_t a, uint16_t b) -> int32_t {
        if ((pairs.size() + 1) * 2 >= cap) grow_ht();
        uint32_t k = (static_cast<uint32_t>(a) << 16) | static_cast<uint32_t>(b);
        size_t idx = ht_hash(k);
        while (ht_vals[idx] >= 0) {
            if (ht_keys[idx] == k) return ht_vals[idx];
            idx = (idx + 1) & (cap - 1);
        }
        int32_t pid = static_cast<int32_t>(pairs.size());
        ht_keys[idx] = k;
        ht_vals[idx] = pid;
        pairs.push_back({k, 0, -1, -1});
        return pid;
    };

    std::vector<int32_t> pos_pid(n, -1);

    auto link_occ = [&](int64_t pos) -> int32_t {
        int64_t np = next_pos[static_cast<size_t>(pos)];
        if (np < 0 || sym[static_cast<size_t>(pos)] < 0 || sym[static_cast<size_t>(np)] < 0) return -1;
        uint16_t a = static_cast<uint16_t>(sym[static_cast<size_t>(pos)]);
        uint16_t b = static_cast<uint16_t>(sym[static_cast<size_t>(np)]);
        if (max_sym_span > 0 && sym_span[a] + sym_span[b] > max_sym_span) return -1;
        int32_t pid = find_or_insert(a, b);
        PairRec& pr = pairs[static_cast<size_t>(pid)];
        prev_occ[static_cast<size_t>(pos)] = pr.tail;
        next_occ[static_cast<size_t>(pos)] = -1;
        if (pr.tail >= 0) next_occ[static_cast<size_t>(pr.tail)] = pos;
        else pr.head = pos;
        pr.tail = pos;
        pr.freq++;
        pos_pid[static_cast<size_t>(pos)] = pid;
        return pid;
    };

    auto unlink_occ = [&](int64_t pos) {
        int32_t pid = pos_pid[static_cast<size_t>(pos)];
        if (pid < 0) return;
        PairRec& pr = pairs[static_cast<size_t>(pid)];
        int64_t pv = prev_occ[static_cast<size_t>(pos)];
        int64_t nx = next_occ[static_cast<size_t>(pos)];
        if (pv >= 0) next_occ[static_cast<size_t>(pv)] = nx;
        else pr.head = nx;
        if (nx >= 0) prev_occ[static_cast<size_t>(nx)] = pv;
        else pr.tail = pv;
        prev_occ[static_cast<size_t>(pos)] = -1;
        next_occ[static_cast<size_t>(pos)] = -1;
        pos_pid[static_cast<size_t>(pos)] = -1;
        pr.freq--;
    };

    for (int64_t i = 0; i + 1 < N; ++i) link_occ(i);

    struct HeapItem {
        int64_t freq;
        int32_t pid;
        bool operator<(const HeapItem& o) const {
            if (freq != o.freq) return freq < o.freq;
            return pid > o.pid;
        }
    };
    std::priority_queue<HeapItem> pq;
    for (int32_t pid = 0; pid < static_cast<int32_t>(pairs.size()); ++pid) {
        if (pairs[static_cast<size_t>(pid)].freq >= min_freq) {
            pq.push({pairs[static_cast<size_t>(pid)].freq, pid});
        }
    }

    uint16_t next_sym = base_alpha;
    std::vector<int32_t> touched_pids;

    while (res.rules.size() < max_rules && !pq.empty()) {
        HeapItem top = pq.top();
        pq.pop();
        if (top.freq != pairs[static_cast<size_t>(top.pid)].freq) continue;
        if (top.freq < min_freq) break;

        uint32_t k = pairs[static_cast<size_t>(top.pid)].key;
        uint16_t A = static_cast<uint16_t>(k >> 16);
        uint16_t B = static_cast<uint16_t>(k & 0xFFFFu);
        uint64_t sp = sym_span[A] + sym_span[B];
        if (max_sym_span > 0 && sp > max_sym_span) continue;

        uint16_t Z = next_sym++;
        sym_span[Z] = sp;
        res.rules.push_back({A, B, sp});
        touched_pids.clear();

        while (pairs[static_cast<size_t>(top.pid)].head >= 0) {
            int64_t p1 = pairs[static_cast<size_t>(top.pid)].head;
            int64_t p2 = next_pos[static_cast<size_t>(p1)];
            unlink_occ(p1);
            if (p2 < 0 || sym[static_cast<size_t>(p1)] != static_cast<int32_t>(A) ||
                sym[static_cast<size_t>(p2)] != static_cast<int32_t>(B)) {
                continue;
            }

            int64_t lp = prev_pos[static_cast<size_t>(p1)];
            int64_t rp = next_pos[static_cast<size_t>(p2)];

            if (lp >= 0 && pos_pid[static_cast<size_t>(lp)] >= 0) unlink_occ(lp);
            if (pos_pid[static_cast<size_t>(p2)] >= 0) unlink_occ(p2);

            sym[static_cast<size_t>(p1)] = Z;
            sym[static_cast<size_t>(p2)] = -1;
            next_pos[static_cast<size_t>(p1)] = rp;
            if (rp >= 0) prev_pos[static_cast<size_t>(rp)] = p1;
            prev_pos[static_cast<size_t>(p2)] = -1;
            next_pos[static_cast<size_t>(p2)] = -1;

            if (lp >= 0) {
                int32_t npid = link_occ(lp);
                if (npid >= 0) touched_pids.push_back(npid);
            }
            if (rp >= 0) {
                int32_t npid = link_occ(p1);
                if (npid >= 0) touched_pids.push_back(npid);
            }
        }
        std::sort(touched_pids.begin(), touched_pids.end());
        touched_pids.erase(std::unique(touched_pids.begin(), touched_pids.end()), touched_pids.end());
        for (int32_t npid : touched_pids) {
            if (pairs[static_cast<size_t>(npid)].freq >= min_freq) {
                pq.push({pairs[static_cast<size_t>(npid)].freq, npid});
            }
        }
    }

    res.seq.reserve(n);
    for (int64_t p = 0; p >= 0; p = next_pos[static_cast<size_t>(p)]) {
        while (p >= 0 && sym[static_cast<size_t>(p)] < 0) p = next_pos[static_cast<size_t>(p)];
        if (p < 0) break;
        res.seq.push_back(static_cast<uint16_t>(sym[static_cast<size_t>(p)]));
    }
    return res;
}

std::vector<uint8_t> build_huffman_lengths(const uint64_t* freqs, size_t n_syms) {
    std::vector<uint8_t> lens(n_syms, 0);
    std::vector<uint16_t> active;
    for (size_t s = 0; s < n_syms; ++s) {
        if (freqs[s] > 0) active.push_back(static_cast<uint16_t>(s));
    }
    if (active.empty()) return lens;
    if (active.size() == 1) {
        lens[active[0]] = 1;
        return lens;
    }

    struct Node {
        uint64_t freq;
        int32_t sym;
        int32_t l, r;
    };
    std::vector<Node> nodes;
    nodes.reserve(2 * active.size());
    struct PQEntry {
        uint64_t f;
        int32_t id;
        bool operator>(const PQEntry& o) const {
            if (f != o.f) return f > o.f;
            return id > o.id;
        }
    };
    std::priority_queue<PQEntry, std::vector<PQEntry>, std::greater<PQEntry>> pq;
    for (uint16_t s : active) {
        int32_t id = static_cast<int32_t>(nodes.size());
        nodes.push_back({freqs[s], static_cast<int32_t>(s), -1, -1});
        pq.push({freqs[s], id});
    }
    while (pq.size() > 1) {
        auto a = pq.top(); pq.pop();
        auto b = pq.top(); pq.pop();
        int32_t id = static_cast<int32_t>(nodes.size());
        nodes.push_back({a.f + b.f, -1, a.id, b.id});
        pq.push({a.f + b.f, id});
    }
    int32_t root = pq.top().id;
    std::vector<std::pair<int32_t, int>> stack = {{root, 0}};
    int max_len = 0;
    while (!stack.empty()) {
        auto [u, d] = stack.back();
        stack.pop_back();
        if (nodes[static_cast<size_t>(u)].sym >= 0) {
            int dl = std::max(1, d);
            lens[static_cast<size_t>(nodes[static_cast<size_t>(u)].sym)] = static_cast<uint8_t>(std::min(dl, 255));
            if (dl > max_len) max_len = dl;
        } else {
            stack.push_back({nodes[static_cast<size_t>(u)].l, d + 1});
            stack.push_back({nodes[static_cast<size_t>(u)].r, d + 1});
        }
    }

    if (max_len > MAX_HUFF_BITS) {
        std::vector<uint16_t> ord = active;
        std::sort(ord.begin(), ord.end(), [&](uint16_t a, uint16_t b) {
            if (freqs[a] != freqs[b]) return freqs[a] > freqs[b];
            return a < b;
        });
        for (uint16_t s : ord) {
            if (lens[s] > MAX_HUFF_BITS) lens[s] = MAX_HUFF_BITS;
        }
        uint64_t kraft = 0;
        const uint64_t ONE = 1ULL << MAX_HUFF_BITS;
        for (uint16_t s : ord) kraft += 1ULL << (MAX_HUFF_BITS - lens[s]);
        for (int idx = static_cast<int>(ord.size()) - 1; idx >= 0 && kraft > ONE; --idx) {
            uint16_t s = ord[static_cast<size_t>(idx)];
            while (lens[s] < MAX_HUFF_BITS && kraft > ONE) {
                kraft -= 1ULL << (MAX_HUFF_BITS - lens[s] - 1);
                lens[s]++;
            }
        }
        for (size_t idx = 0; idx < ord.size() && kraft < ONE; ++idx) {
            uint16_t s = ord[idx];
            while (lens[s] > 1) {
                uint64_t add = 1ULL << (MAX_HUFF_BITS - lens[s]);
                if (kraft + add <= ONE) {
                    kraft += add;
                    lens[s]--;
                } else {
                    break;
                }
            }
        }
    }
    return lens;
}

struct CanonEnc {
    std::vector<uint32_t> code;
    std::vector<uint8_t> len;
};

CanonEnc make_canon_enc(const std::vector<uint8_t>& lens) {
    CanonEnc ce;
    ce.len = lens;
    ce.code.assign(lens.size(), 0);
    int bl_count[MAX_HUFF_BITS + 1] = {};
    for (uint8_t l : lens) if (l > 0) bl_count[l]++;
    uint32_t next_code[MAX_HUFF_BITS + 1] = {};
    uint32_t code = 0;
    for (int bits = 1; bits <= MAX_HUFF_BITS; ++bits) {
        code = (code + static_cast<uint32_t>(bl_count[bits - 1])) << 1;
        next_code[bits] = code;
    }
    for (size_t s = 0; s < lens.size(); ++s) {
        uint8_t l = lens[s];
        if (l > 0) ce.code[s] = next_code[l]++;
    }
    return ce;
}

struct CanonDec {
    int min_len = 1;
    int max_len = 1;
    uint32_t first_code[MAX_HUFF_BITS + 2] = {};
    int32_t first_sym[MAX_HUFF_BITS + 2] = {};
    std::vector<uint16_t> syms;
};

CanonDec make_canon_dec(const std::vector<uint8_t>& lens) {
    CanonDec cd;
    int bl_count[MAX_HUFF_BITS + 1] = {};
    int total = 0;
    cd.min_len = MAX_HUFF_BITS + 1;
    cd.max_len = 0;
    for (uint8_t l : lens) {
        if (l > 0) {
            bl_count[l]++;
            total++;
            if (l < cd.min_len) cd.min_len = l;
            if (l > cd.max_len) cd.max_len = l;
        }
    }
    if (total == 0) {
        cd.min_len = cd.max_len = 1;
        return cd;
    }
    int off[MAX_HUFF_BITS + 2] = {};
    uint32_t code = 0;
    for (int l = 1; l <= MAX_HUFF_BITS; ++l) {
        code = (code + static_cast<uint32_t>(bl_count[l - 1])) << 1;
        cd.first_code[l] = code;
        cd.first_sym[l] = (l == 1) ? 0 : (cd.first_sym[l - 1] + bl_count[l - 1]);
        off[l] = cd.first_sym[l];
    }
    cd.syms.assign(static_cast<size_t>(total), 0);
    for (size_t s = 0; s < lens.size(); ++s) {
        if (lens[s] > 0) cd.syms[static_cast<size_t>(off[lens[s]]++)] = static_cast<uint16_t>(s);
    }
    return cd;
}

struct BitWriter {
    std::vector<uint8_t> buf;
    uint64_t acc = 0;
    int bits = 0;
    uint64_t total_bits = 0;

    void put(uint32_t code, int len) {
        acc = (acc << len) | (static_cast<uint64_t>(code) & ((1ULL << len) - 1ULL));
        bits += len;
        total_bits += static_cast<uint64_t>(len);
        while (bits >= 8) {
            bits -= 8;
            buf.push_back(static_cast<uint8_t>((acc >> bits) & 0xFFu));
        }
    }
    void align_byte() {
        if (bits > 0) {
            buf.push_back(static_cast<uint8_t>((acc << (8 - bits)) & 0xFFu));
            total_bits += static_cast<uint64_t>(8 - bits);
            bits = 0;
            acc = 0;
        }
    }
};

struct BitReader {
    const uint8_t* p;
    size_t len;
    size_t byte_pos = 0;
    uint64_t acc = 0;
    int bits = 0;

    BitReader(const uint8_t* ptr, size_t l) noexcept : p(ptr), len(l) {}

    inline int get1() noexcept {
        if (bits == 0) {
            if (byte_pos >= len) return 0;
            acc = p[byte_pos++];
            bits = 8;
        }
        return static_cast<int>((acc >> (--bits)) & 1ULL);
    }

    inline uint16_t decode_sym(const CanonDec& cd) const noexcept = delete;
    inline uint16_t decode_sym(const CanonDec& cd) noexcept {
        uint32_t code = 0;
        for (int l = 1; l <= cd.max_len; ++l) {
            code = (code << 1) | static_cast<uint32_t>(get1());
            if (l >= cd.min_len) {
                uint32_t base = cd.first_code[l];
                int32_t count = cd.first_sym[l + 1] - cd.first_sym[l];
                if (count > 0 && code >= base && (code - base) < static_cast<uint32_t>(count)) {
                    return cd.syms[static_cast<size_t>(cd.first_sym[l]) + (code - base)];
                }
            }
        }
        return 0;
    }
};

void encode_lens(std::vector<uint8_t>& out, const std::vector<uint8_t>& lens) {
    size_t i = 0, n = lens.size();
    while (i < n) {
        if (lens[i] == 0) {
            size_t j = i;
            while (j < n && lens[j] == 0 && (j - i) < 231) j++;
            size_t run = j - i;
            out.push_back(static_cast<uint8_t>(24u + run));
            i = j;
        } else {
            out.push_back(lens[i]);
            i++;
        }
    }
}

bool decode_lens(const uint8_t* p, size_t len, size_t& off, size_t n_syms, std::vector<uint8_t>& out_lens) {
    out_lens.assign(n_syms, 0);
    size_t i = 0;
    while (i < n_syms) {
        if (off >= len) return false;
        uint8_t v = p[off++];
        if (v <= 24) {
            out_lens[i++] = v;
        } else {
            size_t run = static_cast<size_t>(v) - 24;
            if (i + run > n_syms) return false;
            i += run;
        }
    }
    return true;
}

uint8_t* alloc_out(const std::vector<uint8_t>& v, size_t* out_len) {
    uint8_t* mem = static_cast<uint8_t*>(std::malloc(v.empty() ? 1 : v.size()));
    if (!mem) return nullptr;
    if (!v.empty()) std::memcpy(mem, v.data(), v.size());
    *out_len = v.size();
    return mem;
}

int syz_repair_compress_blk_mf(
    const uint8_t* data, size_t n, uint8_t base_alpha,
    uint16_t max_rules, int min_freq, uint32_t block_bytes, uint32_t max_sym_span,
    uint8_t** out_buf, size_t* out_len) {
    if (base_alpha == 0 || (n > 0 && !data) || block_bytes == 0) return -1;

    std::vector<uint8_t> out;
    out.insert(out.end(), {'R', 'P', 'B', '2'});
    write_u64_le(out, static_cast<uint64_t>(n));
    out.push_back(base_alpha);
    if (n == 0) {
        out.push_back(0);
        *out_buf = alloc_out(out, out_len);
        return *out_buf ? 0 : -1;
    }
    bool all_eq = true;
    for (size_t i = 1; i < n; ++i) {
        if (data[i] != data[0]) { all_eq = false; break; }
    }
    if (all_eq) {
        out.push_back(1);
        out.push_back(data[0]);
        *out_buf = alloc_out(out, out_len);
        return *out_buf ? 0 : -1;
    }
    out.push_back(0);
    write_u16_le(out, static_cast<uint16_t>(block_bytes));

    uint16_t eff_max_rules = static_cast<uint16_t>(std::min<int>(max_rules, 4095 - static_cast<int>(base_alpha)));
    auto rp = run_repair(data, n, base_alpha, eff_max_rules, min_freq, max_sym_span);
    size_t n_syms = static_cast<size_t>(base_alpha) + rp.rules.size();
    std::vector<uint64_t> sym_span(n_syms, 1);
    for (size_t i = 0; i < rp.rules.size(); ++i) sym_span[base_alpha + i] = rp.rules[i].span;

    std::vector<uint64_t> freqs(n_syms, 0);
    for (uint16_t s : rp.seq) freqs[s]++;
    auto lens = build_huffman_lengths(freqs.data(), n_syms);
    auto ce = make_canon_enc(lens);

    const uint64_t max_bits = static_cast<uint64_t>(block_bytes) * 8ULL;
    std::vector<uint64_t> blk_cov;
    std::vector<uint8_t> blk_data;
    size_t idx = 0;
    while (idx < rp.seq.size()) {
        BitWriter bw;
        uint64_t cov = 0;
        while (idx < rp.seq.size()) {
            uint16_t s = rp.seq[idx];
            int cl = ce.len[s];
            if (cl <= 0 || static_cast<uint64_t>(cl) > max_bits) return -2;
            if (bw.total_bits > 0 && bw.total_bits + static_cast<uint64_t>(cl) > max_bits) break;
            bw.put(ce.code[s], cl);
            cov += sym_span[s];
            idx++;
        }
        bw.align_byte();
        if (bw.buf.size() < block_bytes) bw.buf.resize(block_bytes, 0);
        blk_cov.push_back(cov);
        blk_data.insert(blk_data.end(), bw.buf.begin(), bw.buf.end());
    }

    write_u16_le(out, static_cast<uint16_t>(rp.rules.size()));
    for (const auto& r : rp.rules) {
        out.push_back(static_cast<uint8_t>(r.left & 0xFFu));
        out.push_back(static_cast<uint8_t>(((r.left >> 8) & 0x0Fu) | ((r.right & 0x0Fu) << 4)));
        out.push_back(static_cast<uint8_t>(r.right >> 4));
    }
    encode_lens(out, lens);
    write_u64_le(out, static_cast<uint64_t>(blk_cov.size()));
    for (uint64_t c : blk_cov) write_uvar64(out, c);
    out.insert(out.end(), blk_data.begin(), blk_data.end());

    *out_buf = alloc_out(out, out_len);
    return *out_buf ? 0 : -1;
}

}  // namespace

struct SyzRepairBlkCtx {
    uint64_t n = 0;
    uint8_t base_alpha = 3;
    uint8_t const_val = 0;
    bool is_const = false;
    uint16_t n_rules = 0;
    uint32_t block_bytes = 64;
    std::vector<uint16_t> left;
    std::vector<uint16_t> right;
    std::vector<uint64_t> sym_span;
    CanonDec cd;
    std::vector<uint64_t> block_start; // size = n_blocks + 1
    const uint8_t* blocks_ptr = nullptr; // ZERO-COPY borrowed pointer into caller buffer
    size_t blocks_len = 0;
};

int syz_repair_compress_seq(
    const uint8_t* data, size_t n, uint8_t base_alpha,
    uint16_t max_rules, int min_freq,
    uint8_t** out_buf, size_t* out_len) {
    if (base_alpha == 0 || (n > 0 && !data)) return -1;

    std::vector<uint8_t> out;
    out.insert(out.end(), {'R', 'P', 'Q', '2'});
    write_u64_le(out, static_cast<uint64_t>(n));
    out.push_back(base_alpha);
    if (n == 0) {
        write_u16_le(out, 0);
        *out_buf = alloc_out(out, out_len);
        return *out_buf ? 0 : -1;
    }

    uint16_t eff_max_rules = static_cast<uint16_t>(std::min<int>(max_rules, 4095 - static_cast<int>(base_alpha)));
    auto rp = run_repair(data, n, base_alpha, eff_max_rules, min_freq, 0);
    size_t n_syms = static_cast<size_t>(base_alpha) + rp.rules.size();
    std::vector<uint64_t> freqs(n_syms, 0);
    for (uint16_t s : rp.seq) freqs[s]++;
    auto lens = build_huffman_lengths(freqs.data(), n_syms);
    auto ce = make_canon_enc(lens);

    write_u16_le(out, static_cast<uint16_t>(rp.rules.size()));
    for (const auto& r : rp.rules) {
        out.push_back(static_cast<uint8_t>(r.left & 0xFFu));
        out.push_back(static_cast<uint8_t>(((r.left >> 8) & 0x0Fu) | ((r.right & 0x0Fu) << 4)));
        out.push_back(static_cast<uint8_t>(r.right >> 4));
    }
    encode_lens(out, lens);
    write_u64_le(out, static_cast<uint64_t>(rp.seq.size()));
    BitWriter bw;
    for (uint16_t s : rp.seq) bw.put(ce.code[s], ce.len[s]);
    bw.align_byte();
    out.insert(out.end(), bw.buf.begin(), bw.buf.end());

    *out_buf = alloc_out(out, out_len);
    return *out_buf ? 0 : -1;
}

int syz_repair_decompress_seq(
    const uint8_t* buf, size_t len,
    uint8_t** out_data, size_t* out_n) {
    if (!buf || len < 15 || std::memcmp(buf, "RPQ2", 4) != 0) return -1;
    uint64_t n = syz::load_u64_le(buf + 4);
    uint8_t base_alpha = buf[12];
    uint16_t n_rules = syz::load_u16_le(buf + 13);
    if (base_alpha == 0) return -1;
    if (n == 0) {
        *out_data = static_cast<uint8_t*>(std::malloc(1));
        *out_n = 0;
        return *out_data ? 0 : -5;
    }
    size_t off = 15;
    size_t n_syms = static_cast<size_t>(base_alpha) + n_rules;
    if (off + 3 * static_cast<size_t>(n_rules) > len) return -2;
    std::vector<uint16_t> left(n_syms, 0), right(n_syms, 0);
    for (uint16_t i = 0; i < n_rules; ++i) {
        const uint8_t* w = buf + off;
        off += 3;
        uint16_t L = static_cast<uint16_t>(((w[1] & 0x0Fu) << 8) | w[0]);
        uint16_t R = static_cast<uint16_t>((w[2] << 4) | (w[1] >> 4));
        if (L >= static_cast<size_t>(base_alpha) + i || R >= static_cast<size_t>(base_alpha) + i) return -2;
        left[base_alpha + i] = L;
        right[base_alpha + i] = R;
    }
    std::vector<uint8_t> lens;
    if (!decode_lens(buf, len, off, n_syms, lens)) return -3;
    if (off + 8 > len) return -4;
    uint64_t seq_len = syz::load_u64_le(buf + off);
    off += 8;
    CanonDec cd = make_canon_dec(lens);
    BitReader br(buf + off, len - off);

    uint8_t* out = static_cast<uint8_t*>(std::malloc(static_cast<size_t>(n)));
    if (!out) return -5;
    size_t out_pos = 0;
    std::vector<uint16_t> stk;
    stk.reserve(256);
    for (uint64_t k = 0; k < seq_len; ++k) {
        uint16_t s = br.decode_sym(cd);
        stk.push_back(s);
        while (!stk.empty()) {
            uint16_t top = stk.back();
            stk.pop_back();
            if (top < base_alpha) {
                if (out_pos < n) out[out_pos++] = static_cast<uint8_t>(top);
                else { std::free(out); return -6; }
            } else {
                stk.push_back(right[top]);
                stk.push_back(left[top]);
            }
        }
    }
    if (out_pos != n) {
        std::free(out);
        return -6;
    }
    *out_data = out;
    *out_n = static_cast<size_t>(n);
    return 0;
}

SyzRepairBlkCtx* syz_repair_blk_open(const uint8_t* buf, size_t len) {
    if (!buf || len < 14 || std::memcmp(buf, "RPB2", 4) != 0) return nullptr;
    auto* ctx = new SyzRepairBlkCtx();
    ctx->n = syz::load_u64_le(buf + 4);
    ctx->base_alpha = buf[12];
    ctx->is_const = buf[13] != 0;
    if (ctx->base_alpha == 0) { delete ctx; return nullptr; }
    if (ctx->n == 0) return ctx;
    if (ctx->is_const) {
        if (len < 15) { delete ctx; return nullptr; }
        ctx->const_val = buf[14];
        return ctx;
    }
    if (len < 18) { delete ctx; return nullptr; }
    ctx->block_bytes = syz::load_u16_le(buf + 14);
    ctx->n_rules = syz::load_u16_le(buf + 16);
    if (ctx->block_bytes == 0) { delete ctx; return nullptr; }

    size_t off = 18;
    size_t n_syms = static_cast<size_t>(ctx->base_alpha) + ctx->n_rules;
    if (off + 3 * static_cast<size_t>(ctx->n_rules) > len) { delete ctx; return nullptr; }
    ctx->left.assign(n_syms, 0);
    ctx->right.assign(n_syms, 0);
    ctx->sym_span.assign(n_syms, 1);
    for (uint16_t i = 0; i < ctx->n_rules; ++i) {
        const uint8_t* w = buf + off;
        off += 3;
        uint16_t L = static_cast<uint16_t>(((w[1] & 0x0Fu) << 8) | w[0]);
        uint16_t R = static_cast<uint16_t>((w[2] << 4) | (w[1] >> 4));
        if (L >= static_cast<size_t>(ctx->base_alpha) + i || R >= static_cast<size_t>(ctx->base_alpha) + i) {
            delete ctx;
            return nullptr;
        }
        ctx->left[ctx->base_alpha + i] = L;
        ctx->right[ctx->base_alpha + i] = R;
        ctx->sym_span[ctx->base_alpha + i] = ctx->sym_span[L] + ctx->sym_span[R];
    }
    std::vector<uint8_t> lens;
    if (!decode_lens(buf, len, off, n_syms, lens)) { delete ctx; return nullptr; }
    ctx->cd = make_canon_dec(lens);
    if (off + 8 > len) { delete ctx; return nullptr; }
    uint64_t n_blocks = syz::load_u64_le(buf + off);
    off += 8;
    if (n_blocks == 0 || n_blocks > len) { delete ctx; return nullptr; }

    ctx->block_start.resize(static_cast<size_t>(n_blocks) + 1);
    uint64_t acc = 0;
    ctx->block_start[0] = 0;
    for (uint64_t b = 0; b < n_blocks; ++b) {
        uint64_t cov = 0;
        if (!read_uvar64(buf, len, off, cov)) { delete ctx; return nullptr; }
        acc += cov;
        ctx->block_start[static_cast<size_t>(b) + 1] = acc;
    }
    if (acc != ctx->n || off + static_cast<size_t>(n_blocks) * ctx->block_bytes != len) {
        delete ctx;
        return nullptr;
    }
    // Zero-copy: borrow pointer directly into caller's static/mmap buffer
    ctx->blocks_ptr = buf + off;
    ctx->blocks_len = len - off;
    return ctx;
}

void syz_repair_blk_close(SyzRepairBlkCtx* ctx) { delete ctx; }

uint64_t syz_repair_blk_count(const SyzRepairBlkCtx* ctx) { return ctx ? ctx->n : 0; }

uint8_t syz_repair_blk_lookup(const SyzRepairBlkCtx* ctx, uint64_t idx) {
    if (!ctx || idx >= ctx->n) return 0xFFu;
    if (ctx->is_const) return ctx->const_val;

    auto it = std::upper_bound(ctx->block_start.begin() + 1, ctx->block_start.end(), idx);
    size_t b = static_cast<size_t>(it - ctx->block_start.begin() - 1);
    uint64_t lit = idx - ctx->block_start[b];
    const uint8_t* bp = ctx->blocks_ptr + b * ctx->block_bytes;
    BitReader br(bp, ctx->block_bytes);
    uint16_t sym = 0;
    for (;;) {
        sym = br.decode_sym(ctx->cd);
        uint64_t sp = ctx->sym_span[sym];
        if (lit < sp) break;
        lit -= sp;
    }
    while (sym >= ctx->base_alpha) {
        uint16_t L = ctx->left[sym];
        uint64_t lsp = ctx->sym_span[L];
        if (lit < lsp) {
            sym = L;
        } else {
            lit -= lsp;
            sym = ctx->right[sym];
        }
    }
    return static_cast<uint8_t>(sym);
}

int syz_repair_decompress_blk_all(
    const uint8_t* buf, size_t len,
    uint8_t** out_data, size_t* out_n) {
    SyzRepairBlkCtx* ctx = syz_repair_blk_open(buf, len);
    if (!ctx) return -1;
    uint64_t n = ctx->n;
    uint8_t* out = static_cast<uint8_t*>(std::malloc(n ? static_cast<size_t>(n) : 1));
    if (!out) { syz_repair_blk_close(ctx); return -2; }
    if (n == 0 || ctx->is_const) {
        if (n) std::memset(out, ctx->const_val, static_cast<size_t>(n));
        *out_data = out;
        *out_n = static_cast<size_t>(n);
        syz_repair_blk_close(ctx);
        return 0;
    }
    size_t n_blocks = ctx->block_start.size() - 1;
    std::vector<uint16_t> stk;
    stk.reserve(256);
    size_t pos = 0;
    for (size_t b = 0; b < n_blocks; ++b) {
        uint64_t target_end = ctx->block_start[b + 1];
        BitReader br(ctx->blocks_ptr + b * ctx->block_bytes, ctx->block_bytes);
        while (pos < target_end) {
            uint16_t s = br.decode_sym(ctx->cd);
            stk.push_back(s);
            while (!stk.empty()) {
                uint16_t top = stk.back();
                stk.pop_back();
                if (top < ctx->base_alpha) {
                    out[pos++] = static_cast<uint8_t>(top);
                } else {
                    stk.push_back(ctx->right[top]);
                    stk.push_back(ctx->left[top]);
                }
            }
        }
    }
    syz_repair_blk_close(ctx);
    *out_data = out;
    *out_n = static_cast<size_t>(n);
    return 0;
}

int syz_repair_compress_blk(
    const uint8_t* data, size_t n, uint8_t base_alpha,
    uint16_t max_rules, uint32_t block_bytes, uint32_t max_sym_span,
    uint8_t** out_buf, size_t* out_len) {
    return syz_repair_compress_blk_mf(data, n, base_alpha, max_rules, 4, block_bytes, max_sym_span, out_buf, out_len);
}

int syz_repair_compress_seq_auto(
    const uint8_t* data, size_t n, uint8_t base_alpha,
    uint8_t** out_buf, size_t* out_len) {
    uint8_t* best_buf = nullptr;
    size_t best_len = SIZE_MAX;
    const std::pair<uint16_t, int> cfgs[] = {
        {128, 32}, {256, 20}, {512, 16}, {1024, 12}, {2048, 8}, {4092, 6}
    };
    for (auto [mr, mf] : cfgs) {
        uint8_t* cb = nullptr;
        size_t cl = 0;
        if (syz_repair_compress_seq(data, n, base_alpha, mr, mf, &cb, &cl) == 0) {
            if (cl < best_len) {
                if (best_buf) std::free(best_buf);
                best_buf = cb;
                best_len = cl;
            } else {
                std::free(cb);
            }
        }
    }
    if (!best_buf) return -1;
    *out_buf = best_buf;
    *out_len = best_len;
    return 0;
}

int syz_repair_compress_blk_auto(
    const uint8_t* data, size_t n, uint8_t base_alpha,
    uint32_t block_bytes, uint32_t max_sym_span,
    uint8_t** out_buf, size_t* out_len) {
    uint8_t* best_buf = nullptr;
    size_t best_len = SIZE_MAX;
    const std::pair<uint16_t, int> cfgs[] = {
        {128, 32}, {256, 20}, {512, 16}, {1024, 12}, {2048, 8}, {4092, 6}
    };
    for (auto [mr, mf] : cfgs) {
        uint8_t* cb = nullptr;
        size_t cl = 0;
        if (syz_repair_compress_blk_mf(data, n, base_alpha, mr, mf, block_bytes, max_sym_span, &cb, &cl) == 0) {
            if (cl < best_len) {
                if (best_buf) std::free(best_buf);
                best_buf = cb;
                best_len = cl;
            } else {
                std::free(cb);
            }
        }
    }
    if (!best_buf) return -1;
    *out_buf = best_buf;
    *out_len = best_len;
    return 0;
}

void syz_repair_free_buf(void* p) { std::free(p); }

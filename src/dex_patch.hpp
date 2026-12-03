#pragma once
/* Patch TikTok's client-side SIM wrappers and region getters in place.
 * Each DEX uses its own string pool. Only exact values from the selected
 * profile are used, so an unavailable operator string cannot mix regions.
 */
#include "util.hpp"
#include <cstring>
#include <cstdint>
#include <initializer_list>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace dex {

struct PatchReport {
    int dex_files_scanned = 0;
    int methods_stubbed = 0;
    int classes_hit = 0;
    int country_methods = 0;
    int region_getters = 0;
    std::vector<std::string> notes;
    bool ok() const { return methods_stubbed > 0; }
};

inline uint32_t ru32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
inline uint16_t ru16(const uint8_t* p) {
    return uint16_t(p[0]) | (uint16_t(p[1]) << 8);
}
inline void wu16(uint8_t* p, uint16_t v) {
    p[0] = uint8_t(v & 0xff);
    p[1] = uint8_t((v >> 8) & 0xff);
}
inline void wu32(uint8_t* p, uint32_t v) {
    p[0] = uint8_t(v & 0xff);
    p[1] = uint8_t((v >> 8) & 0xff);
    p[2] = uint8_t((v >> 16) & 0xff);
    p[3] = uint8_t((v >> 24) & 0xff);
}

inline uint32_t read_uleb128(const uint8_t* data, size_t size, size_t& off) {
    uint32_t result = 0;
    int shift = 0;
    while (off < size) {
        uint8_t b = data[off++];
        result |= uint32_t(b & 0x7f) << shift;
        if ((b & 0x80) == 0) break;
        shift += 7;
        if (shift >= 35) break;
    }
    return result;
}

inline std::string read_mutf8(const uint8_t* data, size_t size, size_t off) {
    if (off >= size) return {};
    size_t o = off;
    (void)read_uleb128(data, size, o);
    std::string s;
    while (o < size && data[o] != 0) {
        s.push_back(static_cast<char>(data[o++]));
        if (s.size() > 0x10000) break;
    }
    return s;
}

struct DexView {
    std::vector<uint8_t> data;
    uint32_t string_ids_size = 0, string_ids_off = 0;
    uint32_t type_ids_size = 0, type_ids_off = 0;
    uint32_t proto_ids_size = 0, proto_ids_off = 0;
    uint32_t method_ids_size = 0, method_ids_off = 0;
    uint32_t class_defs_size = 0, class_defs_off = 0;

    bool parse() {
        if (data.size() < 0x70) return false;
        if (std::memcmp(data.data(), "dex\n", 4) != 0) return false;
        string_ids_size = ru32(data.data() + 56);
        string_ids_off  = ru32(data.data() + 60);
        type_ids_size   = ru32(data.data() + 64);
        type_ids_off    = ru32(data.data() + 68);
        proto_ids_size  = ru32(data.data() + 72);
        proto_ids_off   = ru32(data.data() + 76);
        method_ids_size = ru32(data.data() + 88);
        method_ids_off  = ru32(data.data() + 92);
        class_defs_size = ru32(data.data() + 96);
        class_defs_off  = ru32(data.data() + 100);
        return true;
    }

    std::string string_at(uint32_t idx) const {
        if (idx >= string_ids_size) return {};
        size_t off = string_ids_off + idx * 4u;
        if (off + 4 > data.size()) return {};
        return read_mutf8(data.data(), data.size(), ru32(data.data() + off));
    }

    std::optional<uint32_t> find_string(const std::string& s) const {
        for (uint32_t i = 0; i < string_ids_size; ++i)
            if (string_at(i) == s) return i;
        return std::nullopt;
    }

    std::string type_name(uint32_t type_idx) const {
        if (type_idx >= type_ids_size) return {};
        size_t off = type_ids_off + type_idx * 4u;
        if (off + 4 > data.size()) return {};
        return string_at(ru32(data.data() + off));
    }

    bool proto_returns_string(uint32_t proto_idx) const {
        if (proto_idx >= proto_ids_size) return false;
        size_t off = proto_ids_off + proto_idx * 12u;
        if (off + 12 > data.size()) return false;
        return type_name(ru32(data.data() + off + 4)) == "Ljava/lang/String;";
    }

    struct MethodId {
        uint16_t class_idx;
        uint16_t proto_idx;
        uint32_t name_idx;
    };

    MethodId method_id(uint32_t idx) const {
        MethodId m{};
        if (idx >= method_ids_size) return m;
        size_t off = method_ids_off + idx * 8u;
        if (off + 8 > data.size()) return m;
        m.class_idx = ru16(data.data() + off);
        m.proto_idx = ru16(data.data() + off + 2);
        m.name_idx  = ru32(data.data() + off + 4);
        return m;
    }
};

// Replace whole instructions while preserving code_item size and registers.
inline bool stub_return_string(std::vector<uint8_t>& data, uint32_t code_off, uint32_t str_idx,
                               uint32_t prefix_units = 0) {
    if (code_off == 0 || size_t(code_off) + 16 > data.size()) return false;
    uint8_t* base = data.data() + code_off;
    const uint32_t insns_size = ru32(base + 12);
    const bool jumbo = str_idx > 0xffffu;
    const uint32_t required = jumbo ? 4u : 3u;
    const uint16_t tries = ru16(base + 6);
    const uint32_t units = prefix_units ? prefix_units : insns_size;
    if (ru16(base) == 0 || units < required || units > insns_size ||
        insns_size > (data.size() - code_off - 16) / 2) return false;
    if (tries != 0) {
        if (!prefix_units) return false;
        const size_t table = size_t(code_off) + 16 + (size_t(insns_size) + (insns_size & 1u)) * 2;
        if (table + size_t(tries) * 8 > data.size()) return false;
        for (uint16_t i = 0; i < tries; ++i) {
            if (ru32(data.data() + table + i * 8) < prefix_units) return false;
        }
    }

    wu32(base + 8, 0); // original debug positions no longer describe the code
    uint8_t* insns = base + 16;
    std::fill_n(insns, size_t(units) * 2, uint8_t{0});
    wu16(insns, jumbo ? 0x001b : 0x001a); // const-string[/jumbo] v0
    wu16(insns + 2, static_cast<uint16_t>(str_idx));
    if (jumbo) wu16(insns + 4, static_cast<uint16_t>(str_idx >> 16));
    wu16(insns + (units - 1) * 2, 0x0011); // return-object v0
    return true;
}

// Two 48.0.4 region getters have catch tables. Their verified entry blocks
// end before the first protected range. Preserve the remaining instructions,
// handler offsets and code_item size.
inline uint32_t region_prefix_48(const std::vector<uint8_t>& data, uint32_t code_off,
                                 const std::string& method) {
    if (data.size() - code_off < 26) return 0;
    const auto* base = data.data() + code_off;
    if (ru16(base + 6) != 1 || ru32(base + 12) < 5) return 0;
    const auto* code = base + 16;
    if (method == "LIZLLL" && ru16(code) == 0x0071 && code[6] == 0x0c) return 4;
    if (method == "LJ" && code[0] == 0x62 && ru16(code + 4) == 0x106e) return 5;
    return 0;
}

inline bool code_starts_with_tag(const std::vector<uint8_t>& data, uint32_t code_off,
                                  const std::set<uint32_t>& string_idxs) {
    if (code_off == 0 || size_t(code_off) + 16 > data.size() || string_idxs.empty()) return false;
    const uint8_t* base = data.data() + code_off;
    uint32_t insns_size = ru32(base + 12);
    if (insns_size > (data.size() - code_off - 16) / 2) return false;
    // The verified BPEA leaf starts by loading its TelephonyManager tag.
    const uint8_t* first = base + 16;
    if (insns_size >= 2 && first[0] == 0x1a) return string_idxs.count(ru16(first + 2)) != 0;
    if (insns_size >= 3 && first[0] == 0x1b) return string_idxs.count(ru32(first + 2)) != 0;
    return false;
}

inline void fix_dex_checksum(std::vector<uint8_t>& data) {
    if (data.size() <= 32) return;
    // SHA-1 of data[32..] → signature [12..32)
    {
        uint32_t h0=0x67452301,h1=0xEFCDAB89,h2=0x98BADCFE,h3=0x10325476,h4=0xC3D2E1F0;
        auto rol=[](uint32_t x,int n){return (x<<n)|(x>>(32-n));};
        const uint8_t* p = data.data() + 32;
        size_t len = data.size() - 32;
        size_t padlen = ((len + 8) / 64 + 1) * 64;
        std::vector<uint8_t> msg(padlen, 0);
        std::memcpy(msg.data(), p, len);
        msg[len] = 0x80;
        uint64_t bl = static_cast<uint64_t>(len) * 8ull;
        for (int i = 0; i < 8; ++i)
            msg[padlen - 8 + i] = static_cast<uint8_t>((bl >> (56 - 8 * i)) & 0xff);
        for (size_t chunk = 0; chunk < padlen; chunk += 64) {
            uint32_t w[80];
            for (int i = 0; i < 16; ++i)
                w[i] = (uint32_t(msg[chunk+4*i])<<24)|(uint32_t(msg[chunk+4*i+1])<<16)|
                       (uint32_t(msg[chunk+4*i+2])<<8)|uint32_t(msg[chunk+4*i+3]);
            for (int i = 16; i < 80; ++i)
                w[i] = rol(w[i-3]^w[i-8]^w[i-14]^w[i-16], 1);
            uint32_t A=h0,B=h1,C=h2,D=h3,E=h4;
            for (int i = 0; i < 80; ++i) {
                uint32_t f,k;
                if (i < 20) { f=(B&C)|((~B)&D); k=0x5A827999; }
                else if (i < 40) { f=B^C^D; k=0x6ED9EBA1; }
                else if (i < 60) { f=(B&C)|(B&D)|(C&D); k=0x8F1BBCDC; }
                else { f=B^C^D; k=0xCA62C1D6; }
                uint32_t t = rol(A,5)+f+E+k+w[i];
                E=D; D=C; C=rol(B,30); B=A; A=t;
            }
            h0+=A; h1+=B; h2+=C; h3+=D; h4+=E;
        }
        auto put_be=[&](uint32_t v, int o){
            data[12+o]=(v>>24)&0xff; data[13+o]=(v>>16)&0xff;
            data[14+o]=(v>>8)&0xff; data[15+o]=v&0xff;
        };
        put_be(h0,0); put_be(h1,4); put_be(h2,8); put_be(h3,12); put_be(h4,16);
    }
    // Adler-32 of [12..end) → checksum @8
    uint32_t a = 1, b = 0;
    const uint8_t* p = data.data() + 12;
    size_t n = data.size() - 12;
    for (size_t i = 0; i < n; ++i) {
        a = (a + p[i]) % 65521;
        b = (b + a) % 65521;
    }
    wu32(data.data() + 8, (b << 16) | a);
}

struct SimSpoofProfile {
    const char* country_iso;
    const char* region;
    const char* mcc_mnc;
    const char* op_name;
    const char* label;
};

inline constexpr SimSpoofProfile kProfiles[] = {
    {"de", "DE", "26201", "Telekom", "Германия (DE)"},
    {"us", "US", "310260", "T-Mobile", "США (US)"},
    {"gb", "GB", "23415", "Vodafone", "Великобритания (GB)"},
};

inline PatchReport patch_dex(std::vector<uint8_t>& buf, const std::string& label,
                             const SimSpoofProfile& profile = kProfiles[0]) {
    PatchReport report;
    report.dex_files_scanned = 1;
    DexView dex;
    dex.data.swap(buf);
    if (!dex.parse()) {
        report.notes.push_back(label + ": not a dex");
        buf.swap(dex.data);
        return report;
    }

    struct Target {
        std::optional<uint32_t> value;
        std::set<uint32_t> tags;
        int patched = 0;
    };
    Target country{dex.find_string(profile.country_iso), {}};
    Target mcc{dex.find_string(profile.mcc_mnc), {}};
    Target name{dex.find_string(profile.op_name), {}};
    Target region{dex.find_string(profile.region), {}};
    auto add_tags = [&](Target& target, std::initializer_list<const char*> tags) {
        if (!target.value) return;
        for (auto tag : tags) {
            if (auto id = dex.find_string(tag)) target.tags.insert(*id);
        }
    };
    add_tags(country, {"TelephonyManager_getSimCountryIso", "TelephonyManager_getNetworkCountryIso",
                       "bpea-getSimCountryIso", "bpea-getNetworkCountryIso"});
    add_tags(mcc, {"TelephonyManager_getSimOperator", "TelephonyManager_getNetworkOperator",
                   "bpea-getSimOperator", "bpea-getNetworkOperator"});
    add_tags(name, {"TelephonyManager_getSimOperatorName", "TelephonyManager_getNetworkOperatorName",
                    "bpea-getSimOperatorName", "bpea-getNetworkOperatorName"});

    const std::set<std::string> hub_methods{"LIZ", "LIZIZ", "LIZJ", "LIZLLL", "LJ", "LJFF"};
    std::set<uint32_t> patched_offsets;
    for (uint32_t c = 0; c < dex.class_defs_size; ++c) {
        const size_t coff = size_t(dex.class_defs_off) + size_t(c) * 32;
        if (coff + 32 > dex.data.size()) break;
        const uint32_t class_idx = ru32(dex.data.data() + coff);
        size_t offset = ru32(dex.data.data() + coff + 24);
        if (!offset || offset >= dex.data.size()) continue;
        auto next = [&] { return read_uleb128(dex.data.data(), dex.data.size(), offset); };
        const uint32_t static_fields = next();
        const uint32_t instance_fields = next();
        const uint32_t direct_methods = next();
        const uint32_t virtual_methods = next();
        for (size_t i = 0; i < size_t(static_fields) + instance_fields && offset < dex.data.size(); ++i) {
            next(); // field_idx_diff
            next(); // access_flags
        }

        const auto type = dex.type_name(class_idx);
        // 48.0.4 moved the 46.4.x region getters from X.155y to X.03vN.
        const bool hub = region.value &&
            (type == "LX/03vN;" || type == "LX/155y;" || type == "LX/C4936155y;");
        std::map<std::string, uint32_t> getters;
        bool class_changed = false;
        auto patch = [&](uint32_t code_off, Target& target, uint32_t prefix_units = 0) {
            if (patched_offsets.count(code_off) ||
                !stub_return_string(dex.data, code_off, *target.value, prefix_units)) return;
            patched_offsets.insert(code_off);
            ++target.patched;
            class_changed = true;
        };
        auto walk = [&](uint32_t count) {
            uint32_t index = 0;
            for (uint32_t i = 0; i < count && offset < dex.data.size(); ++i) {
                index += next();
                const uint32_t access = next();
                const uint32_t code_off = next();
                if (!(access & 0x8) || !code_off || size_t(code_off) + 16 > dex.data.size()) continue;
                const auto method = dex.method_id(index);
                if (!dex.proto_returns_string(method.proto_idx)) continue;
                if (hub && ru16(dex.data.data() + code_off + 2) == 0) {
                    const auto method_name = dex.string_at(method.name_idx);
                    if (hub_methods.count(method_name)) getters.emplace(method_name, code_off);
                }
                if (ru16(dex.data.data() + code_off + 6) != 0) continue;
                for (auto* target : {&country, &mcc, &name}) {
                    if (code_starts_with_tag(dex.data, code_off, target->tags)) {
                        patch(code_off, *target);
                        break;
                    }
                }
            }
        };
        walk(direct_methods);
        walk(virtual_methods);
        if (getters.size() == hub_methods.size()) {
            for (const auto& [method, code_off] : getters) {
                const uint32_t prefix = type == "LX/03vN;"
                    ? region_prefix_48(dex.data, code_off, method) : 0;
                patch(code_off, region, prefix);
            }
        }
        if (class_changed) ++report.classes_hit;
    }

    report.country_methods = country.patched;
    report.region_getters = region.patched;
    report.methods_stubbed = static_cast<int>(patched_offsets.size());
    if (report.ok()) {
        fix_dex_checksum(dex.data);
        report.notes.push_back(label + ": " + profile.region + " [SIM ISO=" +
            std::to_string(country.patched) + ", MCC/MNC=" + std::to_string(mcc.patched) +
            ", operator=" + std::to_string(name.patched) + ", region=" +
            std::to_string(region.patched) + "]");
    }
    buf.swap(dex.data);
    return report;
}

} // namespace dex

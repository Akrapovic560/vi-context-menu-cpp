#include "data.hpp"
#include "embedded.hpp"
#include <algorithm>
#include <cstring>
#include <sstream>
#include <unordered_map>

namespace {
uint64_t rotl(uint64_t x, int r) { return (x << r) | (x >> (64 - r)); }
uint64_t fmix(uint64_t k) {
    k ^= k >> 33;
    k *= 0xff51afd7ed558ccdULL;
    k ^= k >> 33;
    k *= 0xc4ceb9fe1a85ec53ULL;
    return k ^ (k >> 33);
}

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::string part;
    std::istringstream stream(s);
    while (std::getline(stream, part, sep)) out.push_back(part);
    return out;
}

std::vector<data::Model> parse(std::string_view text) {
    std::vector<data::Model> out;
    std::istringstream in{std::string(text)};
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        auto f = split(line, '|');
        if (f.size() < 2) continue;
        uint64_t given = 0;
        if (f.size() > 2 && !f[2].empty()) {
            const char* p = f[2].c_str();
            if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
            given = strtoull(p, nullptr, 16);
        }
        std::string title = f[1];
        if (f.size() > 3) {
            auto extra = split(f[3], ';');
            if (!extra.empty()) {
                for (const char* prefix : {"title=", "name="})
                    if (extra[0].rfind(prefix, 0) == 0) title = extra[0].substr(strlen(prefix));
            }
        }
        out.push_back({f[0], title, given ? given : data::model_key(f[1])});
    }
    return out;
}
}  // namespace

namespace data {
uint64_t model_key(const std::string& name) {
    constexpr uint64_t C1 = 0x87c37b91114253d5ULL, C2 = 0x4cf5ad432745937fULL;
    std::string lower = name;
    for (auto& c : lower) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    const size_t length = lower.size();
    uint64_t h1 = 0, h2 = 0;
    size_t blocks = length / 16;
    for (size_t i = 0; i < blocks; ++i) {
        uint64_t k1, k2;
        memcpy(&k1, lower.data() + i * 16, 8);
        memcpy(&k2, lower.data() + i * 16 + 8, 8);
        h1 ^= rotl(k1 * C1, 31) * C2;
        h1 = (rotl(h1, 27) + h2) * 5 + 0x52dce729;
        h2 ^= rotl(k2 * C2, 33) * C1;
        h2 = (rotl(h2, 31) + h1) * 5 + 0x38495ab5;
    }
    uint8_t tail[16] = {};
    memcpy(tail, lower.data() + blocks * 16, length - blocks * 16);
    uint64_t k1, k2;
    memcpy(&k1, tail, 8);
    memcpy(&k2, tail + 8, 8);
    h2 ^= rotl(k2 * C2, 33) * C1;
    h1 ^= rotl(k1 * C1, 31) * C2;
    h1 ^= length;
    h2 ^= length;
    h1 += h2;
    h2 += h1;
    return fmix(h1) + fmix(h2);
}

uint32_t joaat(const std::string& name) {
    uint32_t h = 0;
    for (unsigned char b : name) {
        h += static_cast<uint32_t>(tolower(b));
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    return h + (h << 15);
}

const std::vector<Model>& vehicles() {
    static const auto list = parse(embedded::vehicles.text());
    return list;
}

const std::vector<Model>& peds() {
    static const auto list = parse(embedded::peds.text());
    return list;
}

const std::string* model_name(uint64_t key) {
    static const auto names = [] {
        std::unordered_map<uint64_t, const std::string*> map;
        for (const auto& m : vehicles()) map.emplace(m.key, &m.name);
        for (const auto& m : peds()) map.emplace(m.key, &m.name);
        return map;
    }();
    auto it = names.find(key);
    return it == names.end() ? nullptr : it->second;
}

const Price* price_of(uint64_t key) {
    static const auto prices = [] {
        std::unordered_map<uint64_t, Price> map;
        std::istringstream in{std::string(embedded::sale_values.text())};
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty() || line[0] == '#') continue;
            auto f = split(line, '|');
            if (f.size() < 4) continue;
            Price p;
            p.model = f[0];
            p.sale = static_cast<uint32_t>(strtoul(f[1].c_str(), nullptr, 10));
            p.lowest = f[2].empty() ? -1 : static_cast<int>(strtol(f[2].c_str(), nullptr, 10));
            p.register_cost = static_cast<uint32_t>(strtoul(f[3].c_str(), nullptr, 10));
            map.emplace(model_key(p.model), p);
        }
        return map;
    }();
    auto it = prices.find(key);
    return it == prices.end() ? nullptr : &it->second;
}
}  // namespace data

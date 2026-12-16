// The lists of vehicles and characters, and the prices.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace data {
uint64_t model_key(const std::string& name);  // the game's 64-bit key of a model name (MurmurHash3 x64 128, low half)
uint32_t joaat(const std::string& name);

struct Model {
    std::string category, name;
    uint64_t key;
};
const std::vector<Model>& vehicles();
const std::vector<Model>& peds();
// The name of a model, if listed.
const std::string* model_name(uint64_t key);

struct Price {
    std::string model;
    uint32_t sale = 0, register_cost = 0;
    int lowest = -1;
};
const Price* price_of(uint64_t key);
}  // namespace data

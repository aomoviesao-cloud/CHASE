#pragma once
// Real cargo: each stack is an actual game item (form id) with a real weight, so a
// raided weapon can be handed to the raiders who took it.

#include <cstdint>
#include <vector>

#include "dplc/types.hpp"

namespace dplc {

struct CargoStack {
    std::uint32_t item = 0;  // game form id (opaque to the core)
    CargoCategory category = CargoCategory::Materials;
    float unitWeight = 0.0f;
    std::uint32_t count = 0;

    double weight() const { return static_cast<double>(unitWeight) * count; }
};

class Cargo {
public:
    // Merges into an existing stack with the same item id.
    void add(const CargoStack& s);
    void add(const Cargo& other);

    const std::vector<CargoStack>& stacks() const { return stacks_; }
    std::vector<CargoStack>& stacks() { return stacks_; }

    double totalWeight() const;
    std::uint32_t countOf(CargoCategory c) const;
    std::uint32_t totalCount() const;
    bool empty() const { return totalCount() == 0; }
    void clear() { stacks_.clear(); }
    // Drops zero-count stacks.
    void compact();

private:
    std::vector<CargoStack> stacks_;
};

inline void Cargo::add(const CargoStack& s) {
    if (s.count == 0) return;
    for (auto& existing : stacks_) {
        if (existing.item == s.item) {
            existing.count += s.count;
            return;
        }
    }
    stacks_.push_back(s);
}

inline void Cargo::add(const Cargo& other) {
    for (const auto& s : other.stacks_) add(s);
}

inline double Cargo::totalWeight() const {
    double w = 0.0;
    for (const auto& s : stacks_) w += s.weight();
    return w;
}

inline std::uint32_t Cargo::countOf(CargoCategory c) const {
    std::uint32_t n = 0;
    for (const auto& s : stacks_)
        if (s.category == c) n += s.count;
    return n;
}

inline std::uint32_t Cargo::totalCount() const {
    std::uint32_t n = 0;
    for (const auto& s : stacks_) n += s.count;
    return n;
}

inline void Cargo::compact() {
    std::vector<CargoStack> kept;
    kept.reserve(stacks_.size());
    for (const auto& s : stacks_)
        if (s.count > 0) kept.push_back(s);
    stacks_.swap(kept);
}

}  // namespace dplc

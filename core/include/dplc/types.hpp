#pragma once
// Basic shared types for the DPLC core. No game headers here, ever.

#include <array>
#include <cmath>
#include <cstdint>
#include <string>

namespace dplc {

using NodeIndex = std::uint32_t;
using EdgeIndex = std::uint32_t;
using CaravanId = std::uint32_t;
using CheckpointId = std::uint32_t;

inline constexpr NodeIndex kInvalidNode = 0xFFFFFFFFu;
inline constexpr EdgeIndex kInvalidEdge = 0xFFFFFFFFu;

// Threat is shown to the player as the "C.H.A.S.E. Threat Index" 0..5.
inline constexpr int kMaxThreat = 5;
inline constexpr int kThreatLevels = kMaxThreat + 1;

struct Vec2 {
    double x = 0.0;
    double y = 0.0;
};

inline double distance(Vec2 a, Vec2 b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

inline Vec2 lerp(Vec2 a, Vec2 b, double t) {
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
}

enum class NodeKind : std::uint8_t {
    Junction,
    Bridge,
    Settlement,
    Site,
    Lair,
};

enum class RoadKind : std::uint8_t {
    Highway,
    Street,
    Dirt,
    Rubble,
};

enum class CargoCategory : std::uint8_t {
    Ammo,
    Weapons,
    Armor,
    Aid,
    Materials,
    Count
};

inline constexpr std::size_t kCargoCategoryCount =
    static_cast<std::size_t>(CargoCategory::Count);

enum class CarrierKind : std::uint8_t {
    Brahmin,
    Robot,
};

// Game time is measured in game hours since the start of the playthrough.
using GameHours = double;

}  // namespace dplc

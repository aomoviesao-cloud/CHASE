#pragma once
// The whole Commonwealth as Fallout4.esm lays it out (world.bin, tools/esm/world.py): the
// landscape of every cell, the water, and everything solid placed there as a footprint:
// road centre lines, floors laid on the land, obstacles, rooftops. What the planner reads to put a
// camp or a post on the real ground and clear of what stands there, anywhere on the map.

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "dplc/placement.hpp"

namespace dplc {

enum class ObstacleKind : std::uint8_t { Thing = 0, Tree = 1, Furniture = 2, Container = 3 };

struct WorldObstacle {
    Footprint shape;
    ObstacleKind kind = ObstacleKind::Thing;
};

class WorldMap {
public:
    static constexpr double kCell = 4096.0;  // a game cell
    static constexpr double kBucket = 1024.0;  // the index's square

    bool empty() const { return cells_.empty(); }
    std::size_t cellCount() const { return cells_.size(); }
    std::size_t floorCount() const { return floors_.size(); }
    std::size_t obstacleCount() const { return obstacles_.size(); }
    std::size_t roadCount() const { return roads_.size(); }
    std::size_t rooftopCount() const { return rooftops_.size(); }

    // The landscape at p; empty off the known cells.
    std::optional<double> landAt(Vec2 p) const;
    // The water level of p's cell; empty off the known cells.
    std::optional<double> waterAt(Vec2 p) const;
    // The ground at p as something dropped from just above z would find it: the highest
    // surface (landscape or floor) no more than stepUp over z; none below: the lowest.
    std::optional<double> groundAt(Vec2 p, double z, double stepUp = 150.0) const;
    // A known surface within tolerance of z at p (on the ground, not on a roof).
    std::optional<bool> onSurface(Vec2 p, double z, double tolerance) const;
    // Dry outdoor ground at p clear of solid obstacles for a standing actor, else empty.
    std::optional<double> clearSpot(Vec2 p, double z, double halfSize = 28.0) const;

    // Everything whose footprint comes within r of p (from above), each once.
    std::vector<const WorldObstacle*> obstaclesNear(Vec2 p, double r) const;
    std::vector<const Footprint*> floorsNear(Vec2 p, double r) const;
    std::vector<RoadSegment> roadsNear(Vec2 p, double r) const;
    std::vector<const Footprint*> rooftopsNear(Vec2 p, double radius) const;

    // Building it (loadWorld; tests).
    void addCell(int cx, int cy, double water, const std::array<float, 33 * 33>& heights);
    void addFloor(const Footprint& f);
    void addObstacle(const WorldObstacle& o);
    void addRoad(const RoadSegment& r);
    void addRooftop(const Footprint& f);
    void clear();

private:
    struct Cell {
        float water = 0.0f;
        float base = 0.0f;
        std::array<std::uint16_t, 33 * 33> h{};
    };
    static std::int64_t key(std::int64_t x, std::int64_t y) { return (x << 32) ^ (y & 0xffffffff); }
    template <class F>
    void eachBucket(Vec2 c, double r, F&& f) const;
    void index(std::unordered_map<std::int64_t, std::vector<std::uint32_t>>& idx, Vec2 c, double r, std::uint32_t i);

    std::unordered_map<std::int64_t, Cell> cells_;
    std::vector<Footprint> floors_;
    std::vector<WorldObstacle> obstacles_;
    std::vector<RoadSegment> roads_;
    std::vector<Footprint> rooftops_;
    std::unordered_map<std::int64_t, std::vector<std::uint32_t>> floorIdx_, obstacleIdx_, roadIdx_, rooftopIdx_;
};

struct ConfigReport;
// world.bin (tools/esm/world.py). False when the bytes are not a world file.
bool loadWorld(std::string_view bytes, WorldMap& out, ConfigReport& report);

}  // namespace dplc

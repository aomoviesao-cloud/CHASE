#include "dplc/world.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

#include "dplc/config.hpp"

namespace dplc {

namespace {

std::int64_t cellOf(double v, double size) { return static_cast<std::int64_t>(std::floor(v / size)); }

// The radius of a footprint's corners round its centre.
double reachOf(const Footprint& f) { return std::sqrt(f.halfX * f.halfX + f.halfY * f.halfY); }

class Reader {
public:
    explicit Reader(std::string_view b) : b_(b) {}
    template <class T>
    bool get(T& v) {
        if (pos_ + sizeof(T) > b_.size()) return false;
        std::memcpy(&v, b_.data() + pos_, sizeof(T));
        pos_ += sizeof(T);
        return true;
    }
    bool bytes(void* out, std::size_t n) {
        if (pos_ + n > b_.size()) return false;
        std::memcpy(out, b_.data() + pos_, n);
        pos_ += n;
        return true;
    }
    bool shape(Footprint& f) {
        float x = 0, y = 0, z = 0;
        std::uint16_t hx = 0, hy = 0, tall = 0, heading = 0;
        if (!get(x) || !get(y) || !get(z) || !get(hx) || !get(hy) || !get(tall) || !get(heading)) return false;
        f.center = {x, y};
        f.halfX = hx;
        f.halfY = hy;
        f.heading = heading / 100.0;
        f.zMin = z;
        f.zMax = static_cast<double>(z) + tall;
        return true;
    }

private:
    std::string_view b_;
    std::size_t pos_ = 0;
};

}  // namespace

void WorldMap::clear() {
    cells_.clear();
    floors_.clear();
    obstacles_.clear();
    roads_.clear();
    rooftops_.clear();
    floorIdx_.clear();
    obstacleIdx_.clear();
    roadIdx_.clear();
    rooftopIdx_.clear();
}

void WorldMap::addCell(int cx, int cy, double water, const std::array<float, 33 * 33>& heights) {
    Cell c;
    c.water = static_cast<float>(water);
    c.base = *std::min_element(heights.begin(), heights.end());
    for (std::size_t i = 0; i < heights.size(); ++i)
        c.h[i] = static_cast<std::uint16_t>(std::clamp(std::lround(heights[i] - c.base), 0L, 65535L));
    cells_[key(cx, cy)] = c;
}

void WorldMap::index(std::unordered_map<std::int64_t, std::vector<std::uint32_t>>& idx, Vec2 c, double r,
                     std::uint32_t i) {
    for (auto bx = cellOf(c.x - r, kBucket); bx <= cellOf(c.x + r, kBucket); ++bx)
        for (auto by = cellOf(c.y - r, kBucket); by <= cellOf(c.y + r, kBucket); ++by) idx[key(bx, by)].push_back(i);
}

void WorldMap::addFloor(const Footprint& f) {
    floors_.push_back(f);
    index(floorIdx_, f.center, reachOf(f), static_cast<std::uint32_t>(floors_.size() - 1));
}

void WorldMap::addObstacle(const WorldObstacle& o) {
    obstacles_.push_back(o);
    index(obstacleIdx_, o.shape.center, reachOf(o.shape), static_cast<std::uint32_t>(obstacles_.size() - 1));
}

void WorldMap::addRoad(const RoadSegment& r) {
    roads_.push_back(r);
    const Vec2 mid{(r.a.x + r.b.x) / 2, (r.a.y + r.b.y) / 2};
    index(roadIdx_, mid, distance(r.a, r.b) / 2 + r.halfWidth, static_cast<std::uint32_t>(roads_.size() - 1));
}

void WorldMap::addRooftop(const Footprint& f) {
    rooftops_.push_back(f);
    index(rooftopIdx_, f.center, reachOf(f), static_cast<std::uint32_t>(rooftops_.size() - 1));
}

template <class F>
void WorldMap::eachBucket(Vec2 c, double r, F&& f) const {
    for (auto bx = cellOf(c.x - r, kBucket); bx <= cellOf(c.x + r, kBucket); ++bx)
        for (auto by = cellOf(c.y - r, kBucket); by <= cellOf(c.y + r, kBucket); ++by) f(key(bx, by));
}

std::optional<double> WorldMap::landAt(Vec2 p) const {
    const auto cx = cellOf(p.x, kCell), cy = cellOf(p.y, kCell);
    const auto it = cells_.find(key(cx, cy));
    if (it == cells_.end()) return std::nullopt;
    const Cell& c = it->second;
    const double u = (p.x - static_cast<double>(cx) * kCell) / 128.0, v = (p.y - static_cast<double>(cy) * kCell) / 128.0;
    const int i = std::clamp(static_cast<int>(u), 0, 31), j = std::clamp(static_cast<int>(v), 0, 31);
    const double fu = std::clamp(u - i, 0.0, 1.0), fv = std::clamp(v - j, 0.0, 1.0);
    auto h = [&](int a, int b) { return static_cast<double>(c.h[static_cast<std::size_t>(b * 33 + a)]); };
    return c.base + h(i, j) * (1 - fu) * (1 - fv) + h(i + 1, j) * fu * (1 - fv) + h(i, j + 1) * (1 - fu) * fv +
           h(i + 1, j + 1) * fu * fv;
}

std::optional<double> WorldMap::waterAt(Vec2 p) const {
    const auto it = cells_.find(key(cellOf(p.x, kCell), cellOf(p.y, kCell)));
    if (it == cells_.end()) return std::nullopt;
    if (it->second.water < -1.0e8) return std::nullopt;  // a cell with no water (world.py NO_WATER)
    return it->second.water;
}

std::optional<double> WorldMap::groundAt(Vec2 p, double z, double stepUp) const {
    const auto land = landAt(p);
    if (!land) return std::nullopt;
    double under = *land <= z + stepUp ? *land : -1e18;
    double lowest = *land;
    const auto it = floorIdx_.find(key(cellOf(p.x, kBucket), cellOf(p.y, kBucket)));
    if (it != floorIdx_.end()) {
        for (auto i : it->second) {
            const auto& s = floors_[i];
            if (s.zMax < *land - 50.0 || !contains(s, p)) continue;
            lowest = std::min(lowest, s.zMax);
            if (s.zMax <= z + stepUp) under = std::max(under, s.zMax);
        }
    }
    return under > -1e17 ? under : lowest;
}

std::optional<bool> WorldMap::onSurface(Vec2 p, double z, double tolerance) const {
    const auto land = landAt(p);
    if (!land) return std::nullopt;
    if (std::abs(*land - z) <= tolerance) return true;
    const auto it = floorIdx_.find(key(cellOf(p.x, kBucket), cellOf(p.y, kBucket)));
    if (it == floorIdx_.end()) return false;
    for (auto i : it->second) {
        const auto& s = floors_[i];
        if (std::abs(s.zMax - z) <= tolerance && contains(s, p)) return true;
    }
    return false;
}

std::optional<double> WorldMap::clearSpot(Vec2 p, double z, double halfSize) const {
    const auto g = groundAt(p, z);
    if (!g) return std::nullopt;
    if (const auto w = waterAt(p); w && *g < *w + 10.0) return std::nullopt;
    const Footprint body{p, halfSize, halfSize, 0.0, *g + 16.0, *g + 128.0};
    for (const auto* o : obstaclesNear(p, halfSize))
        if (overlaps(body, o->shape, 0.0)) return std::nullopt;
    return *g;
}

std::vector<const WorldObstacle*> WorldMap::obstaclesNear(Vec2 p, double r) const {
    std::vector<std::uint32_t> ids;
    eachBucket(p, r, [&](std::int64_t k) {
        if (const auto it = obstacleIdx_.find(k); it != obstacleIdx_.end())
            ids.insert(ids.end(), it->second.begin(), it->second.end());
    });
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    std::vector<const WorldObstacle*> out;
    for (auto i : ids) {
        const auto& o = obstacles_[i];
        if (distance(o.shape.center, p) <= r + reachOf(o.shape)) out.push_back(&o);
    }
    return out;
}

std::vector<const Footprint*> WorldMap::floorsNear(Vec2 p, double r) const {
    std::vector<std::uint32_t> ids;
    eachBucket(p, r, [&](std::int64_t k) {
        if (const auto it = floorIdx_.find(k); it != floorIdx_.end())
            ids.insert(ids.end(), it->second.begin(), it->second.end());
    });
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    std::vector<const Footprint*> out;
    for (auto i : ids)
        if (distance(floors_[i].center, p) <= r + reachOf(floors_[i])) out.push_back(&floors_[i]);
    return out;
}

std::vector<RoadSegment> WorldMap::roadsNear(Vec2 p, double r) const {
    std::vector<std::uint32_t> ids;
    eachBucket(p, r, [&](std::int64_t k) {
        if (const auto it = roadIdx_.find(k); it != roadIdx_.end())
            ids.insert(ids.end(), it->second.begin(), it->second.end());
    });
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    std::vector<RoadSegment> out;
    for (auto i : ids) {
        const auto& s = roads_[i];
        const double len = distance(s.a, s.b);
        double d = distance(s.a, p);
        if (len > 1.0) {
            const Vec2 ax{(s.b.x - s.a.x) / len, (s.b.y - s.a.y) / len};
            const double t = std::clamp((p.x - s.a.x) * ax.x + (p.y - s.a.y) * ax.y, 0.0, len);
            d = distance({s.a.x + ax.x * t, s.a.y + ax.y * t}, p);
        }
        if (d <= r + s.halfWidth) out.push_back(s);
    }
    return out;
}

std::vector<const Footprint*> WorldMap::rooftopsNear(Vec2 p, double radius) const {
    if (radius < 0.0) return {};
    std::vector<std::uint32_t> ids;
    eachBucket(p, radius, [&](std::int64_t k) {
        if (const auto it = rooftopIdx_.find(k); it != rooftopIdx_.end())
            ids.insert(ids.end(), it->second.begin(), it->second.end());
    });
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    std::vector<const Footprint*> out;
    for (auto i : ids)
        if (distance(rooftops_[i].center, p) <= radius + reachOf(rooftops_[i])) out.push_back(&rooftops_[i]);
    return out;
}

bool loadWorld(std::string_view bytes, WorldMap& out, ConfigReport& report) {
    out.clear();
    Reader r(bytes);
    char magic[4] = {};
    std::uint32_t version = 0, cells = 0, floors = 0, obstacles = 0, roads = 0;
    float defaultWater = 0;
    if (!r.bytes(magic, 4) || std::memcmp(magic, "DPLW", 4) != 0 || !r.get(version) || !r.get(defaultWater) ||
        !r.get(cells) || !r.get(floors) || !r.get(obstacles) || !r.get(roads)) {
        report.errors.push_back("world.bin: not a world file");
        return false;
    }
    if (version != 1 && version != 2) {
        report.errors.push_back("world.bin: version " + std::to_string(version) + " (expected 1 or 2)");
        return false;
    }
    std::array<float, 33 * 33> heights{};
    std::array<std::uint16_t, 33 * 33> raw{};
    for (std::uint32_t i = 0; i < cells; ++i) {
        std::int16_t cx = 0, cy = 0;
        float water = 0, base = 0;
        if (!r.get(cx) || !r.get(cy) || !r.get(water) || !r.get(base) || !r.bytes(raw.data(), sizeof(raw))) {
            report.errors.push_back("world.bin: cut short in the cells");
            out.clear();
            return false;
        }
        for (std::size_t k = 0; k < raw.size(); ++k) heights[k] = base + raw[k];
        out.addCell(cx, cy, water, heights);
    }
    for (std::uint32_t i = 0; i < floors; ++i) {
        Footprint f;
        if (!r.shape(f)) {
            report.errors.push_back("world.bin: cut short in the floors");
            out.clear();
            return false;
        }
        out.addFloor(f);
    }
    for (std::uint32_t i = 0; i < obstacles; ++i) {
        WorldObstacle o;
        std::uint8_t kind = 0;
        if (!r.shape(o.shape) || !r.get(kind)) {
            report.errors.push_back("world.bin: cut short in the obstacles");
            out.clear();
            return false;
        }
        o.kind = static_cast<ObstacleKind>(std::min<std::uint8_t>(kind, 3));
        out.addObstacle(o);
    }
    for (std::uint32_t i = 0; i < roads; ++i) {
        float v[7] = {};
        if (!r.bytes(v, sizeof(v))) {
            report.errors.push_back("world.bin: cut short in the roads");
            out.clear();
            return false;
        }
        out.addRoad({{v[0], v[1]}, {v[2], v[3]}, v[4], v[5], v[6]});
    }
    if (version >= 2) {
        std::uint32_t rooftops = 0;
        if (!r.get(rooftops)) {
            report.errors.push_back("world.bin: cut short in the rooftops");
            out.clear();
            return false;
        }
        for (std::uint32_t i = 0; i < rooftops; ++i) {
            Footprint f;
            if (!r.shape(f)) {
                report.errors.push_back("world.bin: cut short in the rooftops");
                out.clear();
                return false;
            }
            out.addRooftop(f);
        }
    }
    return true;
}

}  // namespace dplc

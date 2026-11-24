// Camps in 3D (camp.hpp): what a held sector's camp has, from its men and captives, and
// which way it faces (the nearest side at war with us).

#include <algorithm>
#include <cmath>

#include "dplc/sim.hpp"

namespace dplc {

std::optional<double> LogisticsSim::frontHeadingOf(Vec2 from) const {
    std::optional<double> heading;
    double best = 1e18;
    for (const auto& z : threat_.zones()) {
        if (z.playerHeld || z.vacant || z.skipped || z.activity <= 0.0 || friendHoldsZone(z)) continue;
        const double d = distance(z.center, from);
        if (d < 1.0 || d >= best) continue;
        best = d;
        double h = std::atan2(z.center.x - from.x, z.center.y - from.y) * 180.0 / 3.14159265358979323846;
        heading = h < 0.0 ? h + 360.0 : h;
    }
    return heading;
}

CampOrder LogisticsSim::campOrderFor(int zone, int maxMen) const {
    CampOrder o;
    const auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size()) return o;
    const auto& z = zones[static_cast<std::size_t>(zone)];
    const auto& b = balance_;
    o.center = z.center;
    o.reach = b.campReach;
    o.enemyHeading = frontHeadingOf(z.center);
    const int men = std::clamp(static_cast<int>(std::ceil(z.garrison)), 0, std::max(0, maxMen));
    o.watches = men <= 0 ? 0 : std::clamp(static_cast<int>(std::ceil(men / std::max(1.0, b.campMenPerWatch))), 1, b.campMaxWatches);
    const int sleepers = std::max(0, men - o.watches);
    o.tents = std::clamp(static_cast<int>(sleepers / std::max(1.0, b.campMenPerTent)), 0, b.campMaxTents);
    o.beds = std::clamp(sleepers - static_cast<int>(o.tents * b.campMenPerTent), 0, b.campMaxBeds);
    o.crates = std::clamp(1 + o.tents, 0, b.campMaxCrates);
    o.barriers = o.watches * 2 + (o.enemyHeading ? 3 : 0);
    o.workers = std::clamp(static_cast<int>(captivesIn(zone)), 0, 4);
    o.flag = true;
    o.fire = men > 0;
    std::uint64_t seed = 1469598103934665603ull;  // FNV-1a of the sector's id
    for (char c : z.id) seed = (seed ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    o.seed = seed;
    return o;
}

}  // namespace dplc

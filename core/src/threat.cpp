#include "dplc/threat.hpp"

#include <algorithm>
#include <cmath>

namespace dplc {

double ThreatMap::falloff(double dist, double radius) {
    if (radius <= 0.0) return 0.0;
    const double r = dist / radius;
    if (r <= 0.5) return 1.0;
    if (r >= 1.0) return 0.0;
    return (1.0 - r) / 0.5;
}

double ThreatMap::coverAt(Vec2 p) const {
    double cover = 0.0;
    for (const auto& cp : checkpoints_) {
        if (!cp.manned() || cp.node == kInvalidNode || cp.node >= graph_.nodeCount()) continue;
        const double d = distance(p, graph_.node(cp.node).pos);
        cover += balance_.checkpointCover * std::clamp(cp.strength, 0.0, 2.0) *
                 falloff(d, balance_.checkpointRange);
    }
    for (const auto& src : coverSources_) {
        if (src.cover <= 0.0 || src.reach <= 0.0) continue;
        cover += src.cover * falloff(distance(p, src.pos), src.reach);
    }
    return cover;
}

ThreatSample ThreatMap::samplePoint(Vec2 p, std::span<const std::uint8_t> visibleSectors,
                                    std::span<const std::uint8_t> visibleSites,
                                    std::span<const std::uint8_t> visibleNodes) const {
    ThreatSample s;
    double raw = 0.0;
    for (std::size_t i = 0; i < zones_.size(); ++i) {
        if (!visibleSectors.empty() && !visibleSectors[i]) continue;
        const auto& z = zones_[i];
        const double v = std::max(0.0, z.strength * z.modifier * z.activity * (1.0 - z.suppression)) *
                         falloff(distance(p, z.center), z.radius);
        if (v > raw) {
            raw = v;
            s.zoneIndex = static_cast<int>(i);
            s.faction = z.faction;
        }
    }
    // Dynamic outdoor native hazards take max against zones so overlapping spawns do not stack past cap.
    for (const auto& h : hazards_) {
        if (h.site != -2 && !visibleSites.empty() && (h.site < 0 || !visibleSites[static_cast<std::size_t>(h.site)])) continue;
        if (h.strength <= 0.0 || h.radius <= 0.0) continue;
        const double v = h.strength * falloff(distance(p, h.pos), h.radius);
        if (v > raw) {
            raw = v;
            if (!h.faction.empty()) {
                s.zoneIndex = -1;
                s.faction = h.faction;
            }
        }
    }
    // Enemy posts add to it (a post where their sector is weak still guards its road).
    double posts = 0.0, strongest = 0.0;
    for (const auto& post : enemyPosts_) {
        if (post.node == kInvalidNode || post.node >= graph_.nodeCount() || post.tolling) continue;
        if (!visibleNodes.empty() && !visibleNodes[post.node]) continue;
        const double v = balance_.enemyPostThreat * std::clamp(post.strength, 0.0, 2.0) *
                         falloff(distance(p, graph_.node(post.node).pos), balance_.checkpointRange * 0.5);
        posts += v;
        if (v > strongest && v > raw && (post.zone >= 0 || !post.faction.empty())) {
            strongest = v;
            s.zoneIndex = post.zone;
            if (!post.faction.empty())
                s.faction = post.faction;
            else if (post.zone >= 0 && static_cast<std::size_t>(post.zone) < zones_.size())
                s.faction = zones_[static_cast<std::size_t>(post.zone)].faction;
        }
    }
    raw += posts;
    s.raw = std::clamp(raw, 0.0, static_cast<double>(kMaxThreat));
    s.value = std::clamp(raw - coverAt(p), 0.0, static_cast<double>(kMaxThreat));
    return s;
}

void ThreatMap::rebuild() {
    edgeThreat_.assign(graph_.edgeCount(), {});
    for (EdgeIndex e = 0; e < graph_.edgeCount(); ++e) {
        const RoadEdge& edge = graph_.edge(e);
        if (edge.split) continue;
        const Vec2 a = graph_.node(edge.a).pos;
        const Vec2 b = graph_.node(edge.b).pos;
        // Long roads get more samples so a lair in the middle is not missed.
        const int samples = std::clamp(static_cast<int>(edge.length / 2048.0), 2, 16);
        ThreatSample worst;
        double worstRaw = 0.0;
        for (int i = 0; i <= samples; ++i) {
            const ThreatSample s = samplePoint(lerp(a, b, static_cast<double>(i) / samples));
            worstRaw = std::max(worstRaw, s.raw);
            if (s.value > worst.value ||
                (s.value == worst.value && worst.faction.empty() && !s.faction.empty()) ||
                (s.value == worst.value && worst.zoneIndex < 0 && s.zoneIndex >= 0))
                worst = s;
        }
        worst.raw = worstRaw;
        edgeThreat_[e] = worst;
    }
}

int ThreatMap::edgeIndex(EdgeIndex e) const {
    const double v = edgeThreat(e);
    return std::clamp(static_cast<int>(std::ceil(v - 1e-9)), 0, kMaxThreat);
}

int ThreatMap::rawEdgeIndex(EdgeIndex e) const {
    const double v = edgeThreat_.at(e).raw;
    return std::clamp(static_cast<int>(std::ceil(v - 1e-9)), 0, kMaxThreat);
}

}  // namespace dplc

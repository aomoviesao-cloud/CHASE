#include "dplc/road_graph.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>

namespace dplc {

std::string idKey(std::string_view id) {
    std::string key(id);
    for (char& ch : key)
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    return key == "liberitalia" ? "libertalia" : key;
}

bool sameId(std::string_view a, std::string_view b) {
    // Older co-saves spell the Libertalia site ID with an extra i.
    const bool oldSpellingSize = (a.size() == 11 && b.size() == 10) || (a.size() == 10 && b.size() == 11);
    if (oldSpellingSize) return idKey(a) == idKey(b);
    if (a.size() != b.size()) return false;
    const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
    for (std::size_t i = 0; i < a.size(); ++i)
        if (lower(a[i]) != lower(b[i])) return false;
    return true;
}

NodeIndex RoadGraph::addNode(RoadNode node) {
    if (node.id.empty() || byId_.count(idKey(node.id))) return kInvalidNode;
    const auto index = static_cast<NodeIndex>(nodes_.size());
    byId_.emplace(idKey(node.id), index);
    nodes_.push_back(std::move(node));
    adjacency_.emplace_back();
    return index;
}

EdgeIndex RoadGraph::addEdge(const std::string& aId, const std::string& bId, RoadKind road,
                             double length) {
    const NodeIndex a = find(aId);
    const NodeIndex b = find(bId);
    if (a == kInvalidNode || b == kInvalidNode || a == b) return kInvalidEdge;

    RoadEdge e;
    e.a = a;
    e.b = b;
    e.road = road;
    e.length = length > 0.0 ? length : distance(nodes_[a].pos, nodes_[b].pos);
    if (e.length <= 0.0) e.length = 1.0;  // coincident placeholder nodes

    const auto index = static_cast<EdgeIndex>(edges_.size());
    edges_.push_back(e);
    adjacency_[a].push_back(index);
    adjacency_[b].push_back(index);
    return index;
}

NodeIndex RoadGraph::find(const std::string& id) const {
    auto it = byId_.find(idKey(id));
    return it == byId_.end() ? kInvalidNode : it->second;
}

Vec2 RoadGraph::pointOnEdge(EdgeIndex e, NodeIndex from, double t) const {
    return roadPoint(e, from, t).pos;
}

RoadPoint RoadGraph::roadPoint(EdgeIndex e, NodeIndex from, double t) const {
    const auto& edge = edges_.at(e);
    t = std::clamp(t, 0.0, 1.0);
    if (edge.path.size() == 1) return edge.path.front();
    if (edge.path.empty()) {
        const auto& start = node(from);
        const auto& end = node(edge.other(from));
        return {lerp(start.pos, end.pos, t), start.z + (end.z - start.z) * t};
    }
    if (from == edge.b) t = 1.0 - t;
    const auto next = std::upper_bound(edge.offsets.begin(), edge.offsets.end(), t);
    if (next == edge.offsets.end()) return edge.path.back();
    const auto i = static_cast<std::size_t>(next - edge.offsets.begin());
    const auto& a = edge.path[i - 1];
    const auto& b = edge.path[i];
    const double f = (t - edge.offsets[i - 1]) / (edge.offsets[i] - edge.offsets[i - 1]);
    return {lerp(a.pos, b.pos, f), a.z + (b.z - a.z) * f};
}

void RoadGraph::setPath(const RoadPath& path) {
    const auto a = find(path.a), b = find(path.b);
    if (a == kInvalidNode || b == kInvalidNode) return;
    for (auto i : edgesAt(a)) {
        auto& edge = edges_[i];
        if (edge.other(a) != b) continue;
        edge.walkReason = path.reason;
        edge.verified = path.verified;
        edge.blocked = path.verified && path.points.empty();
        if (path.points.empty()) continue;  // retain the map trace for an unverified crossing
        edge.path.clear();
        edge.offsets.clear();
        double length = 0.0;
        for (std::size_t k = 0; k < path.points.size(); ++k) {
            const std::size_t j = edge.a == a ? k : path.points.size() - 1 - k;
            const double t = path.points.size() > 1 ? static_cast<double>(j) / (path.points.size() - 1) : 0.0;
            const double z = path.heights.size() == path.points.size() ? path.heights[j] :
                node(a).z + (node(b).z - node(a).z) * t;
            if (!edge.path.empty()) {
                const double step = distance(edge.path.back().pos, path.points[j]);
                if (step <= 0.001) continue;
                length += step;
            }
            edge.path.push_back({path.points[j], z});
            edge.offsets.push_back(length);
        }
        if (length > 0.0)
            for (double& x : edge.offsets) x /= length;
    }
}

std::vector<RoadPoint> RoadGraph::remainingPath(EdgeIndex i, NodeIndex from, double t) const {
    const auto& edge = edges_.at(i);
    if (edge.path.size() < 2) return {roadPoint(i, from, t), roadPoint(i, from, 1.0)};
    std::vector<RoadPoint> points{roadPoint(i, from, t)};
    const bool forward = from == edge.a;
    for (std::size_t k = 0; k < edge.path.size(); ++k) {
        const auto j = forward ? k : edge.path.size() - k - 1;
        const double at = forward ? edge.offsets[j] : 1.0 - edge.offsets[j];
        if (at > t) points.push_back(edge.path[j]);
    }
    return points;
}

namespace {
// A point on a line, how far it is walked to the joining node, and the segment it lies on.
struct LinePoint {
    RoadPoint at;
    double walk = 0.0;
    std::size_t segment = 0;
};

RoadPoint lerpPoint(const RoadPoint& a, const RoadPoint& b, double t) {
    return {lerp(a.pos, b.pos, t), a.z + (b.z - a.z) * t};
}

// Points every `step` along the line, within `reach` of its end (fromEnd) or its start.
std::vector<LinePoint> samplesNear(const std::vector<RoadPoint>& line, bool fromEnd, double reach, double step) {
    std::vector<LinePoint> out;
    if (line.size() < 2) return out;
    double walked = 0.0;
    const std::size_t segs = line.size() - 1;
    for (std::size_t n = 0; n < segs && walked <= reach; ++n) {
        const std::size_t k = fromEnd ? segs - 1 - n : n;
        // walked from the node's end of this segment
        const RoadPoint& near = fromEnd ? line[k + 1] : line[k];
        const RoadPoint& far = fromEnd ? line[k] : line[k + 1];
        const double len = distance(near.pos, far.pos);
        for (double d = 0.0; d < len && walked + d <= reach; d += step) {
            const double t = len > 0.0 ? d / len : 0.0;
            out.push_back({lerpPoint(near, far, t), walked + d, k});
        }
        walked += len;
    }
    return out;
}

std::vector<RoadPoint> joinTwo(std::vector<RoadPoint> a, const std::vector<RoadPoint>& b, double maxShortcut,
                               double lookAround, double minSaving) {
    if (a.empty()) return b;
    if (b.empty()) return a;
    const auto tail = samplesNear(a, true, lookAround, 50.0);
    const auto head = samplesNear(b, false, lookAround, 50.0);
    double bestSaving = minSaving;
    const LinePoint* cutA = nullptr;
    const LinePoint* cutB = nullptr;
    for (const auto& p : tail)
        for (const auto& q : head) {
            const double straight = distance(p.at.pos, q.at.pos);
            if (straight > maxShortcut) continue;
            const double saving = p.walk + q.walk - straight;
            if (saving > bestSaving) {
                bestSaving = saving;
                cutA = &p;
                cutB = &q;
            }
        }
    std::vector<RoadPoint> out;
    if (cutA && cutB) {
        out.assign(a.begin(), a.begin() + static_cast<std::ptrdiff_t>(cutA->segment + 1));
        if (distance(out.back().pos, cutA->at.pos) > 0.001) out.push_back(cutA->at);
        if (distance(out.back().pos, cutB->at.pos) > 0.001) out.push_back(cutB->at);
        for (std::size_t k = cutB->segment + 1; k < b.size(); ++k)
            if (distance(out.back().pos, b[k].pos) > 0.001) out.push_back(b[k]);
        return out;
    }
    out = std::move(a);
    for (const auto& p : b)
        if (distance(out.back().pos, p.pos) > 0.001) out.push_back(p);
    return out;
}
}  // namespace

std::vector<RoadPoint> joinRoadLegs(const std::vector<std::vector<RoadPoint>>& legs, double maxShortcut,
                                    double lookAround, double minSaving) {
    std::vector<RoadPoint> out;
    for (const auto& leg : legs) out = joinTwo(std::move(out), leg, maxShortcut, lookAround, minSaving);
    return out;
}

std::optional<Route> RoadGraph::findRoute(NodeIndex start, NodeIndex goal,
                                          const SpeedFn& speedForRoad,
                                          const EdgeCostFn& edgeCost, bool allowBlocked) const {
    if (start >= nodes_.size() || goal >= nodes_.size()) return std::nullopt;
    if (start == goal) return Route{};

    double maxSpeed = 0.0;
    for (auto k : {RoadKind::Highway, RoadKind::Street, RoadKind::Dirt, RoadKind::Rubble})
        maxSpeed = std::max(maxSpeed, speedForRoad(k));
    if (maxSpeed <= 0.0) return std::nullopt;

    const auto inf = std::numeric_limits<double>::infinity();
    std::vector<double> g(nodes_.size(), inf);
    std::vector<EdgeIndex> cameBy(nodes_.size(), kInvalidEdge);
    std::vector<bool> closed(nodes_.size(), false);

    auto heuristic = [&](NodeIndex n) {
        return distance(nodes_[n].pos, nodes_[goal].pos) / maxSpeed;
    };

    using Item = std::pair<double, NodeIndex>;  // f-score, node
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;
    g[start] = 0.0;
    open.push({heuristic(start), start});

    while (!open.empty()) {
        const NodeIndex cur = open.top().second;
        open.pop();
        if (closed[cur]) continue;
        closed[cur] = true;
        if (cur == goal) break;

        for (EdgeIndex ei : adjacency_[cur]) {
            const RoadEdge& e = edges_[ei];
            if (e.split || (e.blocked && !allowBlocked)) continue;
            const NodeIndex next = e.other(cur);
            if (closed[next]) continue;
            const double speed = speedForRoad(e.road);
            if (speed <= 0.0) continue;
            const double hours = e.length / speed;
            const double cost = edgeCost ? edgeCost(ei, hours) : hours;
            if (!(cost < inf)) continue;  // blocked edge
            const double tentative = g[cur] + cost;
            if (tentative < g[next]) {
                g[next] = tentative;
                cameBy[next] = ei;
                open.push({tentative + heuristic(next), next});
            }
        }
    }

    if (!(g[goal] < inf)) return std::nullopt;

    Route route;
    route.cost = g[goal];
    for (NodeIndex n = goal; n != start;) {
        const EdgeIndex ei = cameBy[n];
        const NodeIndex prev = edges_[ei].other(n);
        route.steps.push_back({ei, prev, n});
        route.totalLength += edges_[ei].length;
        n = prev;
    }
    std::reverse(route.steps.begin(), route.steps.end());
    return route;
}

std::vector<NodeIndex> RoadGraph::articulationPoints() const {
    // Iterative Tarjan to avoid deep recursion on large graphs.
    const std::size_t n = nodes_.size();
    std::vector<int> disc(n, -1), low(n, 0);
    std::vector<NodeIndex> parent(n, kInvalidNode);
    std::vector<EdgeIndex> parentEdge(n, kInvalidEdge);  // handles parallel roads
    std::vector<bool> isCut(n, false);
    int timer = 0;

    struct Frame {
        NodeIndex node;
        std::size_t nextEdge;
        int children;
    };

    for (NodeIndex root = 0; root < n; ++root) {
        if (disc[root] != -1) continue;
        std::vector<Frame> stack{{root, 0, 0}};
        disc[root] = low[root] = timer++;

        while (!stack.empty()) {
            Frame& f = stack.back();
            const auto& adj = adjacency_[f.node];
            if (f.nextEdge < adj.size()) {
                const EdgeIndex ei = adj[f.nextEdge++];
                if (edges_[ei].split) continue;
                const NodeIndex to = edges_[ei].other(f.node);
                if (disc[to] == -1) {
                    parent[to] = f.node;
                    parentEdge[to] = ei;
                    ++f.children;
                    disc[to] = low[to] = timer++;
                    stack.push_back({to, 0, 0});
                } else if (ei != parentEdge[f.node]) {
                    low[f.node] = std::min(low[f.node], disc[to]);
                }
            } else {
                const NodeIndex done = f.node;
                const int children = f.children;
                stack.pop_back();
                if (!stack.empty()) {
                    const NodeIndex p = stack.back().node;
                    low[p] = std::min(low[p], low[done]);
                    if (parent[p] != kInvalidNode && low[done] >= disc[p]) isCut[p] = true;
                } else if (children > 1) {
                    isCut[done] = true;  // root with 2+ DFS children
                }
            }
        }
    }

    std::vector<NodeIndex> out;
    for (NodeIndex i = 0; i < n; ++i)
        if (isCut[i]) out.push_back(i);
    return out;
}

NodeIndex RoadGraph::nearestNode(Vec2 p, std::optional<NodeKind> kind,
                                 const std::string& faction) const {
    NodeIndex best = kInvalidNode;
    double bestDist = std::numeric_limits<double>::infinity();
    for (NodeIndex i = 0; i < nodes_.size(); ++i) {
        const RoadNode& node = nodes_[i];
        if (kind && node.kind != *kind) continue;
        if (!faction.empty() && !sameId(node.faction, faction)) continue;
        const double d = distance(p, node.pos);
        if (d < bestDist) {
            bestDist = d;
            best = i;
        }
    }
    return best;
}

EdgeIndex RoadGraph::nearestEdge(Vec2 p, double maxDist, Vec2* at, double* along) const {
    EdgeIndex best = kInvalidEdge;
    double bestDist = maxDist;
    for (EdgeIndex e = 0; e < edges_.size(); ++e) {
        const auto& edge = edges_[e];
        if (edge.split || edge.blocked) continue;
        auto project = [&](Vec2 a, Vec2 b, double from, double to) {
            const double dx = b.x - a.x, dy = b.y - a.y;
            const double len2 = dx * dx + dy * dy;
            const double t = len2 > 0.0 ? std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / len2, 0.0, 1.0) : 0.0;
            const Vec2 q = lerp(a, b, t);
            const double d = distance(p, q);
            if (d <= bestDist) {
                bestDist = d;
                best = e;
                if (at) *at = q;
                if (along) *along = from + (to - from) * t;
            }
        };
        if (edge.path.size() < 2) {
            project(node(edge.a).pos, node(edge.b).pos, 0.0, 1.0);
        } else {
            for (std::size_t i = 1; i < edge.path.size(); ++i)
                project(edge.path[i - 1].pos, edge.path[i].pos, edge.offsets[i - 1], edge.offsets[i]);
        }
    }
    return best;
}

NodeIndex RoadGraph::addRoadside(Vec2 p, const std::string& id, const std::string& name, double maxDist) {
    Vec2 q;
    double fraction = 0.0;
    const EdgeIndex bestEdge = nearestEdge(p, maxDist, &q, &fraction);
    if (bestEdge == kInvalidEdge || id.empty() || find(id) != kInvalidNode) return kInvalidNode;
    const RoadEdge road = edges_[bestEdge];
    const NodeIndex aIdx = road.a;
    const NodeIndex bIdx = road.b;
    const RoadNode& a = nodes_[aIdx];
    const RoadNode& b = nodes_[bIdx];
    const auto roadAt = roadPoint(bestEdge, aIdx, fraction);
    RoadNode n;
    n.id = id;
    n.name = name;
    n.kind = NodeKind::Junction;
    n.pos = p;
    n.z = roadAt.z;
    double heading = std::atan2(b.pos.x - a.pos.x, b.pos.y - a.pos.y) * 180.0 / 3.14159265358979;
    if (heading < 0.0) heading += 360.0;
    n.heading = heading;
    n.roadside = true;
    const Biome inheritedBiome =
        (a.biome != Biome::Rural) ? a.biome
        : (b.biome == Biome::Highway || b.biome == Biome::Urban) ? b.biome
                                                                 : Biome::Rural;
    const std::string aId = a.id, bId = b.id;
    const NodeIndex newIdx = addNode(std::move(n));
    if (newIdx == kInvalidNode) return kInvalidNode;
    if (nodes_.back().biome == Biome::Rural) nodes_.back().biome = inheritedBiome;

    // Replace the spanned edge in adjacency_ while keeping its EdgeIndex slot stable for saves.
    edges_[bestEdge].split = true;
    for (NodeIndex end : {aIdx, bIdx}) {
        auto& adj = adjacency_[end];
        adj.erase(std::remove(adj.begin(), adj.end(), bestEdge), adj.end());
    }
    const EdgeIndex e1 = addEdge(id, aId, road.road, std::max(1.0, road.length * fraction));
    const EdgeIndex e2 = addEdge(id, bId, road.road, std::max(1.0, road.length * (1.0 - fraction)));
    if (road.path.size() >= 2) {
        for (NodeIndex end : {aIdx, bIdx}) {
            const double offset = end == aIdx ? 1.0 - fraction : fraction;
            RoadPath part{id, node(end).id, {}, {}, road.walkReason, road.verified};
            for (const auto& point : remainingPath(bestEdge, end == aIdx ? bIdx : aIdx, offset)) {
                part.points.push_back(point.pos);
                part.heights.push_back(point.z);
            }
            setPath(part);
        }
    }
    if (e1 != kInvalidEdge) edges_[e1].splitOf = bestEdge;
    if (e2 != kInvalidEdge) edges_[e2].splitOf = bestEdge;
    return newIdx;
}

void RoadGraph::truncate(std::size_t nodes, std::size_t edges) {
    if (nodes >= nodes_.size() && edges >= edges_.size()) return;
    const std::size_t keepNodes = std::min(nodes, nodes_.size());
    const std::size_t keepEdges = std::min(edges, edges_.size());
    // Restore original parent edges before dropping the split segments created from them.
    for (std::size_t ei = keepEdges; ei < edges_.size(); ++ei) {
        const EdgeIndex parent = edges_[ei].splitOf;
        if (parent != kInvalidEdge && parent < keepEdges) {
            edges_[parent].split = false;
        }
    }
    for (std::size_t i = keepNodes; i < nodes_.size(); ++i) byId_.erase(idKey(nodes_[i].id));
    nodes_.resize(keepNodes);
    edges_.resize(keepEdges);
    adjacency_.assign(keepNodes, {});
    for (EdgeIndex ei = 0; ei < static_cast<EdgeIndex>(edges_.size()); ++ei) {
        const RoadEdge& e = edges_[ei];
        if (e.split) continue;
        if (e.a < keepNodes && e.b < keepNodes) {
            adjacency_[e.a].push_back(ei);
            adjacency_[e.b].push_back(ei);
        }
    }
}

std::vector<NodeIndex> RoadGraph::destinationsFrom(NodeIndex origin) const {
    std::vector<NodeIndex> out;
    for (NodeIndex i = 0; i < nodes_.size(); ++i)
        if (i != origin && nodes_[i].kind == NodeKind::Settlement) out.push_back(i);
    return out;
}

}  // namespace dplc

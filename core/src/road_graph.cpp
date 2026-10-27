#include "dplc/road_graph.hpp"

#include <algorithm>
#include <limits>
#include <queue>

namespace dplc {

std::string idKey(std::string_view id) {
    std::string key(id);
    for (char& ch : key)
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    return key;
}

bool sameId(std::string_view a, std::string_view b) {
    return a.size() == b.size() && idKey(a) == idKey(b);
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
    const RoadEdge& edge = edges_.at(e);
    const Vec2 start = nodes_.at(from).pos;
    const Vec2 end = nodes_.at(edge.other(from)).pos;
    return lerp(start, end, std::clamp(t, 0.0, 1.0));
}

std::optional<Route> RoadGraph::findRoute(NodeIndex start, NodeIndex goal,
                                          const SpeedFn& speedForRoad,
                                          const EdgeCostFn& edgeCost) const {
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
        if (!faction.empty() && node.faction != faction) continue;
        const double d = distance(p, node.pos);
        if (d < bestDist) {
            bestDist = d;
            best = i;
        }
    }
    return best;
}

NodeIndex RoadGraph::nextOfKind(NodeIndex after, NodeKind kind, NodeIndex skip) const {
    const std::size_t n = nodes_.size();
    const std::size_t start = after < n ? static_cast<std::size_t>(after) + 1 : 0;
    for (std::size_t k = 0; k < n; ++k) {
        const auto i = static_cast<NodeIndex>((start + k) % n);
        if (i != skip && nodes_[i].kind == kind) return i;
    }
    return kInvalidNode;
}

NodeIndex RoadGraph::nthOfKind(std::size_t n, NodeKind kind) const {
    for (NodeIndex i = 0; i < nodes_.size(); ++i)
        if (nodes_[i].kind == kind && n-- == 0) return i;
    return kInvalidNode;
}

std::size_t RoadGraph::countOfKind(NodeKind kind) const {
    return static_cast<std::size_t>(
        std::count_if(nodes_.begin(), nodes_.end(), [&](const RoadNode& n) { return n.kind == kind; }));
}

}  // namespace dplc

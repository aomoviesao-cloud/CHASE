#pragma once

#include "dplc/sim.hpp"

namespace dplc {

std::vector<Vec2> groundRoadPath(const LogisticsSim& sim, const RoadGraph& graph, Vec2 from, Vec2 to);
Vec2 roadProgress(const std::vector<Vec2>& path, double fraction);

}  // namespace dplc

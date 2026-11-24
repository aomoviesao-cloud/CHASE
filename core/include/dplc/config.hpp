#pragma once
// Loads Data/DPLC/*.json. Errors are collected, not thrown, so one bad entry in a
// user-edited file is reported in the log and skipped instead of stopping the mod.

#include <string>
#include <vector>

#include <unordered_map>

#include "dplc/balance.hpp"
#include "dplc/placement.hpp"
#include "dplc/road_graph.hpp"
#include "dplc/sites.hpp"
#include "dplc/threat.hpp"
#include "dplc/world.hpp"

namespace dplc {

struct ConfigReport {
    std::vector<std::string> errors;
    std::vector<std::string> warnings;
    bool ok() const { return errors.empty(); }
};

// Each function returns false only if the text is not valid JSON or has the wrong
// top-level shape. Individual bad entries are skipped and reported.
bool loadRoads(const std::string& jsonText, RoadGraph& out, ConfigReport& report);
bool loadZones(const std::string& jsonText, std::vector<InfluenceZone>& out, ConfigReport& report);
// sites.json (tools/esm/sites.py): every outdoor place with its role.
bool loadSites(const std::string& jsonText, std::vector<Site>& out, ConfigReport& report);
// road_paths.json: each road as it runs on the Pip-Boy map.
bool loadRoadPaths(const std::string& jsonText, std::vector<RoadPath>& out, ConfigReport& report);
// wild.json: creatures with no place of their kind near ([x, y, side]).
bool loadWild(const std::string& jsonText, std::vector<WildPoint>& out, ConfigReport& report);
// footholds.json: camps another mod gives the Minutemen (You and What Army 2).
bool loadFootholds(const std::string& jsonText, std::vector<Foothold>& out, ConfigReport& report);
bool loadBalance(const std::string& jsonText, Balance& out, ConfigReport& report);
// names.json: {"first": [...], "last": [...]} -> Balance::firstNames / lastNames.
bool loadNames(const std::string& jsonText, Balance& out, ConfigReport& report);
// road_pieces.json (tools/esm/road_pieces.py): Fallout4.esm form IDs of road surfaces.
bool loadRoadPieces(const std::string& jsonText, std::vector<std::uint32_t>& out, ConfigReport& report);
// site_refs.json (tools/esm/site_refs.py): road centre lines and obstacles per node.
bool loadSiteRefs(const std::string& jsonText, std::unordered_map<std::string, SiteRefs>& out, ConfigReport& report);
// ground.json (tools/esm/pads.py): the landscape, floors and pads round nodes and places.
bool loadGround(const std::string& jsonText, GroundMap& out, ConfigReport& report);

}  // namespace dplc

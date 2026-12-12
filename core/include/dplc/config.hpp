#pragma once
// Loads Data/DPLC/*.json. Errors are collected, not thrown, so one bad entry in a
// user-edited file is reported in the log and skipped instead of stopping the mod.

#include <string>
#include <vector>
#include <array>
#include <map>

#include <unordered_map>

#include "dplc/balance.hpp"
#include "dplc/camp.hpp"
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

enum class MentionKind { Dialogue, Book, Holotape, Terminal };

struct PlaceMention {
    std::string site;
    std::uint8_t level = 1;
    std::string holder;
    std::uint32_t speaker = 0;
    bool radio = false;
};

using PlaceMentions = std::array<std::map<std::uint64_t, std::vector<PlaceMention>>, 4>;
constexpr std::uint64_t placeMentionKey(std::uint32_t form, std::uint16_t item = 0) {
    return (static_cast<std::uint64_t>(form) << 16) | item;
}
bool loadPlaceMentions(const std::string& text, PlaceMentions& out, ConfigReport& report);

// Each function returns false only if the text is not valid JSON or has the wrong
// top-level shape. Individual bad entries are skipped and reported.
bool loadRoads(const std::string& jsonText, RoadGraph& out, ConfigReport& report);
bool loadZones(const std::string& jsonText, std::vector<InfluenceZone>& out, ConfigReport& report);
// sites.json (tools/esm/sites.py): every outdoor place with its role.
bool loadSites(const std::string& jsonText, std::vector<Site>& out, ConfigReport& report);
// road_paths.json: each road as it runs on the Pip-Boy map.
bool loadWalkRoutes(const std::string& jsonText, RoadGraph& graph, ConfigReport& report);
bool loadRoadPaths(const std::string& jsonText, std::vector<RoadPath>& out, ConfigReport& report);
// wild.json: creatures with no place of their kind near ([x, y, side]).
bool loadWild(const std::string& jsonText, std::vector<WildPoint>& out, ConfigReport& report);
// footholds.json: camps another mod gives the Minutemen (You and What Army 2).
// guest_bases.json: "bases" here; its "sites" are read by loadSites.
bool loadGuestBases(const std::string& jsonText, std::vector<GuestBase>& out, ConfigReport& report);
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
// vignettes.json: reusable handcrafted micro-vignette prop compositions.
bool loadVignettes(const std::string& jsonText, VignetteLibrary& out, ConfigReport& report);
// anchors.json (tools/esm/anchors.py): primary exterior load doors per site/zone.
// interiors.json (tools/esm/interiors.py): doors and interior cells per site.
bool loadInteriors(const std::string& jsonText, std::unordered_map<std::string, SiteInteriors>& out, ConfigReport& report);
// One site's pieces for its 3D view (data/DPLC/interiors/<site>.json).
bool loadSiteScene(const std::string& jsonText, SiteScene& out, ConfigReport& report);
bool loadSiteAnchors(const std::string& jsonText, std::unordered_map<std::string, DoorAnchor>& out,
                     ConfigReport& report);
// flags.json: vanilla flag swaps and clean flagpole hoist positions.
bool loadFlags(const std::string& jsonText, std::vector<FlagSwapEntry>& out, ConfigReport& report);
// restore.json's material remaps (the game's material -> our cleaned one), for the scripts to
// add to the clean material swap; its entries are read with loadFlags.
bool loadRestoreRemaps(const std::string& jsonText, std::vector<std::pair<std::string, std::string>>& out,
                       ConfigReport& report);
// interior_anchors.json: safe interior cell camp placement anchors.
bool loadInteriorAnchors(const std::string& jsonText, std::vector<InteriorCampAnchor>& out, ConfigReport& report);

}  // namespace dplc

#include "dplc/config.hpp"

#include <algorithm>

#include <nlohmann/json.hpp>

namespace dplc {

using nlohmann::json;

namespace {

bool parse(const std::string& text, json& out, ConfigReport& report, const char* file) {
    out = json::parse(text, nullptr, /*allow_exceptions=*/false, /*ignore_comments=*/true);
    if (out.is_discarded()) {
        report.errors.push_back(std::string(file) + ": not valid JSON");
        return false;
    }
    return true;
}

bool readVec2(const json& j, Vec2& out) {
    if (!j.is_array() || j.size() < 2 || !j[0].is_number() || !j[1].is_number()) return false;
    out = {j[0].get<double>(), j[1].get<double>()};
    return true;
}

bool parseNodeKind(const std::string& s, NodeKind& out) {
    if (s == "junction") out = NodeKind::Junction;
    else if (s == "bridge") out = NodeKind::Bridge;
    else if (s == "settlement") out = NodeKind::Settlement;
    else if (s == "site") out = NodeKind::Site;
    else if (s == "lair") out = NodeKind::Lair;
    else return false;
    return true;
}

bool parseRoadKind(const std::string& s, RoadKind& out) {
    if (s == "highway") out = RoadKind::Highway;
    else if (s == "street") out = RoadKind::Street;
    else if (s == "dirt") out = RoadKind::Dirt;
    else if (s == "rubble") out = RoadKind::Rubble;
    else return false;
    return true;
}

template <std::size_t N>
void readTable(const json& j, const char* key, std::array<double, N>& out, ConfigReport& report) {
    if (!j.contains(key)) return;
    const json& a = j[key];
    if (!a.is_array() || a.size() != N) {
        report.warnings.push_back(std::string("balance: '") + key + "' must be an array of " +
                                  std::to_string(N) + " numbers; using defaults");
        return;
    }
    for (std::size_t i = 0; i < N; ++i) {
        if (!a[i].is_number() || a[i].get<double>() < 0.0) {
            report.warnings.push_back(std::string("balance: '") + key + "' has a bad value; using defaults");
            return;
        }
    }
    for (std::size_t i = 0; i < N; ++i) out[i] = a[i].get<double>();
}

void readNumber(const json& j, const char* key, double& out, ConfigReport& report,
                double minValue = 0.0) {
    if (!j.contains(key)) return;
    if (!j[key].is_number() || j[key].get<double>() < minValue) {
        report.warnings.push_back(std::string("balance: '") + key + "' is invalid; using default");
        return;
    }
    out = j[key].get<double>();
}

void readCarrier(const json& j, const char* key, CarrierSpec& out, ConfigReport& report) {
    if (!j.contains(key) || !j[key].is_object()) return;
    const json& c = j[key];
    readNumber(c, "capacity", out.capacity, report, 1.0);
    readNumber(c, "speedMult", out.speedMult, report, 0.01);
    readNumber(c, "armor", out.armor, report);
}

}  // namespace

bool loadRoads(const std::string& text, RoadGraph& out, ConfigReport& report) {
    json j;
    if (!parse(text, j, report, "roads.json")) return false;
    if (!j.is_object() || !j.contains("nodes") || !j["nodes"].is_array()) {
        report.errors.push_back("roads.json: expected an object with a 'nodes' array");
        return false;
    }

    for (const auto& n : j["nodes"]) {
        RoadNode node;
        if (!n.is_object() || !n.contains("id") || !n["id"].is_string()) {
            report.errors.push_back("roads.json: node without a string 'id' skipped");
            continue;
        }
        node.id = n["id"].get<std::string>();
        node.name = n.value("name", node.id);
        if (!parseNodeKind(n.value("kind", std::string("junction")), node.kind)) {
            report.errors.push_back("roads.json: node '" + node.id + "' has unknown kind");
            continue;
        }
        if (!n.contains("pos") || !readVec2(n["pos"], node.pos)) {
            report.errors.push_back("roads.json: node '" + node.id + "' needs pos [x, y] or [x, y, z]");
            continue;
        }
        if (n["pos"].size() >= 3 && n["pos"][2].is_number()) node.z = n["pos"][2].get<double>();
        node.form = n.value("form", std::string());
        node.faction = n.value("faction", std::string());
        node.location = n.value("location", std::string());
        node.zone = n.value("zone", std::string());
        if (n.contains("heading") && n["heading"].is_number()) {
            node.heading = std::fmod(n["heading"].get<double>(), 360.0);
            if (node.heading < 0.0) node.heading += 360.0;
        }
        if (node.kind == NodeKind::Lair && node.faction.empty())
            report.warnings.push_back("roads.json: lair '" + node.id + "' has no faction");
        if (node.kind == NodeKind::Settlement && node.location.empty())
            report.warnings.push_back("roads.json: settlement '" + node.id +
                                      "' has no location (its menu button shows no name)");
        if (out.addNode(std::move(node)) == kInvalidNode)
            report.errors.push_back("roads.json: duplicate node id '" + n["id"].get<std::string>() + "'");
    }

    if (j.contains("edges")) {
        if (!j["edges"].is_array()) {
            report.errors.push_back("roads.json: 'edges' must be an array");
        } else {
            for (const auto& e : j["edges"]) {
                if (!e.is_object() || !e.contains("a") || !e.contains("b") || !e["a"].is_string() ||
                    !e["b"].is_string()) {
                    report.errors.push_back("roads.json: edge needs string 'a' and 'b'");
                    continue;
                }
                const std::string a = e["a"].get<std::string>();
                const std::string b = e["b"].get<std::string>();
                RoadKind road = RoadKind::Street;
                if (!parseRoadKind(e.value("road", std::string("street")), road)) {
                    report.errors.push_back("roads.json: edge " + a + "-" + b + " has unknown road kind");
                    continue;
                }
                const double length = e.value("length", 0.0);
                if (out.addEdge(a, b, road, length) == kInvalidEdge)
                    report.errors.push_back("roads.json: edge " + a + "-" + b +
                                            " references an unknown node or loops on itself");
            }
        }
    }

    for (NodeIndex i = 0; i < out.nodeCount(); ++i)
        if (out.edgesAt(i).empty())
            report.warnings.push_back("roads.json: node '" + out.node(i).id + "' has no roads");
    return true;
}

bool loadSites(const std::string& text, std::vector<Site>& out, ConfigReport& report) {
    json j;
    if (!parse(text, j, report, "sites.json")) return false;
    if (!j.is_object() || !j.contains("sites") || !j["sites"].is_array()) {
        report.errors.push_back("sites.json: expected an object with a 'sites' array");
        return false;
    }
    for (const auto& s : j["sites"]) {
        Site site;
        if (!s.is_object() || !s.contains("id") || !s["id"].is_string() || !s.contains("pos") ||
            !readVec2(s["pos"], site.pos)) {
            report.errors.push_back("sites.json: a site needs string 'id' and pos [x, y]");
            continue;
        }
        site.id = s["id"].get<std::string>();
        site.name = s.value("name", site.id);
        site.z = s.value("z", 0.0);
        site.role = siteRoleFromName(s.value("role", std::string("none")));
        if (s.contains("kind") && s["kind"].is_number_integer()) site.kind = s["kind"].get<int>();
        if (s.contains("marker") && s["marker"].is_string()) site.marker = s["marker"].get<std::string>();
        if (s.contains("native") && s["native"].is_string()) site.native = s["native"].get<std::string>();
        if (s.contains("folk") && s["folk"].is_array() && s["folk"].size() >= 2 && s["folk"][0].is_number() &&
            s["folk"][1].is_number()) {
            site.folkOut = std::max(0, s["folk"][0].get<int>());
            site.folkIn = std::max(0, s["folk"][1].get<int>());
        }
        if (s.contains("people") && s["people"].is_array())
            for (const auto& p : s["people"]) {
                Vec2 v;
                if (readVec2(p, v)) site.people.push_back(v);
            }
        if (s.contains("location") && s["location"].is_string()) site.location = s["location"].get<std::string>();
        if (s.contains("skipWith") && s["skipWith"].is_string()) site.skipWith = s["skipWith"].get<std::string>();
        if (s.contains("pieces") && s["pieces"].is_array())
            for (const auto& p : s["pieces"]) {
                // [form "0x...", x, y, rot]
                if (!p.is_array() || p.size() < 4 || !p[0].is_string()) continue;
                SitePiece piece;
                piece.form = static_cast<std::uint32_t>(std::stoul(p[0].get<std::string>(), nullptr, 16));
                piece.x = p[1].is_number() ? p[1].get<float>() : 0.0f;
                piece.y = p[2].is_number() ? p[2].get<float>() : 0.0f;
                piece.rot = p[3].is_number() ? p[3].get<float>() : 0.0f;
                if (piece.form) site.pieces.push_back(piece);
            }
        out.push_back(std::move(site));
    }
    return true;
}

bool loadRoadPaths(const std::string& text, std::vector<RoadPath>& out, ConfigReport& report) {
    json j;
    if (!parse(text, j, report, "road_paths.json")) return false;
    if (!j.is_object() || !j.contains("paths") || !j["paths"].is_array()) {
        report.errors.push_back("road_paths.json: expected an object with a 'paths' array");
        return false;
    }
    for (const auto& p : j["paths"]) {
        RoadPath path;
        if (!p.is_object() || !p.contains("a") || !p["a"].is_string() || !p.contains("b") || !p["b"].is_string() ||
            !p.contains("points") || !p["points"].is_array())
            continue;
        path.a = p["a"].get<std::string>();
        path.b = p["b"].get<std::string>();
        for (const auto& pt : p["points"]) {
            Vec2 v;
            if (readVec2(pt, v)) path.points.push_back(v);
        }
        if (path.points.size() >= 2) out.push_back(std::move(path));
    }
    return true;
}

bool loadWild(const std::string& text, std::vector<WildPoint>& out, ConfigReport& report) {
    json j;
    if (!parse(text, j, report, "wild.json")) return false;
    if (!j.is_object() || !j.contains("wild") || !j["wild"].is_array()) {
        report.errors.push_back("wild.json: expected an object with a 'wild' array");
        return false;
    }
    for (const auto& w : j["wild"]) {
        if (!w.is_array() || w.size() < 3 || !w[0].is_number() || !w[1].is_number() || !w[2].is_string()) continue;
        out.push_back({{w[0].get<double>(), w[1].get<double>()}, w[2].get<std::string>()});
    }
    return true;
}

bool loadFootholds(const std::string& text, std::vector<Foothold>& out, ConfigReport& report) {
    json j;
    if (!parse(text, j, report, "footholds.json")) return false;
    if (!j.is_object() || !j.contains("footholds") || !j["footholds"].is_array()) {
        report.errors.push_back("footholds.json: expected an object with a 'footholds' array");
        return false;
    }
    for (const auto& f : j["footholds"]) {
        Foothold h;
        if (!f.is_object() || !f.contains("id") || !f["id"].is_string() || !f.contains("pos") || !readVec2(f["pos"], h.pos) ||
            !f.contains("plugin") || !f["plugin"].is_string() || !f.contains("enable") || !f["enable"].is_string()) {
            report.errors.push_back("footholds.json: a camp needs string 'id', 'plugin', 'enable' and pos [x, y]");
            continue;
        }
        h.id = f["id"].get<std::string>();
        h.name = f.value("name", h.id);
        h.plugin = f["plugin"].get<std::string>();
        h.enable = static_cast<std::uint32_t>(std::stoul(f["enable"].get<std::string>(), nullptr, 16));
        h.opposite = f.value("opposite", false);
        out.push_back(std::move(h));
    }
    return true;
}

bool loadZones(const std::string& text, std::vector<InfluenceZone>& out, ConfigReport& report) {
    json j;
    if (!parse(text, j, report, "zones.json")) return false;
    if (!j.is_object() || !j.contains("zones") || !j["zones"].is_array()) {
        report.errors.push_back("zones.json: expected an object with a 'zones' array");
        return false;
    }
    for (const auto& z : j["zones"]) {
        InfluenceZone zone;
        if (!z.is_object() || !z.contains("id") || !z["id"].is_string() || !z.contains("faction") ||
            !z["faction"].is_string()) {
            report.errors.push_back("zones.json: zone needs string 'id' and 'faction'");
            continue;
        }
        zone.id = z["id"].get<std::string>();
        zone.faction = z["faction"].get<std::string>();
        if (!z.contains("center") || !readVec2(z["center"], zone.center)) {
            report.errors.push_back("zones.json: zone '" + zone.id + "' needs center [x, y]");
            continue;
        }
        zone.radius = z.value("radius", zone.radius);
        zone.strength = z.value("strength", zone.strength);
        if (z.contains("location") && z["location"].is_string()) zone.location = z["location"].get<std::string>();
        if (z.contains("name") && z["name"].is_string()) zone.name = z["name"].get<std::string>();
        if (z.contains("skipWith") && z["skipWith"].is_string()) zone.skipWith = z["skipWith"].get<std::string>();
        if (z.contains("clear") && z["clear"].is_string()) {
            const std::string c = z["clear"].get<std::string>();
            if (c == "area") zone.clearByArea = true;
            else if (c == "none") zone.clearNever = true;
            else report.warnings.push_back("zones.json: zone '" + zone.id + "': clear is \"area\" or \"none\"");
        }
        if (z.contains("flank") && z["flank"].is_boolean()) zone.noFlank = !z["flank"].get<bool>();
        if (zone.radius <= 0.0 || zone.strength < 0.0 || zone.strength > kMaxThreat) {
            report.errors.push_back("zones.json: zone '" + zone.id +
                                    "' needs radius > 0 and strength 0..5");
            continue;
        }
        bool dup = false;
        for (const auto& existing : out) dup |= existing.id == zone.id;
        if (dup) {
            report.errors.push_back("zones.json: duplicate zone id '" + zone.id + "'");
            continue;
        }
        out.push_back(std::move(zone));
    }
    return true;
}

bool loadNames(const std::string& text, Balance& out, ConfigReport& report) {
    json j;
    if (!parse(text, j, report, "names.json")) return false;
    out.firstNames.clear();
    out.lastNames.clear();
    for (const char* key : {"first", "last"}) {
        if (!j.is_object() || !j.contains(key) || !j[key].is_array()) {
            report.errors.push_back(std::string("names.json: expected a '") + key + "' array");
            return false;
        }
        auto& list = std::string(key) == "first" ? out.firstNames : out.lastNames;
        for (const auto& n : j[key])
            if (n.is_string() && !n.get<std::string>().empty()) list.push_back(n.get<std::string>());
    }
    return !out.firstNames.empty() && !out.lastNames.empty();
}

bool loadRoadPieces(const std::string& text, std::vector<std::uint32_t>& out, ConfigReport& report) {
    json j;
    if (!parse(text, j, report, "road_pieces.json")) return false;
    if (!j.is_object() || !j.contains("roadPieces") || !j["roadPieces"].is_array()) {
        report.errors.push_back("road_pieces.json: expected an object with a 'roadPieces' array");
        return false;
    }
    out.clear();
    for (const auto& r : j["roadPieces"]) {
        if (!r.is_object() || !r.contains("form") || !r["form"].is_string()) continue;
        try {
            out.push_back(static_cast<std::uint32_t>(std::stoul(r["form"].get<std::string>(), nullptr, 16)));
        } catch (...) {
            report.warnings.push_back("road_pieces.json: bad form id skipped");
        }
    }
    return true;
}

bool loadSiteRefs(const std::string& text, std::unordered_map<std::string, SiteRefs>& out, ConfigReport& report) {
    json j;
    if (!parse(text, j, report, "site_refs.json")) return false;
    if (!j.is_object()) {
        report.errors.push_back("site_refs.json: expected an object of nodes");
        return false;
    }
    out.clear();
    auto row = [](const json& r, double (&v)[7]) {
        if (!r.is_array() || r.size() != 7) return false;
        for (std::size_t i = 0; i < 7; ++i) {
            if (!r[i].is_number()) return false;
            v[i] = r[i].get<double>();
        }
        return true;
    };
    for (const auto& [id, s] : j.items()) {
        if (!s.is_object()) continue;
        SiteRefs refs;
        double v[7];
        if (s.contains("roads") && s["roads"].is_array())
            for (const auto& r : s["roads"])
                if (row(r, v)) refs.roads.push_back({{v[0], v[1]}, {v[2], v[3]}, v[4], v[5], v[6]});
        if (s.contains("obstacles") && s["obstacles"].is_array())
            for (const auto& r : s["obstacles"])
                if (row(r, v)) refs.obstacles.push_back({{v[0], v[1]}, v[2], v[3], v[4], v[5], v[6]});
        out.emplace(id, std::move(refs));
    }
    return true;
}

bool loadBalance(const std::string& text, Balance& out, ConfigReport& report) {
    json j;
    if (!parse(text, j, report, "balance.json")) return false;
    if (!j.is_object()) {
        report.errors.push_back("balance.json: expected an object");
        return false;
    }
    if (j.contains("roadSpeed") && j["roadSpeed"].is_object()) {
        const json& s = j["roadSpeed"];
        const char* names[] = {"highway", "street", "dirt", "rubble"};
        for (std::size_t i = 0; i < 4; ++i) readNumber(s, names[i], out.roadSpeed[i], report, 1.0);
    }
    readTable(j, "attritionPerHour", out.attritionPerHour, report);
    readTable(j, "ambushPerHour", out.ambushPerHour, report);
    readNumber(j, "attackPerStrength", out.attackPerStrength, report, 0.01);
    readNumber(j, "baseHoldHours", out.baseHoldHours, report, 0.01);
    readNumber(j, "minHoldHours", out.minHoldHours, report, 0.01);
    readNumber(j, "maxHoldHours", out.maxHoldHours, report, 0.01);
    readNumber(j, "cargoLossOnWin", out.cargoLossOnWin, report);
    readNumber(j, "sosRunSpeed", out.sosRunSpeed, report, 1.0);
    readNumber(j, "sosWalkSpeed", out.sosWalkSpeed, report, 0.0);
    readNumber(j, "sosPathFactor", out.sosPathFactor, report, 1.0);
    readNumber(j, "sosHoldMargin", out.sosHoldMargin, report, 0.01);
    readNumber(j, "sosUnknownTravelHours", out.sosUnknownTravelHours, report, 0.0);
    readNumber(j, "riskAversion", out.riskAversion, report);
    readNumber(j, "checkpointRange", out.checkpointRange, report, 1.0);
    readNumber(j, "checkpointCover", out.checkpointCover, report);
    readNumber(j, "autoCheckpointReserve", out.autoCheckpointReserve, report);
    readNumber(j, "autoCheckpointCooldownHours", out.autoCheckpointCooldownHours, report);
    readNumber(j, "autoCheckpointQuietDays", out.autoCheckpointQuietDays, report, 0.01);
    for (auto [key, value] : {std::pair<const char*, int*>{"autoCheckpointMax", &out.autoCheckpointMax},
                              {"autoCheckpointMinThreat", &out.autoCheckpointMinThreat}})
        if (j.contains(key) && j[key].is_number_integer()) *value = std::max(0, j[key].get<int>());
    readNumber(j, "lootExpiryDays", out.lootExpiryDays, report, 0.01);
    readNumber(j, "frontlineGap", out.frontlineGap, report);
    readNumber(j, "rearAttackFactor", out.rearAttackFactor, report);
    readNumber(j, "zoneHoldHours", out.zoneHoldHours, report, 0.01);
    readNumber(j, "strayDays", out.strayDays, report);
    readNumber(j, "maxZoneModifier", out.maxZoneModifier, report, 1.0);
    readNumber(j, "troopPower", out.troopPower, report);
    readNumber(j, "checkpointDefense", out.checkpointDefense, report);
    readNumber(j, "garrisonLossOnWin", out.garrisonLossOnWin, report);
    readNumber(j, "garrisonSurviveOnLoss", out.garrisonSurviveOnLoss, report);
    readNumber(j, "marchAttrition", out.marchAttrition, report);
    readNumber(j, "manpowerPerSettlementDay", out.manpowerPerSettlementDay, report);
    readNumber(j, "manpowerCap", out.manpowerCap, report);
    readNumber(j, "manpowerPerSettlementCap", out.manpowerPerSettlementCap, report);
    readNumber(j, "armoryStartWeapons", out.armoryStartWeapons, report);
    readNumber(j, "armoryStartSupplies", out.armoryStartSupplies, report);
    readNumber(j, "unarmedPower", out.unarmedPower, report);
    readNumber(j, "kitLoss", out.kitLoss, report);
    readNumber(j, "supplyPerSoldierHour", out.supplyPerSoldierHour, report);
    readNumber(j, "ammoPerSupply", out.ammoPerSupply, report, 1.0);
    readNumber(j, "aidSupply", out.aidSupply, report);
    readNumber(j, "rosterPer", out.rosterPer, report, 1.0);
    readNumber(j, "spyHours", out.spyHours, report, 1.0);
    readNumber(j, "spyPerRank", out.spyPerRank, report);
    readNumber(j, "intelDays", out.intelDays, report);
    readNumber(j, "frontOrderHours", out.frontOrderHours, report, 1.0);
    readNumber(j, "frontShare", out.frontShare, report);
    readNumber(j, "garrisonFront", out.garrisonFront, report);
    if (j.contains("provinceSide") && j["provinceSide"].is_number_integer())
        out.provinceSide = std::clamp(j["provinceSide"].get<int>(), 4, 128);
    readNumber(j, "provinceSiteReach", out.provinceSiteReach, report);
    readNumber(j, "influenceSettlement", out.influenceSettlement, report);
    readNumber(j, "influencePost", out.influencePost, report);
    readNumber(j, "influenceSector", out.influenceSector, report);
    readNumber(j, "nativeReach", out.nativeReach, report);
    readNumber(j, "peopleReach", out.peopleReach, report);
    readNumber(j, "landPerHead", out.landPerHead, report);
    readNumber(j, "landInsideWeight", out.landInsideWeight, report);
    readNumber(j, "landMax", out.landMax, report);
    readNumber(j, "footholdReach", out.footholdReach, report);
    readNumber(j, "rabbleReach", out.rabbleReach, report);
    readNumber(j, "postReach", out.postReach, report);
    readNumber(j, "influenceStep", out.influenceStep, report, 100.0);
    readNumber(j, "influenceOffRoad", out.influenceOffRoad, report, 0.1);
    readNumber(j, "siteRetakeDays", out.siteRetakeDays, report);
    readNumber(j, "encircleLossPerDay", out.encircleLossPerDay, report);
    readNumber(j, "encircleSurrenderDays", out.encircleSurrenderDays, report);
    readNumber(j, "encircleSurrenderPerDay", out.encircleSurrenderPerDay, report);
    readNumber(j, "encircleBreakoutPerDay", out.encircleBreakoutPerDay, report);
    readNumber(j, "intelRange", out.intelRange, report);
    readNumber(j, "enemyGrowth", out.enemyGrowth, report);
    readNumber(j, "enemyGrowthMax", out.enemyGrowthMax, report);
    if (j.contains("reliefAfterRounds") && j["reliefAfterRounds"].is_number_integer())
        out.reliefAfterRounds = std::clamp(j["reliefAfterRounds"].get<int>(), 1, 48);
    readNumber(j, "reliefShare", out.reliefShare, report);
    readNumber(j, "reliefRange", out.reliefRange, report);
    readNumber(j, "reliefSpeed", out.reliefSpeed, report, 100.0);
    if (j.contains("reliefMax") && j["reliefMax"].is_number_integer())
        out.reliefMax = std::clamp(j["reliefMax"].get<int>(), 0, 10);
    readNumber(j, "feintPower", out.feintPower, report);
    readNumber(j, "feintDelayHours", out.feintDelayHours, report);
    readNumber(j, "feintRange", out.feintRange, report);
    readNumber(j, "feintWarning", out.feintWarning, report);
    readNumber(j, "supplyRunHours", out.supplyRunHours, report, 1.0);
    readNumber(j, "supplyRunLow", out.supplyRunLow, report);
    if (j.contains("supplyRunOrigins") && j["supplyRunOrigins"].is_number_integer())
        out.supplyRunOrigins = std::clamp(j["supplyRunOrigins"].get<int>(), 1, 8);
    readNumber(j, "supplyRunEscort", out.supplyRunEscort, report);
    readNumber(j, "supplyRunKeep", out.supplyRunKeep, report);
    out.reliefShare = std::clamp(out.reliefShare, 0.0, 0.9);
    out.feintPower = std::clamp(out.feintPower, 0.05, 1.0);
    out.feintWarning = std::clamp(out.feintWarning, 0.1, 1.0);
    out.supplyRunKeep = std::clamp(out.supplyRunKeep, 0.0, 1.0);
    for (const auto& [key, ref] : std::initializer_list<std::pair<const char*, double*>>{
             {"difficulty", &out.difficulty}, {"roadsideReach", &out.roadsideReach}, {"roadsideGap", &out.roadsideGap},
             {"enemyRoadside", &out.enemyRoadside}, {"siteGrowthPerDay", &out.siteGrowthPerDay},
             {"siteEnemyGrowth", &out.siteEnemyGrowth}, {"siteMaxStage", &out.siteMaxStage},
             {"siteSupplyPerStage", &out.siteSupplyPerStage}, {"siteDecayPerDay", &out.siteDecayPerDay},
             {"siteStaffBack", &out.siteStaffBack}, {"siteTownRecruits", &out.siteTownRecruits},
             {"siteTownSupplies", &out.siteTownSupplies}, {"siteFactoryWeapons", &out.siteFactoryWeapons},
             {"siteDepotSupplies", &out.siteDepotSupplies}, {"siteBaseDefense", &out.siteBaseDefense},
             {"siteBaseMorale", &out.siteBaseMorale}, {"siteBaseRange", &out.siteBaseRange},
             {"siteHospitalSave", &out.siteHospitalSave}, {"siteHospitalMax", &out.siteHospitalMax},
             {"siteHospitalRange", &out.siteHospitalRange}, {"siteWatchRange", &out.siteWatchRange},
             {"siteEnemyBonus", &out.siteEnemyBonus}, {"siteEnemyBonusMax", &out.siteEnemyBonusMax},
             {"siteAttention", &out.siteAttention}, {"siteAttentionRange", &out.siteAttentionRange},
             {"captiveLabour", &out.captiveLabour}, {"captiveLossPerDay", &out.captiveLossPerDay}})
        readNumber(j, key, *ref, report);
    out.difficulty = std::clamp(out.difficulty, 0.25, 4.0);
    out.siteMaxStage = std::clamp(out.siteMaxStage, 1.0, 5.0);
    readNumber(j, "escortSoldierPower", out.escortSoldierPower, report);
    readNumber(j, "escortSynthPower", out.escortSynthPower, report);
    readNumber(j, "escortSettlerPower", out.escortSettlerPower, report);
    readNumber(j, "escortPerLevel", out.escortPerLevel, report);
    readNumber(j, "escortProgressBonus", out.escortProgressBonus, report);
    readNumber(j, "escortGearCap", out.escortGearCap, report);
    readNumber(j, "synthPerDay", out.synthPerDay, report);
    readNumber(j, "synthCap", out.synthCap, report);
    readNumber(j, "moraleMinutemen", out.moraleMinutemen, report);
    readNumber(j, "moraleSettler", out.moraleSettler, report);
    readNumber(j, "moraleProgressBonus", out.moraleProgressBonus, report);
    readNumber(j, "moraleGearBonus", out.moraleGearBonus, report);
    readNumber(j, "moraleMixedPenalty", out.moraleMixedPenalty, report);
    readNumber(j, "routMorale", out.routMorale, report);
    readNumber(j, "remnantDecayPerDay", out.remnantDecayPerDay, report);
    readNumber(j, "bosPatrolCover", out.bosPatrolCover, report);
    readNumber(j, "railroadIntel", out.railroadIntel, report);
    readNumber(j, "synthRaidPerDay", out.synthRaidPerDay, report);
    readNumber(j, "synthRaidPower", out.synthRaidPower, report);
    readNumber(j, "artilleryRange", out.artilleryRange, report);
    readNumber(j, "artilleryPower", out.artilleryPower, report);
    readNumber(j, "artilleryReloadHours", out.artilleryReloadHours, report);
    readNumber(j, "artilleryNoSpotter", out.artilleryNoSpotter, report);
    readNumber(j, "encircleRatio", out.encircleRatio, report);
    readNumber(j, "battleLethality", out.battleLethality, report);
    readNumber(j, "battleRetreatLoss", out.battleRetreatLoss, report);
    readNumber(j, "battleRoutLoss", out.battleRoutLoss, report);
    readNumber(j, "enemyTroopPower", out.enemyTroopPower, report, 0.01);
    readNumber(j, "enemyMorale", out.enemyMorale, report);
    readNumber(j, "commandDelayHours", out.commandDelayHours, report);
    readNumber(j, "planMemoryPerUse", out.planMemoryPerUse, report);
    readNumber(j, "planForgetPerDay", out.planForgetPerDay, report);
    readNumber(j, "routeMemoryPerUse", out.routeMemoryPerUse, report);
    readNumber(j, "routeForgetPerDay", out.routeForgetPerDay, report);
    readNumber(j, "fogOfWar", out.fogOfWar, report);
    readNumber(j, "homeRange", out.homeRange, report);
    readNumber(j, "depotDays", out.depotDays, report);
    readNumber(j, "outOfSupply", out.outOfSupply, report);
    readNumber(j, "checkpointWarningHours", out.checkpointWarningHours, report);
    readNumber(j, "checkpointRaidPerDay", out.checkpointRaidPerDay, report);
    readNumber(j, "flankMainShare", out.flankMainShare, report);
    readNumber(j, "flankCaughtLoss", out.flankCaughtLoss, report);
    readNumber(j, "flankLearning", out.flankLearning, report);
    if (j.contains("flankDelayRounds") && j["flankDelayRounds"].is_number_integer())
        out.flankDelayRounds = std::max(0, j["flankDelayRounds"].get<int>());
    readNumber(j, "raidSuppression", out.raidSuppression, report);
    readNumber(j, "raidDays", out.raidDays, report);
    readNumber(j, "raidLootShare", out.raidLootShare, report);
    if (j.contains("menuKey") && j["menuKey"].is_number_integer()) out.menuKey = std::max(0, j["menuKey"].get<int>());
    readNumber(j, "generalMorale", out.generalMorale, report);
    readNumber(j, "prestonMorale", out.prestonMorale, report);
    readNumber(j, "ronnieArtillery", out.ronnieArtillery, report);
    readNumber(j, "commanderWoundDays", out.commanderWoundDays, report);
    readNumber(j, "settlementAttackRate", out.settlementAttackRate, report);
    readNumber(j, "settlementAttackPower", out.settlementAttackPower, report);
    readNumber(j, "defensePerRating", out.defensePerRating, report);
    readNumber(j, "settlerMilitia", out.settlerMilitia, report);
    readNumber(j, "uprisingPerDay", out.uprisingPerDay, report);
    readNumber(j, "uprisingRampDays", out.uprisingRampDays, report);    if (j.contains("checkpointTroops") && j["checkpointTroops"].is_number_integer())
        out.checkpointTroops = std::max(0, j["checkpointTroops"].get<int>());
    if (j.contains("artilleryNode") && j["artilleryNode"].is_string())
        out.artilleryNode = j["artilleryNode"].get<std::string>();
    readNumber(j, "checkpointBuildHours", out.checkpointBuildHours, report);
    readNumber(j, "checkpointSpawnRange", out.checkpointSpawnRange, report, 500.0);
    readNumber(j, "checkpointDespawnRange", out.checkpointDespawnRange, report, 500.0);
    if (j.contains("checkpointSoldier") && j["checkpointSoldier"].is_string()) {
        try {
            out.checkpointSoldier = static_cast<std::uint32_t>(std::stoul(j["checkpointSoldier"].get<std::string>(), nullptr, 16));
        } catch (...) {
        }
    }
    readNumber(j, "checkpointLayoutHalfWidth", out.checkpointLayoutHalfWidth, report, 50.0);
    readNumber(j, "enemyPostPerDay", out.enemyPostPerDay, report);
    readNumber(j, "enemyPostThreat", out.enemyPostThreat, report);
    readNumber(j, "enemyPostDetour", out.enemyPostDetour, report, 1.0);
    readNumber(j, "enemyPostFort", out.enemyPostFort, report);
    readNumber(j, "enemyPostDecayPerDay", out.enemyPostDecayPerDay, report);
    readNumber(j, "warTightDays", out.warTightDays, report);
    readNumber(j, "diversionShare", out.diversionShare, report);
    readNumber(j, "diversionHours", out.diversionHours, report);
    readNumber(j, "fledStrength", out.fledStrength, report);
    readNumber(j, "reinforceMorale", out.reinforceMorale, report);
    if (j.contains("battle3DMax") && j["battle3DMax"].is_number_integer()) {
        const int v = j["battle3DMax"].get<int>();
        out.battle3DMax = std::clamp(v, 4, 25);
        if (v != out.battle3DMax) report.warnings.push_back("balance.json: battle3DMax kept to 4..25");
    }
    readNumber(j, "glowingAttack", out.glowingAttack, report);
    readNumber(j, "glowingMorale", out.glowingMorale, report);
    readNumber(j, "reinfestAt", out.reinfestAt, report);
    readNumber(j, "roamHours", out.roamHours, report, 1.0);
    readNumber(j, "roamRange", out.roamRange, report, 1000.0);
    readNumber(j, "roamPresence", out.roamPresence, report);
    readNumber(j, "nightFrom", out.nightFrom, report);
    readNumber(j, "nightTo", out.nightTo, report);
    if (j.contains("checkpointGuardSpots") && j["checkpointGuardSpots"].is_array()) {
        std::vector<Vec2> spots;
        for (const auto& s : j["checkpointGuardSpots"]) {
            Vec2 v;
            if (readVec2(s, v)) spots.push_back(v);
        }
        if (!spots.empty()) out.checkpointGuardSpots = std::move(spots);
    }
    if (j.contains("checkpointBrahminSpot")) readVec2(j["checkpointBrahminSpot"], out.checkpointBrahminSpot);
    // "checkpointFactions": {"gunners": {"soldier": "0x...", "swap": {"0xfrom": "0xto", ...}}}
    if (j.contains("checkpointFactions") && j["checkpointFactions"].is_object()) {
        auto hex = [](const json& v) -> std::uint32_t {
            if (!v.is_string()) return 0;
            try {
                return static_cast<std::uint32_t>(std::stoul(v.get<std::string>(), nullptr, 16));
            } catch (...) {
                return 0;
            }
        };
        std::vector<Balance::FactionSet> sets;
        for (const auto& [faction, f] : j["checkpointFactions"].items()) {
            if (!f.is_object()) continue;
            Balance::FactionSet set{faction, hex(f.value("soldier", json())), {}};
            if (f.contains("swap") && f["swap"].is_object())
                for (const auto& [from, to] : f["swap"].items())
                    if (const std::uint32_t id = hex(json(from))) set.swaps.emplace_back(id, hex(to));
            sets.push_back(std::move(set));
        }
        out.checkpointFactions = std::move(sets);
    }
    // Tiers replace the built-in ones as a whole; form ids are Fallout4.esm hex strings.
    if (j.contains("checkpointTiers") && j["checkpointTiers"].is_array() && !j["checkpointTiers"].empty()) {
        auto formId = [](const nlohmann::json& v) -> std::uint32_t {
            if (v.is_number_unsigned()) return v.get<std::uint32_t>();
            if (!v.is_string()) return 0;
            try {
                return static_cast<std::uint32_t>(std::stoul(v.get<std::string>(), nullptr, 16));
            } catch (...) {
                return 0;
            }
        };
        std::vector<CheckpointTier> tiers;
        for (const auto& t : j["checkpointTiers"]) {
            if (!t.is_object()) continue;
            CheckpointTier tier;
            tier.name = t.value("name", std::string("Checkpoint"));
            tier.minDanger = std::max(0, t.value("minDanger", 0));
            tier.troops = std::max(0, t.value("troops", 2));
            tier.strength = std::clamp(t.value("strength", 1.0), 0.0, 2.0);
            if (t.contains("materials") && t["materials"].is_array())
                for (const auto& m : t["materials"]) {
                    if (!m.is_object()) continue;
                    TierMaterial mat{formId(m.value("component", nlohmann::json())), formId(m.value("scrap", nlohmann::json())),
                                     static_cast<std::uint32_t>(std::max(0, m.value("count", 0)))};
                    if (mat.component && mat.scrap && mat.count) tier.materials.push_back(mat);
                }
            for (auto [key, set] : {std::pair<const char*, std::vector<SetPiece>*>{"built", &tier.built},
                                    {"building", &tier.building}})
                if (t.contains(key) && t[key].is_array())
                    for (const auto& s : t[key]) {
                        if (!s.is_object()) continue;
                        // "form" is one form id, or a list of them (one is picked per site).
                        SetPiece piece{0, s.value("x", 0.0), s.value("y", 0.0), s.value("rot", 0.0), s.value("z", 0.0), {}};
                        const auto f = s.value("form", nlohmann::json());
                        if (f.is_array()) {
                            for (const auto& v : f) {
                                const std::uint32_t id = formId(v);
                                if (!id) continue;
                                if (piece.form)
                                    piece.variants.push_back(id);
                                else
                                    piece.form = id;
                            }
                        } else {
                            piece.form = formId(f);
                        }
                        if (piece.form) set->push_back(piece);
                    }
            tiers.push_back(std::move(tier));
        }
        if (!tiers.empty()) out.checkpointTiers = std::move(tiers);
    }
    if (j.contains("doctrine") && j["doctrine"].is_object()) {
        for (const auto& [faction, d] : j["doctrine"].items()) {
            if (!d.is_object()) continue;
            Doctrine doc = out.doctrine(faction);  // start from the built-in values
            doc.faction = faction;
            readNumber(d, "residual", doc.residual, report);
            readNumber(d, "retreatShare", doc.retreatShare, report);
            readNumber(d, "routResidual", doc.routResidual, report);
            readNumber(d, "attackPerDay", doc.attackPerDay, report);
            readNumber(d, "attackMult", doc.attackMult, report);
            readNumber(d, "learning", doc.learning, report);
            readNumber(d, "postsCalm", doc.postsCalm, report);
            readNumber(d, "postsTight", doc.postsTight, report);
            readNumber(d, "postScuttle", doc.postScuttle, report);
            readNumber(d, "infestation", doc.infestation, report);
            readNumber(d, "driftPerDay", doc.driftPerDay, report);
            readNumber(d, "nightMult", doc.nightMult, report);
            readNumber(d, "growthPerDay", doc.growthPerDay, report);
            readNumber(d, "glowingChance", doc.glowingChance, report);
            readNumber(d, "burnShare", doc.burnShare, report);
            readNumber(d, "roaming", doc.roaming, report);
            readNumber(d, "salvageWeapons", doc.salvageWeapons, report);
            readNumber(d, "salvageSupplies", doc.salvageSupplies, report);
            readNumber(d, "captives", doc.captives, report);
            readNumber(d, "relief", doc.relief, report);
            readNumber(d, "feint", doc.feint, report);
            doc.feint = std::clamp(doc.feint, 0.0, 0.9);
            readNumber(d, "encircles", doc.encircles, report);
            readNumber(d, "cutLoss", doc.cutLoss, report);
            readNumber(d, "cutSurrender", doc.cutSurrender, report);
            readNumber(d, "unitPower", doc.unitPower, report, 0.1);
            if (d.contains("cutBreakout") && d["cutBreakout"].is_number_integer())
                doc.cutBreakout = std::clamp(d["cutBreakout"].get<int>(), 0, 2);
            if (d.contains("plans") && d["plans"].is_array() && d["plans"].size() == doc.planWeights.size())
                for (std::size_t k = 0; k < doc.planWeights.size(); ++k)
                    doc.planWeights[k] = d["plans"][k].is_number() ? std::max(0.0, d["plans"][k].get<double>()) : 0.0;
            bool replaced = false;
            for (auto& existing : out.doctrines) {
                if (&out.doctrine(faction) == &existing) {
                    existing = doc;
                    replaced = true;
                }
            }
            if (!replaced) out.doctrines.push_back(doc);
        }
    }
    readNumber(j, "maxStepHours", out.maxStepHours, report, 0.01);
    readCarrier(j, "brahmin", out.brahmin, report);
    readCarrier(j, "robot", out.robot, report);

    if (out.cargoLossOnWin > 1.0) out.cargoLossOnWin = 1.0;
    if (out.minHoldHours > out.maxHoldHours) {
        report.warnings.push_back("balance: minHoldHours > maxHoldHours; swapping");
        std::swap(out.minHoldHours, out.maxHoldHours);
    }
    return true;
}

}  // namespace dplc

#include "dplc/config.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <tuple>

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

bool parseHexForm(const std::string& str, std::uint32_t& out) {
    if (str.empty()) return false;
    for (char c : str) {
        if (c == '-' || c == '+') return false;
    }
    try {
        std::size_t pos = 0;
        const unsigned long v = std::stoul(str, &pos, 16);
        if (pos != str.size() || static_cast<unsigned long long>(v) > 0xFFFFFFFFull) return false;
        out = static_cast<std::uint32_t>(v);
        return true;
    } catch (...) {
        return false;
    }
}

std::string readString(const json& j, const char* key, const std::string& fallback = {}) {
    const auto it = j.find(key);
    return (it != j.end() && it->is_string()) ? it->get<std::string>() : fallback;
}

// One name per side: the Institute's synths in the field are the Institute ("synths" in
// older data reads as "institute").
std::string factionId(const std::string& f) {
    std::string low = f;
    for (auto& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return low == "synths" ? std::string("institute") : f;
}

double readDouble(const json& j, const char* key, double fallback = 0.0) {
    const auto it = j.find(key);
    return (it != j.end() && it->is_number()) ? it->get<double>() : fallback;
}

int readInt(const json& j, const char* key, int fallback = 0) {
    const auto it = j.find(key);
    return (it != j.end() && it->is_number_integer()) ? it->get<int>() : fallback;
}

bool readBool(const json& j, const char* key, bool fallback = false) {
    const auto it = j.find(key);
    return (it != j.end() && it->is_boolean()) ? it->get<bool>() : fallback;
}

bool readVec2(const json& j, Vec2& out) {
    if (!j.is_array() || j.size() < 2 || !j[0].is_number() || !j[1].is_number()) return false;
    out = {j[0].get<double>(), j[1].get<double>()};
    return true;
}

void readVec2Array(const json& j, const char* key, std::vector<Vec2>& out) {
    const auto it = j.find(key);
    if (it == j.end() || !it->is_array()) return;
    std::vector<Vec2> spots;
    for (const auto& s : *it) {
        Vec2 v;
        if (readVec2(s, v)) spots.push_back(v);
    }
    if (!spots.empty()) out = std::move(spots);
}

std::uint32_t readFormId(const json& v) {
    if (v.is_number_unsigned()) {
        const auto u = v.get<std::uint64_t>();
        return u <= 0xFFFFFFFFull ? static_cast<std::uint32_t>(u) : 0;
    }
    if (!v.is_string()) return 0;
    std::uint32_t id = 0;
    return parseHexForm(v.get<std::string>(), id) ? id : 0;
}

void readFormList(const json& f, SetPiece& piece) {
    if (f.is_array()) {
        for (const auto& v : f) {
            const std::uint32_t id = readFormId(v);
            if (!id) continue;
            if (piece.form)
                piece.variants.push_back(id);
            else
                piece.form = id;
        }
    } else {
        piece.form = readFormId(f);
    }
}

bool readSetPiece(const json& s, SetPiece& piece) {
    piece = SetPiece{};
    if (s.is_object()) {
        piece.x = readDouble(s, "x", 0.0);
        piece.y = readDouble(s, "y", 0.0);
        piece.rot = readDouble(s, "rot", 0.0);
        piece.z = readDouble(s, "z", 0.0);
        if (const auto it = s.find("form"); it != s.end()) readFormList(*it, piece);
        return piece.form != 0;
    }
    if (s.is_array()) {
        // [form, x, y, rot] or [form, x, y, rot, z]
        if (s.size() < 4 || !s[1].is_number() || !s[2].is_number() || !s[3].is_number()) return false;
        readFormList(s[0], piece);
        if (!piece.form) return false;
        piece.x = s[1].get<double>();
        piece.y = s[2].get<double>();
        piece.rot = s[3].get<double>();
        if (s.size() >= 5 && s[4].is_number()) piece.z = s[4].get<double>();
        return true;
    }
    return false;
}

bool readTier(const json& t, CheckpointTier& tier) {
    if (!t.is_object()) return false;
    tier = CheckpointTier{};
    tier.name = readString(t, "name", "Checkpoint");
    tier.minDanger = std::max(0, readInt(t, "minDanger", 0));
    tier.troops = std::max(0, readInt(t, "troops", 2));
    tier.strength = std::clamp(readDouble(t, "strength", 1.0), 0.0, 2.0);
    if (const auto mit = t.find("materials"); mit != t.end() && mit->is_array()) {
        for (const auto& m : *mit) {
            if (!m.is_object()) continue;
            const std::uint32_t comp = m.contains("component") ? readFormId(m["component"]) : 0;
            const std::uint32_t scrap = m.contains("scrap") ? readFormId(m["scrap"]) : 0;
            const int count = readInt(m, "count", 0);
            if (comp && scrap && count > 0) {
                tier.materials.push_back({comp, scrap, static_cast<std::uint32_t>(count)});
            }
        }
    }
    for (auto [key, set] : {std::pair<const char*, std::vector<SetPiece>*>{"built", &tier.built},
                            {"building", &tier.building}}) {
        if (const auto sit = t.find(key); sit != t.end() && sit->is_array()) {
            for (const auto& s : *sit) {
                SetPiece piece;
                if (readSetPiece(s, piece)) set->push_back(std::move(piece));
            }
        }
    }
    return true;
}

void readTiers(const json& arr, std::vector<CheckpointTier>& outTiers) {
    if (!arr.is_array() || arr.empty()) return;
    std::vector<CheckpointTier> tiers;
    for (const auto& t : arr) {
        CheckpointTier tier;
        if (readTier(t, tier)) tiers.push_back(std::move(tier));
    }
    if (!tiers.empty()) outTiers = std::move(tiers);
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
        node.name = readString(n, "name", node.id);
        if (!parseNodeKind(readString(n, "kind", "junction"), node.kind)) {
            report.errors.push_back("roads.json: node '" + node.id + "' has unknown kind");
            continue;
        }
        if (!n.contains("pos") || !readVec2(n["pos"], node.pos)) {
            report.errors.push_back("roads.json: node '" + node.id + "' needs pos [x, y] or [x, y, z]");
            continue;
        }
        if (n["pos"].size() >= 3 && n["pos"][2].is_number()) node.z = n["pos"][2].get<double>();
        node.form = readString(n, "form");
        node.faction = factionId(readString(n, "faction"));
        node.location = readString(n, "location");
        node.zone = readString(n, "zone");
        if (n.contains("biome") && n["biome"].is_string()) node.biome = parseBiome(n["biome"].get<std::string>());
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
                if (!parseRoadKind(readString(e, "road", "street"), road)) {
                    report.errors.push_back("roads.json: edge " + a + "-" + b + " has unknown road kind");
                    continue;
                }
                const double length = readDouble(e, "length", 0.0);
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

bool loadPlaceMentions(const std::string& text, PlaceMentions& out, ConfigReport& report) {
    json root;
    if (!parse(text, root, report, "place_mentions.json") || !root.is_object()) return false;
    constexpr std::array kinds{"INFO", "BOOK", "NOTE", "TERM"};
    PlaceMentions mentions;
    for (std::size_t k = 0; k < kinds.size(); ++k) {
        if (!root.contains(kinds[k]) || !root[kinds[k]].is_object()) {
            report.errors.push_back(std::string("place_mentions.json: missing table ") + kinds[k]);
            continue;
        }
        for (const auto& [id, entries] : root[kinds[k]].items()) {
            const auto validHex = [](std::string_view s) {
                return s.size() == 8 && s.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos;
            };
            const auto validItem = [](std::string_view s) {
                return !s.empty() && s.size() <= 5 && s.find_first_not_of("0123456789") == std::string::npos;
            };
            const bool terminal = kinds[k] == std::string_view("TERM");
            const std::string_view form(id.data(), std::min<std::size_t>(id.size(), 8));
            const std::string_view item = id.size() > 9 ? std::string_view(id).substr(9) : std::string_view{};
            if (!validHex(form) || !entries.is_array() ||
                (terminal ? id.size() < 10 || id[8] != ':' || !validItem(item) : id.size() != 8)) {
                report.errors.push_back("place_mentions.json: invalid key " + id);
                continue;
            }
            const auto fid = static_cast<std::uint32_t>(std::stoul(std::string(form), nullptr, 16));
            const auto page = terminal ? std::stoul(std::string(item)) : 0ul;
            if (fid == 0 || fid > 0x00FFFFFF || page > 65535) {
                report.errors.push_back("place_mentions.json: out-of-range FormID or terminal item " + id);
                continue;
            }
            auto& row = mentions[k][placeMentionKey(fid, static_cast<std::uint16_t>(page))];
            for (const auto& e : entries) {
                if (!e.is_object() || !e.contains("site") || !e["site"].is_string() ||
                    !e.contains("level") || !e["level"].is_number_integer()) {
                    report.errors.push_back("place_mentions.json: invalid mention for " + id);
                    continue;
                }
                PlaceMention mention;
                mention.site = e["site"].get<std::string>();
                const int level = e["level"].get<int>();
                if (mention.site.empty() || level < 1 || level > 2) {
                    report.errors.push_back("place_mentions.json: invalid site or level for " + id);
                    continue;
                }
                mention.level = static_cast<std::uint8_t>(level);
                if (e.contains("holder") && e["holder"].is_string()) mention.holder = e["holder"].get<std::string>();
                if (e.contains("speaker") && e["speaker"].is_string()) {
                    const auto& speaker = e["speaker"].get_ref<const std::string&>();
                    if (validHex(speaker)) mention.speaker = static_cast<std::uint32_t>(std::stoul(speaker, nullptr, 16));
                }
                if (e.contains("radio") && e["radio"].is_boolean()) mention.radio = e["radio"].get<bool>();
                row.push_back(std::move(mention));
            }
        }
    }
    if (!report.ok()) return false;
    out = std::move(mentions);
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
        site.name = readString(s, "name", site.id);
        site.z = readDouble(s, "z", 0.0);
        site.role = siteRoleFromName(readString(s, "role", "none"));
        if (s.contains("biome") && s["biome"].is_string()) site.biome = parseBiome(s["biome"].get<std::string>());
        if (s.contains("disguised") && s["disguised"].is_boolean()) site.disguised = s["disguised"].get<bool>();
        if (s.contains("secret") && s["secret"].is_boolean()) site.secret = s["secret"].get<bool>();
        if (s.contains("coverName") && s["coverName"].is_string()) site.coverName = s["coverName"].get<std::string>();
        if (s.contains("coverFaction") && s["coverFaction"].is_string())
            site.coverFaction = factionId(s["coverFaction"].get<std::string>());
        if (s.contains("kind") && s["kind"].is_number_integer()) site.kind = s["kind"].get<int>();
        if (s.contains("marker") && s["marker"].is_string()) site.marker = s["marker"].get<std::string>();
        if (s.contains("native") && s["native"].is_string()) site.native = factionId(s["native"].get<std::string>());
        if (s.contains("folk") && s["folk"].is_array() && s["folk"].size() >= 2 && s["folk"][0].is_number() &&
            s["folk"][1].is_number()) {
            site.folkOut = std::max(0, s["folk"][0].get<int>());
            site.folkIn = std::max(0, s["folk"][1].get<int>());
        }
        if (s.contains("reach") && s["reach"].is_number()) site.reach = std::max(0.0, s["reach"].get<double>());
        if (s.contains("grounds") && s["grounds"].is_array())
            for (const auto& c : s["grounds"])
                if (c.is_array() && c.size() >= 2 && c[0].is_number_integer() && c[1].is_number_integer())
                    site.grounds.push_back({c[0].get<int>(), c[1].get<int>()});
        if (s.contains("people") && s["people"].is_array())
            for (const auto& p : s["people"]) {
                Vec2 v;
                if (readVec2(p, v)) site.people.push_back(v);
            }
        if (s.contains("location") && s["location"].is_string()) site.location = s["location"].get<std::string>();
        if (s.contains("skipWith") && s["skipWith"].is_string()) site.skipWith = s["skipWith"].get<std::string>();
        if (s.contains("needs") && s["needs"].is_string()) {
            site.needs = s["needs"].get<std::string>();
            site.skipped = !site.needs.empty();  // until the game says that plugin is loaded
        }
        if (s.contains("boss") && s["boss"].is_array())
            for (const auto& id : s["boss"]) {
                std::uint32_t form = 0;
                if (id.is_string() && parseHexForm(id.get<std::string>(), form) && form) site.boss.push_back(form);
            }
        if (s.contains("pieces") && s["pieces"].is_array())
            for (const auto& p : s["pieces"]) {
                // [form "0x...", x, y, rot]
                if (!p.is_array() || p.size() < 4 || !p[0].is_string()) continue;
                SitePiece piece;
                const std::string formStr = p[0].get<std::string>();
                if (!parseHexForm(formStr, piece.form)) {
                    report.warnings.push_back("sites.json: site '" + site.id + "' has invalid piece form '" +
                                              formStr + "'; skipped");
                    continue;
                }
                piece.x = p[1].is_number() ? p[1].get<float>() : 0.0f;
                piece.y = p[2].is_number() ? p[2].get<float>() : 0.0f;
                piece.rot = p[3].is_number() ? p[3].get<float>() : 0.0f;
                if (piece.form) site.pieces.push_back(piece);
            }
        out.push_back(std::move(site));
    }
    return true;
}

bool loadWalkRoutes(const std::string& text, RoadGraph& graph, ConfigReport& report) {
    json j;
    if (!parse(text, j, report, "walk_routes.json")) return false;
    if (!j.is_object() || !j.contains("paths") || !j["paths"].is_array() ||
        !j.contains("approaches") || !j["approaches"].is_array()) {
        report.errors.push_back("walk_routes.json: expected paths and approaches");
        return false;
    }
    auto next = graph;
    for (const auto& a : j["approaches"]) {
        if (!a.is_object() || !a.contains("pos")) return false;
        RoadNode node;
        node.id = readString(a, "id");
        node.zone = readString(a, "zone");
        node.name = readString(a, "name");
        node.kind = NodeKind::Junction;
        const auto& p = a["pos"];
        if (node.zone.empty() || !readVec2(p, node.pos) || p.size() != 3 || !p[2].is_number()) return false;
        node.z = p[2].get<double>();
        if (next.addNode(node) == kInvalidNode ||
            next.addEdge(readString(a, "via"), node.id, RoadKind::Dirt) == kInvalidEdge) return false;
    }
    for (const auto& p : j["paths"]) {
        if (!p.is_object() || !p.contains("points") || !p["points"].is_array()) return false;
        RoadPath path;
        path.a = readString(p, "a");
        path.b = readString(p, "b");
        path.reason = readString(p, "reason");
        path.verified = readBool(p, "verified", true);
        if (next.find(path.a) == kInvalidNode || next.find(path.b) == kInvalidNode) return false;
        for (const auto& pt : p["points"]) {
            Vec2 pos;
            if (!readVec2(pt, pos) || pt.size() != 3 || !pt[2].is_number()) return false;
            path.points.push_back(pos);
            path.heights.push_back(pt[2].get<double>());
        }
        if (path.points.empty() && path.reason.empty()) return false;
        next.setPath(path);
    }
    graph = std::move(next);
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

bool loadGuestBases(const std::string& text, std::vector<GuestBase>& out, ConfigReport& report) {
    json j;
    if (!parse(text, j, report, "guest_bases.json")) return false;
    if (!j.is_object() || !j.contains("bases") || !j["bases"].is_array()) {
        report.errors.push_back("guest_bases.json: expected an object with a 'bases' array");
        return false;
    }
    for (const auto& b : j["bases"]) {
        GuestBase base;
        const auto field = [&](const char* key) {
            return b.is_object() && b.contains(key) && b[key].is_string() ? b[key].get<std::string>() : std::string();
        };
        base.site = field("site");
        base.people = field("people");
        base.plugin = field("plugin");
        if (b.is_object() && b.contains("enable") && b["enable"].is_array())
            for (const auto& id : b["enable"]) {
                std::uint32_t form = 0;
                if (id.is_string() && parseHexForm(id.get<std::string>(), form) && form) base.enable.push_back(form);
            }
        if (base.site.empty() || base.people.empty() || base.plugin.empty() || base.enable.empty()) {
            report.errors.push_back("guest_bases.json: a base needs 'site', 'people', 'plugin' and 'enable' markers");
            continue;
        }
        out.push_back(std::move(base));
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
        h.name = readString(f, "name", h.id);
        h.plugin = f["plugin"].get<std::string>();
        const std::string enableStr = f["enable"].get<std::string>();
        if (!parseHexForm(enableStr, h.enable)) {
            report.warnings.push_back("footholds.json: camp '" + h.id + "' has invalid enable form '" + enableStr +
                                      "'; skipped");
            continue;
        }
        h.opposite = readBool(f, "opposite", false);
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
        zone.faction = factionId(z["faction"].get<std::string>());
        if (!z.contains("center") || !readVec2(z["center"], zone.center)) {
            report.errors.push_back("zones.json: zone '" + zone.id + "' needs center [x, y]");
            continue;
        }
        zone.radius = readDouble(z, "radius", zone.radius);
        zone.strength = readDouble(z, "strength", zone.strength);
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
        if (z.contains("home") && z["home"].is_boolean()) zone.home = z["home"].get<bool>();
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
    out.femaleNames.clear();
    const auto add = [&](const char* key, std::vector<std::string>& list) {
        if (!j.is_object() || !j.contains(key) || !j[key].is_array()) return false;
        for (const auto& n : j[key])
            if (n.is_string() && !n.get<std::string>().empty()) list.push_back(n.get<std::string>());
        return true;
    };
    // first names: "male" and "female" apart (the agent in disguise takes an enemy of
    // his or her sex), or one "first" list (all taken for men)
    const bool apart = add("male", out.firstNames);
    if (add("female", out.femaleNames)) out.firstNames.insert(out.firstNames.end(), out.femaleNames.begin(), out.femaleNames.end());
    if (!apart && out.femaleNames.empty() && !add("first", out.firstNames)) {
        report.errors.push_back("names.json: expected 'male' and 'female' (or 'first') arrays");
        return false;
    }
    if (!add("last", out.lastNames)) {
        report.errors.push_back("names.json: expected a 'last' array");
        return false;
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
        std::uint32_t id = 0;
        if (parseHexForm(r["form"].get<std::string>(), id)) {
            out.push_back(id);
        } else {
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

bool loadGround(const std::string& text, GroundMap& out, ConfigReport& report) {
    json j;
    if (!parse(text, j, report, "ground.json")) return false;
    if (!j.is_object() || !j.contains("grids") || !j["grids"].is_array()) {
        report.errors.push_back("ground.json: expected an object with grids");
        return false;
    }
    out = GroundMap{};
    if (j.contains("step") && j["step"].is_number()) out.step = std::max(1.0, j["step"].get<double>());
    if (j.contains("n") && j["n"].is_number_integer()) out.n = std::clamp(j["n"].get<int>(), 2, 1000);
    if (j.contains("stepUp") && j["stepUp"].is_number()) out.stepUp = j["stepUp"].get<double>();
    const std::size_t cells = static_cast<std::size_t>(out.n) * static_cast<std::size_t>(out.n);
    for (const auto& g : j["grids"]) {
        if (!g.is_object() || !g.contains("id") || !g.contains("h") || !g["h"].is_array() || g["h"].size() != cells) {
            report.warnings.push_back("ground.json: a bad grid skipped");
            continue;
        }
        GroundGrid grid;
        grid.id = g["id"].get<std::string>();
        grid.node = g.value("node", 0) != 0;
        grid.x0 = g.value("x0", 0.0);
        grid.y0 = g.value("y0", 0.0);
        grid.water = g.value("water", 0.0);
        grid.h.reserve(cells);
        for (const auto& v : g["h"]) grid.h.push_back(v.is_number() ? v.get<float>() : 0.0f);
        if (g.contains("pad") && g["pad"].is_array() && g["pad"].size() == 4) {
            const auto& p = g["pad"];
            grid.hasPad = true;
            grid.pad = {p[0].get<double>(), p[1].get<double>()};
            grid.padZ = p[2].get<double>();
            grid.padHeading = p[3].get<double>();
        }
        out.grids.push_back(std::move(grid));
    }
    if (j.contains("floors") && j["floors"].is_array()) {
        out.floors.reserve(j["floors"].size());
        for (const auto& f : j["floors"]) {
            if (!f.is_array() || f.size() != 6) continue;
            GroundFloor floor;
            floor.shape.center = {f[0].get<double>(), f[1].get<double>()};
            floor.shape.halfX = f[2].get<double>();
            floor.shape.halfY = f[3].get<double>();
            floor.shape.heading = f[4].get<double>();
            floor.shape.zMax = f[5].get<double>();
            floor.shape.zMin = floor.shape.zMax;
            out.floors.push_back(floor);
        }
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
    readNumber(j, "autoCheckpointRetryHours", out.autoCheckpointRetryHours, report);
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
    readNumber(j, "insideDefenseEdge", out.insideDefenseEdge, report);
    readNumber(j, "insideGiveUpShare", out.insideGiveUpShare, report);
    out.insideGiveUpShare = std::min(out.insideGiveUpShare, 1.0);
    readNumber(j, "insideHoldHours", out.insideHoldHours, report);
    for (const auto& [key, field, hi] : {std::tuple<const char*, int*, int>{"insideExtrasMax", &out.insideExtrasMax, 12},
                                         {"insideSquadMax", &out.insideSquadMax, 8},
                                         {"awaitPlayerTicks", &out.awaitPlayerTicks, 720}}) {
        if (!j.contains(key) || !j[key].is_number_integer()) continue;
        const int v = j[key].get<int>();
        *field = std::clamp(v, 0, hi);
        if (v != *field) report.warnings.push_back(std::string("balance.json: ") + key + " kept to 0.." + std::to_string(hi));
    }
    readNumber(j, "checkpointDefense", out.checkpointDefense, report);
    readNumber(j, "garrisonLossOnWin", out.garrisonLossOnWin, report);
    readNumber(j, "garrisonSurviveOnLoss", out.garrisonSurviveOnLoss, report);
    readNumber(j, "awaitPlayerReach", out.awaitPlayerReach, report);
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
    readNumber(j, "knowledgeReportRange", out.knowledgeReportRange, report);
    for (auto [key, value] : {std::pair{"knowledgeReportCount", &out.knowledgeReportCount},
                              std::pair{"knowledgeStarterCount", &out.knowledgeStarterCount},
                              std::pair{"knowledgeCatchupPerTick", &out.knowledgeCatchupPerTick}}) {
        if (j.contains(key) && j[key].is_number_integer()) *value = std::clamp(j[key].get<int>(), 0, 127);
    }
    readNumber(j, "knowledgeStarterRange", out.knowledgeStarterRange, report);
    readNumber(j, "knowledgeGrid", out.knowledgeGrid, report);
    readNumber(j, "knowledgeLookoutHours", out.knowledgeLookoutHours, report);
    readNumber(j, "knowledgeWalkStep", out.knowledgeWalkStep, report);
    readNumber(j, "knowledgeFollowReach", out.knowledgeFollowReach, report);
    readNumber(j, "knowledgeHearingRange", out.knowledgeHearingRange, report);
    readNumber(j, "knowledgeProbeSeconds", out.knowledgeProbeSeconds, report, 0.1);
    out.spyHome = readString(j, "spyHome", out.spyHome);
    readNumber(j, "aerialReconChance", out.aerialReconChance, report);
    out.aerialReconChance = std::min(out.aerialReconChance, 1.0);
    readNumber(j, "unseenWarningHours", out.unseenWarningHours, report);
    readNumber(j, "ourReliefSpeed", out.ourReliefSpeed, report, 100.0);
    readNumber(j, "reliefWayLoss", out.reliefWayLoss, report);
    readNumber(j, "reliefAdviceWin", out.reliefAdviceWin, report);
    readNumber(j, "restoreHoursPerItem", out.restoreHoursPerItem, report, 0.05);
    readNumber(j, "restoreSafeRange", out.restoreSafeRange, report);
    readNumber(j, "restoreReserveCap", out.restoreReserveCap, report);
    readNumber(j, "restoreRunHours", out.restoreRunHours, report);
    readNumber(j, "restoreDropReach", out.restoreDropReach, report);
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
    readNumber(j, "supplyRunKeep", out.supplyRunKeep, report);
    readNumber(j, "autoConvoyMinWin", out.autoConvoyMinWin, report);
    readNumber(j, "autoConvoyRetryHours", out.autoConvoyRetryHours, report, 0.1);
    readNumber(j, "autoConvoyMaxEscort", out.autoConvoyMaxEscort, report);
    readNumber(j, "autoConvoyKeepMen", out.autoConvoyKeepMen, report);
    out.autoConvoyMinWin = std::clamp(out.autoConvoyMinWin, 0.0, 1.0);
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
    readNumber(j, "uprisingRampDays", out.uprisingRampDays, report);
    if (j.contains("checkpointTroops") && j["checkpointTroops"].is_number_integer())
        out.checkpointTroops = std::max(0, j["checkpointTroops"].get<int>());
    if (j.contains("artilleryNode") && j["artilleryNode"].is_string())
        out.artilleryNode = j["artilleryNode"].get<std::string>();
    readNumber(j, "checkpointBuildHours", out.checkpointBuildHours, report);
    readNumber(j, "checkpointSpawnRange", out.checkpointSpawnRange, report, 500.0);
    readNumber(j, "checkpointDespawnRange", out.checkpointDespawnRange, report, 500.0);
    if (j.contains("checkpointSoldier") && j["checkpointSoldier"].is_string()) {
        std::uint32_t id = 0;
        if (parseHexForm(j["checkpointSoldier"].get<std::string>(), id)) {
            out.checkpointSoldier = id;
        } else {
            report.warnings.push_back("balance: 'checkpointSoldier' is invalid; using default");
        }
    }
    readNumber(j, "checkpointLayoutHalfWidth", out.checkpointLayoutHalfWidth, report, 50.0);
    readNumber(j, "enemyPostPerDay", out.enemyPostPerDay, report);
    readNumber(j, "enemyPostThreat", out.enemyPostThreat, report);
    readNumber(j, "enemyPostDetour", out.enemyPostDetour, report, 1.0);
    readNumber(j, "tollDetour", out.tollDetour, report, 1.0);
    readNumber(j, "enemyPostFort", out.enemyPostFort, report);
    readNumber(j, "enemyPostDecayPerDay", out.enemyPostDecayPerDay, report);
    readNumber(j, "warTightDays", out.warTightDays, report);
    readNumber(j, "diversionShare", out.diversionShare, report);
    readNumber(j, "diversionHours", out.diversionHours, report);
    readNumber(j, "agentFeintShare", out.agentFeintShare, report);
    readNumber(j, "agentFeintLearning", out.agentFeintLearning, report);
    readNumber(j, "armyReach", out.armyReach, report);
    readNumber(j, "armyReachMin", out.armyReachMin, report);
    readNumber(j, "armyReachMax", out.armyReachMax, report);
    readNumber(j, "corridorReach", out.corridorReach, report);
    readNumber(j, "corridorCut", out.corridorCut, report);
    readNumber(j, "corridorCutRun", out.corridorCutRun, report);
    readNumber(j, "cutSupply", out.cutSupply, report);
    readNumber(j, "retreatSpeed", out.retreatSpeed, report, 100.0);
    readNumber(j, "agentSpeed", out.agentSpeed, report, 100.0);
    readNumber(j, "townHullReach", out.townHullReach, report);
    readNumber(j, "regroupDays", out.regroupDays, report);
    readNumber(j, "regroupAttackMult", out.regroupAttackMult, report);
    readNumber(j, "regroupEscaped", out.regroupEscaped, report);
    readNumber(j, "fledStrength", out.fledStrength, report);
    readNumber(j, "reinforceMorale", out.reinforceMorale, report);
    if (j.contains("nativeActorSpawn") && j["nativeActorSpawn"].is_boolean()) {
        out.nativeActorSpawn = j["nativeActorSpawn"].get<bool>();
    }
    if (j.contains("checkpointSearch") && j["checkpointSearch"].is_boolean())
        out.checkpointSearch = j["checkpointSearch"].get<bool>();
    if (j.contains("wakeFromSleep") && j["wakeFromSleep"].is_boolean())
        out.wakeFromSleep = j["wakeFromSleep"].get<bool>();
    if (j.contains("checkpointHut") && j["checkpointHut"].is_boolean())
        out.checkpointHut = j["checkpointHut"].get<bool>();
    if (j.contains("checkpointDynamicNavmesh") && j["checkpointDynamicNavmesh"].is_boolean())
        out.checkpointDynamicNavmesh = j["checkpointDynamicNavmesh"].get<bool>();
    if (j.contains("cleanFlagSwap")) out.cleanFlagSwap = readFormId(j["cleanFlagSwap"]) & 0x00FFFFFFu;
    if (j.contains("crewCarpenter")) out.crewCarpenter = readFormId(j["crewCarpenter"]) & 0x00FFFFFFu;
    if (j.contains("crewLabourer")) out.crewLabourer = readFormId(j["crewLabourer"]) & 0x00FFFFFFu;
    if (j.contains("crewForeman")) out.crewForeman = readFormId(j["crewForeman"]) & 0x00FFFFFFu;
    for (const auto& [key, list] : {std::pair<const char*, std::vector<std::uint32_t>*>{"soldierFacesMale", &out.soldierFacesMale},
                                    std::pair<const char*, std::vector<std::uint32_t>*>{"soldierFacesFemale", &out.soldierFacesFemale}}) {
        if (!j.contains(key) || !j[key].is_array()) continue;
        std::vector<std::uint32_t> got;
        for (const auto& v : j[key]) {
            const std::uint32_t id = readFormId(v) & 0x00FFFFFFu;
            if (id != 0u) got.push_back(id);
        }
        if (got.empty())
            report.warnings.push_back(std::string("balance: '") + key + "' has no faces; keeping the default");
        else
            *list = std::move(got);
    }
    if (j.contains("checkpointLineBudget") && j["checkpointLineBudget"].is_number_integer())
        out.checkpointLineBudget = std::clamp(j["checkpointLineBudget"].get<int>(), 0, 60);
    if (j.contains("checkpointLineBudgetPerTier") && j["checkpointLineBudgetPerTier"].is_number_integer())
        out.checkpointLineBudgetPerTier = std::clamp(j["checkpointLineBudgetPerTier"].get<int>(), 0, 20);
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
    for (const auto& [key, ref] : std::initializer_list<std::pair<const char*, double*>>{
             {"artilleryMinRange", &out.artilleryMinRange},
             {"arsenalHoursPerShell", &out.arsenalHoursPerShell},
             {"arsenalCap", &out.arsenalCap},
             {"batterySelfHoursPerShell", &out.batterySelfHoursPerShell},
             {"batteryCap", &out.batteryCap},
             {"batteryLowShells", &out.batteryLowShells},
             {"enemyCastleHoursPerShell", &out.enemyCastleHoursPerShell},
             {"enemyCastleCap", &out.enemyCastleCap},
             {"castleLostRecruitPenalty", &out.castleLostRecruitPenalty},
             {"mercyDropOnKill", &out.mercyDropOnKill},
             {"mercyGainPerDay", &out.mercyGainPerDay},
             {"fearGainPerWin", &out.fearGainPerWin},
             {"fearGainPerTake", &out.fearGainPerTake},
             {"fearDecayPerDay", &out.fearDecayPerDay},
             {"captiveSwapRate", &out.captiveSwapRate},
             {"captiveJoinShare", &out.captiveJoinShare},
             {"synthTeleportCap", &out.synthTeleportCap},
             {"synthTeleportCooldownHours", &out.synthTeleportCooldownHours},
             {"synthFearPerBattle", &out.synthFearPerBattle},
             {"synthFearDecayDays", &out.synthFearDecayDays},
             {"directorRecruitPenalty", &out.directorRecruitPenalty},
             {"synthCounterGain", &out.synthCounterGain},
             {"synthCounterMax", &out.synthCounterMax},
             {"footholdCover", &out.footholdCover},
             {"raidCooldownHours", &out.raidCooldownHours},
             {"siegeAttritionPerRound", &out.siegeAttritionPerRound},
             {"siegeMoraleDrain", &out.siegeMoraleDrain}})
        readNumber(j, key, *ref, report);
    readVec2Array(j, "checkpointGuardSpots", out.checkpointGuardSpots);
    if (j.contains("checkpointBrahminSpot")) readVec2(j["checkpointBrahminSpot"], out.checkpointBrahminSpot);
    // "checkpointFactions": {"gunners": {"soldier": "0x...", "swap": {"0xfrom": "0xto", ...}}}
    if (j.contains("checkpointFactions") && j["checkpointFactions"].is_object()) {
        std::vector<Balance::FactionSet> sets;
        for (const auto& [faction, f] : j["checkpointFactions"].items()) {
            if (!f.is_object()) continue;
            Balance::FactionSet set{factionId(faction), f.contains("soldier") ? readFormId(f["soldier"]) : 0, {}};
            if (f.contains("swap") && f["swap"].is_object())
                for (const auto& [from, to] : f["swap"].items()) {
                    std::uint32_t id = 0;
                    if (parseHexForm(from, id) && id) set.swaps.emplace_back(id, readFormId(to));
                }
            if (f.contains("dressing") && f["dressing"].is_array())
                for (const auto& d : f["dressing"])
                    if (const auto id = readFormId(d)) set.dressing.push_back(id);
            if (f.contains("nest") && f["nest"].is_boolean()) set.nest = f["nest"].get<bool>();
            sets.push_back(std::move(set));
        }
        out.checkpointFactions = std::move(sets);
    }
    // "campKits": {"minutemen": [{"role": "tent", "form": "0x64130", "tilt": 0}, ...]}: the
    // kits given replace the built-in ones as a whole.
    if (j.contains("campKits") && j["campKits"].is_object()) {
        std::vector<Balance::CampKit> kits;
        for (const auto& [faction, list] : j["campKits"].items()) {
            if (!list.is_array()) {
                report.warnings.push_back("balance: campKits['" + faction + "'] must be a list; skipped");
                continue;
            }
            Balance::CampKit kit{factionId(faction), {}};
            for (const auto& e : list) {
                if (!e.is_object() || !e.contains("role") || !e["role"].is_string() || !e.contains("form")) {
                    report.warnings.push_back("balance: campKits['" + faction + "'] entry needs role and form; skipped");
                    continue;
                }
                Balance::CampKitEntry entry{e["role"].get<std::string>(), readFormId(e["form"]),
                                            e.contains("tilt") && e["tilt"].is_number() ? e["tilt"].get<double>() : 0.0,
                                            readString(e, "tag")};
                if (entry.form == 0) continue;
                kit.items.push_back(std::move(entry));
            }
            kits.push_back(std::move(kit));
        }
        out.campKits = std::move(kits);
    }
    // "agentFaces": {"gunners": {"female": ["0xFD3AC", ...], "male": [...]}}: replaces or adds
    // a faction's set.
    if (j.contains("agentFaces") && j["agentFaces"].is_object()) {
        for (const auto& [faction, sets] : j["agentFaces"].items()) {
            if (!sets.is_object()) {
                report.warnings.push_back("balance: agentFaces['" + faction + "'] must be an object; skipped");
                continue;
            }
            Balance::AgentFaceSet set{faction, {}, {}};
            for (const auto& [key, list] : sets.items()) {
                if (!list.is_array() || (key != "female" && key != "male")) continue;
                for (const auto& f : list)
                    if (const std::uint32_t id = readFormId(f)) (key == "female" ? set.female : set.male).push_back(id);
            }
            auto it = std::find_if(out.agentFaces.begin(), out.agentFaces.end(),
                                   [&](const auto& s) { return s.faction == faction; });
            if (it != out.agentFaces.end())
                *it = std::move(set);
            else
                out.agentFaces.push_back(std::move(set));
        }
    }
    // "postRoles": {"0x1E02": "block", ...}: adds or replaces entries
    if (j.contains("postRoles") && j["postRoles"].is_object()) {
        for (const auto& [form, role] : j["postRoles"].items()) {
            std::uint32_t id = 0;
            if (!parseHexForm(form, id) || !id || !role.is_string()) continue;
            auto it = std::find_if(out.postRoles.begin(), out.postRoles.end(), [&](const auto& e) { return e.first == id; });
            if (it != out.postRoles.end())
                it->second = role.get<std::string>();
            else
                out.postRoles.emplace_back(id, role.get<std::string>());
        }
    }
    for (auto [key, ref] : std::initializer_list<std::pair<const char*, double*>>{
             {"campReach", &out.campReach}, {"campMenPerTent", &out.campMenPerTent}, {"campMenPerWatch", &out.campMenPerWatch},
             {"pieceTiltSignX", &out.pieceTiltSignX}, {"pieceTiltSignY", &out.pieceTiltSignY},
             {"postRetakeHours", &out.postRetakeHours}, {"postRetakeReach", &out.postRetakeReach}})
        readNumber(j, key, *ref, report);
    for (auto [key, ref] : std::initializer_list<std::pair<const char*, int*>>{{"campMaxWatches", &out.campMaxWatches},
                                                                              {"campMaxTents", &out.campMaxTents},
                                                                              {"campMaxBeds", &out.campMaxBeds},
                                                                              {"campMaxCrates", &out.campMaxCrates}}) {
        if (j.contains(key) && j[key].is_number_integer()) *ref = j[key].get<int>();
    }
    // Tiers replace the built-in ones as a whole; form ids are Fallout4.esm hex strings.
    if (j.contains("checkpointTiers")) readTiers(j["checkpointTiers"], out.checkpointTiers);
    if (j.contains("checkpointBiomes") && j["checkpointBiomes"].is_object()) {
        for (const auto& [biomeKey, bk] : j["checkpointBiomes"].items()) {
            if (!bk.is_object()) {
                report.warnings.push_back("balance: checkpointBiomes['" + biomeKey + "'] must be an object; skipped");
                continue;
            }
            auto existing = std::find_if(out.checkpointBiomes.begin(), out.checkpointBiomes.end(),
                                         [&](const auto& kv) { return sameId(kv.first, biomeKey); });
            Balance::BiomeCheckpointKit& kit =
                existing != out.checkpointBiomes.end() ? existing->second : out.checkpointBiomes[biomeKey];
            readNumber(bk, "halfWidth", kit.halfWidth, report, 50.0);
            readVec2Array(bk, "guardSpots", kit.guardSpots);
            if (bk.contains("brahminSpot")) readVec2(bk["brahminSpot"], kit.brahminSpot);
            if (bk.contains("tiers")) {
                if (bk["tiers"].is_array()) {
                    readTiers(bk["tiers"], kit.tiers);
                } else {
                    report.warnings.push_back("balance: checkpointBiomes['" + biomeKey + "'].tiers must be an array");
                }
            }
        }
    }
    if (j.contains("doctrine") && j["doctrine"].is_object()) {
        for (const auto& [rawFaction, d] : j["doctrine"].items()) {
            if (!d.is_object()) continue;
            const std::string faction = factionId(rawFaction);
            if (faction != rawFaction && j["doctrine"].contains(faction)) continue;  // the Institute's own wins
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
            if (d.contains("post") && d["post"].is_object()) {  // its posts by its lore (2026-12-04)
                const auto& p = d["post"];
                readNumber(p, "calm", doc.postsCalm, report);
                readNumber(p, "tight", doc.postsTight, report);
                readNumber(p, "scuttle", doc.postScuttle, report);
                readNumber(p, "tollShare", doc.tollShare, report);
                doc.tollShare = std::clamp(doc.tollShare, 0.0, 0.9);
                readNumber(p, "backDownAt", doc.backDownAt, report);
                readNumber(p, "rot", doc.postRot, report);
                auto act = [&](const char* key, PostAct& to) {
                    if (!p.contains(key) || !p[key].is_string()) return;
                    const std::string v = p[key].get<std::string>();
                    if (v == "toll") to = PostAct::Toll;
                    else if (v == "rob") to = PostAct::Rob;
                    else if (v == "search") to = PostAct::Search;
                    else if (v == "none") to = PostAct::None;
                    else report.warnings.push_back("balance: doctrine '" + faction + "' post " + key + " '" + v + "' unknown");
                };
                act("onConvoyCalm", doc.postCalm);
                act("onConvoyTight", doc.postTight);
                if (p.contains("look") && p["look"].is_string()) doc.postLook = p["look"].get<std::string>();
            }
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
            if (d.contains("noRout") && d["noRout"].is_boolean()) doc.noRout = d["noRout"].get<bool>();
            if (d.contains("noSurrender") && d["noSurrender"].is_boolean())
                doc.noSurrender = d["noSurrender"].get<bool>();
            if (d.contains("noPrisoners") && d["noPrisoners"].is_boolean())
                doc.noPrisoners = d["noPrisoners"].get<bool>();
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

bool loadVignettes(const std::string& jsonText, VignetteLibrary& out, ConfigReport& report) {
    json j;
    if (!parse(jsonText, j, report, "vignettes.json")) return false;
    if (!j.is_object() || !j.contains("vignettes") || !j["vignettes"].is_array()) {
        report.errors.push_back("vignettes.json: missing 'vignettes' array");
        return false;
    }
    auto readLowerList = [](const json& obj, const char* key) {
        std::vector<std::string> list;
        const auto it = obj.find(key);
        if (it == obj.end() || !it->is_array()) return list;
        for (const auto& item : *it) {
            if (!item.is_string()) continue;
            std::string s = item.get<std::string>();
            for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (!s.empty()) list.push_back(std::move(s));
        }
        return list;
    };
    VignetteLibrary lib;
    for (const auto& vj : j["vignettes"]) {
        if (!vj.is_object()) continue;
        VignetteDef def;
        def.id = readString(vj, "id");
        def.slot = readString(vj, "slot");
        for (char& c : def.slot) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (def.id.empty() || def.slot.empty()) {
            report.warnings.push_back("vignettes.json: entry missing 'id' or 'slot'; skipped");
            continue;
        }
        def.biomes = readLowerList(vj, "biomes");
        def.factions = readLowerList(vj, "factions");
        def.siteRoles = readLowerList(vj, "siteRoles");
        def.minStage = std::max(0, readInt(vj, "minStage", 0));
        def.safeRearOnly = readBool(vj, "safeRearOnly", false);
        def.frontlineOnly = readBool(vj, "frontlineOnly", false);
        def.halfX = std::max(16.0, readDouble(vj, "halfX", 80.0));
        def.halfY = std::max(16.0, readDouble(vj, "halfY", 80.0));
        def.wallSnap = readBool(vj, "wallSnap", false);
        if (!vj.contains("pieces") || !vj["pieces"].is_array()) continue;
        for (const auto& pj : vj["pieces"]) {
            if (!pj.is_object()) continue;
            const std::uint32_t form = pj.contains("form") ? readFormId(pj["form"]) : 0;
            if (!form) continue;
            VignettePiece pc;
            if (const auto r = parseCampRole(readString(pj, "role", "decor"))) pc.role = *r;
            pc.form = form;
            pc.dx = readDouble(pj, "dx", 0.0);
            pc.dy = readDouble(pj, "dy", 0.0);
            pc.dz = readDouble(pj, "dz", 0.0);
            pc.yaw = readDouble(pj, "yaw", 0.0);
            pc.jitter = std::max(0.0, readDouble(pj, "jitter", 0.0));
            pc.onParent = readInt(pj, "onParent", -1);
            def.pieces.push_back(pc);
        }
        if (def.pieces.empty()) {
            report.warnings.push_back("vignettes.json: vignette '" + def.id + "' has no valid pieces; skipped");
            continue;
        }
        lib.vignettes.push_back(std::move(def));
    }
    out = std::move(lib);
    return true;
}

bool loadSiteAnchors(const std::string& jsonText, std::unordered_map<std::string, DoorAnchor>& out,
                     ConfigReport& report) {
    json j;
    if (!parse(jsonText, j, report, "anchors.json")) return false;
    if (!j.is_object() || !j.contains("anchors") || !j["anchors"].is_object()) {
        report.errors.push_back("anchors.json: missing 'anchors' object");
        return false;
    }
    std::unordered_map<std::string, DoorAnchor> map;
    for (const auto& [rawId, aj] : j["anchors"].items()) {
        if (!aj.is_object()) continue;
        DoorAnchor a;
        a.pos.x = readDouble(aj, "x", 0.0);
        a.pos.y = readDouble(aj, "y", 0.0);
        a.z = readDouble(aj, "z", 0.0);
        a.facing = readDouble(aj, "facing", 0.0);
        a.kind = readString(aj, "kind", "door");
        std::string key = rawId;
        for (char& c : key) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        map[std::move(key)] = std::move(a);
    }
    out = std::move(map);
    return true;
}

bool loadInteriors(const std::string& jsonText, std::unordered_map<std::string, SiteInteriors>& out, ConfigReport& report) {
    json j;
    if (!parse(jsonText, j, report, "interiors.json")) return false;
    if (!j.is_object() || !j.contains("sites") || !j["sites"].is_object()) {
        report.errors.push_back("interiors.json: missing 'sites' object");
        return false;
    }
    auto hex = [](const std::string& s) -> std::uint32_t {
        try {
            return static_cast<std::uint32_t>(std::stoul(s, nullptr, 16));
        } catch (...) {
            return 0u;
        }
    };
    std::unordered_map<std::string, SiteInteriors> map;
    for (const auto& [id, sj] : j["sites"].items()) {
        if (!sj.is_object()) continue;
        SiteInteriors si;
        if (sj.contains("cells") && sj["cells"].is_object())
            for (const auto& [form, cj] : sj["cells"].items()) {
                if (!cj.is_object()) continue;
                InteriorCell c;
                c.form = hex(form);
                c.edid = readString(cj, "edid", "");
                c.name = readString(cj, "name", c.edid);
                if (cj.contains("box") && cj["box"].is_array() && cj["box"].size() >= 6)
                    for (int k = 0; k < 6; ++k)
                        if (cj["box"][static_cast<std::size_t>(k)].is_number()) c.box[k] = cj["box"][static_cast<std::size_t>(k)].get<double>();
                c.pieces = readInt(cj, "refs", 0);
                if (c.form != 0 && c.pieces > 0) si.cells.push_back(std::move(c));
            }
        if (sj.contains("doors") && sj["doors"].is_array())
            for (const auto& dj : sj["doors"]) {
                if (!dj.is_object()) continue;
                InteriorDoor d;
                d.pos = {readDouble(dj, "x", 0.0), readDouble(dj, "y", 0.0)};
                d.z = readDouble(dj, "z", 0.0);
                d.facing = readDouble(dj, "facing", 0.0);
                d.cell = hex(readString(dj, "cell", "0"));
                if (dj.contains("in") && dj["in"].is_array() && dj["in"].size() >= 3 && dj["in"][0].is_number() &&
                    dj["in"][1].is_number() && dj["in"][2].is_number()) {
                    d.in = {dj["in"][0].get<double>(), dj["in"][1].get<double>()};
                    d.inZ = dj["in"][2].get<double>();
                }
                if (si.cell(d.cell)) si.doors.push_back(d);
            }
        if (sj.contains("outside") && sj["outside"].is_object()) {
            const auto& oj = sj["outside"];
            si.outside.name = "Outside";
            if (oj.contains("box") && oj["box"].is_array() && oj["box"].size() >= 6)
                for (int k = 0; k < 6; ++k)
                    if (oj["box"][static_cast<std::size_t>(k)].is_number()) si.outside.box[k] = oj["box"][static_cast<std::size_t>(k)].get<double>();
            si.outside.pieces = readInt(oj, "refs", 0);
            if (oj.contains("lod") && oj["lod"].is_array())
                for (const auto& m : oj["lod"])
                    if (m.is_string()) si.outsideLod.push_back(m.get<std::string>());
        }
        if (!si.cells.empty() || si.outside.pieces > 0 || !si.outsideLod.empty()) map[id] = std::move(si);
    }
    out = std::move(map);
    return true;
}

bool loadSiteScene(const std::string& jsonText, SiteScene& out, ConfigReport& report) {
    json j;
    if (!parse(jsonText, j, report, "interiors scene")) return false;
    if (!j.is_object() || !j.contains("models") || !j["models"].is_array()) {
        report.errors.push_back("interiors scene: missing 'models' array");
        return false;
    }
    SiteScene scene;
    int dropped = 0;
    for (const auto& m : j["models"]) scene.models.push_back(m.is_string() ? m.get<std::string>() : std::string());
    // [model, x, y, z, rx, ry, rz(, scale)]; a row with a model out of the list is dropped
    auto rows = [&](const json& arr, std::vector<ScenePiece>& dst) {
        if (!arr.is_array()) return;
        for (const auto& r : arr) {
            if (!r.is_array() || r.size() < 7) continue;
            bool numbers = true;
            for (const auto& v : r) numbers = numbers && v.is_number();
            if (!numbers) continue;
            const auto m = r[0].get<long long>();
            if (m < 0 || static_cast<std::size_t>(m) >= scene.models.size() || scene.models[static_cast<std::size_t>(m)].empty()) {
                ++dropped;
                continue;
            }
            ScenePiece p;
            p.model = static_cast<std::uint32_t>(m);
            p.x = r[1].get<double>();
            p.y = r[2].get<double>();
            p.z = r[3].get<double>();
            p.rx = r[4].get<double>();
            p.ry = r[5].get<double>();
            p.rz = r[6].get<double>();
            p.scale = r.size() >= 8 ? r[7].get<double>() : 1.0;
            dst.push_back(p);
        }
    };
    if (j.contains("outside")) rows(j["outside"], scene.outside);
    if (j.contains("cells") && j["cells"].is_object())
        for (const auto& [form, arr] : j["cells"].items()) {
            std::uint32_t f = 0;
            try {
                f = static_cast<std::uint32_t>(std::stoul(form, nullptr, 16));
            } catch (...) {
                continue;
            }
            std::vector<ScenePiece> pieces;
            rows(arr, pieces);
            if (f != 0 && !pieces.empty()) scene.cells.emplace_back(f, std::move(pieces));
        }
    // [x, y, z, pieces] groups of damage nothing can cover
    auto groups = [](const json& arr, std::vector<StuckGroup>& dst) {
        if (!arr.is_array()) return;
        for (const auto& g : arr) {
            if (!g.is_array() || g.size() < 4 || !g[0].is_number() || !g[1].is_number() || !g[2].is_number() || !g[3].is_number())
                continue;
            dst.push_back({g[0].get<double>(), g[1].get<double>(), g[2].get<double>(), g[3].get<int>()});
        }
    };
    if (j.contains("stuck") && j["stuck"].is_object()) {
        const auto& sj = j["stuck"];
        if (sj.contains("outside")) groups(sj["outside"], scene.stuckOutside);
        if (sj.contains("cells") && sj["cells"].is_object())
            for (const auto& [form, arr] : sj["cells"].items()) {
                std::uint32_t f = 0;
                try {
                    f = static_cast<std::uint32_t>(std::stoul(form, nullptr, 16));
                } catch (...) {
                    continue;
                }
                std::vector<StuckGroup> g;
                groups(arr, g);
                if (f != 0 && !g.empty()) scene.stuckCells.emplace_back(f, std::move(g));
            }
    }
    if (dropped > 0) report.warnings.push_back("interiors scene: " + std::to_string(dropped) + " pieces with no model dropped");
    out = std::move(scene);
    return true;
}

bool loadRestoreRemaps(const std::string& jsonText, std::vector<std::pair<std::string, std::string>>& out,
                       ConfigReport& report) {
    json j;
    if (!parse(jsonText, j, report, "restore.json")) return false;
    std::vector<std::pair<std::string, std::string>> maps;
    if (j.is_object() && j.contains("remaps") && j["remaps"].is_array()) {
        for (const auto& r : j["remaps"]) {
            if (!r.is_array() || r.size() < 2 || !r[0].is_string() || !r[1].is_string()) {
                report.errors.push_back("restore.json: a remap is [source material, clean material]");
                continue;
            }
            maps.emplace_back(r[0].get<std::string>(), r[1].get<std::string>());
        }
    }
    out = std::move(maps);
    return true;
}

bool loadFlags(const std::string& jsonText, std::vector<FlagSwapEntry>& out, ConfigReport& report) {
    json j;
    if (!parse(jsonText, j, report, "flags.json")) return false;
    if (!j.is_object() || !j.contains("flags") || !j["flags"].is_array()) {
        report.errors.push_back("flags.json: expected an object with a 'flags' array");
        return false;
    }
    auto isForbiddenBosFlag = [](std::uint32_t form) {
        return form == 0x000E0F8Cu || form == 0x0017FE26u || form == 0x0017FE2Cu;
    };
    std::uint32_t defaultClean = 0x000F15C4u;
    if (j.contains("cleanBase")) {
        defaultClean = readFormId(j["cleanBase"]);
        if (isForbiddenBosFlag(defaultClean)) {
            report.errors.push_back("flags.json: forbidden BoS logo FormID in 'cleanBase'");
        } else if (defaultClean == 0) {
            report.errors.push_back("flags.json: invalid top-level 'cleanBase' FormID");
        }
    }
    std::vector<FlagSwapEntry> entries;
    for (const auto& fj : j["flags"]) {
        if (!fj.is_object()) {
            report.errors.push_back("flags.json: flag entry must be an object");
            continue;
        }
        FlagSwapEntry e;
        e.ref = fj.contains("ref") ? readFormId(fj["ref"]) : 0;
        e.origBase = fj.contains("origBase") ? readFormId(fj["origBase"]) : 0;
        e.cleanForm = fj.contains("cleanForm") ? readFormId(fj["cleanForm"]) : defaultClean;
        if (fj.contains("pos") && fj["pos"].is_array()) {
            if (fj["pos"].size() >= 2 && fj["pos"][0].is_number() && fj["pos"][1].is_number()) {
                e.x = fj["pos"][0].get<double>();
                e.y = fj["pos"][1].get<double>();
            }
            if (fj["pos"].size() >= 3 && fj["pos"][2].is_number()) e.z = fj["pos"][2].get<double>();
        }
        e.x = readDouble(fj, "x", e.x);
        e.y = readDouble(fj, "y", e.y);
        e.z = readDouble(fj, "z", e.z);
        if (fj.contains("rot") && fj["rot"].is_array()) {
            if (fj["rot"].size() >= 1 && fj["rot"][0].is_number()) e.rx = fj["rot"][0].get<double>();
            if (fj["rot"].size() >= 2 && fj["rot"][1].is_number()) e.ry = fj["rot"][1].get<double>();
            if (fj["rot"].size() >= 3 && fj["rot"][2].is_number()) e.rz = fj["rot"][2].get<double>();
        }
        e.rx = readDouble(fj, "rx", e.rx);
        e.ry = readDouble(fj, "ry", e.ry);
        e.rz = readDouble(fj, "rz", e.rz);
        e.scale = readDouble(fj, "scale", 1.0);
        if (!std::isfinite(e.scale) || e.scale <= 0.0) e.scale = 1.0;
        e.siteId = readString(fj, "siteId");
        e.zoneId = readString(fj, "zoneId");
        e.cellEdid = readString(fj, "cellEdid");
        e.cellForm = fj.contains("cellForm") ? readFormId(fj["cellForm"]) : 0;
        e.interior = readBool(fj, "interior", false);
        e.swap = readBool(fj, "swap", true);
        e.cover = readBool(fj, "cover", false);
        e.dress = readBool(fj, "dress", false);
        e.coverOf = fj.contains("coverOf") ? readFormId(fj["coverOf"]) : 0;
        e.minStage = std::max(0.0, readDouble(fj, "minStage", 0.0));
        {
            const std::string kind = readString(fj, "kind");  // restore.json only
            // RestoreKind's numbers (sim.hpp): debris 4 and furniture 5 since v40
            e.restoreKind = kind == "statue" ? 0 : kind == "boards" ? 1 : kind == "lamp" ? 2 : kind == "painting" ? 3
                          : kind == "debris" ? 4 : kind == "furniture" ? 5 : -1;
        }
        // debris is only carried out: the game's ref hidden (a swap), nothing put in its place
        const bool clearOnly = e.restoreKind == 4 && e.swap && e.ref != 0;

        if (e.cover && (e.swap || e.ref != 0)) {
            // a precombined flag is never disabled: a cover names no ref and swaps nothing
            report.errors.push_back("flags.json: a cover entry must have 'swap' false and no 'ref'");
            continue;
        }
        if (isForbiddenBosFlag(e.cleanForm)) {
            report.errors.push_back("flags.json: forbidden BoS logo FormID in 'cleanForm'");
            continue;
        }
        if (e.cleanForm == 0 && !clearOnly) {
            report.errors.push_back("flags.json: entry has missing or invalid 'cleanForm'");
            continue;
        }
        if (e.swap && e.ref == 0) {
            report.errors.push_back("flags.json: swap entry requires a non-zero 'ref' FormID");
            continue;
        }
        entries.push_back(std::move(e));
    }
    out = std::move(entries);
    return true;
}

bool loadInteriorAnchors(const std::string& jsonText, std::vector<InteriorCampAnchor>& out, ConfigReport& report) {
    json j;
    if (!parse(jsonText, j, report, "interior_anchors.json")) return false;
    if (!j.is_object() || !j.contains("anchors") || !j["anchors"].is_array()) {
        report.errors.push_back("interior_anchors.json: expected an object with an 'anchors' array");
        return false;
    }
    std::vector<InteriorCampAnchor> anchors;
    for (const auto& aj : j["anchors"]) {
        if (!aj.is_object()) {
            report.errors.push_back("interior_anchors.json: anchor entry must be an object");
            continue;
        }
        InteriorCampAnchor a;
        a.id = readString(aj, "id");
        if (a.id.empty()) {
            report.errors.push_back("interior_anchors.json: anchor missing non-empty string 'id'");
            continue;
        }
        a.zoneId = readString(aj, "zoneId");
        a.cellEdid = readString(aj, "cellEdid");
        a.cellForm = aj.contains("cellForm") ? readFormId(aj["cellForm"]) : 0;
        a.locationForm = aj.contains("locationForm") ? readFormId(aj["locationForm"]) : 0;
        if (a.cellForm == 0 && a.locationForm == 0) {
            report.errors.push_back("interior_anchors.json: anchor '" + a.id +
                                    "' requires non-zero 'cellForm' or 'locationForm'");
            continue;
        }
        bool hasCoords = false;
        if (aj.contains("pos") && aj["pos"].is_array() && aj["pos"].size() >= 3 &&
            aj["pos"][0].is_number() && aj["pos"][1].is_number() && aj["pos"][2].is_number()) {
            a.x = aj["pos"][0].get<double>();
            a.y = aj["pos"][1].get<double>();
            a.z = aj["pos"][2].get<double>();
            hasCoords = true;
        } else if (aj.contains("x") && aj["x"].is_number() &&
                   aj.contains("y") && aj["y"].is_number() &&
                   aj.contains("z") && aj["z"].is_number()) {
            a.x = aj["x"].get<double>();
            a.y = aj["y"].get<double>();
            a.z = aj["z"].get<double>();
            hasCoords = true;
        }
        if (!hasCoords || !std::isfinite(a.x) || !std::isfinite(a.y) || !std::isfinite(a.z)) {
            report.errors.push_back("interior_anchors.json: anchor '" + a.id + "' requires numeric x, y, z coordinates");
            continue;
        }
        a.heading = readDouble(aj, "heading", 0.0);
        if (!std::isfinite(a.heading)) a.heading = 0.0;
        if (aj.contains("clearRadius")) {
            if (!aj["clearRadius"].is_number() || !std::isfinite(aj["clearRadius"].get<double>()) ||
                aj["clearRadius"].get<double>() <= 0.0) {
                report.errors.push_back("interior_anchors.json: anchor '" + a.id + "' needs 'clearRadius' > 0");
                continue;
            }
            a.clearRadius = aj["clearRadius"].get<double>();
        }
        anchors.push_back(std::move(a));
    }
    out = std::move(anchors);
    return true;
}

}  // namespace dplc

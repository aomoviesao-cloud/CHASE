#include "dplc/camp_mind.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>

#include <nlohmann/json.hpp>

#include "dplc/config.hpp"

namespace dplc {

using json = nlohmann::json;

namespace {

std::string lower(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool hasAny(const std::string& low, std::initializer_list<const char*> words) {
    for (const char* w : words)
        if (low.find(w) != std::string::npos) return true;
    return false;
}

double hash01(std::uint64_t seed, std::uint64_t salt) {
    std::uint64_t x = seed ^ (salt * 0x9E3779B97F4A7C15ull);
    x ^= x >> 33;
    x *= 0xFF51AFD7ED558CCDull;
    x ^= x >> 33;
    x *= 0xC4CEB3F99D2C9A2Full;
    x ^= x >> 33;
    return static_cast<double>(x >> 11) / static_cast<double>(1ull << 53);
}

double num(const json& o, const char* key, double fallback) {
    return o.is_object() && o.contains(key) && o[key].is_number() ? o[key].get<double>() : fallback;
}

}  // namespace

bool loadCampStyle(const std::string& jsonText, CampStyle& out, ConfigReport& report) {
    const json j = json::parse(jsonText, nullptr, false, true);
    if (j.is_discarded() || !j.is_object()) {
        report.errors.push_back("camp_style.json: not valid JSON");
        return false;
    }
    CampStyle s;
    const json& wr = j.value("wallRow", json::object());
    s.wallGap = std::clamp(num(wr, "gap", s.wallGap), 0.0, 80.0);
    s.headToWallShare = std::clamp(num(wr, "headToWallShare", s.headToWallShare), 0.0, 1.0);
    s.wallSpacing = std::clamp(num(wr, "spacing", s.wallSpacing), 90.0, 400.0);
    const json& rg = j.value("ring", json::object());
    s.ringRadius = std::clamp(num(rg, "radius", s.ringRadius), 120.0, 450.0);
    s.ringLow = std::clamp(num(rg, "radiusLow", s.ringLow), 100.0, s.ringRadius);
    s.ringHigh = std::clamp(num(rg, "radiusHigh", s.ringHigh), s.ringRadius, 500.0);
    s.ringAngle = std::clamp(num(rg, "angleToFire", s.ringAngle), 0.0, 90.0);
    const json& rw = j.value("rows", json::object());
    s.rowSpacing = std::clamp(num(rw, "spacing", s.rowSpacing), 90.0, 320.0);
    const json& fi = j.value("fire", json::object());
    s.fireByWall = std::clamp(num(fi, "byWallShare", s.fireByWall), 0.0, 1.0);
    s.fireToBeds = std::clamp(num(fi, "toBeds", s.fireToBeds), 150.0, 800.0);
    auto share = [&](const char* key, double fallback) {
        if (!fi.contains(key) || !fi[key].is_object()) return fallback;
        const double b = num(fi[key], "barrelfire", 0.0), f = num(fi[key], "fire", 0.0);
        return b + f > 0.0 ? b / (b + f) : fallback;
    };
    s.barrelByWall = share("kindsByWall", s.barrelByWall);
    s.barrelInOpen = share("kindsInTheOpen", s.barrelInOpen);
    s.samples = static_cast<int>(num(wr, "samples", 0.0) + num(fi, "samples", 0.0));
    out = s;
    return true;
}

const char* campPostureName(CampPosture p) {
    switch (p) {
        case CampPosture::Bivouac: return "bivouac";
        case CampPosture::DugIn: return "dug in";
        case CampPosture::Settled: return "settled";
    }
    return "?";
}

const char* bedLayoutName(BedLayout b) {
    switch (b) {
        case BedLayout::Ring: return "ring round the fire";
        case BedLayout::WallRow: return "rows against the walls";
        case BedLayout::TentLine: return "a line of tents";
        case BedLayout::Ward: return "ward rows";
        case BedLayout::Barracks: return "barracks rows";
    }
    return "?";
}

const char* fireSpotName(FireSpot f) {
    switch (f) {
        case FireSpot::Middle: return "in the middle";
        case FireSpot::ByWall: return "against a wall";
        case FireSpot::Lee: return "against a wall away from the enemy";
    }
    return "?";
}

std::string placeLore(const std::string& placeName, const std::string& siteRole) {
    const std::string n = lower(placeName);
    // the name first: it says what the place was before the war
    if (hasAny(n, {"police", "precinct", "rationing site"})) return "police";
    if (hasAny(n, {"fort ", "fort-", "armory", "national guard", "military", "checkpoint", "bunker", "outpost",
                   "castle", "waypoint", "camp ", "listening post", "satellite", "army"}))
        return "military";
    if (hasAny(n, {"hospital", "medical", "clinic", "memorial"})) return "hospital";
    if (hasAny(n, {"church", "chapel", "cathedral", "pentecostal", "meeting house"})) return "church";
    if (hasAny(n, {"school", "academy", "college", "university", "prep"})) return "school";
    if (hasAny(n, {"farm", "homestead", "ranch", "orchard", "acres", "hollow"})) return "farm";
    if (hasAny(n, {"wreck", "uss ", "fms ", "ship", "boat"})) return "ship";
    if (hasAny(n, {"wharf", "pier", "marina", "dock", "harbor", "harbour", "shipyard", "boathouse"})) return "harbor";
    if (hasAny(n, {"factory", "plant", "works", "industries", "ironworks", "foundry", "brewery", "assembly",
                   "power", "energy", "substation", "reactor", "treatment"}))
        return "industry";
    if (hasAny(n, {"mart", "store", "depot", "warehouse", "freight", "supply", "stockpile", "hardware", "station",
                   "diner", "red rocket", "gas", "motel", "drive-in", "shop", "apparel"}))
        return "store";
    if (hasAny(n, {"overpass", "highway", "bridge", "interchange", "tunnel", "underpass"})) return "highway";
    if (hasAny(n, {"common", "park", "garden", "pond", "lake", "beach", "field", "cemetery", "graveyard"}))
        return "park";
    if (hasAny(n, {"cabin", "house", "home", "cottage", "estate", "bungalow"})) return "home";
    if (hasAny(n, {"office", "building", "tower", "hall", "hq", "headquarters", "library", "museum", "bank"}))
        return "office";
    // then the role the war gives it
    if (siteRole == "hospital") return "hospital";
    if (siteRole == "base") return "military";
    if (siteRole == "factory" || siteRole == "foundry") return "industry";
    if (siteRole == "depot") return "store";
    if (siteRole == "town") return "home";
    return "";
}

CampBrief thinkCamp(const CampFacts& f, const CampStyle& s) {
    CampBrief b;
    b.lore = placeLore(f.placeName, f.siteRole);
    b.ringRadius = s.ringRadius;
    b.ringAngle = s.ringAngle;
    auto why = [&](std::string line) { b.reasons.push_back(std::move(line)); };
    const std::string where = f.placeName.empty() ? std::string("here") : f.placeName;
    const bool walls = f.wallsNear > 0 && !f.openAround;
    const bool fewMen = f.beds <= 3;

    // 1. how settled: a front and new ground dig in; safe and held long settle; few and new bivouac
    if (f.front && !f.safeRear && f.stage < 1.5) {
        b.posture = CampPosture::DugIn;
        why("a front is near and the ground is new: dug in, the fire kept out of the enemy's sight");
    } else if (f.safeRear || f.stage >= 1.5) {
        b.posture = CampPosture::Settled;
        why(f.safeRear ? "safe behind the lines: a settled camp, kept in order"
                       : "held a while: a settled camp, kept in order");
    } else if (fewMen) {
        b.posture = CampPosture::Bivouac;
        why("few men on new ground: a bivouac for the night");
    } else {
        b.posture = CampPosture::Settled;
        why("enough men and no front pressing: a camp kept in order");
    }

    // 2. the beds: the place's lore first, then what stands round the middle
    if (b.lore == "hospital") {
        b.beds = BedLayout::Ward;
        why(where + " was a hospital: beds in rows like a ward, heads to its wall");
    } else if ((b.lore == "military" || b.lore == "police") && (walls || f.entrance)) {
        b.beds = BedLayout::Barracks;
        why(where + (b.lore == "police" ? " was a police station" : " is a military place") +
            ": the men sleep in rows like quarters, heads to the wall");
    } else if (f.deck) {
        b.beds = BedLayout::WallRow;
        why("on a wreck's deck: bedrolls along the rail and the deckhouse, off the open deck");
    } else if (fewMen && !walls) {
        b.beds = BedLayout::Ring;
        why("a few men in the open: bedrolls round the fire, side on to it, as travellers camp");
    } else if (walls) {
        b.beds = BedLayout::WallRow;
        why(b.lore == "church"   ? where + " was a church: rows along its walls like pews"
            : b.lore == "school" ? where + " was a school: rows along its walls"
            : b.lore == "store" || b.lore == "industry"
                ? where + ": backs to the building's walls, out of the wind and off the open lot"
                : "walls here: backs to them (Bethesda's own camps sleep against something solid)");
    } else {
        b.beds = BedLayout::TentLine;
        why(b.lore == "farm" || b.lore == "park" ? "open ground (" + b.lore + "): a field camp, tents in a line behind the fire"
                                                 : "open ground and enough men: tents in a line behind the fire");
    }
    if (b.beds == BedLayout::Ward || b.beds == BedLayout::Barracks) {
        b.bedSpacing = s.rowSpacing;
        b.headToWall = true;
    } else {
        b.bedSpacing = s.wallSpacing;
        // one way for the whole camp, the share Bethesda used (a ship's rail: along it)
        b.headToWall = !f.deck && hash01(f.seed, 17) < s.headToWallShare;
        if (b.beds == BedLayout::WallRow) why(b.headToWall ? "heads to the wall" : "lying along the wall");
    }

    // tents: a field camp pitches them all; against walls the walls are the shelter
    if (b.beds == BedLayout::Ring) {
        b.tentShare = 0.0;
        why("no tents: bedrolls under the sky round the fire");
    } else if (b.beds == BedLayout::TentLine) {
        b.tentShare = 1.0;
    } else {
        b.tentShare = b.posture == CampPosture::Settled ? 0.5 : 0.34;
        why("few tents: the walls are the shelter");
    }

    // 3. the fire
    if (b.beds == BedLayout::Ring || b.beds == BedLayout::TentLine) {
        b.fire = FireSpot::Middle;
    } else if (b.posture == CampPosture::DugIn) {
        b.fire = FireSpot::Lee;
    } else {
        b.fire = FireSpot::ByWall;
    }
    if (b.posture == CampPosture::DugIn && b.fire == FireSpot::Middle)
        why("the fire low in the middle, the tents between it and the enemy");
    else
        why(std::string("the fire ") + fireSpotName(b.fire));
    // a burning barrel on hard ground (city, industry, a deck, a road) as Bethesda did; the
    // cooking fire in the country and in a settled camp's middle
    const bool hard = f.biome == "urban" || f.biome == "highway" || b.lore == "industry" || b.lore == "store" ||
                      b.lore == "harbor" || b.lore == "ship" || b.lore == "highway" || f.deck;
    if (b.fire == FireSpot::Middle) {
        b.barrelFire = hard && hash01(f.seed, 23) < s.barrelInOpen;
    } else {
        b.barrelFire = hard ? hash01(f.seed, 29) < std::max(s.barrelByWall, 0.5) : hash01(f.seed, 31) < s.barrelByWall * 0.35;
    }
    if (b.barrelFire) why("a burning barrel for the fire, as on hard ground in the game");
    return b;
}

}  // namespace dplc

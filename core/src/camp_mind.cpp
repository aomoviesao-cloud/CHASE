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

std::uint32_t hexForm(const json& v) {
    if (v.is_number_unsigned() || v.is_number_integer()) return v.get<std::uint32_t>();
    if (!v.is_string()) return 0;
    try {
        return static_cast<std::uint32_t>(std::stoul(v.get<std::string>(), nullptr, 16));
    } catch (...) {
        return 0;
    }
}

std::vector<std::string> strings(const json& o, const char* key) {
    std::vector<std::string> out;
    if (o.contains(key) && o[key].is_array())
        for (const auto& v : o[key])
            if (v.is_string()) out.push_back(v.get<std::string>());
    return out;
}

// Brotherhood logos never go into a Minutemen camp (as loadFlags).
bool forbiddenForm(std::uint32_t f) { return f == 0x000E0F8Cu || f == 0x0017FE26u || f == 0x0017FE2Cu; }

}  // namespace

bool PlaceLore::has(const std::vector<std::string>& v, const char* word) const {
    return std::find(v.begin(), v.end(), word) != v.end();
}

const std::vector<std::uint32_t>* PlaceLore::kitFor(const std::string& role) const {
    for (const auto& [r, forms] : kit)
        if (r == role && !forms.empty()) return &forms;
    return nullptr;
}

double PlaceLoreLibrary::insideShare(const PlaceLore& p) const {
    if (p.bedsIn + p.bedsOut >= 2) return static_cast<double>(p.bedsIn) / (p.bedsIn + p.bedsOut);
    std::string key;
    if (!p.sets.empty()) key = p.sets.front();
    if (!p.encs.empty()) key += (key.empty() ? "" : "+") + p.encs.front();
    if (key.empty()) key = "none";
    const auto it = kindInside.find(key);
    return it == kindInside.end() ? -1.0 : it->second;
}

std::string PlaceLoreLibrary::nameOf(std::uint32_t form) const {
    const auto it = names.find(form);
    return it == names.end() ? std::string() : it->second;
}

bool loadPlaceLore(const std::string& jsonText, PlaceLoreLibrary& out, ConfigReport& report) {
    const json j = json::parse(jsonText, nullptr, false, true);
    if (j.is_discarded() || !j.is_object() || !j.contains("places") || !j["places"].is_object()) {
        report.errors.push_back("place_lore.json: not valid JSON or no \"places\"");
        return false;
    }
    PlaceLoreLibrary lib;
    for (const auto& [id, o] : j["places"].items()) {
        if (!o.is_object()) continue;
        PlaceLore p;
        p.sets = strings(o, "set");
        p.encs = strings(o, "enc");
        p.types = strings(o, "type");
        p.interior = o.value("interior", false);
        p.bedsIn = std::max(0, o.value("bedsIn", 0));
        p.bedsOut = std::max(0, o.value("bedsOut", 0));
        p.bedsCovered = std::clamp(o.value("bedsCovered", 0), 0, p.bedsOut);
        if (o.contains("kit") && o["kit"].is_object()) {
            for (const auto& [role, list] : o["kit"].items()) {
                std::vector<std::uint32_t> forms;
                if (list.is_array())
                    for (const auto& e : list) {
                        const std::uint32_t f = hexForm(e.is_array() && !e.empty() ? e[0] : e);
                        if (f && !forbiddenForm(f)) forms.push_back(f);
                    }
                if (!forms.empty()) p.kit.emplace_back(role, std::move(forms));
            }
        }
        if (o.contains("interiorBeds") && o["interiorBeds"].is_array()) {
            for (const auto& b : o["interiorBeds"]) {
                if (!b.is_array() || b.size() < 6 || !b[1].is_number() || !b[2].is_number() || !b[3].is_number() ||
                    !b[4].is_number())
                    continue;
                PlaceLore::Bed bed;
                bed.cell = hexForm(b[0]);
                bed.x = b[1].get<double>();
                bed.y = b[2].get<double>();
                bed.z = b[3].get<double>();
                bed.heading = b[4].get<double>();
                bed.form = hexForm(b[5]);
                if (bed.cell) p.interiorBeds.push_back(bed);
            }
        }
        lib.places.emplace(id, std::move(p));
    }
    if (j.contains("groups") && j["groups"].is_object())
        for (const auto& [k, g] : j["groups"].items())
            if (g.is_object() && g.contains("inside") && g["inside"].is_number())
                lib.kindInside[k] = std::clamp(g["inside"].get<double>(), 0.0, 1.0);
    if (j.contains("bounds") && j["bounds"].is_object()) {
        for (const auto& [k, b] : j["bounds"].items()) {
            const std::uint32_t f = hexForm(json(k));
            if (!f || !b.is_array() || b.size() < 6) continue;
            std::array<double, 6> box{};
            bool ok = true;
            for (std::size_t i = 0; i < 6; ++i) {
                if (!b[i].is_number()) ok = false;
                else box[i] = b[i].get<double>();
            }
            if (!ok) continue;
            lib.bounds[f] = box;
            if (b.size() > 6 && b[6].is_string()) lib.names[f] = b[6].get<std::string>();
        }
    }
    out = std::move(lib);
    return true;
}

std::string loreFromTags(const PlaceLore& p) {
    static const std::pair<const char*, const char*> table[] = {
        {"Military", "military"},    {"Encampment", "military"}, {"Hospital", "hospital"},
        {"School", "school"},        {"Ship", "ship"},           {"Waterfront", "harbor"},
        {"Factory", "industry"},     {"Brewery", "industry"},    {"Quarry", "industry"},
        {"SalvageYard", "industry"}, {"Utility", "industry"},    {"Airport", "industry"},
        {"Store", "store"},          {"Warehouse", "store"},     {"Office", "office"},
        {"Telecom", "office"},       {"Skyscraper", "office"},   {"Monument", "office"},
        {"Laboratory", "office"},    {"Vault", "office"},        {"Park", "park"},
        {"Natural", "park"},         {"RuinsTown", "home"},
    };
    for (const auto& [tag, word] : table)
        if (p.isSet(tag)) return word;
    if (p.isType("Settlement") || p.isType("WorkshopSettlement")) return "farm";
    return "";
}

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
    // the game's own tags say what the place was; police stations have none (the name does)
    const std::string named = placeLore(f.placeName, f.siteRole);
    const std::string tagged = f.lore ? loreFromTags(*f.lore) : std::string();
    b.lore = named == "police" || tagged.empty() ? named : tagged;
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
        // only a ship is a wreck (2026-12-04: Hyde Park's wooden decks were called one)
        why(b.lore == "ship" ? "on a wreck's deck: bedrolls along the rail and the deckhouse, off the open deck"
                             : "on a deck: bedrolls along its rail and walls, off the open boards");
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

    // 4. who was here before: what they left the first days
    if (f.lore && !f.lore->encs.empty()) {
        b.before = f.lore->encs.front();
        const bool fresh = f.stage < 1.0;
        if (f.lore->isEnc("Raiders")) {
            why("raiders lived here: their beds and tables are used, their junk cleared");
            if (fresh) b.clearing = 1;
        } else if (f.lore->isEnc("Gunners")) {
            why("Gunners held it: their sandbags and barricades kept");
        } else if (f.lore->isEnc("SuperMutants")) {
            why("super mutants lived here: the camp kept off their butchery, the men clear it first");
            if (fresh) b.clearing = 2;
        } else if (f.lore->isEnc("Ghouls")) {
            why("ghouls were here: the dead are carried out and burnt first");
            if (fresh) b.clearing = 1;
        } else if (f.lore->isEnc("BrotherhoodOfSteel")) {
            why("the Brotherhood held it: their barricades kept");
        } else if (f.lore->isEnc("Robots")) {
            why("robots guarded it: the wrecks dragged aside");
            if (fresh) b.clearing = 1;
        } else if (f.lore->isEnc("Mirelurks") || f.lore->isEnc("Bugs") || f.lore->isEnc("Deathclaw")) {
            why("only creatures lived here: nothing of theirs to use");
        }
    }

    // 5. where the men sleep: where the place's people slept (Bethesda's own beds)
    const bool town = f.friendlyTown || (f.lore && f.lore->isType("WorkshopSettlement"));
    if (town) {
        b.sleepInside = true;
        why("a settlement of ours: the men sleep with the settlers in their barns and porches, "
            "no soldiers' camp in their yard");
    } else if (f.lore && f.lore->interior && f.insideShare >= 0.5) {
        b.sleepInside = true;
        const int all = f.lore->bedsIn + f.lore->bedsOut;
        why(all >= 2 ? "its people slept inside (" + std::to_string(f.lore->bedsIn) + " of " + std::to_string(all) +
                           " beds): the men sleep in there, outside only the watch, the fire and the flag"
                     : std::string("places like it are slept in inside: the men sleep in there, outside only the "
                                   "watch, the fire and the flag"));
    } else if (f.lore && f.lore->bedsOut >= 2 && f.lore->bedsCovered * 5 >= f.lore->bedsOut * 2) {
        b.underCover = true;
        why("its people slept outdoors under a roof (" + std::to_string(f.lore->bedsCovered) + " of " +
            std::to_string(f.lore->bedsOut) + "): beds under cover first");
    }
    if (b.sleepInside) b.tentShare = 0.0;

    // 6. the place's own things
    if (f.lore && !f.lore->kit.empty()) {
        b.ownKit = true;
        why("uses what its people left here (their tables, crates, barriers) before the kit carried in");
    }

    // 7. the Minutemen's own standing: a ragtag militia first, an army once the Castle is ours
    b.standing = f.castleHeld && f.settlements >= 6 ? 2 : (f.castleHeld || f.settlements >= 3) ? 1 : 0;
    why(b.standing == 0   ? "a militia still scraping by: bedrolls and what can be carried"
        : b.standing == 1 ? "the militia organised: more lights, a radio, things kept in order"
                          : "an army with the Castle behind it: kit in order, flags flown");
    if (b.standing == 2 && b.posture == CampPosture::Settled && b.beds == BedLayout::TentLine && f.beds >= 6 &&
        !b.sleepInside) {
        b.companyStreet = true;
        why("a settled base in the open: tents in two rows facing over a lane, as the Army laid its camps");
    }
    return b;
}

}  // namespace dplc

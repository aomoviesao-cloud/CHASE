#pragma once
// How a camp is pitched, decided from the place before a piece is laid: what the place is
// (its lore: a hospital, a police station, a farm, a wreck's deck), what stands round the
// camp's middle (walls, open ground), the war (a front, how long we have held it, how many
// men), then the way Bethesda pitched its own camps there (camp_style.json, measured from
// Fallout4.esm). Every choice carries its reason, so the log reads like the sergeant's
// thinking. The same facts give the same brief.

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace dplc {

struct ConfigReport;  // config.hpp (which includes camp.hpp, which includes this)

// Measured from Bethesda's camps (tools/esm/camp_style.py); the defaults are those numbers.
struct CampStyle {
    // beds against something solid outdoors: off it, head to it (share) or along it, apart
    double wallGap = 10.0, headToWallShare = 0.45, wallSpacing = 231.0;
    // small camps in the open: beds this far from the fire, at this angle to the line to it
    // (90: side on)
    double ringRadius = 253.0, ringLow = 190.0, ringHigh = 271.0, ringAngle = 72.0;
    // beds side by side indoors (wards, barracks)
    double rowSpacing = 195.0;
    // fires: against something solid (share), how far from a wall camp's beds, how often a
    // burning barrel by a wall / in the open
    double fireByWall = 0.83, fireToBeds = 393.0;
    double barrelByWall = 0.71, barrelInOpen = 0.53;
    int samples = 0;  // beds and fires it was learnt from (0: the built-in numbers)
};
bool loadCampStyle(const std::string& jsonText, CampStyle& out, ConfigReport& report);

// What Bethesda says of a place (place_lore.json, tools/esm/place_lore.py): its Location's
// own keywords (LocSet*: what it was; LocEnc*: who lives there; LocType*), where its people
// slept (beds in its interior, outside, outside under a roof) and what they used, by the
// camp's roles (the base forms placed there most).
struct PlaceLore {
    std::vector<std::string> sets, encs, types;
    bool interior = false;  // it has an inside (an interior cell of its own)
    int bedsIn = 0, bedsOut = 0, bedsCovered = 0;
    std::vector<std::pair<std::string, std::vector<std::uint32_t>>> kit;  // role -> forms, most used first
    struct Bed {
        std::uint32_t cell = 0;
        double x = 0.0, y = 0.0, z = 0.0, heading = 0.0;
        std::uint32_t form = 0;
    };
    std::vector<Bed> interiorBeds;
    bool has(const std::vector<std::string>& v, const char* word) const;
    bool isSet(const char* w) const { return has(sets, w); }
    bool isEnc(const char* w) const { return has(encs, w); }
    bool isType(const char* w) const { return has(types, w); }
    const std::vector<std::uint32_t>* kitFor(const std::string& role) const;
};

struct PlaceLoreLibrary {
    std::unordered_map<std::string, PlaceLore> places;
    // share of beds inside for a kind of place ("Factory+Raiders", "Raiders", "none")
    std::unordered_map<std::string, double> kindInside;
    // the kit forms' bounds (x0, y0, z0, x1, y1, z1) and names (dplc_cli; the DLL reads the game's)
    std::unordered_map<std::uint32_t, std::array<double, 6>> bounds;
    std::unordered_map<std::uint32_t, std::string> names;
    const PlaceLore* find(const std::string& siteId) const {
        const auto it = places.find(siteId);
        return it == places.end() ? nullptr : &it->second;
    }
    // where this kind of place's people sleep: the place's own beds when it has some, else
    // its kind's (LocSet + LocEnc), else -1 (unknown)
    double insideShare(const PlaceLore& p) const;
    std::string nameOf(std::uint32_t form) const;
};
bool loadPlaceLore(const std::string& jsonText, PlaceLoreLibrary& out, ConfigReport& report);

enum class CampPosture : std::uint8_t { Bivouac, DugIn, Settled };
// Ring: round the fire (few men, open ground). WallRow: backs to the walls. TentLine: tents in
// a line behind the fire (open ground, more men). Ward: rows of beds like a field hospital.
// Barracks: rows head to the wall like soldiers' quarters.
enum class BedLayout : std::uint8_t { Ring, WallRow, TentLine, Ward, Barracks };
// Middle: the fire is the camp's middle. ByWall: against a wall near the beds. Lee: against a
// wall on the side away from the enemy (no fire seen from their side).
enum class FireSpot : std::uint8_t { Middle, ByWall, Lee };

const char* campPostureName(CampPosture p);
const char* bedLayoutName(BedLayout b);
const char* fireSpotName(FireSpot f);

struct CampFacts {
    std::string placeName;   // the site's name ("Cambridge Police Station")
    std::string siteRole;    // "hospital", "base", "depot", ...
    std::string biome;       // "rural", "highway", "urban", "town"
    std::string faction = "minutemen";
    int men = 0;             // beds + watches
    int beds = 0;
    double stage = 0.0;      // how settled the place is (days held, supplies)
    bool front = false;      // a front is known (an enemy heading)
    bool safeRear = false;
    int wallsNear = 0;       // solid walls within reach of the camp's middle
    bool openAround = true;  // nothing solid close round the middle
    bool deck = false;       // on a deck over the water (a wreck)
    bool entrance = false;   // a building's door is known there
    std::uint64_t seed = 0;
    // What the game says of the place (place_lore.json); none: its name is read instead.
    const PlaceLore* lore = nullptr;
    double insideShare = -1.0;  // where its people slept (PlaceLoreLibrary::insideShare)
    // the Minutemen's own standing: a settlement of ours next to the camp (they sleep with the
    // settlers); the Castle held and how many settlements are ours (a ragtag militia early,
    // an army later)
    bool friendlyTown = false;
    bool castleHeld = false;
    int settlements = 0;
};

struct CampBrief {
    CampPosture posture = CampPosture::Bivouac;
    BedLayout beds = BedLayout::Ring;
    FireSpot fire = FireSpot::Middle;
    bool barrelFire = false;      // a burning barrel, not the cooking fire
    bool headToWall = true;       // WallRow: head to the wall (else along it)
    double bedSpacing = 231.0;    // rows: centre to centre
    double ringRadius = 253.0;
    double ringAngle = 72.0;
    // how many of the asked tents are pitched: none round a travellers' fire, half where the
    // men sleep against walls (the walls and eaves are their shelter), all in a field camp
    double tentShare = 1.0;
    // the men sleep inside, where the place's people slept: outside only the watch's bedroll,
    // the fire and the flag (the beds inside are the place's own, dressed when the player
    // goes in)
    bool sleepInside = false;
    // beds under a roof first (a porch, an overpass) where the place's people slept so
    // outdoors
    bool underCover = false;
    // the place's own things stand in for the kit's (its tables, crates, barriers...)
    bool ownKit = false;
    // more men put to work the first days: clearing what the last people left
    int clearing = 0;
    // the Minutemen's standing: 0 ragtag (bedrolls, barrel fires), 1 organised (cots, a radio,
    // more lights), 2 an army (and a settled base laid out as a company street)
    int standing = 0;
    bool companyStreet = false;
    std::string before;           // who lived here before ("Raiders"), from the game
    std::string lore;             // what the place was, from the game's tags or its name and role
    std::vector<std::string> reasons;
};

// The place's lore from its name and role: "police", "military", "hospital", "church",
// "school", "farm", "industry", "store", "harbor", "ship", "highway", "home", "park",
// "office", "" (nothing to read).
std::string placeLore(const std::string& placeName, const std::string& siteRole);
// The same words from the game's LocSet* tags ("" when none says it).
std::string loreFromTags(const PlaceLore& lore);

CampBrief thinkCamp(const CampFacts& facts, const CampStyle& style);

}  // namespace dplc

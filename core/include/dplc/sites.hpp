#pragma once
// Places of the Commonwealth and what they become in our hands or theirs.
// Every map marker outdoors has a
// role from its kind and lore (data/DPLC/sites.json, tools/esm/sites.py). Who holds a
// site follows the War Map's provinces; a held site develops over time, dynamically
// (safety, supply, upkeep), and is lost when the ground changes hands.

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "dplc/types.hpp"

namespace dplc {

enum class SiteRole : std::uint8_t {
    None,      // a place that stays as it is (graves, ponds, quest and faction places)
    Town,      // settlers move in: recruits and supplies
    Base,      // a Minutemen base: stronger front nearby, battles start steadier
    Hospital,  // a field hospital: wounded come back from battles nearby
    Factory,   // weapon kits for the arsenal
    Foundry,   // the furnaces: more weapon kits and supplies (Saugus Ironworks)
    Depot,     // supplies for the arsenal; counts as home for supply
    Watch,     // a lookout: their numbers and plans known in reach
    Count
};
const char* siteRoleName(SiteRole r);           // "town", "base", ...
SiteRole siteRoleFromName(const std::string& s); // None if unknown
inline bool isCombatSiteRole(SiteRole r) {
    return r == SiteRole::Base || r == SiteRole::Watch;
}

// A piece placed by hand for a site in game (option C: curated layouts), relative
// to the site's position: Fallout4.esm form, offset, heading.
struct SitePiece {
    std::uint32_t form = 0;
    float x = 0.0f, y = 0.0f, rot = 0.0f;
};

struct Site {
    std::string id;
    std::string name;
    Vec2 pos;
    double z = 0.0;
    SiteRole role = SiteRole::None;
    Biome biome = Biome::Rural;
    bool disguised = false;         // hides real native faction under cover until revealed
    // Where it lies is the game's own secret (the Institute): nobody can tell of it, no lookout
    // sees it and walking over it shows nothing; known once he was in it or the Pip-Boy shows it.
    bool secret = false;
    std::string coverName;
    std::string coverFaction;
    int kind = -1;                  // the map marker's type (its Pip-Boy icon), -1 unknown
    std::string marker;             // "Fallout4.esm|0xID" the map marker reference, optional
    std::string native;             // its own people ("raiders", "brotherhood", ...), "" none
    std::vector<Vec2> people;       // where its people stand outdoors (its ground), empty: all inside
    int folkOut = 0, folkIn = 0;    // how many they are, outdoors and inside (Fallout4.esm)
    // Its grounds as the game draws them: the exterior cells (grid x, y; 4096 wide) that
    // carry its own Location, near its marker (tools/esm/site_grounds.py).
    std::vector<std::pair<int, int>> grounds;
    // How far round itself it holds when that is less than Balance::nativeReach (sites.json
    // "reach"; a ship is far smaller than the 2000 round a place); 0: nativeReach.
    double reach = 0.0;
    bool clearedInGame = false;     // runtime, from the game (its Location cleared), not saved
    // Its people seen standing outdoors again since the game called its Location cleared
    // (the game keeps the flag while the outdoor cells respawn: seen 2026-11-21, super
    // mutants in front of the Gwinnett Restaurant while the map said nobody's). Saved v26.
    bool peopleBack = false;
    // None of its people left standing outdoors, looked at twice with the player near every
    // spot where they stood, though the game never called its Location cleared (seen
    // 2026-11-27: Gunners Plaza fallen in a quest, still holding its sector). Saved v37.
    bool peopleGone = false;
    int goneLooks = 0;              // runtime: looks in a row that found none of them
    // People another mod moved in (guest_bases.json): `native` is theirs while they are there,
    // homeNative who lived there before. Runtime, from the game, not saved.
    bool guests = false;
    std::string homeNative;
    bool cleared() const { return !guests && ((clearedInGame && !peopleBack) || peopleGone); }
    bool gone = false;             // runtime: its map marker is off in the game (the ship moved on), not saved
    bool away = false;             // runtime: its leader is at another place of his (LogisticsSim::siteAway)
    bool off() const { return gone || away; }  // holds nothing on the map
    std::string location;         // "Fallout4.esm|0xID" LCTN, optional
    std::string skipWith;           // left out while this plugin is loaded (as zones)
    std::string needs;              // only while this plugin is loaded (a DLC's place)
    // Its leaders: Fallout4.esm references of the location ref type Boss in its Location
    // (tools/esm/site_bosses.py); an agent who finds a sector's leader marks one.
    std::vector<std::uint32_t> boss;
    std::vector<SitePiece> pieces;  // curated layout; empty = laid out by the game layer
    // runtime (saved v20)
    bool skipped = false;
    std::string owner;              // "" nobody, "us", or an enemy faction
    double stage = 0.0;             // 0..Balance::siteMaxStage
    GameHours since = 0.0;          // when the current owner got it
};

// A creature standing where no place of its kind is near (wild.json): it holds the
// ground round it all the same (Balance::peopleReach), as wild ground.
struct WildPoint {
    Vec2 pos;
    std::string side;  // "mirelurks", "ghouls", "deathclaws"
};

// A place where another mod's people settle during its story (data/DPLC/guest_bases.json from
// tools/esm/guest_bases.py): theirs while one of its enable markers is on.
struct GuestBase {
    std::string site;
    std::string people;                 // "cpd"
    std::string plugin;                 // the markers' plugin
    std::vector<std::uint32_t> enable;  // enable markers (references in that plugin)
    bool active = false;                // runtime, from the game (not saved)
};

// A camp another mod gives the Minutemen (You and What Army 2's waystations,
// data/DPLC/footholds.json from tools/esm/yawa2_camps.py): ours while the game has its
// enable marker on, as the player rebuilds the Minutemen.
struct Foothold {
    std::string id;
    std::string name;
    Vec2 pos;
    std::string plugin;         // "YouAndWhatArmy2.esm"
    std::uint32_t enable = 0;   // its enable marker (a reference in that plugin)
    bool opposite = false;      // on while the marker is off
    bool active = false;        // runtime, from the game (not saved)
    bool cut = false;
    bool defendedElsewhere = false;
    std::string occupier;
    double guards = 0.0;
    bool ours() const { return active && occupier.empty(); }
    bool lost() const { return active && !occupier.empty(); }
    double reach(double full) const { return cut ? full * 0.5 : full; }

};

}  // namespace dplc

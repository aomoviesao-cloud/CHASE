#pragma once
// Every tunable number lives here. Loaded from Data/DPLC/balance.json and adjustable
// through MCM, so balancing never needs a recompile.

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "dplc/types.hpp"

namespace dplc {

struct CarrierSpec {
    double capacity = 250.0;   // carry weight
    double speedMult = 1.0;    // multiplies road speed
    double armor = 1.0;        // added to escort defense
};

// What a faction's post does to a convoy of ours that comes to it (balance.json doctrine
// "post": "onConvoyCalm" / "onConvoyTight"). None: today's way, the post only makes the road
// round it dangerous. Toll: it takes a share of the cargo and lets it pass (strong escorts pass
// unpaid). Rob: it stops the convoy and fights for the cargo (an ambush at the post).
// Search: it goes through the cargo and takes the weapons (tollShare of each weapon stack: the
// Brotherhood takes tech off the road), then lets it pass.
enum class PostAct : std::uint8_t { None, Toll, Rob, Search };

// How a hostile faction fights for its sectors (balance.json "doctrine").
struct Doctrine {
    std::string faction;
    double residual = 0.3;      // threat left in a sector it lost (scattered / stragglers)
    double retreatShare = 0.0;  // strength that regroups in its nearest sector (organized)
    double routResidual = 0.3;  // threat left for strayDays after a decisive defeat
    double attackPerDay = 0.15; // counterattacks per day on a frontline sector
    double attackMult = 1.0;    // x zone strength x attackPerStrength
    double learning = 0.5;      // how fast it learns our plans and roads (0..1)
    // Checkpoints of its own: at most postsCalm while
    // quiet, postsTight when the war is tight for it; postScuttle = the chance it
    // blows a post up as it loses it. 0 posts = it builds none.
    double postsCalm = 0.0;
    double postsTight = 0.0;
    double postScuttle = 0.0;
    // Creatures. infestation (1):
    // not an army: no counterattacks, settlement attacks or posts, the cargo of a
    // convoy it beats stays on the road; a sector we took creeps back at driftPerDay
    // (of strength) unless a post of ours stands in it. nightMult: ambushes at night.
    // growthPerDay: nests multiply (an untaken sector grows). glowingChance: an ambush
    // brings a Glowing One. burnShare: cargo burnt in a raid (the Forged). roaming (1):
    // no home, the sector wanders the roads (deathclaws).
    double infestation = 0.0;
    double driftPerDay = 0.0;
    double nightMult = 1.0;
    double growthPerDay = 0.0;
    double glowingChance = 0.0;
    double burnShare = 0.0;
    double roaming = 0.0;
    // Beasts (feral ghouls, mirelurks, deathclaws, critters): an infestation or a roaming pack.
    // They hold no posts, whatever balance.json gives them (2026-12-06: "ghouls or anything not
    // intelligent cannot set up a post, it is against the lore").
    bool beasts() const { return infestation > 0.0 || roaming > 0.0; }
    // Taking its sector pays: weapon kits and supplies
    // for the arsenal, and captives freed who join the reserve.
    double salvageWeapons = 0.0;
    double salvageSupplies = 0.0;
    double captives = 0.0;
    // Its plans when it attacks us, weights by
    // EnemyPlan: assault, flank, swarm, siege, infiltrate. All 0 = assault only.
    std::array<double, 5> planWeights{1.0, 0.0, 0.0, 0.0, 0.0};
    // See war3.cpp. relief: chance per hour that one of
    // its other sectors sends help to a battle we drag on (0 = never). feint: share
    // of its attacks on us that are feints covering a real attack elsewhere.
    double relief = 0.0;
    double feint = 0.0;
    // How its relief comes: x the march speed and x the share of men sent (the
    // Brotherhood by vertibird: fast and few; the Institute's synths by relay: at once and
    // fewer still, reliefTeleport).
    double reliefSpeedMult = 1.0;
    double reliefShareMult = 1.0;
    bool reliefTeleport = false;
    // It keeps agents among our settlers (Gunners buy word, the Institute replaces
    // people): their spies leak our plans to it.
    bool spies = false;
    // It watches from the air (the Brotherhood's vertibirds and recon squads): no spies
    // among us, but our attacks on it may be seen coming (Balance::aerialReconChance).
    bool aerialRecon = false;
    // It keeps stores an agent can burn (Gunners, the Brotherhood).
    bool stores = false;
    // Our agents can pass for one of its people (humans: raiders, Gunners, ...). Super
    // mutants eat people, synths and creatures are no one to pass for: no agent goes there.
    bool passable = false;
    // Encirclement (war5.cpp). encircles (1): an organized army that can cut our sectors
    // off (raiders, super mutants and creatures cannot: their ground only makes roads
    // dangerous). Cut off themselves: cutLoss x Balance::encircleLossPerDay a day;
    // cutSurrender (1): they may give up; cutBreakout: 0 half get through to their
    // nearest sector, 1 the camp scatters (left empty: no man's land), 2 they attack the
    // nearest of our posts holding the ring.
    double encircles = 0.0;
    double cutLoss = 1.0;
    double cutSurrender = 0.0;
    int cutBreakout = 1;
    // One of their fighters against one Minuteman (battles in rounds and forecasts): a
    // super mutant hits harder and takes more killing than a raider.
    double unitPower = 1.0;
    // Nerve & captivity rules: mindless/mechanical/zealot enemies never rout; Gunners
    // and zealots/creatures never surrender; Gunners take no prisoners.
    bool noRout = false;
    bool noSurrender = false;
    bool noPrisoners = false;
    // How it defends when we attack (DefensePlan weights: Stand, Hold, Ambush, FallBack,
    // Sally, Scatter; Ambush only when it knew we were coming), and how far it sends relief
    // (x Balance::reliefRange: a radio net, vertibirds, the relay).
    std::array<double, 6> defense{1.0, 0.0, 0.0, 0.0, 0.0, 0.0};
    double reliefRangeMult = 1.0;
    // Its posts by its lore (doctrine "post" block, 2026-12-04; postsCalm / postsTight /
    // postScuttle may sit in it as "calm", "tight", "scuttle"): what a post does to our convoys
    // while the war with it is calm and while it is tight (Balance::warTightDays after we hurt
    // it), the share of each cargo stack a toll takes, and from what escort strength (x the
    // post's own defense) a toll post lets a convoy through unpaid. postLook: its look kit for
    // the 3D set (style.json "factions"), "" the common one. (Kept last: the built-in table
    // below fills the fields in order.)
    PostAct postCalm = PostAct::None;
    PostAct postTight = PostAct::None;
    double tollShare = 0.1;
    double backDownAt = 1.5;
    std::string postLook;
    // x Balance::enemyPostDecayPerDay when its post is cut off from its sector: a raiders'
    // post nobody feeds rots fast and its men drift off (postRot 2).
    double postRot = 1.0;
};

// What a checkpoint costs and gives, by the danger of its site.
// Materials are Fallout4.esm forms: the component taken from a workbench
// and the scrap item the construction convoy carries (raided convoys lose it).
struct TierMaterial {
    std::uint32_t component = 0;  // CMPO
    std::uint32_t scrap = 0;      // MISC
    std::uint32_t count = 0;
};
// One vanilla object of a checkpoint's 3D set, placed by the game layer when the
// player comes near: x across the road (right +), y along it (ahead +), rot added to
// the road's heading, all relative to the site; z lifts it above the ground found
// there (negative sinks it); form = a Fallout4.esm base object.
struct SetPiece {
    std::uint32_t form = 0;
    double x = 0.0, y = 0.0, rot = 0.0, z = 0.0;
    std::vector<std::uint32_t> variants;  // more forms that may stand in this slot
    // The form standing in this slot at a site: picked from form + variants by the
    // site's id, so every post looks a little different but always the same.
    std::uint32_t formAt(std::string_view site, std::size_t slot) const {
        if (variants.empty()) return form;
        std::uint32_t h = 2166136261u;  // FNV-1a
        for (char c : site) h = (h ^ static_cast<unsigned char>(c)) * 16777619u;
        h = (h ^ static_cast<std::uint32_t>(slot)) * 16777619u;
        h ^= h >> 13;
        const std::size_t pick = h % (variants.size() + 1);
        return pick == 0 ? form : variants[pick - 1];
    }
};
struct CheckpointTier {
    std::string name;
    int minDanger = 0;        // the site's Threat Index from which this tier is built
    int troops = 2;
    double strength = 1.0;    // x checkpointCover and checkpointDefense (up to 2)
    std::vector<TierMaterial> materials;
    std::vector<SetPiece> built;     // the finished post
    std::vector<SetPiece> building;  // while it goes up (with the convoy's Brahmin)
};

struct Balance {
    // World units per game hour on each road kind (index = RoadKind).
    std::array<double, 4> roadSpeed{15000.0, 13500.0, 12000.0, 9000.0};

    // Fraction of each cargo stack lost per game hour on an edge, by threat 0..5.
    std::array<double, kThreatLevels> attritionPerHour{0.0, 0.002, 0.01, 0.03, 0.06, 0.12};

    // Ambush rate per game hour of exposure, by threat 0..5.
    std::array<double, kThreatLevels> ambushPerHour{0.0, 0.01, 0.04, 0.10, 0.20, 0.35};

    // Combat abstraction for Phase 1.
    double attackPerStrength = 10.0;  // enemy power per point of zone strength
    double baseHoldHours = 1.0;       // how long an evenly matched caravan holds out
    double minHoldHours = 0.5;
    double maxHoldHours = 12.0;
    double cargoLossOnWin = 0.10;     // fraction lost even when the ambush is repelled

    // SOS hold once the game layer knows how far the player is (see sosHoldHours):
    // time for the player to get there (running, or fast travel) x margin x
    // (1 + win chance).
    double sosRunSpeed = 373.0;         // world units per real second (Player_Default_MT run)
    double sosWalkSpeed = 92.6;         // fast travel passes time as walking (Player_Default_MT walk)
    double sosPathFactor = 1.4;         // roads, hills and detours vs a straight line
    double sosHoldMargin = 1.1;         // slack on top of the bare travel time
    double sosUnknownTravelHours = 2.0; // player in another worldspace (e.g. indoors)

    // Route planning: cost multiplier per point of threat (0 = ignore danger).
    double riskAversion = 0.6;

    // Checkpoints.
    double checkpointRange = 8192.0;  // world units (about two cells)
    double checkpointCover = 2.0;     // threat points removed at full strength

    // Automatic checkpoints: C.H.A.S.E. builds at most
    // autoCheckpointMax, one per autoCheckpointCooldownHours, on unheld chokepoints with
    // a road at autoCheckpointMinThreat or more, never leaving fewer than
    // autoCheckpointReserve soldiers in the pool; one whose roads have been quiet (no
    // threat before cover) for autoCheckpointQuietDays is stood down.
    int autoCheckpointMax = 3;
    int autoCheckpointMinThreat = 2;
    double autoCheckpointReserve = 10.0;
    double autoCheckpointCooldownHours = 24.0;
    // No nearby workbench could pay: tried again after this long (each try reads the
    // workbenches' stores, seen 2026-11-21: up to 8 s a try, once a game hour).
    double autoCheckpointRetryHours = 6.0;
    double autoCheckpointQuietDays = 7.0;
    // Chosen and automatic checkpoints go up by convoy from the paying settlement (it
    // can be ambushed), then take this long to build.
    double checkpointBuildHours = 6.0;
    // 3D sets are in balance.json ("built", "building"); the built-in tiers have none.
    std::vector<CheckpointTier> checkpointTiers{
        {"Small post", 0, 2, 1.0, {{0x1FAC2, 0x731A3, 15}, {0x1FABD, 0x731A4, 10}, {0x5A0C4, 0x106D99, 10}}, {}, {}},
        {"Fortified post", 3, 3, 1.5,
         {{0x1FAC2, 0x731A3, 25}, {0x1FABD, 0x731A4, 20}, {0x5A0C4, 0x106D99, 20}, {0x1223C7, 0xAEC5F, 5}}, {}, {}},
        {"Bunker", 5, 4, 2.0,
         {{0x1FAC2, 0x731A3, 30}, {0x1FABD, 0x731A4, 35}, {0x5A0C4, 0x106D99, 40}, {0x1223C7, 0xAEC5F, 10},
          {0x1FA9B, 0x6907B, 3}}, {}, {}},
    };
    // The 3D set appears when the player is this close (world units) and is deleted
    // beyond checkpointDespawnRange; the soldiers standing there are this NPC.
    double checkpointSpawnRange = 6000.0;
    double checkpointDespawnRange = 9000.0;
    std::uint32_t checkpointSoldier = 0x1BF0C4;  // LvlMinuteman_Auto
    // Layouts are drawn for a road this wide on each side of its centre line (the set
    // is stretched to the real asphalt); soldiers stand at the first spots (x, y like
    // the pieces), the Brahmin at checkpointBrahminSpot while building.
    // An enemy faction's posts: its soldiers, and pieces swapped for its own look
    // (to = 0: left out, e.g. the Minutemen flag).
    struct FactionSet {
        std::string faction;
        std::uint32_t soldier = 0;
        std::vector<std::pair<std::uint32_t, std::uint32_t>> swaps;
        // Its own things laid round its post by its lore (2026-12-05): super mutants' meat
        // bags, the Brotherhood's searchlights, a nest's broken eggs. Fallout4.esm statics.
        std::vector<std::uint32_t> dressing;
        // A nest, not a post (creatures): no barricades, only the dressing and its creatures.
        bool nest = false;
    };
    std::vector<FactionSet> checkpointFactions{
        {"gunners", 0x22B62F, {{0x16BD74, 0}, {0x21C948, 0x21C962}}},  // LvlGunnerNoLegendary; Gunner barriers
    };
    const FactionSet* checkpointFaction(const std::string& faction) const {
        for (const auto& f : checkpointFactions)
            if (f.faction.size() == faction.size() &&
                std::equal(f.faction.begin(), f.faction.end(), faction.begin(), [](char a, char b) {
                    return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
                }))
                return &f;
        return nullptr;
    }
    // Camps laid out on the spot (camp.hpp): what each side pitches, by role ("flag",
    // "fire", "tent", "bed", "crate", "watch", "barrier", "work"), the form and how far it
    // may lean with the ground (0: stands level). The first kit is used for a side with none.
    struct CampKitEntry {
        std::string role;
        std::uint32_t form = 0;
        double maxTilt = 0.0;
        std::string tag;  // a flavour used only when the camp's brief asks ("barrel")
    };
    struct CampKit {
        std::string faction;
        std::vector<CampKitEntry> items;
    };
    std::vector<CampKit> campKits{
        {"minutemen",
         {{"flag", 0x16BD74, 0.0},     // FlagpoleMinutemen01
          {"wallflag", 0x16BD71, 0.0}, // FlagMinutemenWall01
          {"fire", 0x10C3B6, 0.0},     // WorkbenchCookingFire
          {"fire", 0x1865B9, 0.0},     // WorkbenchCookingStove
          {"fire", 0xC79B4, 0.0},      // WorkbenchCookingGroundPot
          {"fire", 0x48281, 0.0, "barrel"},  // MetalBarrel01Fire02_Static (hard ground, by a wall)
          {"tent", 0x64130, 0.0},      // Tent_Forest01
          {"bed", 0xD75BC, 8.0},       // NpcBedSleepingBagSleep01
          {"crate", 0x211F5, 5.0},     // WoodCrate01
          {"crate", 0x211F6, 5.0},     // WoodCrate02
          {"crate", 0x211F7, 5.0},     // WoodCrate03
          {"crate", 0x18C1D8, 5.0},    // FootLocker01_Static
          {"crate", 0x211F4, 5.0},     // WoodBarrel01
          {"crate", 0x18CD4, 5.0},     // MetalBarrelStatic01
          {"table", 0x1820C, 3.0},     // MetalTable01
          {"table", 0xBD53C, 3.0},     // OfficeDesk01
          {"seat", 0x1F93B, 5.0},      // NpcStoolFederalistSit01
          {"light", 0x8E7C5, 3.0},     // OilLampOn
          {"light", 0x15A0A7, 3.0},    // OilLampOnHandleUp
          {"light", 0x1D2C7, 3.0},     // Lantern01
          {"dressing", 0x60CB4, 3.0},  // AmmoBox
          {"dressing", 0x106F6D, 3.0}, // RadioMicrophoneTable01
          {"dressing", 0x1D2C7, 3.0},  // Lantern01
          {"watch", 0x1A90C4, 5.0},    // WorkshopGuardPostFurniture
          {"barrier", 0x72A0C, 12.0},  // SandbagWallNoSkirt01
          {"barrier", 0x2FC43, 12.0},  // SandbagPileSmall01
          {"barrier", 0x21C948, 10.0}, // BOSBarricadeBase01Military (U.S. Army olive)
          {"work", 0xD96C7, 5.0},      // NPCStandHammerHorizontal
          {"work", 0x366B6, 5.0},      // NPCPushBroomSweep
          {"work", 0xD96C1, 5.0},      // NPCKneelHammerVertical
          {"work", 0xD96C9, 5.0}}},    // NPCStandHammerVertical
        {"gunners",                    // and any side with no kit of its own: no Minutemen flag
         {{"fire", 0xC79B4, 0.0},      // WorkbenchCookingGroundPot
          {"fire", 0x48281, 0.0, "barrel"},
          {"tent", 0x64130, 0.0},      // Tent_Forest01
          {"bed", 0xD75BC, 8.0},
          {"crate", 0x211F5, 5.0},
          {"crate", 0x4424D, 5.0},     // WoodCrate_Empty
          {"crate", 0x18C1D8, 5.0},    // FootLocker01_Static
          {"table", 0xBD53C, 3.0},     // OfficeDesk01
          {"seat", 0x1F93B, 5.0},      // NpcStoolFederalistSit01
          {"light", 0x8E7C5, 3.0},     // OilLampOn
          {"dressing", 0x60CB4, 3.0},
          {"dressing", 0x106F6D, 3.0},
          {"watch", 0x1A90C4, 5.0},
          {"barrier", 0x72A0C, 12.0},
          {"barrier", 0x2FC43, 12.0}}},
        {"brotherhood",
         {{"flag", 0x17FE26, 0.0},     // FlagpoleBOS01
          {"wallflag", 0x17FE2C, 0.0}, // FlagBOSWall01
          {"fire", 0xC79B4, 0.0},
          {"tent", 0x64130, 0.0},
          {"bed", 0xD75BC, 8.0},
          {"crate", 0x1939CA, 5.0},
          {"crate", 0x18C1D8, 5.0},
          {"table", 0x1820C, 3.0},
          {"seat", 0x1F93B, 5.0},
          {"light", 0x8E7C5, 3.0},
          {"dressing", 0x60CB4, 3.0},
          {"dressing", 0x106F6D, 3.0},
          {"watch", 0x1A90C4, 5.0},
          {"barrier", 0x72A0C, 12.0}}},
        {"raiders",
         {{"flag", 0x1EDF02, 0.0},
          {"wallflag", 0x1EDEF8, 0.0},
          {"fire", 0xC79B4, 0.0},
          {"fire", 0x48281, 0.0, "barrel"},
          {"tent", 0x2039EC, 0.0},
          {"bed", 0xD75BC, 8.0},
          {"crate", 0x4424D, 5.0},
          {"seat", 0x1F93B, 5.0},
          {"light", 0x8E7C5, 3.0},
          {"dressing", 0x38C1E, 3.0},
          {"watch", 0x1A90C4, 5.0},
          {"barrier", 0x72A0C, 12.0},
          {"barrier", 0x2FC43, 12.0},
          {"decor", 0x1EDEF2, 10.0},
          {"decor", 0x1EDF02, 10.0}}},
        {"supermutants",
         {{"flag", 0x2039E4, 0.0},
          {"fire", 0xC79B4, 0.0},
          {"bed", 0xD75BC, 8.0},
          {"crate", 0x4424D, 5.0},
          {"watch", 0x1A90C4, 5.0},
          {"barrier", 0x72A0C, 12.0},
          {"barrier", 0x2FC43, 12.0},
          {"decor", 0x2039E4, 10.0}}},
        {"institute",
         {{"flag", 0x1824DE, 0.0},
          {"wallflag", 0x1824E1, 0.0},
          {"fire", 0xC79B4, 0.0},
          {"tent", 0x64130, 0.0},
          {"bed", 0xD75BC, 8.0},
          {"crate", 0x1E7820, 5.0},
          {"crate", 0x18C1D8, 5.0},
          {"table", 0x1820C, 3.0},
          {"seat", 0x1F93B, 5.0},
          {"light", 0x8E7C5, 3.0},
          {"dressing", 0x1E7820, 3.0},
          {"dressing", 0x106F6D, 3.0},
          {"watch", 0x1A90C4, 5.0},
          {"barrier", 0x72A0C, 12.0}}},
    };
    const CampKit* campKit(const std::string& faction) const {
        for (const auto& k : campKits)
            if (k.faction == faction) return &k;
        return campKits.empty() ? nullptr : &campKits.front();
    }
    // An enemy side's kit: its own, else the Gunners' (never the Minutemen's flag).
    const CampKit* enemyCampKit(const std::string& faction) const {
        for (const auto& k : campKits)
            if (k.faction == faction) return &k;
        for (const auto& k : campKits)
            if (k.faction == "gunners") return &k;
        return nullptr;
    }
    // A checkpoint tier's pieces by role (camp.hpp: "block" across the road, "barrier"
    // walls round a watch post, "watch", "flag", "fire", "tent", "bed", "crate", "light",
    // "seat", "decor", "work"); balance.json "postRoles" adds or replaces entries.
    std::vector<std::pair<std::uint32_t, std::string>> postRoles{
        {0x1E02, "block"},   {0x1E03, "block"},   {0x1E04, "block"},   {0x1E07, "block"},   {0x1E08, "block"},  // JerseyBarricade
        {0x21C948, "block"}, {0x21C94B, "block"}, {0x21C94E, "block"}, {0x21C951, "block"}, {0x21C954, "block"}, // Military barricades
        {0x21C962, "block"}, {0xE0F8C, "block"},                                                                // Gunners / BoS barricades
        {0x1A4CD7, "block"}, {0x226CB, "block"},  {0x726CF, "block"},  {0x726D0, "block"},  // police, construction, barricades
        {0x5BA45, "block"},                                                                 // bollard
        {0x72A0C, "barrier"}, {0x2FC43, "barrier"}, {0x32B2D, "barrier"}, {0x117D37, "barrier"},
        {0x5E0D9, "barrier"}, {0x1DFB, "barrier"},  {0x1DFC, "barrier"},                    // sandbags, shack walls, fences, blocks
        {0x192E0, "watch"},  {0x1A90C4, "watch"}, {0x5DD9B, "watch"},                       // guard tower, guard post, standing post
        {0x16BD74, "flag"},  {0x17FE26, "flag"},  {0x1824DE, "flag"},  {0xF15C4, "flag"},   // flagpoles
        {0x16BD71, "wallflag"}, {0x17FE2C, "wallflag"}, {0x1824E1, "wallflag"},             // flags hung on a wall
        {0x10C3B6, "fire"},  {0xC79B4, "fire"},   {0x1865B9, "fire"},                       // cooking fire, pot, stove
        {0xD75BC, "bed"},
        {0x64130, "tent"},   {0x2039EC, "tent"},
        {0x211F5, "crate"},  {0x211F6, "crate"},  {0x211F7, "crate"},  {0x4424D, "crate"},  // wood crates
        {0xC3885, "crate"},  {0x211F4, "crate"},  {0x18CD4, "crate"},  {0x18CD9, "crate"},  // pallet, barrels
        {0x1939CA, "crate"}, {0x1E7820, "crate"}, {0xC3884, "crate"},
        {0x1D8F6, "crate"},  {0x6907B, "crate"},  {0x731A3, "crate"},  {0x731A4, "crate"},
        {0xAEC5F, "crate"},  {0x106D99, "crate"}, {0x18C1D8, "crate"}, {0x175500, "crate"}, // supplies, footlockers
        {0x211ED, "light"},  {0x8E7C5, "light"},  {0x15A0A7, "light"}, {0xB3919, "light"}, {0xC5371, "light"},
        {0x1820C, "table"},  {0xBD53C, "table"},  {0x19B595, "table"}, {0x19B605, "table"}, // tables, desk, debris tables
        {0x1F93B, "seat"},   {0x32575, "seat"},                                             // NpcStoolFederalistSit01, sitting marker
        {0x60CB4, "dressing"}, {0x38C1E, "dressing"}, {0x106F6D, "dressing"}, {0x1D2C7, "dressing"}, // ammo boxes, radio, lantern
        {0x366B6, "work"},   {0xD96C1, "work"},   {0xD96C7, "work"},   {0xD96C9, "work"},
        {0x18AF95, "decor"}, {0x10FCB2, "decor"}, {0x6462B, "decor"},                       // civilian stalls (Safe Rear)
        {0x1EDEF8, "decor"}, {0x1EDF02, "decor"}, {0x2039E4, "decor"}, {0x24843, "decor"},  // raider props, spikes, traffic cone
    };
    double campReach = 1500.0;     // how far from the sector's point a camp may stand
    double campMenPerTent = 2.0;   // bedrolls under a tent; the rest in the open
    double campMenPerWatch = 5.0;  // one watch post for this many men (at least one)
    int campMaxWatches = 3;
    int campMaxTents = 3;
    int campMaxBeds = 8;
    int campMaxCrates = 3;
    // A piece leaning with the ground: game angle X = this x its pitch (front up), Y = this x
    // its roll (right side up).
    double pieceTiltSignX = -1.0;
    double pieceTiltSignY = 1.0;
    double checkpointLayoutHalfWidth = 376.0;  // a rural road
    std::vector<Vec2> checkpointGuardSpots{{520.0, -80.0}, {520.0, 80.0}, {-520.0, 0.0}, {300.0, 540.0}};
    Vec2 checkpointBrahminSpot{720.0, 420.0};
    struct BiomeCheckpointKit {
        double halfWidth = 376.0;
        std::vector<Vec2> guardSpots;
        Vec2 brahminSpot{720.0, 420.0};
        std::vector<CheckpointTier> tiers;
    };
    std::map<std::string, BiomeCheckpointKit> checkpointBiomes;
    const BiomeCheckpointKit* biomeKit(std::string_view biome) const {
        for (const auto& [k, v] : checkpointBiomes) {
            if (k.size() == biome.size() &&
                std::equal(k.begin(), k.end(), biome.begin(), [](char a, char b) {
                    return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
                }))
                return &v;
        }
        return nullptr;
    }
    const CheckpointTier* tierForBiome(std::string_view biome, std::size_t tier) const {
        if (const auto* kit = biomeKit(biome); kit && tier < kit->tiers.size()) return &kit->tiers[tier];
        if (tier < checkpointTiers.size()) return &checkpointTiers[tier];
        return nullptr;
    }
    // A checkpoint's tier, from its strength (posts keep no tier of their own).
    std::size_t tierOfStrength(double strength) const {
        std::size_t best = 0;
        for (std::size_t i = 1; i < checkpointTiers.size(); ++i)
            if (std::abs(checkpointTiers[i].strength - strength) < std::abs(checkpointTiers[best].strength - strength))
                best = i;
        return best;
    }
    // The tier for a site of this danger (the last whose minDanger it reaches).
    std::size_t checkpointTier(int danger) const {
        std::size_t t = 0;
        for (std::size_t i = 0; i < checkpointTiers.size(); ++i)
            if (danger >= checkpointTiers[i].minDanger) t = i;
        return t;
    }

    // Loot ledger: raided cargo the lair still holds expires after this many days.
    double lootExpiryDays = 14.0;

    // ----- Phase 2 war layer -----
    // A player sector is on the frontline when its edge is this close to an enemy one.
    double frontlineGap = 8000.0;
    double rearAttackFactor = 0.2;   // counterattack rate and power in the rear area
    double zoneHoldHours = 6.0;      // from "attack coming" to the fight
    // Nobody of ours saw them set out (no manned post near their road or near the target,
    // no foothold or lookout on their sector, no scouting on it): the word comes only this
    // long before they arrive.
    double unseenWarningHours = 0.5;
    double strayDays = 3.0;          // stragglers on the roads after a rout
    double maxZoneModifier = 2.0;    // cap for sectors swollen by retreating troops
    double troopPower = 3.0;         // defense per garrison soldier
    // Fighting inside their place (the yard taken, the rest hold the rooms): no guns,
    // and they fight as 1 + this as many.
    double insideDefenseEdge = 0.5;
    // The player inside their place: more of theirs than the game's own people there
    // come as extras, at most this many; the last of them (this share of those inside when
    // the player first went in) give up once none of theirs stands where the player is;
    // the hourly inside rounds wait this long after the last word from inside.
    int insideExtrasMax = 6;
    double insideGiveUpShare = 0.2;
    double insideHoldHours = 1.0;
    // Our men who follow the player inside (the rest hold the yard).
    int insideSquadMax = 5;
    double checkpointDefense = 15.0; // defense of a full-strength checkpoint in the sector
    double garrisonLossOnWin = 0.2;  // share of the garrison lost holding an even fight
    double garrisonSurviveOnLoss = 0.3; // share that escapes when the sector falls
    // An attack that reaches the place where the player is waits for him (sim.hpp
    // playerAtZone): at most awaitPlayerTicks script ticks (5 s each) while he is there and
    // does not come out to fight; a settlement counts as his place within awaitPlayerReach.
    int awaitPlayerTicks = 24;
    double awaitPlayerReach = 2500.0;
    // While the game's sleep / wait menu is open the war moves on with the clock, and an
    // attack that reaches the place where the player is closes the menu (wakes him). Off:
    // the attack still waits for him, and he finds it when he gets up.
    bool wakeFromSleep = true;
    // An army on the march loses men to snipers and stragglers in hostile land:
    // attritionPerHour (by threat) x marchAttrition, as a share of its soldiers.
    double marchAttrition = 1.0;
    double manpowerPerSettlementDay = 0.5; // recruits per settlement per day (x bonus)
    double manpowerCap = 200.0;
    // The reserve
    // can hold manpowerPerSettlementCap per recruiting settlement, never less than
    // manpowerCap. The war grows on both sides: enemy forces are multiplied by
    // 1 + enemyGrowth x (our army above manpowerCap) / manpowerCap, at most enemyGrowthMax.
    double manpowerPerSettlementCap = 40.0;
    // The arsenal (the war costs things). Weapon kits:
    // soldiers beyond the kits fight at unarmedPower; the fallen lose kitLoss of
    // theirs. Supplies (ammo, food, medicine): each soldier in a battle uses
    // supplyPerSoldierHour; without them the battle fights at outOfSupply. Fed by
    // cargo delivered to the arsenal (artilleryNode): a weapon = a kit, ammoPerSupply
    // rounds = 1 supply, an aid item = aidSupply.
    double armoryStartWeapons = 60.0;
    double armoryStartSupplies = 300.0;
    double unarmedPower = 0.4;
    double kitLoss = 0.6;
    double supplyPerSoldierHour = 0.05;
    double ammoPerSupply = 20.0;
    double aidSupply = 2.0;
    // Notable soldiers: one named soldier per
    // rosterPer of our army (rosterMin..rosterMax), names drawn from names.json;
    // xp to reach Corporal, Sergeant, Lieutenant, Captain.
    double rosterPer = 10.0;
    int rosterMin = 5;
    int rosterMax = 60;
    std::array<double, 4> rankXp{3.0, 7.0, 12.0, 18.0};
    std::vector<std::string> firstNames;   // men's and women's
    std::vector<std::string> lastNames;
    std::vector<std::string> femaleNames;  // the women's first names (names.json "female")
    // A soldier's name ("Rosa Delgado") is a woman's: its first word is a woman's name.
    bool nameIsFemale(const std::string& fullName) const {
        const std::string first = fullName.substr(0, fullName.find(' '));
        for (const auto& n : femaleNames)
            if (n == first) return true;
        return false;
    }
    // A disguised agent's body: the faction's own NPCs whose sex and face are their own (their
    // outfit, weapons and stats come from the faction's template), so a woman's name gets a
    // woman at once and the same agent always the same face. Fallout4.esm encGunnerFaceF01-F04
    // and encGunnerFaceM01-M09; balance.json "agentFaces" replaces or adds factions.
    struct AgentFaceSet {
        std::string faction;
        std::vector<std::uint32_t> female;
        std::vector<std::uint32_t> male;
    };
    std::vector<AgentFaceSet> agentFaces{
        {"gunners",
         {0x0FD3AC, 0x1BCEA4, 0x1EA898, 0x1EA899},
         {0x0FD3AD, 0x0FD3AE, 0x1BCEA2, 0x1BCEA3, 0x1EA893, 0x1EA894, 0x1EA895, 0x1EA896, 0x1EA897}}};
    // The face for this agent among the faction's (0: none, spawn from its levelled list):
    // picked by the agent's name, so it never changes between visits.
    std::uint32_t agentFaceFor(const std::string& faction, const std::string& agentName) const {
        const bool female = nameIsFemale(agentName);
        for (const auto& set : agentFaces) {
            if (set.faction != faction) continue;
            const auto& list = female ? set.female : set.male;
            if (list.empty()) return 0;
            std::uint64_t h = 1469598103934665603ull;
            for (const char c : agentName) h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ull;
            return list[static_cast<std::size_t>(h % list.size())];
        }
        return 0;
    }
    // Agents: a mission takes spyHours; base success by mission (Recon, Sabotage, Agitate,
    // (unused: was Disinform), FindLeader, CounterIntel) + spyPerRank per rank; intel lasts
    // intelDays. Agents work from spyHome (a settlement of ours): none without it.
    double spyHours = 24.0;
    std::array<double, 6> spyBase{0.75, 0.5, 0.6, 0.0, 0.5, 0.6};
    double spyPerRank = 0.08;
    double intelDays = 3.0;
    double knowledgeReportRange = 26000.0;
    int knowledgeReportCount = 2;
    int knowledgeStarterCount = 2;
    double knowledgeStarterRange = 65536.0;
    double knowledgeGrid = 8192.0;
    double knowledgeLookoutHours = 1.0;
    double knowledgeWalkStep = 96.0;
    double knowledgeFollowReach = 1800.0;
    double knowledgeHearingRange = 2400.0;
    int knowledgeCatchupPerTick = 8;
    double knowledgeProbeSeconds = 0.25;
    std::string spyHome = "castle";
    // A faction that watches from the air (Doctrine::aerialRecon) sees our attack on it
    // coming this often, and finds our weakest place for a feint this often; hunting
    // spies does nothing against it.
    double aerialReconChance = 0.35;
    // Relief we send to a convoy, settlement or sector under attack: it marches at
    // ourReliefSpeed (units an hour, straight line x 1.3 for the roads); each enemy
    // sector its way crosses costs reliefWayLoss x the sector's threat of its men (half
    // at most).
    double ourReliefSpeed = 9000.0;
    double reliefWayLoss = 0.04;
    double reliefAdviceWin = 0.75;  // the Relief page advises the fewest men that reach this chance to hold
    // The War Map's provinces: provinceSide x provinceSide cells (128 the most). Each
    // cell is the ground of the nearest site within provinceSiteReach world units, and
    // a site goes with the sector (or our settlement) nearest it for its size.
    int provinceSide = 96;
    double provinceSiteReach = 15000.0;
    // Influence (war5.cpp; the War Map's pale layer, display only): every cell goes to
    // the side strongest nearby. A source has these points at its place and loses one
    // per influenceStep world units along the roads (influenceStep / influenceOffRoad
    // off them). Sectors: x their strength, at most x1.5, none for a rabble (raiders,
    // mutants: only armies patrol). An idle post: half. A place's own people stay
    // home: no influence, and their ground reaches only nativeReach from the place.
    // (10 / 7 / 8 at 2500 until 2026-11-15: our pale blue reached raider dens and the
    // Institute's crater, "like you are making fun of it")
    double influenceSettlement = 6.0;
    double influencePost = 4.0;
    double influenceSector = 6.0;
    // A place holds its grounds (this far round it); where its people stand outdoors
    // (sites.json "people", from Fallout4.esm) it also holds peopleReach round each of
    // them, and that ground and its roads are dangerous. A place whose people all stay
    // inside holds only its grounds.
    double nativeReach = 2000.0;
    double peopleReach = 1800.0;
    // A place's people within townHullReach of it hold one area: the outline round them.
    double townHullReach = 4000.0;
    // Round its ground a place also holds the land nobody else holds, as far as
    // landPerHead x sqrt(its people: outdoors + landInsideWeight x inside), at most
    // landMax (seen 2026-11-15: the map was mostly nobody's; a big gang such as Corvega's
    // holds more land than a few raiders who stay in a brewery).
    double landPerHead = 900.0;
    double landInsideWeight = 0.3;
    double landMax = 6000.0;
    // A sector of a rabble (raiders, super mutants: Doctrine::encircles 0) holds ground
    // only this far from its centre and its places, however far its threat reaches;
    // armies (Gunners, the Brotherhood) hold their whole sector.
    double rabbleReach = 6000.0;
    // A camp another mod gives the Minutemen (footholds.json, while on in the game): our
    // ground this far round it, and a source of our influence like a post.
    double footholdReach = 3000.0;
    // A manned post of ours holds the ground this far round it, as a camp does.
    double postReach = 2500.0;
    double influenceStep = 2000.0;
    double influenceOffRoad = 1.5;
    // Empty places: a place nobody holds (cleared in the game, or its sector empty)
    // stays nobody's for siteRetakeDays, then the side with influence there takes it
    // (ours first when ours is there at all; friends take nothing).
    double siteRetakeDays = 3.0;
    // Encirclement by roads: every road from a sector to its faction's other sectors
    // (ours: to our settlements) crosses the other side's held ground or posts. No help
    // comes in; it loses encircleLossPerDay of its strength a day (creatures do not
    // starve); after encircleSurrenderDays it may give up (encircleSurrenderPerDay a
    // day) or break out (encircleBreakoutPerDay: half its men reach their nearest
    // sector, the place is left empty).
    double encircleLossPerDay = 0.05;
    double encircleSurrenderDays = 3.0;
    double encircleSurrenderPerDay = 0.2;
    double encircleBreakoutPerDay = 0.1;
    double intelRange = 8000.0;  // how far a post of ours watches (the ring on the map)
    // Front commander: one order every frontOrderHours at most, with frontShare of
    // the reserve; automatic garrisons keep garrisonFront per frontline sector.
    double frontOrderHours = 12.0;
    double frontShare = 0.4;
    double garrisonFront = 8.0;
    double enemyGrowth = 0.5;
    double enemyGrowthMax = 3.0;
    // Enemy relief armies (war3.cpp): after reliefAfterRounds rounds of our attack, a
    // sector of the same faction within reliefRange may send reliefShare of its men
    // (Doctrine::relief), marching at reliefSpeed units an hour; reliefMax per battle.
    // While they are away their own sector is that much weaker.
    int reliefAfterRounds = 3;
    double reliefShare = 0.3;
    double reliefRange = 40000.0;
    double reliefSpeed = 12000.0;
    int reliefMax = 2;
    // Enemy feints (war3.cpp, Doctrine::feint): a small attack (feintPower of a real
    // one, quick to break) on one place, then the real attack on another of ours
    // within feintRange feintDelayHours later, with feintWarning of the usual time
    // to answer it.
    double feintPower = 0.3;
    double feintDelayHours = 3.0;
    double feintRange = 40000.0;
    double feintWarning = 0.5;
    // Quartermaster (war3.cpp): a supply run to the arsenal every supplyRunHours (or
    // sooner when the arsenal's supplies fall under supplyRunLow), from up to
    // supplyRunOrigins settlements, each with an escort sized to its road (autoConvoy*
    // below); the game layer packs the origin workbench's food, water and aid above
    // supplyRunKeep of it.
    double supplyRunHours = 48.0;
    double supplyRunLow = 60.0;
    int supplyRunOrigins = 2;
    double supplyRunKeep = 0.5;
    // Convoys the simulation sends by itself (quartermaster supply runs, artillery shell
    // runs, C.H.A.S.E. construction convoys) take escort men from the reserve, sized to the
    // danger of the worst road of their route: the fewest men with whom they win an ambush
    // there with autoConvoyMinWin or more (none where the carriers alone do), at most
    // autoConvoyMaxEscort; autoConvoyKeepMen stay in the reserve at home. A convoy the
    // reserve cannot man (or whose road not even autoConvoyMaxEscort men would win) waits
    // and is tried again autoConvoyRetryHours later. Convoys the player sends go as he
    // sends them.
    double autoConvoyMinWin = 0.35;
    double autoConvoyRetryHours = 6.0;
    double autoConvoyMaxEscort = 10.0;
    double autoConvoyKeepMen = 2.0;
    // Difficulty: x enemy troops and x the upkeep of our sites.
    double difficulty = 1.0;
    // Posts anywhere on a road: within roadsideReach of a road, and not within
    // roadsideGap of another node (then that node is used). Enemies put a post on a
    // road (not a crossroads) with chance enemyRoadside when they build one.
    double roadsideReach = 900.0;
    double roadsideGap = 300.0;
    double enemyRoadside = 0.35;
    // Sites (war4.cpp): a held site grows siteGrowthPerDay stages a day at best (x
    // safety x supply), up to siteMaxStage; each stage needs one of our soldiers (taken
    // from the reserve) and siteSupplyPerStage supplies a day (x difficulty); without
    // supplies it falls back siteDecayPerDay. Enemy sites grow at siteEnemyGrowth.
    double siteGrowthPerDay = 0.6;
    // Restoring places we hold (restore.cpp): the crew puts one thing back every
    // restoreHoursPerItem while the materials for it are there and no fight is within
    // restoreSafeRange; our settlements gather materials into a reserve (per settlement a day,
    // wood / steel / glass / copper / cloth, at most restoreReserveCap each); C.H.A.S.E. sends a
    // convoy with what the next restoreRunItems things need, at most one every
    // restoreRunHours a place. Materials on a convoy of his reach the held place within
    // restoreDropReach of where it unloads.
    // (2026-12-05: 3 things every 6 h kept crews waiting for materials most of the day with the
    // reserve full: 8 things, every 2 h at most, a thing an hour)
    double restoreHoursPerItem = 1.0;
    double restoreSafeRange = 6000.0;
    std::array<double, 5> materialsPerSettlementDay{6.0, 3.0, 1.0, 1.0, 2.0};
    std::array<double, 5> materialsReserveStart{24.0, 12.0, 4.0, 4.0, 10.0};
    double restoreReserveCap = 200.0;
    int restoreRunItems = 8;
    double restoreRunHours = 2.0;
    double restoreDropReach = 3000.0;
    // the scrap items of each material (wood, steel, glass, copper, cloth) in Fallout4.esm: a
    // convoy of his carrying them brings that much
    std::array<std::uint32_t, 5> materialItems{0x000731A3, 0x000731A4, 0x00069085, 0x0006907C, 0x000AEC5F};
    double siteEnemyGrowth = 0.4;
    double siteMaxStage = 3.0;
    double siteSupplyPerStage = 0.4;
    double siteDecayPerDay = 0.3;
    double siteStaffBack = 0.5;      // share of a lost site's staff that comes home
    // What a stage gives a day: town recruits and supplies, factory kits (foundry x2),
    // depot supplies; base defense (x troopPower) and morale for battles within
    // siteBaseRange; hospital: share of the fallen saved per stage (battles within
    // siteHospitalRange, at most siteHospitalMax); watch: intel within siteWatchRange.
    double siteTownRecruits = 0.3;
    double siteTownSupplies = 0.5;
    double siteFactoryWeapons = 0.5;
    double siteDepotSupplies = 2.0;
    double siteBaseDefense = 1.5;
    double siteBaseMorale = 2.0;
    double siteBaseRange = 20000.0;
    double siteHospitalSave = 0.08;
    double siteHospitalMax = 0.3;
    double siteHospitalRange = 25000.0;
    double siteWatchRange = 20000.0;
    // Counterweights: their developed sites strengthen their attacks (x 1 + siteEnemyBonus
    // per stage, at most siteEnemyBonusMax); ours draw their attacks (x 1 + siteAttention
    // per stage within siteAttentionRange).
    double siteEnemyBonus = 0.03;
    double siteEnemyBonusMax = 1.5;
    double siteAttention = 0.1;
    double siteAttentionRange = 15000.0;
    double captiveLabour = 0.0;     // deprecated forced-labor field (0 = Minutemen POW parole/intel only)
    double captiveLossPerDay = 0.05;
    // Nerve, mercy & fear: humane Minutemen internment yields parole/exchange + enemy fear/nerve effects.
    double mercyDropOnKill = 0.20;
    double mercyGainPerDay = 0.03;
    double fearGainPerWin = 0.06;
    double fearGainPerTake = 0.12;
    double fearDecayPerDay = 0.02;
    double captiveSwapRate = 0.25;
    double captiveJoinShare = 0.15;

    // Escorts: power per person, + per player level, Minutemen progress bonus
    // (x (1 + progressBonus x escortProgressBonus)), gear counted up to escortGearCap
    // per person. Gear power = weapon damage + armor rating (game layer).
    double escortSoldierPower = 6.0;
    double escortSynthPower = 8.0;
    double escortSettlerPower = 3.0;
    double escortPerLevel = 0.2;
    double escortProgressBonus = 0.5;
    double escortGearCap = 15.0;
    double synthPerDay = 1.0;        // Institute production for a Director player
    double synthCap = 100.0;
    double synthTeleportCap = 10.0;
    double synthTeleportCooldownHours = 24.0;
    double synthFearPerBattle = 0.10;
    double synthFearDecayDays = 7.0;
    double directorRecruitPenalty = 0.20;
    double synthCounterGain = 0.15;
    double synthCounterMax = 0.45;
    double footholdCover = 0.50;

    // Morale 0..100 (escortMorale): base per kind, + Minutemen progress, + gear,
    // - Minutemen marching with synths. Below routMorale a beaten escort routs.
    double moraleMinutemen = 60.0;
    double moraleSettler = 60.0;
    double moraleProgressBonus = 20.0;
    double moraleGearBonus = 10.0;
    double moraleMixedPenalty = 25.0;
    double routMorale = 35.0;

    // Faction quests. Destroyed factions leave a
    // remnant that fades by remnantDecayPerDay (1 = full strength).
    double remnantDecayPerDay = 1.0 / 45.0;
    double bosPatrolCover = 0.4;   // friendly Brotherhood: fewer ambushes on highways
    double railroadIntel = 0.25;   // friendly Railroad: fewer ambushes everywhere
    double synthRaidPerDay = 0.05; // hostile Institute: raids anywhere, per caravan
    double synthRaidPower = 40.0;
    std::string artilleryNode = "castle";  // Minutemen artillery after Old Guns
    double artilleryRange = 50000.0;
    double artilleryMinRange = 2000.0;
    double artilleryPower = 20.0;  // 2026-11-22: was 35 (a barrage won almost alone)
    // Each shot uses a shell (Castle arsenal or per-settlement battery) and the guns reload
    // for artilleryReloadHours; without a spotter a barrage does artilleryNoSpotter of its power.
    double artilleryReloadHours = 12.0;
    double artilleryNoSpotter = 0.5;
    double arsenalHoursPerShell = 4.0;
    double arsenalCap = 10.0;
    double batterySelfHoursPerShell = 12.0;
    double batteryCap = 3.0;
    double batteryLowShells = 1.0;
    double enemyCastleHoursPerShell = 12.0;
    double enemyCastleCap = 3.0;
    double castleLostRecruitPenalty = 0.25;
    // An encirclement needs at least this many of ours per enemy.
    double encircleRatio = 1.5;

    // Battles in rounds (battle.hpp, round 5).
    double battleLethality = 0.05;    // troops lost per point of enemy power per round
    double battleRetreatLoss = 0.10;  // share lost falling back in order
    double battleRoutLoss = 0.40;     // share lost in a rout
    double enemyTroopPower = 1.0;     // enemy troops = attack power / (troopPower x this)
    double enemyMorale = 60.0;
    double commandDelayHours = 0.5;   // orders by radio; 0 = off (player option)
    double planMemoryPerUse = 0.25;   // familiarity gained per use, x doctrine learning
    double planForgetPerDay = 0.05;
    double routeMemoryPerUse = 0.1;   // a road's ambush rate x (1 + memory)
    double routeForgetPerDay = 0.05;
    double fogOfWar = 0.4;            // enemy estimate error without intel (+-)
    double homeRange = 8192.0;        // Minutemen feed themselves this close to home
    double depotDays = 3.0;           // a convoy delivery keeps a settlement a depot this long
    double outOfSupply = 0.6;         // power x this beyond supply
    double checkpointWarningHours = 2.0;
    double checkpointRaidPerDay = 0.05;
    int checkpointTroops = 2;
    // Flank: the main group fights alone (x flankMainShare of our power) for
    // flankDelayRounds while the flank group goes round; a flank they have read
    // (familiarity > 0.5) catches the flank group on the way (flankCaughtLoss of our
    // men); they learn it flankLearning x faster than other plans.
    double flankMainShare = 0.55;
    int flankDelayRounds = 1;
    double flankCaughtLoss = 0.1;
    double flankLearning = 1.5;
    double raidSuppression = 0.3;     // a successful raid: enemy sector x (1 - this)
    double raidDays = 3.0;            // both x 0.5..1.5 by the share of their supply train killed
    double raidLootShare = 0.4;       // a won raid carries home this share of the sector's salvage
    double raidCooldownHours = 24.0;
    double siegeAttritionPerRound = 0.06;
    double siegeMoraleDrain = 3.0;
    // Key that opens the command window: a Windows virtual-key code, as F4SE's
    // RegisterForKey takes (121 = F10, 0 = none). Seen 2026-11-13: 68 (a scan code
    // for F10) is the D key, so walking right opened the window.
    int menuKey = 121;
    double generalMorale = 10.0;      // player present
    double prestonMorale = 15.0;      // Preston leads
    double ronnieArtillery = 1.5;     // Ronnie leads: artillery x this
    double commanderWoundDays = 3.0;

    // Settlements: owned settlements within frontlineGap
    // of an enemy sector are attacked at doctrine attackPerDay x settlementAttackRate;
    // defense = workshop Defense rating x defensePerRating + settlers x settlerMilitia
    // (as fighters) + garrison + checkpoints within homeRange.
    double settlementAttackRate = 0.5;
    double settlementAttackPower = 1.0;
    double defensePerRating = 1.0;
    double settlerMilitia = 0.5;
    // Uprisings (package A): an occupied settlement's settlers rise at
    // uprisingPerDay x Happiness/50, ramping up over uprisingRampDays of occupation,
    // and fight the occupiers in rounds: rebels = settlers x settlerMilitia x
    // (0.5 + Happiness/100) at settler morale.
    double uprisingPerDay = 0.05;
    double uprisingRampDays = 3.0;

    // Enemy checkpoints: a faction under
    // its cap builds one at enemyPostPerDay; a post adds enemyPostThreat x strength to
    // the roads within half checkpointRange; convoys detour around one if that costs
    // at most enemyPostDetour x the time. The war is tight for a faction for
    // warTightDays after it lost a sector or fought a battle. A post whose sector
    // fell loses enemyPostDecayPerDay of its strength a day; gone below 0.25.
    double enemyPostPerDay = 0.0;      // off unless balance.json sets it (0.5 there)
    double enemyPostThreat = 1.5;
    double enemyPostDetour = 1.5;
    // A post that only takes a toll is paid through: convoys go round it only when that costs
    // at most tollDetour x the time (2026-12-04).
    double tollDetour = 1.2;
    double enemyPostFort = 0.5;        // its defenders fight x (1 + this x strength)
    double enemyPostDecayPerDay = 0.25;
    double warTightDays = 5.0;
    // Diversion: a feint on one sector draws diversionShare of the faction's strength
    // away from its other sectors for diversionHours (less as it learns the trick).
    double diversionShare = 0.3;
    double diversionHours = 12.0;
    // Our agent inside the sector feinted at sells it: the share drawn x agentFeintShare
    // (at most 0.9), and they learn the trick x agentFeintLearning as fast.
    double agentFeintShare = 1.5;
    double agentFeintLearning = 0.5;
    // Armies on the War Map (war7.cpp): an army in the field holds armyReach x sqrt(men)
    // round it (armyReachMin..armyReachMax); on the way out a corridorReach-wide line back
    // along its road, cut where the other side holds strongly (an enemy sector of strength
    // x activity >= corridorCut; ours: a garrison of corridorCut x 2 men or a manned post).
    // An army whose line is cut fights with cutSupply of its supply. Beaten armies go home
    // at retreatSpeed units an hour.
    double armyReach = 700.0;
    double armyReachMin = 1500.0;
    double armyReachMax = 5000.0;
    double corridorReach = 900.0;
    double corridorCut = 3.0;
    double corridorCutRun = 2500.0;  // the line is cut only where they hold this much of it in a row
    double cutSupply = 0.75;
    double retreatSpeed = 9000.0;
    // A post the player takes by himself stands empty: our men must walk in (sent from the
    // Posts tab, at retreatSpeed); if none of ours is there after postRetakeHours, the side
    // it was taken from (or the nearest other within postRetakeReach) takes it back.
    double postRetakeHours = 12.0;
    double postRetakeReach = 25000.0;
    // An agent walks from the Castle to his sector at agentSpeed units an hour (alone, by
    // back ways: slower than an army on the road), then works there spyHours.
    double agentSpeed = 6000.0;
    // Survivors of a lost sector gather in their nearest one for regroupDays to plan: the
    // lost sector if ours (else our held sector nearest it) is counterattacked x
    // regroupAttackMult as often (their men go in, the attack x (1 + what gathered)). A
    // sector the player clears in person: regroupEscaped of the usual share got away.
    double regroupDays = 3.0;
    double regroupAttackMult = 3.0;
    double regroupEscaped = 0.5;

    std::vector<Doctrine> doctrines = encirclementRules({
        {"raiders", 0.3, 0.0, 0.3, 0.10, 0.8, 0.3},
        {"gunners", 0.1, 0.5, 0.6, 0.25, 1.2, 1.0, 2.0, 4.0, 0.5},
        {"supermutants", 0.3, 0.0, 0.3, 0.20, 1.5, 0.05},
        {"cultists", 0.3, 0.0, 0.3, 0.05, 1.0, 0.2},  // Children of Atom: few, zealous
        {"synths", 0.2, 0.0, 0.2, 0.05, 1.4, 0.8},    // the Institute's synths in the field
        {"brotherhood", 0.1, 0.5, 0.5, 0.20, 1.6, 1.0},
        {"railroad", 0.1, 0.4, 0.4, 0.10, 1.1, 1.0},
        {"institute", 0.2, 0.0, 0.2, 0.15, 1.4, 0.8},
        {"triggermen", 0.3, 0.1, 0.3, 0.10, 0.9, 0.4},
        //  faction       resid retr rout  atk/d mult learn posts  infest drift night grow  glow  burn roam
        {"ghouls", 0.2, 0.0, 0.2, 0.0, 1.0, 0.0, 0, 0, 0, 1, 0.10, 2.0, 0.0, 0.15, 0.0, 0},
        {"mirelurks", 0.2, 0.0, 0.2, 0.0, 1.1, 0.0, 0, 0, 0, 1, 0.10, 1.0, 0.05, 0.0, 0.0, 0},
        // wildlife that attacks (insects, molerats, wild dogs, yao guai): a place's people only
        {"critters", 0.2, 0.0, 0.2, 0.0, 0.6, 0.0, 0, 0, 0, 1, 0.10, 1.0, 0.0, 0.0, 0.0, 0},
        // hostile robots guarding a place (they stay, they never attack out)
        {"machines", 0.0, 0.0, 0.0, 0.0, 1.2, 0.0},
        {"deathclaws", 0.0, 0.0, 0.0, 0.0, 2.0, 0.0, 0, 0, 0, 1, 0.0, 1.5, 0.0, 0.0, 0.0, 1},
        {"forged", 0.3, 0.0, 0.3, 0.15, 1.3, 0.3, 0, 0, 0, 0, 0.0, 1.0, 0.0, 0.0, 0.5, 0},
    });
    // Who can cut us off, and what each does when cut off: Gunners, the Brotherhood and
    // the Institute are armies (they encircle, give up, get through to their own);
    // raiders and the Forged melt away (the camp scatters); super mutants and the
    // Children of Atom never give up and hit back (slow to starve, the mutants most).
    static std::vector<Doctrine> encirclementRules(std::vector<Doctrine> v) {
        // one of theirs against one Minuteman (seen 2026-11-15: 15 Minutemen took Faneuil
        // Hall's mutants for certain on paper and were beaten in person)
        const std::pair<const char*, double> kUnit[] = {
            {"raiders", 0.9},   {"gunners", 1.2}, {"supermutants", 2.5}, {"cultists", 1.0}, {"synths", 1.4},
            {"brotherhood", 2.0}, {"railroad", 1.2}, {"institute", 1.4}, {"triggermen", 1.0}, {"ghouls", 0.7},
            {"mirelurks", 1.5}, {"deathclaws", 6.0}, {"forged", 1.0}, {"critters", 0.5}, {"machines", 1.2}};
        for (auto& d : v)
            for (const auto& u : kUnit)
                if (d.faction == u.first) d.unitPower = u.second;
        for (auto& d : v) {
            const std::string& f = d.faction;
            if (f == "gunners" || f == "brotherhood" || f == "institute" || f == "synths") {
                d.encircles = 1.0;
                d.cutSurrender = 1.0;
                d.cutBreakout = 0;
            } else if (f == "supermutants") {
                d.cutLoss = 0.4;
                d.cutBreakout = 2;
                d.noSurrender = true;  // lore: a super mutant never gives up
            } else if (f == "cultists") {
                d.cutLoss = 0.6;
                d.cutBreakout = 2;
            }
            if (f == "ghouls" || f == "mirelurks" || f == "deathclaws" || f == "cultists" || f == "synths" ||
                f == "machines" || f == "institute" || f == "critters") {
                d.noRout = true;
                d.noSurrender = true;
            }
            if (f == "gunners") {
                d.noSurrender = true;
                d.noPrisoners = true;
            }
            // Organized armies: agents among our settlers; how their relief comes.
            if (f == "gunners" || f == "institute" || f == "synths") d.spies = true;
            if (f == "brotherhood") d.aerialRecon = true;  // lore: recon squads, vertibirds
            if (f == "gunners" || f == "brotherhood") d.stores = true;
            if (f == "raiders" || f == "gunners" || f == "triggermen" || f == "forged" || f == "brotherhood" ||
                f == "cultists" || f == "railroad")
                d.passable = true;
            if (f == "brotherhood") {  // vertibirds from the Prydwen or the airport
                d.reliefSpeedMult = 4.0;
                d.reliefShareMult = 0.5;
                d.reliefRangeMult = 3.0;
            } else if (f == "institute" || f == "synths") {  // the relay
                d.reliefTeleport = true;
                d.reliefShareMult = 0.35;
                d.reliefRangeMult = 10.0;
            } else if (f == "gunners") {
                d.reliefRangeMult = 1.5;  // a radio net and paid men on call
            }
            // How each defends when we attack (Stand, Hold, Ambush, FallBack, Sally, Scatter):
            // mercenaries dig in, wait for us and give ground in order; a rabble scatters or
            // jumps us; super mutants charge; the Brotherhood holds and falls back in order;
            // the Institute's synths hold and wait; creatures come at us.
            if (f == "gunners") d.defense = {0.1, 0.35, 0.3, 0.25, 0.1, 0.0};
            else if (f == "raiders" || f == "forged" || f == "triggermen") d.defense = {0.2, 0.0, 0.25, 0.0, 0.25, 0.3};
            else if (f == "supermutants") d.defense = {0.2, 0.2, 0.0, 0.0, 0.6, 0.0};
            else if (f == "brotherhood") d.defense = {0.1, 0.5, 0.1, 0.3, 0.1, 0.0};
            else if (f == "institute" || f == "synths") d.defense = {0.1, 0.45, 0.3, 0.15, 0.0, 0.0};
            else if (f == "cultists") d.defense = {0.3, 0.3, 0.2, 0.0, 0.2, 0.0};
            else if (d.infestation > 0.0 || f == "critters" || f == "machines") d.defense = {0.4, 0.0, 0.1, 0.0, 0.5, 0.0};
        }
        return v;
    }
    // 3D morale: one enemy who got away adds this much (x its sector's strength) back.
    double fledStrength = 0.04;
    // Reinforcements sent into a battle under way lift its morale by this much.
    double reinforceMorale = 5.0;
    // How many fighters a 3D battle spawns per side (the
    // losses are scaled to the real numbers). Fallout 4's combat AI is heavy: 12 is
    // safe, up to 25 for strong PCs (clamped 4..25).
    int battle3DMax = 12;
    // Men for 3D battles, held camps and posts placed by the DLL in one call each group.
    // Off: actors made that way (CreateReferenceAtLocation) were seen in game without their
    // body shown and without a script object (2026-11-27, USS Riptide); kept for testing.
    bool nativeActorSpawn = false;
    // How a checkpoint is laid in 3D: true, the search on the navmesh's cuts (chokes.json,
    // style.json, post_search.hpp); false, the classic planner (camp.hpp planPost, with the
    // hero layouts). The building stage always uses the classic one.
    bool checkpointSearch = true;
    // a guard hut of the workshop's shack pieces at each post (the men sleep in it, no tents)
    bool checkpointHut = true;
    // Barrier and block pieces the search's line may use: base + perTier x tier (repeats of
    // the tier's own forms; everything a post spawns stays under the 128 a set can hold).
    int checkpointLineBudget = 16;
    int checkpointLineBudgetPerTier = 10;
    // Let the game cut its navmesh round the barriers we place (TESObjectREFR::
    // UpdateDynamicNavmesh, as the workshop does), so men walk round them, not through.
    bool checkpointDynamicNavmesh = false;
    // DPLC.esp's material swap (MSWP, local FormID) that puts the clean U.S. flag materials on
    // the flags we place at held places (flags.json "dress"); 0: none, dressed flags are not
    // placed. Its remap list is set by the scripts at load.
    std::uint32_t cleanFlagSwap = 0x0000BE77u;  // DPLC_CleanUSFlags
    // DPLC.esp's restoration crew (NPC_, local FormIDs): Minutemen faces from the game's own
    // soldiers in the work outfit, by job: carpenter (hammer, wrench, paint), labourer (the
    // broom), foreman (the clipboard). 0: the crew is the plain Minutemen soldier, as before.
    std::uint32_t crewCarpenter = 0u;
    std::uint32_t crewLabourer = 0u;
    std::uint32_t crewForeman = 0u;
    // The faces named soldiers are placed as (Fallout4.esm local ids): the game's own Minutemen
    // face NPCs (EncMinutemenFace*, full NPCs with the Minutemen outfit; We Are The Minutemen
    // dresses the same records), by the sex of the soldier's name.
    std::vector<std::uint32_t> soldierFacesMale = {0x1BF0AE, 0x1BF0AF, 0x1BF0B0, 0x1BF0B1, 0x1BF0B2, 0x1BF0B3,
                                                   0x24A032, 0x24A033, 0x24A034, 0x24A035, 0x24A036, 0x24A037};
    std::vector<std::uint32_t> soldierFacesFemale = {0x1BF0AB, 0x1BF0AC, 0x1BF0AD, 0x24A02F, 0x24A030, 0x24A031};
    // Glowing One: the attack x glowingAttack, the escort's morale - glowingMorale.
    double glowingAttack = 1.5;
    double glowingMorale = 15.0;
    // A sector we took from an infestation is theirs again once it has crept back to
    // reinfestAt (x its strength).
    double reinfestAt = 0.6;
    // Roaming factions move every roamHours to a crossroads within roamRange, and are
    // there (not just passing) roamPresence of the time.
    double roamHours = 18.0;
    double roamRange = 30000.0;
    double roamPresence = 0.4;
    // Night: from nightFrom to nightTo o'clock (game time).
    double nightFrom = 20.0;
    double nightTo = 6.0;
    // Doctrine of a faction (case-insensitive); a neutral default if unknown (below).

    // Simulation sub-step, so sleeping 24h gives the same results as playing 24h.
    double maxStepHours = 0.25;

    CarrierSpec brahmin{250.0, 1.0, 1.0};
    CarrierSpec robot{400.0, 1.2, 4.0};

    const Doctrine& doctrine(const std::string& faction) const {
        static const Doctrine kDefault{};
        for (const auto& d : doctrines) {
            if (d.faction.size() != faction.size()) continue;
            bool same = true;
            for (std::size_t i = 0; i < faction.size() && same; ++i)
                same = std::tolower(static_cast<unsigned char>(d.faction[i])) ==
                       std::tolower(static_cast<unsigned char>(faction[i]));
            if (same) return d;
        }
        return kDefault;
    }

    const CarrierSpec& carrier(CarrierKind k) const {
        return k == CarrierKind::Robot ? robot : brahmin;
    }
    double speed(RoadKind r) const { return roadSpeed[static_cast<std::size_t>(r)]; }
};

}  // namespace dplc

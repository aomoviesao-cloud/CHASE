#pragma once
// LogisticsSim: the Phase 1 strategic layer. Moves caravans along roads, applies
// attrition, rolls ambushes, resolves fights the player doesn't attend, and keeps
// track of raided cargo so the lair that took it can use it.
//
// The game layer drives it with advance(deltaGameHours) and drains events.

#include <array>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "dplc/balance.hpp"
#include "dplc/battle.hpp"
#include "dplc/camp.hpp"
#include "dplc/cargo.hpp"
#include "dplc/rng.hpp"
#include "dplc/road_graph.hpp"
#include "dplc/serializer.hpp"
#include "dplc/sites.hpp"
#include "dplc/threat.hpp"

namespace dplc {

enum class CaravanState : std::uint8_t {
    EnRoute,
    UnderAttack,  // SOS sent, waiting for the deadline or the player
    Relieved,     // the player arrived; the 3D layer owns the fight now
};

struct Caravan {
    CaravanId id = 0;
    std::string label;
    NodeIndex origin = kInvalidNode;
    NodeIndex destination = kInvalidNode;
    Route route;
    std::size_t stepIndex = 0;
    double progress = 0.0;  // world units along the current step

    CarrierKind carrier = CarrierKind::Brahmin;
    std::uint32_t carrierCount = 1;
    double escortPower = 0.0;  // computed by the game layer from real gear
    double escortTroops = 0.0; // Minutemen from the manpower pool; survivors return
    double escortSynths = 0.0; // synths from the Institute pool; they never retreat
    double morale = 50.0;
    Cargo cargo;

    CaravanState state = CaravanState::EnRoute;
    GameHours departedAt = 0.0;
    GameHours attackDeadline = 0.0;
    int attackerZone = -1;
    std::string attackerFaction;
    double attackPower = 0.0;
    double winChance = 0.0;

    double lostToAttrition = 0.0;  // weight

    // A construction convoy: on arrival its soldiers build a checkpoint of this tier
    // with the materials it carries (v13).
    bool build = false;
    bool buildAutomatic = false;
    std::uint32_t buildTier = 0;

    // An army on the march to an order's target (v16): no cargo, its soldiers are the
    // escort; on arrival the battle (marchKind, marchTarget, marchPlan) starts.
    bool march = false;
    std::uint8_t marchKind = 0;  // LogisticsSim::OrderKind
    std::string marchTarget;
    std::uint8_t marchPlan = 0;  // BattlePlan

    // An artillery ammo convoy from The Castle arsenal to an outlying battery (v25).
    bool ammoRun = false;
    double ammoShells = 0.0;

    // Building materials for a place being restored (v38): restoreSite = the site id,
    // materials by Material (wood, steel, glass, copper, cloth).
    bool materialsRun = false;
    std::string restoreSite;
    std::array<double, 5> materials{};

    // Enemy posts on its way (v39): the ones it already came past this trip (a toll is paid
    // once, a post stops it once), and the post that stopped it now (its cargo, if lost, is
    // kept at that post, not carried to a lair).
    std::vector<CheckpointId> postsPassed;
    NodeIndex stoppedAt = kInvalidNode;

    bool arrived() const { return stepIndex >= route.steps.size(); }
};

// Restoring places we hold (v38, restore.cpp): what the work needs and what is put back.
enum Material : int { MatWood = 0, MatSteel, MatGlass, MatCopper, MatCloth, MaterialCount };
// Kinds keep their numbers (saves, restore.json): new ones go before RestoreKindCount.
// Debris (v40): loose rubble and trash piles, not precombined, cleared; furniture (v40): broken
// furniture swapped for the game's intact twin.
enum RestoreKind : int { RestoreStatue = 0, RestoreBoards, RestoreLamp, RestorePainting, RestoreDebris, RestoreFurniture, RestoreKindCount };
constexpr int kRestoreKindsV38 = 4;  // the kinds save v38 counted
const char* materialName(int m);      // "Wood" ...
const char* restoreKindName(int k);   // "flags" (by statues), "boards", "lamps", "paintings", "debris", "furniture"
int restoreKindOf(const std::string& kind);  // restore.json "kind" -> RestoreKind, -1 unknown
// One thing of a place: its kind and its number among the place's things of that kind
// (restore.json order).
struct RestoreItemId {
    int kind = -1;
    int ordinal = -1;
    bool valid() const { return kind >= 0 && ordinal >= 0; }
    bool operator==(const RestoreItemId& o) const { return kind == o.kind && ordinal == o.ordinal; }
};
// The player's word to a place's crew about one thing (v40).
enum class RestoreOrder : int { First = 0, Skip = 1, Unskip = 2 };
// One place being restored: how many of each kind it has, which are back, the materials on
// hand there, the work time saved up toward the next one, and the player's orders: things to
// do first (in his order) and things to leave.
struct RestorePlace {
    std::string site;
    Vec2 pos;
    std::array<int, RestoreKindCount> total{};
    std::array<int, RestoreKindCount> done{};               // how many are back (kept with `back`)
    std::array<std::vector<std::uint8_t>, RestoreKindCount> back{};  // per thing: 1 back
    std::vector<RestoreItemId> first;                       // fix these first, in this order
    std::vector<RestoreItemId> skipped;                     // leave these
    std::array<double, MaterialCount> stock{};
    double work = 0.0;
    GameHours nextRunAt = 0.0;
    bool waiting = false;  // work stopped for want of materials (not saved)
    bool isBack(int kind, int ordinal) const;
    bool isSkipped(int kind, int ordinal) const;
};

struct DispatchOrder {
    std::string label;
    std::string originId;
    std::string destinationId;
    CarrierKind carrier = CarrierKind::Brahmin;
    std::uint32_t carrierCount = 1;
    double escortPower = 0.0;
    double escortTroops = 0.0;  // Minutemen taken from manpower() (clamped to what is there)
    double escortSynths = 0.0;  // taken from synths() (clamped)
    double morale = 50.0;       // escortMorale(); scales escortPower, low = rout when beaten
    Cargo cargo;
    bool build = false;         // construction convoy (see Caravan::build)
    bool buildAutomatic = false;
    std::uint32_t buildTier = 0;
};

// What the player sends along. Soldiers are
// Minutemen, or synths for Institute players; settlers are real unnamed settlers
// whose own gear the game layer measures; gear = the crate's optional escort kit.
struct EscortSpec {
    double minutemen = 0.0;
    double synths = 0.0;
    double settlers = 0.0;
    double settlerGear = 0.0;    // summed gear power of the settlers' own equipment
    int playerLevel = 1;
    double progressBonus = 0.0;  // Minutemen progress, 0..1 (as setRecruitment)
    double gear = 0.0;           // gear power of the escort kit
};
// Escort power for DispatchOrder::escortPower. Gear only counts as far as there are
// people to carry it (Balance::escortGearCap each).
double escortPower(const Balance& b, const EscortSpec& e);
// Morale 0..100 of the people in an escort. Synths feel nothing (100 when alone and
// never rout), Minutemen mistrust marching with them, settlers scare easily.
double escortMorale(const Balance& b, const EscortSpec& e);
// Multiplier on escort power from morale: 50 = x1.
double moraleFactor(double morale);

enum class DispatchError : std::uint8_t {
    None,
    UnknownNode,
    SameNode,
    NoRoute,
    OverCapacity,
    NoCarriers,
    EmptyCargo,
    Occupied,  // origin or destination is held by the enemy
    NoEscort,  // a convoy the simulation sends by itself: dangerous route, no escort man to go
};

struct DispatchResult {
    DispatchError error = DispatchError::None;
    CaravanId id = 0;
    double plannedHours = 0.0;
    explicit operator bool() const { return error == DispatchError::None; }
};

enum class EventType : std::uint8_t {
    Departed,
    AmbushStarted,  // the SOS: flare + radio
    AmbushRepelled,
    Raided,
    Delivered,
    Cancelled,
    LootExpired,
    // War layer: `zone` = index into threat().zones(), `faction` = the enemy.
    ZoneTaken,      // the player took the sector; flag = routed (decisive defeat)
    ZoneAttacked,   // counterattack coming: holdHours until the fight, winChance
    ZoneHeld,       // the garrison held; holdHours unused
    ZoneLost,       // the enemy retook the sector; flag = withdrawn by order
    CheckpointLost, // a checkpoint in a lost sector was overrun; node = its node; flag = taken over by `faction`
    // Battles in rounds (round 5): battle = its id; zone/node where it is fought.
    BattleStarted,
    BattleReport,     // after each round: ours, enemyEstimate, morale, round
    BattleEnded,      // outcome
    CommanderWounded, // the field commander was hurt in a lost battle (never killed)
    // Settlements (node = the settlement, zone = the attacking sector or -1).
    SettlementAttacked,  // attack coming: holdHours, winChance
    SettlementHeld,
    SettlementOccupied,  // flag = withdrawn by order
    SettlementLiberated,
    SettlementUprising,  // the settlers rose against the occupiers: a battle (Uprising) starts
    UprisingCrushed,     // the uprising failed (won: SettlementLiberated instead)
    ArtilleryFired,      // the guns fired (one shell used): ours = shells left; node/zone where
    CheckpointMothballed, // an automatic checkpoint's roads stayed quiet: unmanned; node, ours = troops back
    CheckpointRemanned,   // danger came back: manned again; node, ours = troops posted
    CheckpointBuilding,   // a construction convoy arrived: building; node, holdHours = hours left
    CheckpointBuilt,      // finished and manned; node, ours = troops
    // Enemy checkpoints (v14): node, faction.
    EnemyPostBuilt,       // an enemy faction set up a post; flag = forward (the war is tight)
    EnemyPostGone,        // their post is gone; flag = they blew it up as we took it, else abandoned (no supply)
    CheckpointCaptured,   // we took their post: it is ours now; ours = troops manning it
    CheckpointScuttled,   // we blew up our own post; ours = soldiers back to the pool
    DiversionDrawn,       // a feint drew `faction` away from its other sectors for holdHours; zone = the feint
    ZoneReinfested,       // a sector we took from creatures is theirs again (they crept back); zone, faction
    MarchArrived,         // an army reached its target: battle = the battle it started (0 = nothing to fight), node
    // 2026-11-11 (save v18)
    SoldierPromoted,      // note = name, round = new rank
    SoldierFell,          // note = name; flag = friendly fire
    SpyReport,            // a mission ended: flag = success, note = what happened, zone
    SpyCaught,            // note = name, zone
    EnemySpyCaught,       // counter-intelligence caught one of theirs
    DailyReport,          // once a game day: the game layer shows dailyReport()
    FrontOrder,           // a front commander sent an army: battle 0, caravan = the march
    // 2026-11-11 (save v19, war3.cpp)
    EnemyRelief,          // a relief army for battle: zone = where it comes from, ours = its men,
                          // flag = arrived (false: seen on its way, holdHours = time to arrive)
    FeintRevealed,        // the attack on node/zone was a feint: the real one hits here
                          // (zone or node); note says where
    // 2026-11-12 (save v20, war4.cpp)
    SiteGrew,             // a site reached a new stage: note, round = stage, flag = ours, faction
    SiteLost,             // a developed site changed hands: note, flag = it was ours
    // 2026-11-15 (save v23, war5.cpp)
    SiteTaken,            // an empty place was taken: note, faction, flag = by us
    Encirclement,         // a sector cut off, freed, given up or broken out: zone, note, flag = ours
    // 2026-11-22 (save v29)
    LeaderFound,          // an agent found the leader of `zone`; note = the agent's name
    OurRelief,            // relief we sent: ours = men, flag = arrived (false: lost on the way or
                          // came back), node / zone / caravan = where to, pos = target, note
    // 2026-11-22 (save v35)
    EnemyRegroup,         // survivors of a sector they lost gather in another to plan: zone = where
                          // they gather, faction, note; flag = they took the lost sector back
    // 2026-11-24 (save v36)
    PostManned,           // our men reached a post we took empty: ours = men
    PostRetaken,          // a post we took empty, nobody of ours there in time: faction took it
                          // back; ours = our men on the way who turn back
    // 2026-12-04 (no save change: events are not saved)
    GarrisonMoved,        // men moved in or out of a held sector by the automatic garrisons or a
                          // feint's bait: zone, ours = men (> 0 in, < 0 out), holdHours = the
                          // garrison after the move, flag = frontline, note = why
    // 2026-12-04 (save v38, restore.cpp)
    Restored,             // one more thing put back at a place: note = site id, round = RestoreKind,
                          // ours = how many of that kind are back, holdHours = how many there are
    MaterialsArrived,     // building materials reached a place: note = site id, caravan,
                          // ours = units in all, flag = sent by C.H.A.S.E. (else on a convoy of his)
    // 2026-12-04 (posts by faction lore)
    TollPaid,             // a convoy of ours came past a toll post: caravan, node, faction,
                          // ours = weight taken, flag = let through unpaid (escort too strong),
                          // round = 1 if it was sent by the player
};

// Ranks: notable soldiers rise by surviving and winning.
enum class Rank : std::uint8_t { Private, Corporal, Sergeant, Lieutenant, Captain, Count };
const char* rankName(Rank r);       // "Pvt." ...
// A standing post a named soldier holds (v31), besides a battle or a mission (posting):
// with an army on the march (dutyRef = caravan id), the front commander, the commander of
// a held sector's garrison (zone id), of one of our posts (node id), of relief on its way
// (relief id).
enum class Duty : std::uint8_t { None, March, Front, Garrison, Post, Relief, Count };
const char* dutyName(Duty d);
struct SoldierNote {
    GameHours time = 0.0;
    std::string text;
};
struct Soldier {
    std::uint32_t id = 0;
    std::string name;
    Rank rank = Rank::Private;
    double xp = 0.0;
    std::uint8_t role = 0;          // 0 line, 1 agent (spy)
    std::uint8_t status = 0;        // 0 active, 1 fallen, 2 captured
    std::uint32_t posting = 0;      // battle id (line) or mission index + 1 (agent); 0 = free
    std::string capturedIn;         // enemy zone id where an agent was captured (v25)
    // v31: his standing post, and his service record.
    Duty duty = Duty::None;
    std::string dutyRef;
    GameHours enlistedAt = 0.0;
    std::uint16_t battles = 0, wins = 0, missions = 0, missionsOk = 0, captured = 0;
    std::vector<SoldierNote> record;  // oldest first, at most LogisticsSim::historyCap()
    // v41: the game's own face NPC he is placed as (Fallout4.esm local id; 0 none chosen yet):
    // the same face every time he is seen (2026-12-06: his face changed at every placing).
    std::uint32_t face = 0;
    // v43: what he wears (the armour and clothes he was given the first time he was placed, full
    // form ids), put on him again every time he is placed (2026-12-11: his clothes changed at
    // every placing, rolled again from the outfit's levelled lists). Empty: not seen yet.
    std::vector<std::uint32_t> outfit;
};
// Alive, not captured, not in a battle or on a mission, holding no post.
inline bool soldierFree(const Soldier& s) { return s.status == 0 && s.posting == 0 && s.duty == Duty::None; }

struct ArtilleryBattery {
    std::string node;
    bool built = false;
    double shells = 0.0;
    GameHours nextReadyAt = 0.0;
    GameHours runRetryAt = 0.0;  // its shell run waits until then (no route, or no escort): not saved
};

// Agent missions. Disinform is gone (2026-11-22: lies mean nothing to a band everyone
// knows; feints do that job); its slot stays for old saves. FindLeader was Assassinate:
// the agent finds him, the player deals with him.
enum class SpyMission : std::uint8_t { Recon, Sabotage, Agitate, Disinform, FindLeader, CounterIntel, Count };
const char* spyMissionName(SpyMission m);
struct SpyJob {
    std::uint32_t agent = 0;
    SpyMission mission = SpyMission::Recon;
    int zone = -1;                  // an enemy sector (counter-intelligence: -1)
    NodeIndex node = kInvalidNode;  // Agitate: an occupied settlement
    GameHours due = 0.0;
    // v30: a FindLeader agent who found him stays in the sector (no due time) until the
    // leader dies, the sector is no longer theirs, his cover goes or the Castle is lost.
    bool staying = false;
    // v30: when we attack his sector he stays hidden among them (keeps his cover, no help
    // in the fight) instead of turning on them.
    bool hidden = false;
    // v33: he walks there from the Castle first (Balance::agentSpeed); until then he is on
    // the road: not in the sector, not seen there in 3D, no help in a fight there.
    GameHours arriveAt = 0.0;
    std::string site;  // reconnaissance at a place without its own sector
};

// What a front commander does on his own.
enum class FrontStance : std::uint8_t { Off, Attack, Hold, FallBack };

struct SimEvent {
    EventType type = EventType::Departed;
    CaravanId caravan = 0;
    GameHours time = 0.0;
    Vec2 pos;
    std::optional<double> roadHeight;
    NodeIndex node = kInvalidNode;  // destination, lair, or origin depending on type
    std::string faction;
    double holdHours = 0.0;  // AmbushStarted: how long the caravan can hold
    double winChance = 0.0;  // AmbushStarted
    Cargo cargo;             // Delivered / Raided / Cancelled / LootExpired
    int zone = -1;           // war events
    bool flag = false;       // ZoneTaken: routed; ZoneLost: withdrawn; Raided: routed
    std::uint32_t battle = 0;
    BattleKind battleKind = BattleKind::ZoneDefense;
    BattleOutcome outcome = BattleOutcome::Ongoing;
    int round = 0;
    double ours = 0.0;          // our troops left
    double enemyEstimate = 0.0; // fog of war
    double morale = 0.0;
    bool march = false;         // the convoy in a caravan event is an army on the march
    std::string note;           // BattleReport / BattleEnded: what happened (battleNote)
};

enum class FieldCommander : std::uint8_t { None, Preston, Ronnie };

enum class WeatherKind : std::uint8_t { Clear = 0, Overcast = 1, Rain = 2, Fog = 3, Radstorm = 4 };

// Game hours for the player to run `distance` world units at the given timescale
// (game seconds per real second). distance < 0 means unknown (another worldspace).
GameHours sosTravelHours(const Balance& b, double distance, double timescale);
// How long an SOS holds once the player's travel time is known: travel x margin x
// (2 x win chance), clamped to [minHoldHours, maxHoldHours]. An even fight holds for
// the travel time plus the margin, a strong escort longer, a weak one shorter.
GameHours sosHoldHours(const Balance& b, GameHours travelHours, double winChance);

// Where the player stands with a quest faction (brotherhood, railroad, institute),
// as the game layer reads it from quests. Absent = not in the Commonwealth yet.
enum class FactionStanding : std::uint8_t {
    Absent,
    Friendly,
    Neutral,
    Hostile,
    Destroyed,  // a remnant fades, then nothing
};

struct FactionState {
    std::string id;
    FactionStanding standing = FactionStanding::Absent;
    double remnant = 0.0;  // 1 when destroyed, fades to 0
};

// A settlement's war state. Occupied only in
// our system: the game's workshop keeps its owner and its settlers,
// but it gives no recruits, sends and takes no convoys and feeds no one
// until it is liberated.
struct SettlementState {
    NodeIndex node = kInvalidNode;
    double defenseRating = 0.0;  // the workshop's Defense rating (game layer)
    double settlers = 0.0;       // population (game layer); they man the walls
    double garrison = 0.0;       // soldiers from the pool
    bool underAttack = false;
    GameHours attackDeadline = 0.0;
    GameHours warnAt = 0.0;      // unseen attack: the word comes then (0: given, v29)
    double attackPower = 0.0;
    int attackerZone = -1;
    std::string attacker;        // faction attacking or occupying
    bool occupied = false;
    double occupiers = 0.0;      // enemy troops holding it
    GameHours occupiedSince = 0.0;
    double happiness = 50.0;     // the workshop's Happiness (game layer), 0..100
    bool playerDefending = false; // the player is there: the 3D fight decides (attack or occupation)
};

struct LootEntry {
    NodeIndex lair = kInvalidNode;  // kInvalidNode if the faction has no lair node
    std::string faction;
    Vec2 pos;
    Cargo cargo;
    GameHours created = 0.0;
    GameHours expires = 0.0;
};

struct SimStats {
    std::uint32_t dispatched = 0;
    std::uint32_t delivered = 0;
    std::uint32_t raided = 0;
    std::uint32_t ambushes = 0;
    double weightDelivered = 0.0;
    double weightLostAttrition = 0.0;
    double weightLostRaids = 0.0;
};

enum class KnowledgeLevel : std::uint8_t { Unknown, Heard, Found, Scouted };
enum class PlaceKind { Site, Sector, Node };

struct PlaceKnowledge {
    KnowledgeLevel level = KnowledgeLevel::Unknown;
    std::string source;
    std::string reportedHolder;
    GameHours learnedAt = -1.0;  // no date available in a migrated save
    GameHours scoutedUntil = 0.0;
};

class LogisticsSim {
public:
    LogisticsSim(RoadGraph& graph, const Balance& balance, std::uint64_t seed = 1);

    GameHours now() const { return now_; }
    // Used once when a game is first started with the mod, so time starts at the
    // game's own clock.
    void setNow(GameHours t) { now_ = t; }
    // Advances to an absolute game time (the game's own clock, in hours). A new
    // sim (now() <= 0) adopts the time without simulating; an earlier time does
    // nothing. Returns the hours simulated. now() is saved, so this works the
    // same right after loading a save.
    GameHours advanceTo(GameHours gameTime);

    ThreatMap& threat() { return threat_; }
    const ThreatMap& threat() const { return threat_; }

    // ----- player commands -----
    DispatchResult dispatch(const DispatchOrder& order);
    bool cancel(CaravanId id);
    // The player reached the ambush; the 3D layer takes over the fight.
    bool playerEngaged(CaravanId id);
    // The 3D fight is over. survival = fraction of cargo that made it.
    // carrierLost: won, but its Brahmin fell: the convoy cannot go on, its cargo is left
    // where it stood (road loot) and the escort goes home.
    bool resolveByPlayer(CaravanId id, bool won, double survival, bool carrierLost = false);
    // The game layer reports how far the player is from a fresh SOS; the deadline
    // becomes now() + sosHoldHours. Returns the new hold, or nothing if the caravan
    // is not waiting for help.
    std::optional<GameHours> setSOSDistance(CaravanId id, double distance, double timescale);

    // troops: soldiers posted there, taken from manpower() (clamped). automatic: built by
    // C.H.A.S.E. (counts toward Balance::autoCheckpointMax, may be stood down).
    std::optional<CheckpointId> addCheckpoint(const std::string& nodeId, double strength = 1.0,
                                              double troops = 0.0, bool automatic = false);
    bool removeCheckpoint(CheckpointId id);

    // Checkpoints the player picks or C.H.A.S.E. builds.
    // Sites: chokepoints nobody holds with some danger, the most dangerous first (worst
    // Threat Index of the roads meeting there), then the ones convoys were hit at most,
    // bridges first.
    std::vector<std::string> checkpointSites() const;
    int siteDanger(const std::string& nodeId) const;  // worst Threat Index there, -1 unknown
    // Index into Balance::checkpointTiers for a site (by its danger), -1 unknown.
    int siteTier(const std::string& nodeId) const;
    // Sends the construction convoy: origin = the paying settlement, cargo = the tier's
    // scrap, escort = the tier's soldiers from the pool. Refused if the site is taken.
    // tier < 0: the one the site's danger recommends (siteTier); any tier may be chosen
    // (advice and a warning, no minimum). An automatic one takes autoConvoyEscort men
    // (the tier's soldiers count among them; men beyond the post's crew come back once it
    // is built) and waits (NoEscort, tried again after Balance::autoConvoyRetryHours)
    // when the reserve cannot spare them (autoConvoySpareMen).
    DispatchResult dispatchBuild(DispatchOrder order, const std::string& siteId, bool automatic, int tier = -1);
    // The chance a convoy with this defense (escort power + carriers' armor) would win an
    // ambush on the worst road of the route, as startAmbush rolls it; 1 if no road on it
    // can be ambushed.
    double routeWinChance(const Route& route, double defense) const;
    // The one rule for convoys the simulation sends by itself (quartermaster runs, shell
    // runs, automatic construction convoys; not the player's, not armies): the escort is
    // sized to the danger of the worst road of the route. autoConvoyEscort = the fewest
    // Minutemen (escortPower at player level 1, x their morale) with whom the convoy wins
    // an ambush there with Balance::autoConvoyMinWin or more: 0 where the carriers alone
    // do, -1 where not even Balance::autoConvoyMaxEscort men would. autoConvoySpareMen =
    // the reserve less Balance::autoConvoyKeepMen kept at home. autoConvoyMayGo: these
    // men are enough. A convoy whose men the reserve cannot spare (or -1) waits
    // (autoConvoyRetryHours).
    int autoConvoyEscort(const Route& route, CarrierKind carrier = CarrierKind::Brahmin,
                         std::uint32_t carriers = 1) const;
    double autoConvoySpareMen() const;
    bool autoConvoyMayGo(const Route& route, double escortMen, CarrierKind carrier = CarrierKind::Brahmin,
                         std::uint32_t carriers = 1) const;
    // The 3D set: the checkpoint nearest to p within radius (nullptr if none), and the
    // way the road runs there (degrees clockwise from north, along the most dangerous
    // road meeting at the node) so the set stands across it.
    const Checkpoint* checkpointNear(Vec2 p, double radius) const;
    double siteHeading(NodeIndex n) const;
    // Why that convoy would be refused (checked before any materials are taken).
    DispatchError buildRefusal(const std::string& originId, const std::string& siteId) const;
    // Owned, unoccupied settlements nearest to a site (they pay the materials).
    std::vector<std::string> checkpointSuppliers(const std::string& nodeId, std::size_t max = 5) const;
    void setAutoCheckpoints(bool on) { autoCheckpoints_ = on; }
    bool autoCheckpoints() const { return autoCheckpoints_; }
    int autoCheckpointCount() const;
    // The sites C.H.A.S.E. may build on now, the most dangerous first; the game layer
    // builds on the first its settlements can pay for. Empty if none (switched off, at
    // the cap, too soon, too few soldiers to spare, nothing dangerous enough). A list
    // returned starts the cooldown: one try a day.
    std::vector<std::string> nextAutoCheckpoints();

    // ----- enemy checkpoints -----
    // Ours or theirs at a node (nullptr if none); Checkpoint::faction tells which.
    const Checkpoint* postAt(const std::string& nodeId) const;
    // The war is tight for a faction: it lost a sector or fought within warTightDays.
    bool warTight(const std::string& faction) const;
    // Sets one up now (console tests; the simulation builds them by itself). tier < 0:
    // by the faction's sector strength.
    std::optional<CheckpointId> addEnemyPost(const std::string& nodeId, const std::string& faction, int tier = -1);
    // Where a faction may have a post: its own ground or nobody's, no other side's living place
    // within postReach (abWon: won from us / walking back into its own: our ground allowed).
    bool postGroundAllows(NodeIndex node, const std::string& faction, bool abWon);
    // What a post does to a convoy of ours there now (by warTight(faction)).
    PostAct postActNow(const Checkpoint& post) const;
    // A post's own defense on the escort-power scale (its men behind sandbags, as a battle on
    // it counts them): a toll post lets an escort of Doctrine::backDownAt x this pass unpaid.
    double postDefense(const Checkpoint& post) const;
    // The player killed its soldiers in 3D: it is ours, manned from the pool (tier
    // troops); nobody to man it = it is destroyed. False if no enemy post there.
    bool postClearedByPlayer(const std::string& nodeId);
    // Its soldiers in 3D were killed by others (creatures, another gang), none by us:
    // the post is overrun and left a wreck, nobody's. False if no enemy post there.
    bool postOverrunInGame(const std::string& nodeId);
    // We blow up our own post: gone, the soldiers come back (a raid on it ends with
    // them falling back in order). False if none of ours there.
    bool scuttleCheckpoint(const std::string& nodeId);
    // How much of a faction is drawn away from this sector by our feints (0..1).
    double diversionAgainst(const std::string& faction, int zone) const;
    // 3D morale: `men` of a faction broke and got away near p. An army's survivors
    // regroup in its nearest sector (Balance::fledStrength each, x retreatShare for
    // the organized, half that for a rabble); creatures never flee. Returns the zone
    // they joined, -1 if none.
    int enemyFled(const std::string& faction, Vec2 p, int men);
    // Manual override (console, terminal): stays until changed. 1.0 restores.
    bool setZoneModifier(const std::string& zoneId, double modifier);
    // Index into threat().zones() of the zone a lair feeds (roads.json "zone", else the
    // nearest zone of its faction that covers it), or -1.
    int zoneOfLair(NodeIndex lair) const;
    int findZone(const std::string& zoneId) const;
    // Display name of a sector: its lair's name (the game's location name), else the id.
    std::string zoneName(int zone) const;
    std::string rawZoneName(int zone) const;

    // ----- war layer -----
    // The player cleared a lair: its sector is the player's until retaken. Organized
    // factions retreat (part of the strength regroups in their nearest sector);
    // `decisive` routs them instead. False if the lair feeds no sector or it is
    // already the player's.
    // plan: how it was taken, when the sim fought it (who gives up depends on it).
    bool lairCleared(const std::string& lairId, bool decisive = false, std::optional<BattlePlan> plan = std::nullopt);
    // The game respawned a lair the player holds: its faction attacks at once.
    bool lairRespawned(const std::string& lairId);
    // The player walks into a lair we hold that the game respawned:
    // with a garrison (>= 1) it is stragglers the garrison cleans out
    // (swept again, returns 1); an empty lair is retaken by attack (lairRespawned, 2);
    // 0 if neither applies.
    int lairFoundRespawned(const std::string& lairId);
    // The same for any sector we hold whose place's people are seen back (notePeopleSeen too).
    int peopleBackInHeldZone(int zone);
    // No man's land. The player cleared a lair in game: its sector is held by nobody
    // (no threat, no enemy moves) until an assault order occupies it without a fight
    // (occupyVacant: the men stay as its garrison) or the game respawns the lair and
    // the old owner is back (vacantRetaken). False if nothing changed.
    bool lairEmptied(const std::string& lairId);
    bool occupyVacant(int zone, double minutemen);
    bool vacantRetaken(const std::string& lairId);
    std::vector<std::string> vacantLairs() const;
    // The same by sector index, for sectors without a lair node (their Location
    // cleared, or "clear": "area"). zoneClearMethod: 0 never (roaming, "none", no way to
    // tell), 1 by its Location, 2 by area, 3 by its lair node.
    bool zoneEmptied(int zone);
    // Several sectors emptied in one pass (the game's cleared flags read together): their
    // survivors never regroup at another of them. Returns those emptied.
    std::vector<int> zonesEmptied(const std::vector<int>& zones);
    bool zoneRetaken(int zone);
    std::vector<int> vacantZones() const;
    int zoneClearMethod(int zone) const;
    // A faction the game does not set against the player (Faction.IsPlayerEnemy):
    // its sectors are left out like another mod's place. Runtime only; the game layer
    // sends it again after a load.
    void setFactionPeaceful(const std::string& faction, bool peaceful);
    // A player sector with an enemy sector within Balance::frontlineGap.
    bool isFrontline(int zone) const;
    // Answers to a ZoneAttacked event. Withdraw: the sector and its checkpoints are
    // lost at once, the garrison returns to the pool. Defend by the player: no
    // auto-resolve, the 3D fight reports back with resolveZoneBattle.
    bool withdrawZone(int zone);
    bool playerDefendsZone(int zone);
    bool resolveZoneBattle(int zone, bool won, double garrisonLost);

    // Manpower: recruits per day = settlements x manpowerPerSettlementDay x (1 + bonus).
    void setRecruitment(int settlements, double bonus);
    double manpower() const { return manpower_; }
    // The reserve's ceiling: Balance::manpowerPerSettlementCap per recruiting
    // settlement, never below Balance::manpowerCap.
    double manpowerLimit() const;
    // Every Minuteman we have: reserve, garrisons, battles, armies on the march.
    double armySize() const;
    // The war grows on both sides: enemy troops x this (Balance::enemyGrowth).
    double enemyScale() const;

    // ----- the arsenal (the war costs things) -----
    double weapons() const { return weapons_; }
    double supplies() const { return supplies_; }
    void addToArsenal(double weapons, double supplies);
    // Credits direct deposits into the arsenal using the same rates as deliver().
    bool recordArsenalDeposit(CargoCategory cat, std::uint32_t count);
    // Share of the army that has a weapon kit (1 if all), and the power that gives:
    // armed + (1 - armed) x Balance::unarmedPower.
    double armedShare() const;
    double armedPower() const;
    // What the last taken sector gave (shown once by the game layer).
    struct Salvage { double weapons = 0.0, supplies = 0.0, recruits = 0.0; int zone = -1; };
    const Salvage& lastSalvage() const { return lastSalvage_; }

    // ----- notable soldiers (war2.cpp) -----
    const std::vector<Soldier>& roster() const { return roster_; }
    const Soldier* soldier(std::uint32_t id) const;
    // Named soldiers in a battle (their ids), for reports and 3D notices.
    std::vector<std::uint32_t> soldiersIn(std::uint32_t battle) const;
    // Adds a named soldier now (console tests; the roster also grows by itself).
    std::uint32_t enlist(Rank rank = Rank::Private);
    // How long each soldier's record is kept: 0 short (8 lines), 1 long (32), 2 full.
    int historyLength() const { return historyLength_; }
    void setHistoryLength(int n);
    std::size_t historyCap() const;
    // Who holds a post (null if nobody): Front (ref ""), Garrison (zone id), Post (node id),
    // Relief (relief id), March (caravan id: the first of them).
    const Soldier* onDuty(Duty d, const std::string& ref = std::string()) const;
    const Soldier* frontCommander() const { return onDuty(Duty::Front); }
    // Appoints a free soldier (or one already holding another post, who leaves it) to the
    // front (Sergeant or higher), a held sector's garrison or one of our posts; whoever held
    // it before is free again. "" done, else why not.
    std::string appoint(std::uint32_t soldier, Duty d, const std::string& ref = std::string());
    // Takes him off his standing post. False if he holds none.
    bool relieve(std::uint32_t soldier);
    // The named soldiers the player picked to go with the next order he sends (up to 3).
    const std::vector<std::uint32_t>& orderPicks() const { return orderPicks_; }
    // Picks or unpicks him; returns whether he is picked now (false also if refused).
    bool toggleOrderPick(std::uint32_t soldier);
    // The next order the player sends takes the picked soldiers (else the best free ones);
    // the front commander's own orders never do. Clear after the order went (or not).
    void usePickedOfficers();
    void clearPendingOfficers() { pendingOfficers_.clear(); }
    // The stance the front commander follows: Off while no one is appointed.
    FrontStance activeFront() const { return frontCommander() ? frontStance_ : FrontStance::Off; }
    // Named soldiers' 3D combat deeds and casualties (war6.cpp).
    bool recordSoldierKill3D(std::uint32_t soldierId, const std::string& victimName, const std::string& locationName);
    bool recordSoldierDeath3D(std::uint32_t soldierId, const std::string& killerName, const std::string& locationName);
    std::vector<std::uint32_t> soldiersForContext(int zone, const std::string& nodeId, std::uint32_t battleId,
                                                  int maxCount) const;
    // The face a named soldier is placed as, chosen once (by the sex of his name, the face fewest
    // of the living wear) and kept for good; 0 for no soldier or no faces in balance.
    std::uint32_t soldierFace(std::uint32_t id);
    // What a named soldier wears (Soldier::outfit); empty for none known. Set keeps at most 32
    // forms, without zeros or repeats; an empty list forgets it (he is dressed again).
    std::vector<std::uint32_t> soldierOutfit(std::uint32_t id) const;
    bool setSoldierOutfit(std::uint32_t id, const std::vector<std::uint32_t>& forms);

    // ----- spies (war2.cpp) -----
    // Sends a free agent on a mission (zone: an enemy sector; node: an occupied
    // settlement for Agitate). Returns the agent id, 0 if refused.
    // agent: the soldier to send (0: the best free one).
    std::uint32_t sendSpy(SpyMission mission, int zone, const std::string& nodeId = std::string(),
                          std::uint32_t agent = 0);
    std::uint32_t sendSpyTo(SpyMission mission, const std::string& target, std::uint32_t agent = 0);
    std::string spyTargetName(const std::string& target) const;
    // Chance (0..1) the mission succeeds with this agent (by rank; harder missions lower).
    double spyChance(SpyMission mission, std::uint32_t agent) const;
    const std::vector<SpyJob>& spyJobs() const { return spyJobs_; }
    bool intelOn(int zone) const;          // recon: numbers exact, their plan known
    double enemySpies() const { return enemySpies_; }  // 0..1: how much of our plans leaks
    // Agents work from Balance::spyHome (the Castle): none until we hold it; lost, the
    // agents out come home.
    bool spiesAvailable() const;
    // The mission can be sent at this sector (Sabotage: only where they keep stores).
    bool spyMissionFits(SpyMission mission, int zone) const;
    // The leader of a sector found by our agent is dead (the game saw him die): the
    // sector is weaker (x 0.75) and the faction shaken. False if not an enemy sector.
    bool leaderKilled(int zone);
    // Fallout4.esm references that may be a sector's leader: the Boss references of its
    // faction's places inside it, nearest the sector's heart first.
    std::vector<std::uint32_t> zoneLeaders(int zone) const;
    // Our agent of that name was killed in a fight the game showed: the named soldier is
    // dead (his mission, if any, ends). False if no such soldier alive.
    bool agentFell(const std::string& name);
    // Our agent of that name was killed by friendly fire: marks fallen, clears duty/picks/spy job,
    // emits SoldierFell with flag = true, and drops battleId's morale by 10 (clamped >= 0).
    bool agentFellByFriendlyFire(const std::string& name, std::uint32_t battleId = 0);
    // The spy job of our agent in an enemy sector (there now: on a mission or staying), null if none.
    const SpyJob* agentIn(int zone) const;
    // Hours an agent takes from the Castle to that sector (0: no sector, or no Castle).
    double agentTravelHours(int zone) const;
    bool agentArrived(const SpyJob& j) const { return now_ >= j.arriveAt; }
    // Strike / Stay hidden for the agent of spyJobs()[index]: hidden, he keeps his cover
    // when we attack his sector. False if that job is not in an enemy sector.
    bool setSpyHidden(std::size_t index, bool hidden);
    // Our agent in that sector comes home (the game found no leader alive for him to stay
    // with). False if none there.
    bool recallAgent(int zone, const std::string& why);
    // Where our agent waits for the player at a sector: from `heart` (their place) out
    // toward `from` (the player), at least minOut, and clear of the ground their people
    // hold (peopleReach round each one standing outdoors, nativeReach round each of their
    // places in the sector); at most maxOut out.
    Vec2 agentWaitPoint(int zone, Vec2 heart, Vec2 from, double minOut, double maxOut) const;
    // Whether anyone of ours sees an attack coming: a manned post near the target or near
    // where they set out, a foothold or lookout on their sector, our scouting on it.
    bool attackSeen(int fromZone, Vec2 target, double nearTarget) const;

    // ----- relief we send (war2.cpp, save v29) -----
    // To a convoy under ambush (caravan id), a settlement of ours under attack (node id)
    // or a sector of ours under attack (zone id): `men` from the reserve (fromZone -1,
    // they set out from our settlement nearest the target) or from the garrison of a
    // sector of ours. Returns the relief id, 0 if refused (nothing under attack there,
    // no men, too late).
    // officer: a free named soldier to lead them (0 none): fewer lost on the way by his
    // rank, and he joins the fight they reach.
    std::uint32_t sendRelief(int kind, const std::string& target, double men, int fromZone, std::uint32_t officer = 0);
    struct OurReliefInfo {
        std::uint32_t id = 0;
        int kind = 0;            // 0 convoy, 1 settlement, 2 sector
        std::string target;      // caravan id, node id or zone id
        double men = 0.0;
        int fromZone = -1;       // -1 the reserve
        Vec2 from, to;
        GameHours arrive = 0.0;
    };
    const std::vector<OurReliefInfo>& ourReliefs() const { return ourReliefs_; }
    // Hours for relief from `fromZone` (-1: the reserve) to reach a point.
    double reliefHours(int fromZone, Vec2 to) const;
    // What sending relief would do (the Relief page): kind/target as sendRelief.
    // where: "Sanctuary -> Red Rocket" for a convoy (its route), else the place's name;
    // hoursLeft: until the attack is settled without help (-1: already fighting, rounds
    // decide); winAlone / winWith: the chance to hold without / with the advised men (a
    // battle under way: a rough share of strength); available: men at the source;
    // advised: the fewest that bring it to reliefAdviceWin (all there are when none do);
    // inTime: they arrive before it is settled.
    struct ReliefAdvice {
        bool ok = false;
        std::string where;
        std::string enemy;
        double hoursLeft = -1.0;
        bool fighting = false;
        double winAlone = 0.0;
        double available = 0.0;
        double hoursThere = 0.0;
        bool inTime = true;
        int advised = 0;
        double winWith = 0.0;
    };
    // men >= 0: winWith is for that many (capped at those available) instead of the advised.
    ReliefAdvice reliefAdvice(int kind, const std::string& target, int fromZone, int men = -1) const;

    // ----- restoring places we hold (restore.cpp, v38) -----
    // A place held a while gets its things back (restore.json: flags by statues, boarded
    // floors, lit lamps, cleaned paintings), one at a time, by a work crew using materials
    // that convoys bring: C.H.A.S.E. sends them from the materials our settlements gather,
    // or the player sends wood, steel, glass, copper or cloth on a convoy of his own.
    // The game layer tells how many of each kind each place has (restore.json), once a load.
    void setRestoreTotals(const std::string& site, int kind, int total);
    const RestorePlace* restorePlace(const std::string& site) const;
    const std::map<std::string, RestorePlace>& restorePlaces() const { return restorePlaces_; }
    // How many of `kind` are back at the site (0 unknown).
    int restoredCount(const std::string& site, int kind) const;
    // The place is ours now (a sector, foothold, post or settlement of ours round it).
    bool restoreHeld(const std::string& site) const;
    // What one more of `kind` needs (vanilla workshop costs).
    static std::array<double, MaterialCount> restoreCost(int kind);
    // Whether that one thing is back.
    bool restoredItem(const std::string& site, int kind, int ordinal) const;
    // The next kind the crew would put back (-1: all done), and whether the materials for
    // it are there.
    int nextRestoreKind(const RestorePlace& p) const;
    // The next thing the crew puts back: the first of the player's "first" not back yet, else
    // flags, debris, boards, furniture, lamps, paintings in their order, skipped ones left out
    // (invalid: nothing left to do).
    RestoreItemId nextRestoreItem(const RestorePlace& p) const;
    // The next `n` things in the crew's order (for what to send them).
    std::vector<RestoreItemId> restoreQueue(const RestorePlace& p, int n) const;
    // The player's order about one thing (false: no such place or thing).
    bool orderRestore(const std::string& site, RestoreItemId item, RestoreOrder order);
    // A thing the game will not let us change (its reference has an enable parent: the engine
    // refuses to disable it): left for good, and no longer counted back if it was (2026-12-06:
    // Faneuil Hall's debris counted 42 of 53 taken away while the pieces stayed). True if changed.
    bool restoreCannotFix(const std::string& site, RestoreItemId item);
    // A place's per-thing marks sized to its totals; where only a count is known (saves
    // before v40) the first ones of the kind are back.
    static void syncRestoreItems(RestorePlace& p);
    void addRestoreMaterials(const std::string& site, int material, double amount);
    const std::array<double, MaterialCount>& materialsReserve() const { return materialsReserve_; }
    // Materials on their way to the site (convoys of C.H.A.S.E.), units in all.
    double restoreMaterialsOnTheWay(const std::string& site) const;

    // ----- enemy plans (war2.cpp) -----
    // The plan an enemy uses against one of our defenses (EnemyPlan in battle.hpp).
    // Chosen when the attack is announced; known in advance with intel nearby.
    std::uint8_t pendingEnemyPlan(int key) const;  // bit 0x80: known in advance
    // Picks it (doctrine weights; their spies favour infiltration) for an attack keyed
    // by zone index or 100000 + settlement node; `warning` gets the scouts' line when known.
    std::uint8_t rollEnemyPlan(const std::string& faction, int key, Vec2 pos, std::string& warning);

    // ----- delegation (war2.cpp) -----
    void setFrontStance(FrontStance s) { frontStance_ = s; }
    FrontStance frontStance() const { return frontStance_; }
    void setAutoGarrison(bool on) { autoGarrison_ = on; }
    bool autoGarrison() const { return autoGarrison_; }

    // ----- relief armies, feints, quartermaster (war3.cpp, save v19) -----
    struct EnemyReliefView {
        std::uint32_t battle = 0;
        int fromZone = -1;      // >= 0 sector index; -2 Brotherhood Prydwen/Airport; -3 Institute CIT
        int targetZone = -1;
        std::string faction;
        std::string fromName;
        double troops = 0.0;
        Vec2 pos{};
        Vec2 fromPos{};
        Vec2 toPos{};
        GameHours hoursLeft = 0.0;
        bool seen = false;
        bool airOrRelay = false;
    };
    std::vector<EnemyReliefView> activeEnemyReliefs() const;
    bool factionDestroyed(const std::string& faction) const;
    // Enemy men on their way to a battle (relief not yet arrived).
    double reliefOnWay(std::uint32_t battle) const;
    // Share (0..1) of a sector's men away helping elsewhere.
    double reliefAway(int zone) const;
    // The attack keyed like rollEnemyPlan (zone, or 100000 + settlement node) is a
    // feint: 0 no, 1 yes, 2 yes and our scouts saw through it.
    int feintAt(int key) const;
    // How readily a faction feints at us (0..1): rises each time we take the bait.
    double feintBait(const std::string& faction) const;
    // Quartermaster: supply runs to the arsenal on their own (off on a new install).
    void setQuartermaster(bool on) { quartermaster_ = on; }
    bool quartermaster() const { return quartermaster_; }
    // Origins (settlement node ids) whose run is due now, safest road first; the game
    // layer packs and dispatches each (Dispatch to Balance::artilleryNode). Empty
    // most of the time; at most once per run interval. Each run takes autoConvoyEscort men
    // for its route (supplyRunEscortFor), one run after another out of autoConvoySpareMen;
    // a run the reserve cannot man is left out; none left: tried again after
    // Balance::autoConvoyRetryHours.
    std::vector<std::string> nextSupplyRuns();
    // The escort men the last nextSupplyRuns gave this origin's run (0 if none).
    double supplyRunEscortFor(const std::string& originId) const;
    GameHours nextSupplyRunAt() const { return nextSupplyRun_; }
    GameHours supplyRetryAt() const { return supplyRetryAt_; }

    // ----- roadside posts, sites (war4.cpp, save v20) -----
    // A place for a post at p on a road: an existing node within roadsideGap, else a new
    // node on the nearest road within roadsideReach. Its id, or "" if no road is near.
    std::string roadsideSite(Vec2 p);
    // Every outdoor place (sites.json); set by the game layer before a load, like zones.
    std::vector<Site>& sites() { return sites_; }
    const std::vector<Site>& sites() const { return sites_; }
    const Site* site(const std::string& id) const;
    // Sites near p (radius), nearest first.
    std::vector<std::string> sitesNear(Vec2 p, double radius) const;
    // Leaves out sites whose skipWith names a loaded plugin (as setModPresent does for zones).
    void setSiteModPresent(const std::string& gate, bool present);
    // x the enemy's attack strength from a faction's developed sites.
    double factionSiteBonus(const std::string& faction) const;
    // Valid enemy targets for covert spy operations (excludes vacant, infestations, machines).
    std::vector<std::string> spyTargets(SpyMission mission = SpyMission::Recon) const;
    // Our soldiers working at our sites (they count in total siteStaff; combat roles count in armySize).
    double siteStaff() const;
    double combatSiteStaff() const;
    // POWs / captives held safely after surrendering near p: adds intel & accelerates prisoner swaps.
    // a_faction: who gave up (raiders, triggermen...): never one that fights to the death.
    int addCaptives(Vec2 p, double n, const std::string& a_faction = "");
    // The sector an assault under way is taking at p (its circle + 3000), -1 none.
    int assaultTaking(Vec2 p) const;
    double captivesIn(int zone) const;
    // Whose people most of a sector's captives are ("" none): their bodies are shown at work.
    std::string captiveFactionIn(int zone) const;
    // Whether a faction's people can ever be taken alive (super mutants, synths and creatures
    // fight to the death; the Institute's scientists are people and give up).
    bool canBeCaptive(const std::string& faction) const;
    // Nerve, mercy & fear reputation (v25).
    double fearOf(const std::string& faction) const;
    double mercy() const { return mercy_; }
    void setMercy(double m) { mercy_ = std::clamp(m, 0.0, 1.0); }
    // Who gives up, the same rule in 3D (MoraleAndCrowd.CanSurrender) and in the sim: the
    // Gunners only when encircled and our mercy is known (>= 0.7; lore: they do not
    // surrender); those whose kind never gives up (super mutants, synths, creatures,
    // zealots, machines) never; the others do. Sets the last few inside giving up and the
    // captives a taken sector yields.
    bool takesCaptivesFrom(const std::string& faction, std::optional<BattlePlan> plan) const;
    void recordCaptiveKilled(const std::string& faction, int count = 1);
    void recordNerveRoute(const std::string& faction);
    // Read-only roadside preview without mutating road graph; rollback an unconfirmed roadside node.
    struct RoadsidePreview {
        std::string existingNode;
        Vec2 pos;
        double heading = 0.0;
        bool valid = false;
    };
    RoadsidePreview previewRoadside(Vec2 p) const;
    bool rollbackRoadside(const std::string& nodeId);

    // ----- provinces (war2.cpp; the War Map's layer) -----
    // A grid of Balance::provinceSide x provinceSide cells over the map; each cell's
    // owner: -1 nobody, 0 us, 1 + zone index of the enemy sector holding it.
    int provinceSide() const { return provinceSide_; }
    const std::vector<std::int16_t>& provinces() const { return provinces_; }
    // Makes sure the grid exists and is drawn: the War Map can open before the first
    // step after loading a save made with another grid size.
    void ensureProvinces();
    // The grid's corners in world units (row 0 is the southern edge, min.y).
    Vec2 provinceMin() const { return provinceMin_; }
    Vec2 provinceMax() const { return provinceMax_; }
    int provinceAt(Vec2 p) const;
    double provinceShareOurs() const;  // share of the claimed cells that are ours
    // The site (index in sites()) whose ground each cell is, -1 none: the map's
    // provinces inside a sector.
    const std::vector<int>& provinceSites() const { return provinceSites_; }
    // The site whose people give each cell its holder (its grounds, where they stand, the
    // land round them), -1 none: the map hides a disguised place's ground by it.
    const std::vector<int>& provinceFrom() const { return provinceFrom_; }
    // A province owner: -1 nobody, 0 us, 1 + zone index (a sector's holder), or
    // kNativeBase + k for a place held by its own people (nativeNames()[k]).
    static constexpr int kNativeBase = 100;
    const std::vector<std::string>& nativeNames() const { return nativeNames_; }
    std::string provinceOwnerName(int owner) const;  // "minutemen", a faction, or ""
    // Draws the grid afresh at the next step (no creeping): when what the game says of
    // the places changed (cleared, found), not the war.
    void markProvincesStale() { provincesFresh_ = true; }
    // Friendly or neutral people (the Brotherhood, Diamond City, settlers...): static
    // default check; isFriendlyNative also honors live Brotherhood/Railroad/Institute standing.
    static bool friendlyNative(const std::string& faction);
    bool isFriendlyNative(const std::string& faction) const;
    // Fog-of-war & disguised sites (v25).
    PlaceKnowledge placeKnowledge(PlaceKind kind, std::size_t index) const;
    void learnSite(std::string_view id, KnowledgeLevel level, std::string_view source,
                   std::string_view holder = {});
    void learnSector(int zone, KnowledgeLevel level, std::string_view source);
    void scoutSector(int zone, std::string_view source);
    void discoverGround(Vec2 position);
    void discoverLocation(std::string_view location);
    Vec2 reportedPosition(Vec2 exact, KnowledgeLevel level) const;
    std::string nodeDisplayName(NodeIndex node) const;
    std::string attackOrigin(int zone, Vec2 destination) const;
    std::uint64_t knowledgeRevision() const { return knowledgeRevision_; }
    void revealSite(const std::string& siteId);
    bool isSiteKnown(std::size_t siteIndex) const;
    bool isSiteKnown(const std::string& siteId) const;
    void revealDisguisedSite(const std::string& siteId);
    bool isSiteDisguised(std::size_t siteIndex) const;
    bool isSiteDisguised(const std::string& siteId) const;
    std::string siteDisplayName(std::size_t siteIndex) const;
    std::string siteDisplayFaction(std::size_t siteIndex) const;

    // ----- influence, supply roads, encirclement (war5.cpp, save v23) -----
    // Influence per cell (owner codes as provinces(), -1 none): the War Map's pale layer
    // under the held ground. Worked out again at most once a game hour.
    const std::vector<std::int16_t>& influence();
    // Cells one of our quiet roads crosses (influence() first): the map shows them ours
    // over ground a place's own people hold (they stay home) or nobody holds.
    const std::vector<char>& ourRoadCells() const { return ourRoads_; }
    // A cell of no man's land: round a place nobody holds since it was cleared (in the
    // game or its sector emptied, not taken since), within Balance::nativeReach.
    bool noMansLand(int cell) const;
    // How far round itself place s holds: Balance::nativeReach, or its own smaller reach.
    double siteOwnReach(std::size_t s) const;
    bool sitePlaceOfZone(std::size_t s, int zone) const;
    // How dangerous a place's own people make the ground round p (0..3): hostile people
    // who stand outdoors (sites.json people, within Balance::peopleReach), 3 for strong
    // ones (super mutants), 1 just beyond. Indoor-only places make nothing outside dangerous.
    int placeDangerAt(Vec2 p, std::span<const std::uint8_t> visibleSites = {}) const;
    // A sector whose own place the game says is cleared is empty (also hourly).
    void syncClearedSectors();
    // The game layer looked where a cleared place's people stood outdoors (the player
    // near): `alive` of its side standing there. Some alive: they are back (the game
    // keeps the cleared flag while outdoor cells respawn); none: cleared again. True if
    // that changed the place.
    bool notePeopleSeen(std::size_t site, int alive);
    // A road as the War Map shows it: 0 ours (our influence, quiet), 1..3 dangerous
    // (by its Threat Index), -1 nothing to show. influence() first.
    int roadState(EdgeIndex e) const;
    // Days a sector has been cut off by roads (0: it is not).
    double encircledDays(int zone) const;
    // Who took an empty place (Site index): "", "minutemen" or a faction.
    std::string siteTakenBy(std::size_t site) const;
    // March arrows: our armies along the road still ahead; enemy relief armies and
    // attacks on us only when known (seen on the way, or intel on where they come from).
    struct MapArrow {
        int owner = 0;  // as provinces(): 0 us, 1 + zone index
        double men = 0.0;
        std::vector<Vec2> path;
    };
    std::vector<MapArrow> mapArrows() const;
    // Armies in the field on the War Map (war7.cpp, save v32): ours on the march or going
    // home beaten, theirs coming at us (seen) or going home beaten. Each holds the ground
    // round it (armyReach x sqrt(men), within armyReachMin..Max) and, on the way out, a
    // corridor back along the road it came by (supply line, corridorReach wide); where
    // the corridor crosses ground the other side holds strongly it is cut.
    struct MapArmy {
        int owner = 0;               // 0 us, 1 + zone index
        double men = 0.0;
        Vec2 pos;
        std::vector<Vec2> trail;     // from where it set out to pos (empty: going home, no line)
        bool cut = false;            // its supply line is cut
        bool home = false;           // beaten, going home
        CaravanId caravan = 0;       // ours on the march
    };
    std::vector<MapArmy> mapArmies() const;
    double armyReach(double men) const;
    // Beaten armies going home (war7.cpp, save v32): ours carry the survivors back to the
    // reserve when they arrive; theirs only show on the map.
    struct Retreat {
        int owner = 0;               // 0 us, 1 + zone index
        double men = 0.0, synths = 0.0;
        Vec2 from, to;
        GameHours leave = 0.0, arrive = 0.0;
    };
    const std::vector<Retreat>& retreats() const { return retreats_; }
    // The supply line of our army on the march is cut.
    bool marchCut(CaravanId id) const;
    // How we defend a battle they brought to us (DefensePlan 0..5). False if not one.
    bool setOurDefense(std::uint32_t battle, int plan);
    // Survivors of a sector an army lost gather in its nearest sector for regroupDays to
    // plan (war7.cpp, v35): they walk there (on the War Map), that sector is stronger
    // meanwhile; the lost sector, if we hold it, else (it lies empty: the game's cleared
    // flag decides who walks in) our held sector nearest it, is counterattacked more often
    // and harder (the gathered men go in); nothing done by the end, they drift away.
    struct Regroup {
        int lost = -1;           // the sector they lost
        int at = -1;             // where they gather
        double extra = 0.0;      // added to its modifier
        GameHours since = 0.0, until = 0.0;
    };
    const std::vector<Regroup>& regroups() const { return regroups_; }
    void regroupFrom(int lostZone, double strength);  // strength = zone strength x modifier moved
    // x the counterattack rate on a sector we hold that they gather to strike (1: none):
    // the sector they lost, or (it lies empty) our held sector nearest to it.
    double regroupAttackFactor(int zone) const;
    // Their attack on it set out: the gathered men go in (x the attack's power), the
    // gathering ends.
    double useRegroup(int zone);
    // A held sector's camp in 3D (camp.hpp): its men (the garrison, at most maxMen) in
    // tents, on bedrolls and at watch posts, sandbags by the watch posts, crates, captives at
    // work, facing the front; the same sector gives the same seed.
    // men >= 0: the camp of that many men instead of the sector's garrison (a preview).
    CampOrder campOrderFor(int zone, int maxMen, int men = -1) const;
    // The sector's own place (index into sites()): the place in its Location or its lair's,
    // else the place nearest its point within 2500; -1 none.
    int ownPlaceOfZone(int zone) const;
    // The place a road node stands at: the place in the node's Location, else the nearest
    // within 1500; -1 none.
    int placeOfNode(NodeIndex n) const;
    // Toward the nearest sector of a side at war with us (game degrees); none when there is none.
    std::optional<double> frontHeadingOf(Vec2 from) const;
    // A post we took empty (postClearedByPlayer): send men from the reserve (its tier's
    // number) from our nearest settlement; they walk there (Balance::retreatSpeed). The
    // hours until they arrive; -1 not an empty post of ours or men already sent, -2 nobody
    // in the reserve.
    double sendMenToPost(const std::string& nodeId);
    const Checkpoint* ourPostAt(const std::string& nodeId) const;
    void stepClaims();  // men arriving at empty posts; empty posts retaken
    // Toward our nearest held sector or settlement (an enemy post faces us); none when none.
    std::optional<double> ourHeadingOf(Vec2 from) const;
    // Other people's ground near p (within r): round each friendly place still lived in and
    // round each of its people standing outdoors (Drumlin Diner's patio): camps and posts keep
    // out of it.
    std::vector<Footprint> yardsNear(Vec2 p, double r) const;
    // The battery that fires on a target (the nearest ready one in range: the Castle or a
    // settlement's), node id; "" none.
    std::string firingBattery(Vec2 target) const;
    // Where our manned posts watch: centre and Balance::intelRange.
    std::vector<std::pair<Vec2, double>> intelRings() const;
    // The owner code of a faction name: 0 us, 1 + a zone of it, kNativeBase + k, -1 none.
    int ownerCode(const std::string& faction) const;
    // Camps another mod gives the Minutemen (footholds.json; You and What Army 2): set by
    // the game layer before a load like sites; `active` from the game (its marker on).
    // Creatures with no place of their kind near (wild.json), set by the game layer at load.
    std::vector<WildPoint>& wild() { return wild_; }
    std::vector<Foothold>& footholds() { return footholds_; }
    // Another mod's war beside ours (other_wars.cpp). Its people settle in a place: the place is
    // theirs and friendly, no target, until they leave. Land the player holds there is ours, and
    // that war defends it: ours starts no attack on it, nor where that war is fighting now. With
    // its raids running it alone attacks our settlements. Locations are "Plugin.esm|0xID".
    std::vector<GuestBase>& guestBases() { return guestBases_; }
    const std::vector<GuestBase>& guestBases() const { return guestBases_; }
    void setGuestActive(std::size_t base, bool active);
    void setOtherWarLand(const std::vector<std::string>& locations);
    void setOtherWarFights(const std::vector<std::string>& locations);
    void setOtherWarRaids(bool running) { otherWarRaids_ = running; }
    bool leftToOtherWar(int zone) const;
    bool settlementLeftToOtherWar(NodeIndex node) const;
    bool siteLeftToOtherWar(const Site& site) const;  // on land held there: no camp, crew or works of ours
    const std::vector<Foothold>& footholds() const { return footholds_; }
    // An active camp of ours within reach of p.
    bool footholdNear(Vec2 p, double reach) const;
    const Foothold* campById(const std::string& id) const;
    const Foothold* occupiedCampNear(Vec2 pos, double range) const;
    std::string campLabel(const Foothold& camp) const;
    bool setCampActive(std::size_t index, bool active);
    void campDefenses(const std::vector<Vec2>& centers, bool unresolved);
    bool retakeCamp(const std::string& id);
    bool campBusy(const Foothold& camp) const;
    // Roads as they run on the map (road_paths.json), set by the game layer at load.
    void setRoadPaths(const std::vector<RoadPath>& paths) { for (const auto& path : paths) graph_.setPath(path); }
    // The way an edge runs, from its node a to b: the map's path if known, else the
    // straight line.
    std::vector<Vec2> edgePath(EdgeIndex e) const;
    // Our men cut off in a sector break out by order: half come home, the sector is lost.
    // False if it is not ours or not cut off.
    bool breakOut(int zone);
    // Our men who gave up while cut off: prisoners at an enemy sector (by index), freed
    // when we take it or it is left empty.
    double prisonersAt(int zone) const;
    // A place's own people the game has done away with (Ironsides dead: the player sided
    // with the scavengers): their places hold nothing. Runtime, sent after each load.
    void setNativeGone(const std::string& native, bool gone);
    // Where a place's leader (a Boss reference, sites.json "boss") is now, from the game
    // (v33). Of the places that share a leader (a ship that moves, the USS Constitution
    // before and after its last voyage), only the one nearest him holds ground.
    void setBossAt(std::uint32_t boss, Vec2 pos);
    void clearBossAt(std::uint32_t boss);
    std::vector<std::uint32_t> sharedBosses() const;  // leaders of more than one place
    bool siteAway(std::size_t site) const;
    void refreshAway();  // sets Site::away from where the leaders are
    // Where the player is (the game layer, every tick): the General in a sector cut off
    // keeps its men going. Not saved.
    void setPlayerSpot(Vec2 p, bool outdoors) {
        playerSpot_ = p;
        playerOutdoors_ = outdoors;
        if (outdoors) discoverGround(p);
    }
    // The sector whose own Location the player is inside (an interior of its place), -1 none.
    // Not saved.
    void setPlayerInsideZone(int zone) {
        if (zone >= 0 && playerInsideZone_ != zone) learnSector(zone, KnowledgeLevel::Found, "Visited");
        playerInsideZone_ = zone;
    }

    // An attack that reaches the place where the player is waits for him (2026-11-29: Faneuil
    // Hall was lost while he slept inside it, fought in rounds within one jump of the clock).
    // At the place: outdoors within the sector's radius / Balance::awaitPlayerReach of a
    // settlement, or inside the sector's own Location. The wait ends when he fights it in 3D
    // (playerDefending), leaves, or after Balance::awaitPlayerTicks game ticks there without
    // fighting (notePlayerTick, once a script tick: a jump of hours counts as one).
    bool playerAtZone(int zone) const;
    bool playerAtSettlement(NodeIndex node) const;
    void notePlayerTick();
    // The sector whose attack has arrived and waits for the player now, -1 none.
    int zoneAttackAtHand() const;
    // An attack waits for the player somewhere he is (sector or settlement): the game wakes
    // him from sleep or a wait. Its place's name in a_where.
    bool attackAtHand(std::string* a_where = nullptr) const;
    // The player left his sector's defense after killing a_share of them: the rest come on
    // and the garrison fights them in rounds. A negative share: the game was loaded mid-fight,
    // nothing is settled and the attack waits for him again.
    bool playerLeavesZoneDefense(int zone, double share);
    // The attackers' head count for a sector under attack (0 if none).
    double zoneAttackers(int zone) const;

    // Live weather and Radio Freedom tactical modifiers (runtime only, not saved).
    void setWeather(WeatherKind w) { weather_ = w; }
    WeatherKind weather() const { return weather_; }
    double weatherVisibilityFactor() const;
    double effectiveAerialReconChance() const;
    double weatherStealthPlanBonus(BattlePlan plan) const;
    double weatherSpyBonus(SpyMission mission) const;
    void setRadioFreedom(bool tuned) { radioFreedom_ = tuned; }
    bool radioFreedom() const { return radioFreedom_; }
    double effectiveCommandDelayHours() const;

    double recruitBonus() const { return recruitBonus_; }
    double recruitmentMultiplier() const;
    // Institute synths: a separate pool, produced at Balance::synthPerDay once the
    // player is the Institute's Director (walk roads after Institute destruction).
    void setSynthProduction(bool on) { synthProduction_ = on; }
    bool synthProduction() const { return synthProduction_; }
    int maxOrderSynths() const;
    double synthTeleportCooldownLeft() const { return std::max(0.0, nextSynthTeleportAt_ - now_); }
    double synthFear() const { return synthFear_; }
    double synthCounter(const std::string& faction) const;

    // Quest factions (round 4). Their zones only threaten while Hostile or as a
    // fading remnant; Friendly Brotherhood/Railroad lower ambush rates; a Hostile
    // Institute raids anywhere; Minutemen artillery helps fights near batteries.
    void setFactionStanding(const std::string& faction, FactionStanding s);
    const FactionState* faction(const std::string& faction) const;
    void setArtillery(bool on) { artillery_ = on; }
    void setArtilleryBatteries(const std::vector<std::string>& settlementNodes);
    void setSettlementArtillery(const std::string& settlementNode, bool hasGuns);
    const std::vector<ArtilleryBattery>& artilleryBatteries() const { return batteries_; }
    bool donateCastleShell(int shells = 1);
    double arsenalShells() const { return arsenalShells_; }
    int totalArtilleryShells() const;
    bool enemyCastleCovers(Vec2 p) const;
    bool artilleryCovers(Vec2 p) const;
    bool batteryReservedForBarrage(Vec2 pos) const;
    // The guns need shells (the game layer counts them at the artillery node's
    // workbench and removes one per ArtilleryFired) and reload after each shot.
    void setArtilleryShells(int shells) { artilleryShells_ = std::max(0, shells); }
    int artilleryShells() const { return artilleryShells_; }
    enum class GunStatus : std::uint8_t { None, OutOfRange, NoShells, Reloading, Ready };
    GunStatus gunStatus(Vec2 target) const;
    GunStatus gunStatus() const;  // ignoring range
    double gunReloadHours() const { return std::max(0.0, artilleryReadyAt_ - now_); }
    // Someone to direct the guns: a checkpoint near the target, or Railroad intel.
    bool spotted(Vec2 target) const;
    // Multiplier on the ambush rate of an edge from friendly factions.
    double ambushRateFactor(const RoadEdge& edge) const;
    // Recomputes InfluenceZone::activity; call after replacing the zones.
    void updateZoneActivity();
    // Another mod's record (InfluenceZone::skipWith, "Plugin.esm|0xID") is loaded or
    // not: sectors that name it are left out. Not saved; set on every game load.
    void setModPresent(const std::string& gate, bool present);

    // ----- battles in rounds (round 5, battle.hpp) -----
    // Operations against an enemy sector, with troops from the pools. Return the
    // battle id, or nothing (not an enemy sector / nobody to send).
    std::optional<std::uint32_t> orderAssault(int zone, double minutemen, double synths, BattlePlan plan);
    std::optional<std::uint32_t> orderRaid(int zone, double minutemen, double synths, BattlePlan plan);
    // Hit the staging area of a coming attack on our sector; a win cancels it.
    std::optional<std::uint32_t> spoilingAttack(int zone, double minutemen, double synths);
    // The plan our garrison uses when the attack on this sector comes.
    bool setDefensePlan(int zone, BattlePlan plan);
    // Orders by radio reach the field after Balance::commandDelayHours (at once if
    // the player is there).
    bool orderPlan(std::uint32_t battle, BattlePlan plan);
    bool orderRetreat(std::uint32_t battle);
    // Send Minutemen from the pool into a battle under way
    // (holotape Battle page): only our attacks and sector defenses (their
    // survivors return to the pool or garrison), not one fought in 3D. They join at
    // once, morale + Balance::reinforceMorale. Returns how many went.
    double reinforceBattle(std::uint32_t battle, double minutemen);
    bool setPlayerPresent(std::uint32_t battle, bool present);
    // Of a sector's people, the share that stays inside its place (sites.json folk of the
    // places that are that sector's); 0 for armies (they hold the field) or not known.
    double zoneInsideShare(int zone) const;  // mapProvinceSites() first
    // One round of a battle whose enemy is partly inside: the yard first, then inside.
    // True when this round took the yard (the rest hold out inside).
    bool fightBattleRound(Battle& b) const;
    // The player inside the place of an assault (its interior). gameHeads: how many of
    // the game's own people live inside (sites.json folk); extrasAlive: how many spawned
    // extras were alive when the player last left (deleted then). What the game layer
    // sets up: the share of the game's people inside already dead (killed meanwhile by
    // our men's hourly rounds) and how many extras to spawn (the sector is stronger than
    // its people, at most Balance::insideExtrasMax). heads = how many should be alive now.
    struct InsideEntry {
        bool ok = false;
        double sweep = 0.0;
        int extras = 0;
        int heads = 0;
    };
    InsideEntry enterInside(std::uint32_t battle, int gameHeads, int extrasAlive);
    // While the player is inside: kills of theirs and our men lost there; cellEmpty = no
    // one of theirs alive where the player stands. 0 = no such battle, 1 = it goes on,
    // 2 = the place is ours (all dead, or the last few gave up: Balance::insideGiveUpShare).
    int insideReport(std::uint32_t battle, int kills, double oursLost, bool cellEmpty);
    // The player came out: the hourly rounds go on with who is left.
    bool leaveInside(std::uint32_t battle);
    const std::vector<Battle>& battles() const { return battles_; }
    const Battle* battle(std::uint32_t id) const;
    // How a battle stands when the player comes on it (for the 3D scene): ourHeading = game
    // degrees from the fight toward the side our men came from (our nearest settlement, the
    // way armies march from; < 0 unknown); progress 0 (just begun) .. 1 (closing in on the
    // last of them); the dead so far on each side; rounds fought.
    struct BattleScene {
        double ourHeading = -1.0;
        double progress = 0.0;
        double oursLost = 0.0;
        double theirsLost = 0.0;
        int round = 0;
    };
    std::optional<BattleScene> battleScene(std::uint32_t id) const;

    // Holotape orders. Kinds of order: Post attacks
    // an enemy checkpoint (node id), Diversion feints at an enemy sector.
    enum class OrderKind : std::uint8_t { Assault, Raid, Liberation, Post, Diversion };
    enum class OrderIssuer { Player, Simulation };
    // Any kind of order: the battle id, or nothing if refused.
    std::optional<std::uint32_t> sendOrder(OrderKind kind, const std::string& target, double minutemen,
                                           double synths, BattlePlan plan, OrderIssuer issuer = OrderIssuer::Player);
    // The order as an army on the march: it leaves the
    // nearest owned settlement with a road to the target, walks there like a convoy
    // (it can be ambushed) and starts the battle on arrival. The march (caravan) id,
    // or nothing if refused; with no settlement to march from the battle starts at
    // once and its id is in *battle.
    std::optional<CaravanId> startMarch(OrderKind kind, const std::string& target, double minutemen, double synths,
                                        BattlePlan plan, std::uint32_t* battle = nullptr,
                                        OrderIssuer issuer = OrderIssuer::Player);
    // Where an order's army goes: the target's node (a sector: its lair, else the
    // crossroads nearest its centre).
    NodeIndex orderTargetNode(OrderKind kind, const std::string& target) const;
    // A battle fought in 3D: while the player fights it
    // the rounds wait; he reports the losses (our men, theirs) and the result: 0 he
    // left (the simulation goes on with what is left), 1 won, 2 lost, 3 our men ran.
    bool takeBattle3D(std::uint32_t id);
    bool resolveBattle3D(std::uint32_t id, double oursLost, double enemyLost, int result);
    // Losses so far in a fight in 3D, applied at once so the Battles page shows them
    // while it lasts; resolveBattle3D then reports only what came after.
    bool battle3DLosses(std::uint32_t id, double oursLost, double enemyLost);
    // A Night raid of ours that has not fought a round waits for dark (no rounds, no
    // 3D fight) while it is day (Balance::nightFrom .. nightTo).
    bool waitingForDark(const Battle& b) const;
    // The player opened fire there while they lay low: they go in now, as a frontal
    // assault (the night is lost). If he clears the sector first (zoneEmptied), an
    // assault lying low walks in and holds it; a raid or feint goes home.
    bool goInNow(std::uint32_t id);
    // Our men killed after a fight is over (lingering, the held camp): the garrison
    // of a sector we hold around p loses them, else the pool. The sector, -1 the pool.
    int menKilled(Vec2 p, double men);
    // Targets for an order, nearest to `from` first: sector ids (enemy sectors) for
    // an assault, raid or diversion, settlement node ids (occupied) for a liberation,
    // enemy post node ids for a post.
    std::vector<std::string> orderTargets(OrderKind kind, Vec2 from) const;
    bool knowsOrderTarget(OrderKind kind, const std::string& target) const;
    // C.H.A.S.E.'s estimate (0..1) that the order would win: the battle is fought out
    // in advance against the enemy numbers spread over the fog of war (intel narrows
    // it). Nothing changes (no troops, no plan memory). -1 if the order is refused.
    double forecastOrder(OrderKind kind, const std::string& target, double minutemen, double synths,
                         BattlePlan plan) const;
    // The plan the battle would really use: a Barrage with no guns in range is fought
    // as a Frontal assault.
    BattlePlan effectiveOrderPlan(OrderKind kind, const std::string& target, BattlePlan plan) const;
    // Plans that suit a kind of order: assault: frontal,
    // flank, encircle, night raid, siege, barrage, feigned retreat; raid: hit and run,
    // ambush, night raid; liberation: frontal, flank, night raid, siege, barrage.
    std::vector<BattlePlan> orderPlans(OrderKind kind) const;
    // Why the order cannot go as set up, "" if it can: a plan that does not suit the
    // order, or an encirclement without Balance::encircleRatio x their numbers.
    std::string orderProblem(OrderKind kind, const std::string& target, double minutemen, double synths,
                             BattlePlan plan) const;
    // Battles under way, oldest first, and where each is fought: a node id
    // (settlement, checkpoint) or the sector's lair node id, "" if none.
    std::vector<std::uint32_t> battleIds() const;
    std::string battlePlace(std::uint32_t id) const;

    void setFieldCommander(FieldCommander c) { commander_ = c; }
    FieldCommander fieldCommander() const { return commander_; }
    bool commanderWounded() const { return commanderWoundedUntil_ > now_; }
    // The field commander went down fighting beside the player in 3D: out for
    // Balance::commanderWoundDays, never killed. False if none leads or already out.
    bool woundCommander();

    // Supply: 1 near home (owned settlements, checkpoints, settlements a convoy
    // reached lately), Balance::outOfSupply beyond.
    void setOwnedSettlements(const std::vector<std::string>& nodeIds);
    const std::vector<NodeIndex>& ownedSettlements() const { return ownedSettlements_; }
    double supplyAt(Vec2 p) const;
    // How well an enemy faction knows a plan (0..1), and a road's ambush memory.
    double planFamiliarity(const std::string& faction, BattlePlan plan) const;
    double routeMemory(EdgeIndex e) const;
    double synths() const { return synths_; }
    void returnSynths(double n);
    // Moves soldiers between the pool and a player sector's garrison (negative =
    // back to the pool). Returns how many actually moved.
    double assignGarrison(int zone, double troops);
    // Soldiers leaving / returning for a 3D fight (assault, escort). take returns how
    // many were available.
    double takeTroops(double troops);
    void returnTroops(double troops);

    // ----- settlements -----
    // Owned settlements (setOwnedSettlements) near an enemy sector get attacked; one
    // that falls is occupied until an assault or the player in 3D frees it.
    const std::vector<SettlementState>& settlements() const { return settlements_; }
    const SettlementState* settlement(const std::string& nodeId) const;
    bool isOccupied(NodeIndex n) const;
    int occupiedCount() const;
    // From the game: the workshop's Defense rating and population.
    bool setSettlementDefense(const std::string& nodeId, double rating, double settlers);
    bool setSettlementHappiness(const std::string& nodeId, double happiness);
    double assignSettlementGarrison(const std::string& nodeId, double troops);
    // The enemy sector next to it attacks now (console tests). False if none in reach.
    bool attackSettlement(const std::string& nodeId);
    // Answer to SettlementAttacked: leave it to them now, the garrison returns.
    bool withdrawSettlement(const std::string& nodeId);
    std::optional<std::uint32_t> orderLiberation(const std::string& nodeId, double minutemen, double synths,
                                                 BattlePlan plan);
    // The player fought the occupiers in 3D: `share` of them died (1 = all, liberated).
    bool damageOccupiers(const std::string& nodeId, double share);
    // Defend in person: while the player is there the attack waits for the 3D fight
    // (resolveSettlementBattle); leaving hands it back to the simulation, weakened by
    // the share of attackers he killed (damageAttackers). On an occupied settlement it
    // marks the 3D liberation fight: no off-screen uprising meanwhile.
    bool playerDefendsSettlement(const std::string& nodeId, bool present);
    // Uprising (package A): an occupied settlement's settlers rise at a small daily
    // chance (Happiness, days occupied) and fight the occupiers in rounds. While the
    // player is there (playerDefendsSettlement) it waits and damageOccupiers decides.
    // Won = liberated; lost = UprisingCrushed. This one starts it now (console tests).
    bool settlementUprising(const std::string& nodeId);
    bool uprisingUnderWay(const std::string& nodeId) const;
    bool resolveSettlementBattle(const std::string& nodeId, bool won);
    bool damageAttackers(const std::string& nodeId, double share);
    // Enemy troops in a coming attack (for the 3D fight), 0 if none.
    double settlementAttackers(const std::string& nodeId) const;

    // A lair taken by an ordered assault: when the player first walks in, its
    // generic enemies are found dead (game layer), then lairSwept.
    bool lairNeedsSweep(const std::string& lairId) const;
    bool lairSwept(const std::string& lairId);
    // The same for a sector with no lair node (swept by its Location or area).
    bool zoneSwept(int zone);
    // Console tests: a held lair waits for a sweep again.
    bool requestSweep(const std::string& lairId);

    const RoadGraph& graph() const { return graph_; }
    const Balance& balance() const { return balance_; }

    // ----- simulation -----
    void advance(GameHours delta);
    std::vector<SimEvent> drainEvents();

    // Raided cargo held at a lair; removed from the ledger when taken, because the
    // game layer then places it on real NPCs / in the boss chest.
    Cargo takeLoot(NodeIndex lair);
    // Cargo creatures left on the road (no lair): the nearest heap within radius of p,
    // taken from the ledger (the game layer puts it in a bag there). Empty if none.
    Cargo takeRoadLoot(Vec2 p, double radius, Vec2* where = nullptr);
    // Where the nearest such heap lies within radius, if any.
    std::optional<Vec2> roadLootNear(Vec2 p, double radius) const;
    // Night (Balance::nightFrom .. nightTo, game time): creatures ambush more.
    bool isNight(GameHours t) const;
    const std::vector<LootEntry>& loot() const { return loot_; }

    const std::vector<Caravan>& caravans() const { return caravans_; }
    Vec2 positionOf(const Caravan& c) const { return caravanPos(c); }
    const Caravan* caravan(CaravanId id) const;
    // Where a convoy (or army on the march) is on its road now.
    std::optional<Vec2> caravanPosition(CaravanId id) const;
    const SimStats& stats() const { return stats_; }

    // Route preview for the terminal, without dispatching.
    std::optional<Route> planRoute(const std::string& originId, const std::string& destId,
                                   CarrierKind carrier) const;

    // ----- persistence -----
    static constexpr std::uint32_t kSaveMagic = 0x434C5044;  // "DPLC"
    static constexpr std::uint32_t kSaveVersion = 47;  // 47 waystations; 46 settlements that told what they know; 45 known places; 44 captives remember who they were; 43 named soldiers' outfits; 42 assault garrison grace period; 41 named soldiers' faces; 40 restored things one by one and the player's crew orders, debris and furniture; 39 convoys past enemy posts (tolls, robbery); 38 restoring places with materials; 37 places whose people are gone outdoors; 36 posts taken empty, men sent, retaken; 35 regrouping after a lost sector; 34 defense plans, battle hours; 33 agents walk there, where leaders are; 32 beaten armies going home; 31 named soldiers' posts, records, picks; 30 agents staying / hidden; 29 unseen attacks, our relief; 28 inside at the start of a battle; 27 the player inside a place (heads); 26 people back at cleared places; 25 nerve/artillery-net/synths/fog/disguise/v5-fixes; 24 prisoners; 23 empty places taken, encirclement; 22 no man's land; 21 captives; 20 roadside nodes, sites; 19 relief armies, feints, quartermaster; 17 arsenal, 18 roster, spies, enemy plans, fronts, provinces;  // 3 war, 4 escorts, 5 morale, 6 factions, 7 battles, 8 settlements, 9 uprisings, 10 gun reload, 11 automatic checkpoints, 12 mothballed, 13 construction, 14 enemy posts, diversions, 15 roamers, 16 marches, 3D battles
    void save(ByteWriter& w) const;
    // On failure the simulation is left empty but valid and false is returned.
    bool load(ByteReader& r);

private:
    Caravan* findCaravan(CaravanId id);
    void stepCaravan(Caravan& c, double dt);
    bool passPost(Caravan& c, NodeIndex n, GameHours when);  // a toll or a robbery at an enemy post
    // faction/attack empty/0: from the edge's dominant zone.
    void startAmbush(Caravan& c, GameHours when, const std::string& faction = {}, double attack = 0.0);
    void resolveAmbush(Caravan& c, bool won, double survival, GameHours when);
    void raid(Caravan& c, GameHours when);
    void deliver(Caravan& c, GameHours when);
    void applyAttrition(Caravan& c, double rate, double dt);
    Vec2 caravanPos(const Caravan& c) const;
    double rateAt(const std::array<double, kThreatLevels>& table, double threat) const;
    void removeFinished();
    void stepWar(double dt);
    void stepFactions(double dt);
    void stepBattles();
    void stepMemory(double dt);
    void stepCheckpoints();
    void stepEnemyPosts(double dt);
    void stepCreatures(double dt);  // infestations creep back, nests grow, roamers move
    void markTight(const std::string& faction);
    bool buildEnemyPost(const std::string& faction, bool tight);
    std::optional<Battle> postBattle(const std::string& nodeId, double minutemen, double synths, BattlePlan plan) const;
    std::optional<Battle> diversionBattle(int zone, double minutemen, double synths, BattlePlan plan) const;
    // Our post at `index` falls to `faction`: theirs if it builds posts, else gone.
    void losePost(std::size_t index, const std::string& faction, int zone, double holders);
    void emitPost(EventType type, NodeIndex node, const std::string& faction, bool flag = false, double ours = 0.0);
    bool siteTaken(NodeIndex n) const;  // a checkpoint there (ours or theirs), or a construction convoy on its way
    std::uint32_t startBattle(Battle b);
    void finishBattle(Battle& b);
    void emitBattle(EventType type, const Battle& b);
    double ourSideOf(Vec2 p) const;
    void paySalvage(int zone, std::optional<BattlePlan> plan = std::nullopt);
    void raidDone(Battle& b);  // a won raid: loot home, the sector weak by what they lost
    // war2.cpp
    void saveV18(ByteWriter& w) const;
    bool loadV18(ByteReader& r);
    void resetV18();
    void stepV18(double dt);              // roster growth, spies, fronts, provinces, daily report
    void battleStartedV18(Battle& b);     // named soldiers posted, enemy plan, enemy spies
    void battleEndedV18(const Battle& b); // xp, promotions, the fallen
    std::string newSoldierName();
    void stepSpies();
    void stepFronts(double dt);
    void stepProvinces(double dt);
    void initProvinces();
    // war3.cpp
    void saveV19(ByteWriter& w) const;
    bool loadV19(ByteReader& r);
    void resetV19();
    void stepV19(double dt);              // relief armies, feints come due
    void battleStartedV19(Battle& b);     // a feint's attackers are quick to break
    void battleEndedV19(const Battle& b); // relief armies go home
    // An attack about to be announced on `key` (zone or 100000 + node): maybe it is a
    // feint; returns x attack power (feintPower if so, else 1).
    double planFeint(const std::string& faction, int key, int fromZone, Vec2 pos);
    void tookBait(int key);               // the player answered the attack on key
    void stepRelief(double dt);
    void stepFeints();
    // war4.cpp
    void saveRoadside(ByteWriter& w) const;  // right after the header (nodes first)
    bool loadRoadside(ByteReader& r);
    void saveV20(ByteWriter& w) const;
    bool loadV20(ByteReader& r);
    void saveV21(ByteWriter& w) const;  // captives
    bool loadV21(ByteReader& r);
    void saveV22(ByteWriter& w) const;  // no man's land
    bool loadV22(ByteReader& r);
    std::vector<std::string> peaceful_;  // runtime: factions not set against the player
    // war5.cpp
    void saveV23(ByteWriter& w) const;
    bool loadV23(ByteReader& r);
    void saveV24(ByteWriter& w) const;  // prisoners
    bool loadV24(ByteReader& r);
    std::vector<std::pair<std::string, double>> prisoners_;  // enemy zone id -> our men held there
    std::vector<Foothold> footholds_;  // from footholds.json; active from the game (not saved)
    std::vector<WildPoint> wild_;      // from wild.json (not saved)
    std::vector<std::string> nativesGone_;  // setNativeGone (not saved)
    Vec2 playerSpot_;
    bool playerOutdoors_ = false;
    int playerInsideZone_ = -1;
    // runtime: script ticks an arrived attack has waited for the player, per zone / settlement
    std::map<int, int> zoneAwaited_;
    std::map<NodeIndex, int> nodeAwaited_;
    bool zoneAwaitsPlayer(int zone) const;
    bool settlementAwaitsPlayer(const SettlementState& s) const;
    GameHours nextRingOrder_ = 0.0;  // the front commander's answer to a ring (not saved)
    void resetV23();
    void stepV23(double dt);           // empty places taken, encirclement
    void computeInfluence();
    void checkEncirclement();
    bool siteEmpty(std::size_t s) const;  // nobody holds it (cleared, or its sector empty)
    // A quest faction at peace with us (friendly or neutral, not destroyed) still holds
    // its sector's place, though the sector makes no war (seen 2026-11-21: Old North
    // Church, the Railroad's, showed "nobody holds it").
    bool friendHoldsZone(const InfluenceZone& z) const;
    // A place's own people the game or the war has done away with: setNativeGone, or a
    // quest faction destroyed (seen 2026-11-21: the Prydwen down, Brotherhood places
    // still coloured).
    bool nativeGone(const std::string& native) const;
    bool cutOff(int zone) const { return encircledDays(zone) > 0.0; }
    std::vector<std::int16_t> influence_;   // not saved
    std::vector<char> ourRoads_;            // per cell: one of our quiet roads crosses it (not saved)
    GameHours influenceAt_ = -1e18;         // not saved
    struct SiteHold {
        GameHours emptySince = -1.0;
        std::string takenBy;
    };
    std::vector<SiteHold> siteHold_;         // per site (saved by id)
    std::vector<GameHours> encircledSince_;  // per zone, -1 not (saved by id)
    std::vector<char> brokeOut_;             // per zone: broke out once while cut off (not saved)
    GameHours nextEncircleCheck_ = 0.0;      // not saved
    GameHours nextRetakeCheck_ = 0.0;        // not saved
    void resetV20();
    void stepSites(double dt);
    void battleStartedV20(Battle& b);      // a base nearby steadies the men
    void battleEndedV20(const Battle& b);  // a hospital nearby saves some of the fallen
    double siteBonusNear(SiteRole role, Vec2 p, double range) const;  // sum of our stages
    double siteAttention(Vec2 p) const;    // x their attack rate near our sites, minus 1
    bool watchCovers(Vec2 p) const;        // one of our lookouts sees this far
    std::string siteOwnerAt(Vec2 p) const; // from the provinces: "", "us" or a faction
    bool buildRoadsidePost(const std::string& faction, bool tight);
    void usePlan(Battle& b, BattlePlan plan);
    // The battle an order would start (troops clamped to the pools), or nothing.
    std::optional<Battle> assaultBattle(int zone, double minutemen, double synths, BattlePlan plan) const;
    std::optional<Battle> raidBattle(int zone, double minutemen, double synths, BattlePlan plan) const;
    std::optional<Battle> liberationBattle(const std::string& nodeId, double minutemen, double synths,
                                           BattlePlan plan) const;
    std::optional<Battle> orderBattle(OrderKind kind, const std::string& target, double minutemen, double synths,
                                      BattlePlan plan) const;
    double fogOfWarAt(Vec2 p) const;
    void takeZone(int zone, bool decisive, std::optional<BattlePlan> plan = std::nullopt);
    bool zoneInBattle(int zone) const;
    double enemyTroops(double attackPower) const;
    double artilleryAt(Vec2 p) const;
    void fireArtillery(Vec2 pos, NodeIndex node, int zone);
    void startCheckpointRaid(std::size_t checkpoint, int zone);
    FactionStanding standingOf(const std::string& faction) const;
    void startZoneAttack(int zone, double rateFactor);
    void loseZone(int zone, bool withdrawn);
    double zoneDefense(int zone) const;
    SettlementState* findSettlement(const std::string& nodeId);
    int settlementFront(NodeIndex n) const;
    double settlementDefense(const SettlementState& s) const;
    bool settlementInBattle(NodeIndex n) const;
    void stepSettlements(double dt);
    void startSettlementAttack(SettlementState& s, int zone);
    void defendSettlement(SettlementState& s);
    void occupy(SettlementState& s, const std::string& faction, double occupiers, bool withdrawn);
    void liberate(SettlementState& s);
    void rise(SettlementState& s);
    Battle* uprisingAt(NodeIndex n);
    void emitSettlement(EventType type, const SettlementState& s, bool flag = false);
    void emitZone(EventType type, int zone, bool flag = false);
    void emit(SimEvent e) { events_.push_back(std::move(e)); }
    void reset();

    RoadGraph& graph_;  // posts on roads add nodes in play (war4.cpp); trimmed back on load
    const Balance& balance_;
    ThreatMap threat_;
    Rng rng_;
    GameHours now_ = 0.0;
    CaravanId nextCaravanId_ = 1;
    CheckpointId nextCheckpointId_ = 1;
    std::vector<Caravan> caravans_;
    std::vector<CaravanId> finished_;
    std::vector<LootEntry> loot_;
    std::vector<SimEvent> events_;
    SimStats stats_;
    double manpower_ = 0.0;
    double weapons_ = 0.0;   // arsenal: weapon kits (v17), set from Balance in the constructor
    double supplies_ = 0.0;  // arsenal: supplies (v17)
    Salvage lastSalvage_;    // not saved
    // v18 (war2.cpp)
    std::vector<Soldier> roster_;
    std::uint32_t nextSoldierId_ = 1;
    std::vector<Retreat> retreats_;               // v32
    std::vector<std::pair<std::uint32_t, Vec2>> bossAt_;  // v33
    std::vector<Regroup> regroups_;                        // v35
    std::vector<int> clearingNow_;                         // zonesEmptied's pass (not saved)
    // ownPlaceOfZone / placeOfNode worked out once (refreshPlaceCache; not saved)
    void refreshPlaceCache() const;
    int findPlaceOfNode(NodeIndex n) const;
    mutable std::vector<int> ownPlaceCache_;
    mutable std::vector<int> nodePlaceCache_;
    mutable double placeCacheKey_ = 0.0;
    mutable bool placeCacheReady_ = false;
    int historyLength_ = 0;                       // v31
    std::vector<std::uint32_t> orderPicks_;       // v31
    std::vector<std::uint32_t> pendingOfficers_;  // the order being sent now (not saved)
    std::vector<SpyJob> spyJobs_;
    std::vector<GameHours> legacyIntelUntil_; // v18-v44 sector recon, migrated on load
    std::vector<GameHours> disinfoUntil_;     // by zone: their reading of our plans is fooled
    double enemySpies_ = 0.2;                 // 0..1
    std::vector<std::pair<int, std::uint8_t>> pendingEnemyPlans_;  // key -> plan
    std::vector<std::pair<NodeIndex, GameHours>> agitated_;
    FrontStance frontStance_ = FrontStance::Off;
    bool autoGarrison_ = false;
    GameHours nextFrontOrder_ = 0.0;
    GameHours nextDailyReport_ = 0.0;
    GameHours nextRosterGrowth_ = 0.0;
    int provinceSide_ = 0;
    std::vector<std::int16_t> provinces_;
    Vec2 provinceMin_, provinceMax_;
    bool provincesFresh_ = false;  // not saved: a loaded grid is never fresh
    // not saved, worked out again when the grid or the sites change
    std::vector<int> provinceSites_;  // per cell: the nearest site, -1 none
    std::vector<int> provincePeople_; // per cell: the site whose people stand there most, -1 none
    std::vector<int> provinceGround_; // per cell: the site whose grounds (Location cells) it lies in, -1 none
    std::vector<std::int16_t> provinceWild_;  // per cell: owner code of stray creatures there, -1 none
    std::vector<int> provinceFrom_;           // per cell: the site that holds it (stepProvinces), -1 none
    std::vector<int> siteZone_;       // per site: the sector it is the place of, -1 none
    std::vector<int> siteNative_;     // per site: index in nativeNames_, -1 none
    std::vector<std::string> nativeNames_;
    std::size_t provinceSitesKey_ = 0;
    void mapProvinceSites();
    // v19 (war3.cpp)
    struct ReliefArmy {
        std::uint32_t battle = 0;
        int fromZone = -1;
        double troops = 0.0;
        double share = 0.0;      // of its sector's men
        GameHours arrive = 0.0;
        bool arrived = false;
        bool seen = false;       // announced on its way
        GameHours departedAt = 0.0;
        int targetZone = -1;
        std::string faction;
        Vec2 fromPos{};
        Vec2 toPos{};
        NodeIndex fromPost = kInvalidNode;
        bool airOrRelay = false;
        bool jammed = false;
    };
    bool pickReliefSource(const std::string& faction, int excludeZone, Vec2 toPos, double enemySize,
                          bool airOrRelay, ReliefArmy& out);
    void dispatchRelief(ReliefArmy r, const Doctrine& d);
    std::vector<ReliefArmy> reliefs_;
    struct FeintPlan {
        std::string faction;
        int fakeKey = -1;        // zone, or 100000 + settlement node
        int realKey = -1;
        int fromZone = -1;       // the sector that strikes
        GameHours realAt = 0.0;
        bool known = false;      // our scouts saw through it
        bool baited = false;     // the player (or his men) answered the feint
    };
    std::vector<FeintPlan> feints_;
    std::vector<std::pair<std::string, double>> feintBait_;  // faction -> 0..1
    bool quartermaster_ = false;
    GameHours nextSupplyRun_ = 0.0;
    GameHours supplyRetryAt_ = -1.0;  // due but no settlement could reach the arsenal: try again then (not saved)
    std::vector<std::pair<std::string, double>> supplyRunMen_;  // last nextSupplyRuns: origin, escort men (not saved)
    bool feintsOff_ = false;  // while the real strike after a feint starts (not saved)
    // v20 (war4.cpp)
    std::size_t baseNodes_ = 0, baseEdges_ = 0;  // the network from roads.json
    std::vector<Site> sites_;
    GameHours nextSiteStep_ = 0.0;               // not saved
    struct CaptiveGroup {
        std::string zone;     // the sector they are held in
        std::string faction;  // v44: who they were ("" from older saves: the sector's old owners)
        double count = 0.0;
    };
    std::vector<CaptiveGroup> captives_;  // v21
    int recruitSettlements_ = 0;
    double recruitBonus_ = 0.0;
    double synths_ = 0.0;
    bool synthProduction_ = false;
    bool artillery_ = false;
    int artilleryShells_ = 0;          // set by the game layer, not saved
    GameHours artilleryReadyAt_ = 0.0; // saved (v10)
    bool autoCheckpoints_ = false;     // off on a new install; saved (v11)
    GameHours autoCheckpointTried_ = -1e9;  // saved (v11)
    std::vector<FactionState> factions_;
    std::set<std::string> modsPresent_;  // setModPresent; not saved

    struct PlanMemory {
        std::string faction;
        std::array<double, kBattlePlanCount> familiarity{};
    };
    std::vector<Battle> battles_;
    std::uint32_t nextBattleId_ = 1;
    std::vector<PlanMemory> planMemory_;
    std::vector<double> routeMemory_;          // per edge
    std::vector<GameHours> lastDelivery_;      // per node, -1 = never
    std::vector<NodeIndex> ownedSettlements_;  // set by the game layer, not saved
    std::vector<SettlementState> settlements_; // one per settlement node
    FieldCommander commander_ = FieldCommander::None;
    GameHours commanderWoundedUntil_ = 0.0;

    // v14: enemy posts (in threat_), when the war is tight per faction, feints.
    std::vector<std::pair<std::string, GameHours>> tightUntil_;
    struct DiversionState {
        std::string faction;
        int zone = -1;         // the sector feinted at (not weakened itself)
        GameHours until = 0.0;
        double share = 0.0;    // of the faction's strength drawn away elsewhere
    };
    std::vector<DiversionState> diversions_;
    std::vector<std::pair<std::string, double>> diversionMemory_;  // how well each faction knows the trick
    double growthSinceRebuild_ = 0.0;  // nests: the threat map is rebuilt when they have grown enough

    // v25: nerve/mercy/fear, per-settlement MinArtillery + Castle arsenal, synth teleport/fear/counter,
    // fog-of-war/disguised sites, raid cooldowns, rebuilt unified threat map.
    void saveV25(ByteWriter& w) const;
    bool loadV25(ByteReader& r);
    void saveV26(ByteWriter& w) const;
    bool loadV26(ByteReader& r);
    void saveV27(ByteWriter& w) const;
    bool loadV27(ByteReader& r);
    void saveV28(ByteWriter& w) const;
    bool loadV28(ByteReader& r);
    // v29 (war2.cpp): attacks nobody saw yet, relief we sent.
    void saveV29(ByteWriter& w) const;
    bool loadV29(ByteReader& r);
    void saveV30(ByteWriter& w) const;
    bool loadV30(ByteReader& r);
    void saveV31(ByteWriter& w) const;
    bool loadV31(ByteReader& r);
    void saveV32(ByteWriter& w) const;
    bool loadV32(ByteReader& r);
    void saveV33(ByteWriter& w) const;
    bool loadV33(ByteReader& r);
    void saveV34(ByteWriter& w) const;
    bool loadV34(ByteReader& r);
    void saveV35(ByteWriter& w) const;
    bool loadV35(ByteReader& r);
    void saveV36(ByteWriter& w) const;
    bool loadV36(ByteReader& r);
    void saveV37(ByteWriter& w) const;
    bool loadV37(ByteReader& r);
    // restore.cpp (v38)
    void saveV38(ByteWriter& w) const;
    bool loadV38(ByteReader& r);
    void saveV39(ByteWriter& w) const;  // convoys' posts passed, the post that stopped one
    bool loadV39(ByteReader& r);
    void saveV40(ByteWriter& w) const;  // restored things one by one, the player's crew orders
    bool loadV40(ByteReader& r);
    void saveV41(ByteWriter& w) const;  // named soldiers' faces (war6.cpp)
    bool loadV41(ByteReader& r);
    void saveV43(ByteWriter& w) const;  // named soldiers' outfits (war6.cpp)
    bool loadV43(ByteReader& r);
    void saveV44(ByteWriter& w) const;  // captives with who they were (war4.cpp)
    bool loadV44(ByteReader& r);
    void syncRestoreItems();  // every place's, after a load
    void stepRestore(double dt);
    void deliverMaterials(Caravan& c, GameHours when);
    void materialsFromCargo(const Caravan& c, GameHours when);  // a convoy of his with wood, steel ...
    std::map<std::string, RestorePlace> restorePlaces_;
    std::array<double, MaterialCount> materialsReserve_{};
    void stepRegroups();
    // war7.cpp: survivors of our beaten attack walk home (from `at`); theirs too (owner).
    void retreatOurs(Vec2 at, double men, double synths);
    void retreatTheirs(int fromZoneOwner, Vec2 at, double men, Vec2 home);
    void stepRetreats();
    // The cells each army holds now (-9999 none, -9998 a gap where its line is cut: the
    // ground shows its holder at once), for stepProvinces.
    std::vector<std::int16_t> armyGround() const;
    // An army of `owner` cannot hold its line at p: the other side's people stand there
    // (for theirs: a manned post of ours, or a sector of ours with a strong garrison).
    bool lineCutAt(int owner, Vec2 p) const;
    std::vector<std::pair<Vec2, bool>> lineSamples(const MapArmy& a) const;
    // Named soldiers (war6.cpp, v31): a line in his record; promotion with its line; the
    // posts whose reason is gone given up (army arrived, sector lost, post gone, relief done).
    Soldier* soldierMut(std::uint32_t id);
    const char* heOf(const Soldier& s) const;
    const char* hisOf(const Soldier& s) const;
    void noteSoldier(Soldier& s, std::string text);
    void promote(Soldier& s, std::uint32_t battle);
    void stepDuties();
    std::string battlePlace(const Battle& b) const;
    // Old saves with a front stance and no front commander: the best named man takes it.
    void appointDefaultFront();
    // A feint ended at a sector where our agent is: he made it look real (war2.cpp).
    void agentInFeint(const Battle& b, bool seenThrough, double share, double known);
    void stepOurReliefs();
    void arriveRelief(OurReliefInfo& r);
    void giveBack(const OurReliefInfo& r, double men);
    void oneInstitute();  // after a load: "synths" -> "institute"
    std::vector<OurReliefInfo> ourReliefs_;
    std::uint32_t nextReliefId_ = 1;
    void resetV25();
    void stepV25(double dt);
    void rebuildThreat();
    int selectArtilleryBattery(Vec2 target) const;
    double useArtilleryAt(Vec2 pos, NodeIndex node, int zone);
    void releaseBattlePostings(std::uint32_t battleId);
    void freeCapturedSpiesIn(int zone);

    double mercy_ = 0.5;
    std::map<std::string, double> fearOfUs_;
    std::vector<ArtilleryBattery> batteries_;
    double arsenalShells_ = 0.0;
    double arsenalProgress_ = 0.0;
    double enemyCastleShells_ = 0.0;
    double enemyCastleProgress_ = 0.0;
    GameHours enemyCastleReadyAt_ = 0.0;
    GameHours nextSynthTeleportAt_ = 0.0;
    double synthFear_ = 0.0;
    std::map<std::string, double> synthCounter_;
    std::map<std::string, GameHours> raidCooldownUntil_;
    std::map<std::string, PlaceKnowledge> knownPlaces_;
    std::uint64_t knowledgeRevision_ = 0;
    std::optional<Vec2> lastDiscoverySpot_;
    bool briefedAtFirstSettlement_ = false;
    GameHours nextLookoutReport_ = 0.0;
    std::string_view placeLocation(PlaceKind kind, std::size_t index) const;
    bool matchesPlace(PlaceKind kind, std::size_t index, std::size_t site, std::string_view location) const;
    std::string placeKey(PlaceKind kind, std::size_t index) const;
    std::size_t mainSite(PlaceKind kind, std::size_t index) const;
    std::uint32_t startSpy(SpyMission mission, int zone, NodeIndex node, std::size_t site, std::uint32_t agent);
    void rememberPlace(const std::string& key, KnowledgeLevel level, std::string_view source,
                       std::string_view holder = {}, GameHours scoutedUntil = 0.0, bool legacy = false);
    void learnNearby(Vec2 origin, double range, int count, KnowledgeLevel level,
                     std::string_view source, std::string_view faction = {});
    void settlementKnowledge(NodeIndex node);
    void learnFromJourney(const Caravan& caravan);
    void updateLookoutKnowledge();
    void migratePlaceKnowledge();
    void saveV45(ByteWriter& w) const;
    bool loadV45(ByteReader& r);
    std::set<std::string> toldSettlements_;  // joined and told us of their neighbours (v46)
    bool settlementsToldBefore_ = false;     // a v45 save: those owned now have told already
    std::vector<GuestBase> guestBases_;      // from guest_bases.json (not saved)
    std::set<std::string> otherWarLand_;     // runtime, from the game (not saved)
    std::set<std::string> otherWarFights_;
    bool otherWarRaids_ = false;
    void resetOtherWar();  // another save: nothing is known of that war until the game says
    void saveV46(ByteWriter& w) const;
    bool loadV46(ByteReader& r);
    void saveCamps(ByteWriter& w) const;
    bool loadCamps(ByteReader& r);
    void campChanged();
    void checkCampRoads();
    std::vector<char> campRoads(NodeIndex source) const;
    void raidCamps(double dt);
    bool campWaits(const Battle& b) const;
    void finishCampBattle(const Battle& b, bool won);
    void clearCampOrders(const std::string& id);
    GameHours nextCampRaid_ = 0.0;
    bool campGrace_ = true;
    bool raidStarted_ = false;

    std::set<std::string> revealedDisguised_;
    WeatherKind weather_ = WeatherKind::Clear;  // runtime only, not saved
    bool radioFreedom_ = false;                 // runtime only, not saved
};

}  // namespace dplc

#pragma once
// Battles fought in rounds. One round = one game
// hour: both sides lose troops by the other's power, morale falls with losses, a
// side that breaks routs. Plans change the numbers; enemies that have seen a plan
// too often are ready for it, and a familiar trick backfires.

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>

#include "dplc/balance.hpp"
#include "dplc/rng.hpp"
#include "dplc/types.hpp"

namespace dplc {

enum class BattlePlan : std::uint8_t {
    Frontal,
    Flank,
    Encircle,       // the enemy cannot rout: it fights to the end
    Ambush,         // trick
    HitAndRun,      // short: breaks off after a few rounds
    FeignedRetreat, // trick
    NightRaid,
    Barrage,        // needs artillery; heavy first round
    Siege,          // slow and cheap; the enemy starves
    Count
};
inline constexpr std::size_t kBattlePlanCount = static_cast<std::size_t>(BattlePlan::Count);

const char* planName(BattlePlan p);
const char* planBlurb(BattlePlan p);  // one plain line for the holotape (system text)
bool isTrick(BattlePlan p);

struct PlanSpec {
    double attack;          // x our power
    double losses;          // x our losses
    double enemyMoraleHit;  // x enemy morale loss
    double minutemen;       // affinity: x power of Minutemen and settlers
    double synths;          // affinity: x power of synths
    int maxRounds;          // the battle ends (undecided) after this many rounds
};
const PlanSpec& planSpec(BattlePlan p);

enum class BattleKind : std::uint8_t {
    ZoneDefense,       // an enemy counterattack on a sector we hold
    Assault,           // we attack an enemy sector
    Raid,              // we hit an enemy sector's supply (a few rounds)
    CheckpointDefense, // an enemy raid on one of our checkpoints
    Spoiling,          // we hit the staging area of a coming attack
    SettlementDefense, // an enemy attack on one of our settlements (node)
    Liberation,        // we free an occupied settlement (node)
    Uprising,          // its settlers rise against the occupiers (node); waits while the player is there
    PostAssault,       // we attack an enemy checkpoint (node); won = it is ours (or they blow it up)
    Diversion,         // a feint on an enemy sector: it draws their strength from elsewhere
};
inline constexpr BattleKind kLastBattleKind = BattleKind::Diversion;

enum class BattleOutcome : std::uint8_t {
    Ongoing,
    Won,       // the enemy is destroyed, routed or gave up
    Lost,      // we are destroyed or overrun
    Routed,    // our side broke and ran
    Withdrew,  // we fell back in order (ordered, or the clock ran out on an attack)
};

struct Battle {
    std::string camp;  // an off-road post, keyed separately from road nodes
    int campWait = 0;
    std::uint32_t id = 0;
    BattleKind kind = BattleKind::ZoneDefense;
    int zone = -1;
    NodeIndex node = kInvalidNode;  // checkpoint battles
    std::string faction;            // the enemy
    Vec2 pos;

    // Our side
    double minutemen = 0.0;   // Minutemen, garrison or settlers (people)
    double synths = 0.0;
    double morale = 50.0;     // people only; synths do not care
    double fixedDefense = 0.0;  // checkpoints, walls (defense battles); take their share of hits, worn down
    double artillery = 0.0;   // power of a barrage (0 = none in range)
    double supply = 1.0;      // x our power
    double moraleBonus = 0.0; // General or Preston present, added once at the start
    bool playerPresent = false;

    // Enemy side
    double enemy = 0.0;       // troops
    // Of `enemy`, those inside their place (an assault on a place whose people stay
    // partly indoors, sites.json folk): the yard is fought first, then inside (v26).
    double enemyInside = 0.0;
    double enemyOutside() const { return std::max(0.0, enemy - std::min(enemyInside, enemy)); }
    bool fightingInside() const { return enemyInside >= 0.5 && enemyOutside() < 0.5; }
    // The player inside their place (its interior): the game's own fight there decides,
    // no hourly inside rounds meanwhile (refreshed by the game layer; not saved).
    GameHours playerInsideUntil = -1.0;
    // How many of the game's people inside stand for `enemyInside` (set when the player
    // first goes in; < 0 not yet), what each is worth in troops, and how many there were
    // then (v27).
    double insideHeads = -1.0;
    // enemyInside when the battle began (v28): what the game's own people inside stand for
    // before any fight there (none of them found dead until the war's rounds fought inside).
    double insideOriginal = 0.0;
    double insideWeight = 0.0;
    double insideStartHeads = 0.0;
    double enemyMorale = 60.0;
    bool enemyRouted = false;
    bool enemyNoRout = false; // mindless, mechanical or zealot enemies fight to the death
    bool teleported = false;  // Institute synth teleport strike (no reinforcements)

    BattlePlan plan = BattlePlan::Frontal;
    BattlePlan pendingPlan = BattlePlan::Frontal;
    GameHours pendingAt = -1.0;  // < 0: no order on the way
    bool retreatOrdered = false;
    GameHours retreatAt = -1.0;
    double planFactor = 1.0;     // from the enemy's familiarity, fixed when a plan starts
    bool backfire = false;

    int round = 0;
    GameHours nextRound = 0.0;
    bool in3D = false;           // the player fights it in 3D: no rounds meanwhile (v16)
    double startMinutemen = 0.0, startSynths = 0.0, startEnemy = 0.0;
    BattleOutcome outcome = BattleOutcome::Ongoing;
    std::string note;            // what happened in the last round (battleNote), not saved
    std::uint8_t enemyPlan = 0;  // EnemyPlan when they attack us; DefensePlan when we attack (v18, saved apart)
    bool enemyKnown = false;     // our scouts or spies saw it coming
    int hours = 0;               // hours since it began, 3D hours too (v34): relief comes by them
    std::uint8_t ourDefense = 0; // DefensePlan when they attack us (v34): how we defend

    bool hasPeople() const { return minutemen > 0.0; }
    double ours() const { return minutemen + synths; }
};

// One round. Returns the outcome after it (also stored in b.outcome).
BattleOutcome fightRound(Battle& b, const Balance& bal);

// How much of a plan still works against an enemy that has seen it (familiarity
// 0..1): 1 - 0.5 x familiarity; a trick seen often (> 0.5) backfires (x0.5).
double planEffect(BattlePlan p, double familiarity, bool& backfire);

// The enemy's plan when it attacks us, by doctrine.
enum class EnemyPlan : std::uint8_t { Assault, Flank, Swarm, Siege, Infiltrate, Count };
const char* enemyPlanName(EnemyPlan p);
// x the enemy's power this round, by its plan against our plan; known in advance
// (intel) it is 15% weaker. Siege: weaker blows (x0.7) but our morale drains.
double enemyPlanEdge(EnemyPlan p, BattlePlan ours, bool known);

// How they defend when we attack, by doctrine (2026-11-22: before, they always just
// stood): Stand (as before), Hold (dug in: harder, hold to lower morale, call relief at
// once), Ambush (they knew we were coming: the first hour hurts), FallBack (give ground,
// then an inner line), Sally (come out to meet us: our nerve suffers), Scatter (a rabble:
// weaker, breaks early).
enum class DefensePlan : std::uint8_t { Stand, Hold, Ambush, FallBack, Sally, Scatter, Count };
const char* defensePlanName(DefensePlan p);
// x their power this round, by their plan against ours.
double defensePlanEdge(DefensePlan p, BattlePlan ours, int round);
// x the morale they break at.
double defenseRoutMult(DefensePlan p);
// One plain line for the round when their plan shows (round 2 of our attack).
const char* defensePlanLine(DefensePlan p);
// The same plans for us when they attack (2026-11-22): x our power against their plan
// (their EnemyPlan read as the attack it is), and the line for round 2 of our defense.
// An ambush works only if we knew they were coming (else we just stand).
double ourDefenseEdge(DefensePlan p, EnemyPlan theirs, int round, bool known);
const char* ourDefenseLine(DefensePlan p);
const char* ourDefenseName(DefensePlan p);

// The round report tells what happened, not only
// numbers. One plain system line (<= 60 chars, ASCII) for the round just fought:
// `before` is the battle before fightRound, `after` after it. `ourSide` is the compass
// heading (degrees, 0 = north) from the battle to where our men came from, < 0 if
// unknown. A flank comes in from the side (ourSide + 90).
std::string battleNote(const Battle& before, const Battle& after, double ourSide);
// "north", "north-east", ... for a heading in degrees.
const char* compassWord(double heading);

}  // namespace dplc

#include "dplc/battle.hpp"

#include <algorithm>
#include <cmath>

namespace dplc {

namespace {

//                         attack losses moraleHit mm    synth maxRounds
const PlanSpec kPlans[] = {
    /* Frontal        */ {1.00, 1.20, 1.0, 0.85, 1.20, 12},
    /* Flank          */ {1.05, 1.05, 1.2, 1.00, 1.00, 12},  // 2026-11-13: was 1.15/1.00/1.5, better than Frontal in everything
    /* Encircle       */ {1.10, 1.10, 1.2, 0.95, 1.15, 16},
    /* Ambush         */ {1.40, 0.70, 1.5, 1.25, 0.90, 6},
    /* HitAndRun      */ {0.80, 0.50, 1.0, 1.25, 0.80, 3},
    /* FeignedRetreat */ {1.60, 0.80, 2.0, 1.20, 0.80, 6},
    /* NightRaid      */ {1.30, 0.80, 1.3, 1.15, 0.90, 6},
    /* Barrage        */ {1.00, 0.90, 1.4, 1.00, 1.00, 12},  // 2026-11-22: was 2.0 (they always routed)
    /* Siege          */ {0.50, 0.30, 0.8, 0.90, 1.20, 48},
};
static_assert(sizeof(kPlans) / sizeof(kPlans[0]) == kBattlePlanCount);

double moraleMult(double morale) {
    return 0.75 + 0.5 * std::clamp(morale, 0.0, 100.0) / 100.0;
}

}  // namespace

const char* planName(BattlePlan p) {
    static const char* names[] = {"Frontal assault", "Flank",       "Encircle",
                                  "Ambush",          "Hit and run", "Feigned retreat",
                                  "Night raid",      "Barrage",     "Siege"};
    const auto i = static_cast<std::size_t>(p);
    return i < kBattlePlanCount ? names[i] : "?";
}

const char* planBlurb(BattlePlan p) {
    static const char* blurbs[] = {
        "Straight at them. Simple, costly.",
        "Split up, hit their side. Learned fast.",
        "Surround them: none escape. Needs numbers.",
        "Wait for them in cover. Short.",
        "Strike and pull out. Very short.",
        "Fall back, draw them out, turn on them.",
        "Attack in the dark. Short.",
        "Castle guns first, then the assault.",
        "Cut them off and wait. Slow, cheap.",
    };
    const auto i = static_cast<std::size_t>(p);
    return i < kBattlePlanCount ? blurbs[i] : "";
}

bool isTrick(BattlePlan p) {
    return p == BattlePlan::Ambush || p == BattlePlan::FeignedRetreat || p == BattlePlan::NightRaid;
}

const PlanSpec& planSpec(BattlePlan p) {
    const auto i = static_cast<std::size_t>(p);
    return kPlans[i < kBattlePlanCount ? i : 0];
}

double planEffect(BattlePlan p, double familiarity, bool& backfire) {
    const double f = std::clamp(familiarity, 0.0, 1.0);
    backfire = (isTrick(p) || p == BattlePlan::Flank) && f > 0.5;
    if (backfire) return p == BattlePlan::Flank ? 0.7 : 0.5;  // a read flank: they guard that side
    return 1.0 - 0.5 * f;
}

const char* enemyPlanName(EnemyPlan p) {
    static const char* names[] = {"a straight assault", "a flank attack", "a swarm from all sides", "a siege",
                                  "infiltration"};
    const auto i = static_cast<std::size_t>(p);
    return i < static_cast<std::size_t>(EnemyPlan::Count) ? names[i] : "?";
}

double enemyPlanEdge(EnemyPlan p, BattlePlan ours, bool known) {
    double edge = 1.0;
    switch (p) {
        case EnemyPlan::Flank:  // a ring or our own flank meets it; a straight line is turned
            edge = ours == BattlePlan::Encircle || ours == BattlePlan::Flank ? 0.8
                   : ours == BattlePlan::Frontal                           ? 1.25 : 1.05;
            break;
        case EnemyPlan::Swarm:  // many small groups: a line holds, a thin ring breaks
            edge = ours == BattlePlan::Frontal ? 0.85 : ours == BattlePlan::Encircle ? 1.2 : 1.0;
            break;
        case EnemyPlan::Siege:  // they wait; a sally hurts them
            edge = ours == BattlePlan::HitAndRun || ours == BattlePlan::NightRaid ? 0.55 : 0.7;
            break;
        case EnemyPlan::Infiltrate:
            edge = known ? 0.8 : 1.3;
            break;
        default: break;
    }
    return known ? edge * 0.85 : edge;
}

const char* defensePlanName(DefensePlan p) {
    static const char* names[] = {"to stand and fight", "to hold, dug in", "an ambush", "to fall back to an inner line",
                                  "to come out at us", "to scatter"};
    const auto i = static_cast<std::size_t>(p);
    return i < static_cast<std::size_t>(DefensePlan::Count) ? names[i] : "?";
}

double defensePlanEdge(DefensePlan p, BattlePlan ours, int round) {
    switch (p) {
        case DefensePlan::Hold:  // dug in: shells and hunger find fixed positions
            return ours == BattlePlan::Barrage || ours == BattlePlan::Siege ? 0.9 : 1.2;
        case DefensePlan::Ambush:  // waiting for us: the first hour hurts, a wide move less
            if (round > 1) return 1.0;
            return ours == BattlePlan::Flank || ours == BattlePlan::Encircle ? 1.15 : 1.5;
        case DefensePlan::FallBack:  // ground given, then an inner line (a ring leaves no way back)
            if (ours == BattlePlan::Encircle) return 0.9;
            return round <= 2 ? 0.8 : 1.25;
        case DefensePlan::Sally:  // they come out: good against men digging in, bad into a trap
            if (ours == BattlePlan::Ambush || ours == BattlePlan::FeignedRetreat) return 0.85;
            return ours == BattlePlan::Siege || ours == BattlePlan::Barrage ? 1.25 : 1.1;
        case DefensePlan::Scatter: return 0.85;
        default: return 1.0;
    }
}

double defenseRoutMult(DefensePlan p) {
    switch (p) {
        case DefensePlan::Hold: return 0.5;     // they hold on long after others would run
        case DefensePlan::Scatter: return 1.5;  // a rabble runs early
        case DefensePlan::Sally: return 0.8;
        default: return 1.0;
    }
}

const char* defensePlanLine(DefensePlan p) {
    switch (p) {
        case DefensePlan::Hold: return "They hold their positions, dug in.";
        case DefensePlan::Ambush: return "They were waiting for us.";
        case DefensePlan::FallBack: return "They give ground, back to an inner line.";
        case DefensePlan::Sally: return "They come out to meet us.";
        case DefensePlan::Scatter: return "They scatter under our fire.";
        default: return "";
    }
}

double ourDefenseEdge(DefensePlan p, EnemyPlan theirs, int round, bool known) {
    if (p == DefensePlan::Ambush && !known) return 1.0;  // nobody to wait for: we just stand
    // their attack read as one of ours, so one table serves both sides
    BattlePlan as = BattlePlan::Frontal;
    switch (theirs) {
        case EnemyPlan::Flank: as = BattlePlan::Flank; break;
        case EnemyPlan::Swarm: as = BattlePlan::Encircle; break;
        case EnemyPlan::Siege: as = BattlePlan::Siege; break;
        case EnemyPlan::Infiltrate: as = BattlePlan::NightRaid; break;
        default: break;
    }
    return defensePlanEdge(p, as, round);
}

const char* ourDefenseLine(DefensePlan p) {
    switch (p) {
        case DefensePlan::Hold: return "We hold our positions, dug in.";
        case DefensePlan::Ambush: return "We were waiting for them.";
        case DefensePlan::FallBack: return "We give ground, back to an inner line.";
        case DefensePlan::Sally: return "We go out to meet them.";
        case DefensePlan::Scatter: return "Our men scatter and fight on alone.";
        default: return "";
    }
}

const char* ourDefenseName(DefensePlan p) {
    static const char* names[] = {"Stand and fight", "Hold, dug in", "Ambush (needs warning)", "Fall back to an inner line",
                                  "Sally out", "Scatter"};
    const auto i = static_cast<std::size_t>(p);
    return i < static_cast<std::size_t>(DefensePlan::Count) ? names[i] : "?";
}

const char* compassWord(double heading) {
    static const char* words[] = {"north", "north-east", "east", "south-east",
                                  "south", "south-west", "west", "north-west"};
    double h = std::fmod(heading, 360.0);
    if (h < 0.0) h += 360.0;
    return words[static_cast<int>((h + 22.5) / 45.0) % 8];
}

std::string battleNote(const Battle& before, const Battle& after, double ourSide) {
    const std::string from = ourSide >= 0.0 ? std::string(" from the ") + compassWord(ourSide) : std::string();
    const std::string side = ourSide >= 0.0 ? std::string(" from the ") + compassWord(ourSide + 90.0) : std::string();
    switch (after.outcome) {
        case BattleOutcome::Won:
            return after.enemyRouted ? "They break and run. The field is ours." : "The last of them fall. The field is ours.";
        case BattleOutcome::Lost: return "Our line is overrun.";
        case BattleOutcome::Routed: return "Our men break and run.";
        case BattleOutcome::Withdrew: return "We fall back in order.";
        default: break;
    }
    const double ourLoss = before.ours() - after.ours();
    const double enemyLoss = before.enemy - after.enemy;
    const bool changed = before.round > 0 && before.plan != after.plan;
    const bool defending = after.kind == BattleKind::ZoneDefense || after.kind == BattleKind::CheckpointDefense ||
                           after.kind == BattleKind::SettlementDefense;
    if (defending && after.round == 1 && after.enemyPlan != 0)
        return std::string(after.enemyKnown ? "As our scouts said: " : "They come at us with ") +
               enemyPlanName(static_cast<EnemyPlan>(std::min<std::uint8_t>(after.enemyPlan, 4))) + ".";
    if (after.round == 1 || changed) {
        switch (after.plan) {
            case BattlePlan::Frontal: return "Our line goes straight at them" + from + ".";
            case BattlePlan::Flank:
                if (defending) return "The flank group hits them" + side + ".";
                return after.backfire ? "They saw the flank coming. The flank group is caught."
                                      : "Our main group holds their eyes. The flank group goes round.";
            case BattlePlan::Encircle: return "We close the ring around them. None will escape.";
            case BattlePlan::Ambush:
                return after.backfire ? "They saw the ambush coming." : "The ambush springs. They walk into our fire.";
            case BattlePlan::HitAndRun: return "We strike fast" + from + ", ready to pull out.";
            case BattlePlan::FeignedRetreat:
                return after.backfire ? "We fall back. They do not take the bait." : "We fall back. They give chase.";
            case BattlePlan::NightRaid:
                return after.backfire ? "Flares go up. They expected a night raid." : "We go in under cover of night.";
            case BattlePlan::Barrage:
                return after.artillery > 0.0 ? "Shells fall on their positions." : "No guns in range. We go in on foot.";
            case BattlePlan::Siege: return "We cut their roads and dig in.";
            default: break;
        }
    }
    if (after.plan == BattlePlan::FeignedRetreat && after.round == 2 && !after.backfire)
        return "We turn on them as they chase.";
    if (after.plan == BattlePlan::Flank && !defending && after.round == 2 && before.plan == BattlePlan::Flank)
        return after.backfire ? "The flank group joins the line, battered." : "The flank group hits them" + side + ".";
    if (!defending && after.round == 2 && after.enemyPlan != 0)  // how they defend shows
        return defensePlanLine(static_cast<DefensePlan>(std::min<std::uint8_t>(after.enemyPlan, 5)));
    if (defending && after.round == 2 && after.ourDefense != 0)  // how we defend
        return ourDefenseLine(static_cast<DefensePlan>(std::min<std::uint8_t>(after.ourDefense, 5)));
    if (after.plan == BattlePlan::Siege) {
        if (after.enemyMorale < 30.0 && before.enemyMorale >= 30.0)
            return "Hunger breaks them; they are wavering.";
        if (after.hasPeople() && after.morale < 30.0 && before.morale >= 30.0)
            return "Our men are wavering.";
        if (ourLoss > 1.5 * enemyLoss) return "They are bleeding us.";
        if (after.enemy < before.enemy && after.enemyMorale < before.enemyMorale)
            return "They starve and lose heart behind walls.";
        if (enemyLoss <= ourLoss) return "They grow hungry behind their walls.";
    }
    if (after.enemyMorale < 30.0 && before.enemyMorale >= 30.0) return "They are wavering.";
    if (after.hasPeople() && after.morale < 30.0 && before.morale >= 30.0) return "Our men are wavering.";
    if (enemyLoss > 1.5 * ourLoss) return "We are winning the exchange.";
    if (ourLoss > 1.5 * enemyLoss) return "They are bleeding us.";
    return "Hard fighting. No ground given.";
}

BattleOutcome fightRound(Battle& b, const Balance& bal) {
    if (b.outcome != BattleOutcome::Ongoing) return b.outcome;
    const PlanSpec& spec = planSpec(b.plan);
    ++b.round;
    ++b.hours;

    // Ordered retreat: in order if morale holds (or only synths), else a rout.
    if (b.retreatOrdered) {
        const bool rout = b.hasPeople() && b.morale < bal.routMorale;
        const double loss = rout ? bal.battleRoutLoss : bal.battleRetreatLoss;
        b.minutemen *= 1.0 - loss;
        b.synths *= 1.0 - loss;
        b.outcome = rout ? BattleOutcome::Routed : BattleOutcome::Withdrew;
        return b.outcome;
    }

    const bool defending = b.kind == BattleKind::ZoneDefense || b.kind == BattleKind::CheckpointDefense ||
                           b.kind == BattleKind::SettlementDefense;
    // Flank (our attack): the main group fights alone while the flank group goes
    // round; a flank they read catches that group on the way.
    double split = 1.0;
    if (b.plan == BattlePlan::Flank && !defending && b.round <= bal.flankDelayRounds) {
        split = std::clamp(bal.flankMainShare, 0.0, 1.0);
        if (b.round == 1 && b.backfire) {
            const double caught = std::clamp(bal.flankCaughtLoss, 0.0, 1.0);
            b.minutemen *= 1.0 - caught;
            b.synths *= 1.0 - caught;
        }
    }
    // Siege: cut them off from supplies; defenders starve and lose morale each hour.
    if (b.plan == BattlePlan::Siege && b.enemy > 0.0) {
        b.enemy = std::max(0.0, b.enemy * (1.0 - bal.siegeAttritionPerRound));
        b.enemyMorale = std::max(0.0, b.enemyMorale - bal.siegeMoraleDrain);
    }
    // How we defend, against their plan (defenses only).
    const auto ourDef = static_cast<DefensePlan>(std::min<std::uint8_t>(b.ourDefense, 5));
    const double defEdge = defending ? ourDefenseEdge(ourDef, static_cast<EnemyPlan>(std::min<std::uint8_t>(b.enemyPlan, 4)),
                                                      b.round, b.enemyKnown)
                                     : 1.0;
    const double factor = b.planFactor * b.supply * split * defEdge;
    const double ours = (b.minutemen * spec.minutemen * moraleMult(b.morale) +
                         b.synths * spec.synths) * bal.troopPower * spec.attack * factor +
                        b.fixedDefense +
                        (b.round == 1 && b.plan == BattlePlan::Barrage ? b.artillery : 0.0);
    const auto enemyPlan = static_cast<EnemyPlan>(std::min<std::uint8_t>(b.enemyPlan, 4));
    // one of theirs against one of ours: hits that much harder and takes that much more killing
    const double unit = std::max(0.1, bal.doctrine(b.faction).unitPower);
    const auto defense = static_cast<DefensePlan>(std::min<std::uint8_t>(b.enemyPlan, 5));
    const double theirs = b.enemy * unit * bal.troopPower * moraleMult(b.enemyMorale) *
                          (defending ? enemyPlanEdge(enemyPlan, b.plan, b.enemyKnown)
                                     : defensePlanEdge(defense, b.plan, b.round));
    if (defending && enemyPlan == EnemyPlan::Siege && b.hasPeople()) b.morale -= 3.0;  // hunger, nerves
    if (!defending && defense == DefensePlan::Sally && b.hasPeople()) b.morale -= 2.0;  // they come at us
    if (defending && ourDef == DefensePlan::Sally) b.enemyMorale -= 2.0;               // we go out at them

    const double enemyLoss = std::min(b.enemy, ours * bal.battleLethality / unit);
    // Walls, turrets and posts (fixedDefense) take their share of the enemy's fire, as
    // many defenders as they are worth (fixedDefense / troopPower), and are worn down by
    // it; the people behind them take the rest. With nobody behind them they still fall.
    // (Seen 2026-11-27: a settlement shown at 55% fell in its first hour, every hit on its
    // few settlers, none on its turrets.)
    const double hits = theirs * bal.battleLethality * spec.losses;
    const double wallMen = b.fixedDefense > 0.0 ? b.fixedDefense / std::max(0.1, bal.troopPower) : 0.0;
    const double peopleShare = b.ours() + wallMen > 0.0 ? b.ours() / (b.ours() + wallMen) : 1.0;
    const double ourLoss = std::min(b.ours(), hits * peopleShare);
    if (wallMen > 0.0) b.fixedDefense = std::max(0.0, b.fixedDefense - hits * (1.0 - peopleShare) * bal.troopPower);
    const double ourTotal = b.ours();
    if (ourTotal > 0.0) {  // losses split between people and synths by their share
        const double synthShare = b.synths / ourTotal;
        b.synths = std::max(0.0, b.synths - ourLoss * synthShare);
        b.minutemen = std::max(0.0, b.minutemen - ourLoss * (1.0 - synthShare));
    }
    b.enemy = std::max(0.0, b.enemy - enemyLoss);

    // Morale: losses hurt, being outnumbered hurts; plans hit the enemy's harder.
    if (b.startMinutemen + b.startSynths > 0.0)
        b.morale -= 50.0 * ourLoss / (b.startMinutemen + b.startSynths);
    if (theirs > 2.0 * ours) b.morale -= 5.0;
    if (b.startEnemy > 0.0)
        b.enemyMorale -= 50.0 * enemyLoss / b.startEnemy * (b.backfire ? 0.5 : spec.enemyMoraleHit);
    if (ours > 2.0 * theirs) b.enemyMorale -= 5.0;
    if (b.backfire) b.morale -= 5.0;  // the trick is read: confusion

    const bool encircled = b.plan == BattlePlan::Encircle;
    if (b.ours() < 0.5) {
        b.outcome = BattleOutcome::Lost;  // walls alone do not hold
    } else if (b.enemy < 0.5) {
        b.outcome = BattleOutcome::Won;
    } else if (!b.enemyNoRout && !encircled && b.enemyMorale < bal.routMorale * (defending ? 1.0 : defenseRoutMult(defense))) {
        b.enemyRouted = true;
        b.outcome = BattleOutcome::Won;
    } else if (b.hasPeople() && b.synths <= 0.0 && b.morale < bal.routMorale * (defending ? defenseRoutMult(ourDef) : 1.0)) {
        b.outcome = BattleOutcome::Routed;  // synths alongside keep the line
        b.minutemen *= 1.0 - bal.battleRoutLoss;
    } else if (b.round >= spec.maxRounds) {
        // Time is up: a defender held; a raid that hurt them more than us did its
        // job; an attack falls back.
        const double theyLost = b.startEnemy - b.enemy;
        const double weLost = b.startMinutemen + b.startSynths - b.ours();
        const bool raidDone = (b.kind == BattleKind::Raid || b.kind == BattleKind::Spoiling) && theyLost > weLost;
        b.outcome = defending || raidDone ? BattleOutcome::Won : BattleOutcome::Withdrew;
    }
    return b.outcome;
}

}  // namespace dplc

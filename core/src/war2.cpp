// The war's second layer:
// notable soldiers who rise in rank, spies on both sides, the enemy's plans when it
// attacks us, front commanders who act on their own, and the War Map's provinces.
// Saved as version 18 (saveV18 / loadV18, appended after everything else).

#include <algorithm>
#include <cctype>
#include <cmath>
#include <queue>

#include "dplc/battle.hpp"
#include "dplc/sim.hpp"

namespace dplc {

namespace {
constexpr int kSettlementKey = 100000;  // pendingEnemyPlans_ keys: zone index, or this + settlement node
constexpr int kCheckpointKey = 200000;
constexpr std::uint8_t kKnownBit = 0x80;

bool defendingKind(BattleKind k) {
    return k == BattleKind::ZoneDefense || k == BattleKind::CheckpointDefense || k == BattleKind::SettlementDefense;
}
bool ourAttackKind(BattleKind k) {
    return k == BattleKind::Assault || k == BattleKind::Raid || k == BattleKind::Liberation ||
           k == BattleKind::PostAssault || k == BattleKind::Diversion || k == BattleKind::Spoiling;
}

// Our agents go only where they can pass for one of them (Doctrine::passable): not among
// super mutants (they eat people), synths, creatures or machines.
bool factionUsesSpies(const std::string& faction, const Balance& b) { return b.doctrine(faction).passable; }

bool spyEligibleZone(const InfluenceZone& z, const Balance& b) {
    return !z.playerHeld && !z.skipped && !z.vacant && z.activity > 0.0 && factionUsesSpies(z.faction, b);
}

// Only the organized armies keep agents among our settlers (Doctrine::spies): the
// Gunners buy word, the Brotherhood sends recon, the Institute replaces people.
bool factionHasSpies(const std::string& faction, const Balance& b) { return b.doctrine(faction).spies; }

// Cap active dedicated agents so high-rank veterans return to line duty instead of
// draining the battle officer pool permanently.
void rebalanceAgentRoles(std::vector<Soldier>& roster, Soldier* preferBack = nullptr) {
    int active = 0, agents = 0, line = 0;
    for (const auto& s : roster) {
        if (s.status != 0) continue;
        ++active;
        if (s.role == 1) ++agents;
        else ++line;
    }
    const int agentCap = std::clamp(active / 5, 1, 4);
    auto needsDemote = [&]() { return agents > agentCap || (active >= 4 && line < 3); };
    if (preferBack && soldierFree(*preferBack) && preferBack->role == 1 && needsDemote()) {
        preferBack->role = 0;
        --agents;
        ++line;
    }
    while (needsDemote()) {
        Soldier* pick = nullptr;
        for (auto& s : roster) {
            if (!soldierFree(s) || s.role != 1) continue;
            if (!pick || s.rank < pick->rank) pick = &s;
        }
        if (!pick) break;
        pick->role = 0;
        --agents;
        ++line;
    }
}
}  // namespace

const char* rankName(Rank r) {
    static const char* names[] = {"Pvt.", "Cpl.", "Sgt.", "Lt.", "Capt."};
    const auto i = static_cast<std::size_t>(r);
    return i < static_cast<std::size_t>(Rank::Count) ? names[i] : "?";
}

const char* spyMissionName(SpyMission m) {
    static const char* names[] = {"Scout a sector", "Burn their stores", "Rally the settlers", "(none)",
                                  "Find their leader", "Hunt their spies"};
    const auto i = static_cast<std::size_t>(m);
    return i < static_cast<std::size_t>(SpyMission::Count) ? names[i] : "?";
}

void LogisticsSim::resetV18() {
    roster_.clear();
    nextSoldierId_ = 1;
    historyLength_ = 0;
    retreats_.clear();
    bossAt_.clear();
    regroups_.clear();
    orderPicks_.clear();
    pendingOfficers_.clear();
    spyJobs_.clear();
    legacyIntelUntil_.clear();
    disinfoUntil_.clear();
    enemySpies_ = 0.2;
    pendingEnemyPlans_.clear();
    agitated_.clear();
    frontStance_ = FrontStance::Off;
    autoGarrison_ = false;
    nextFrontOrder_ = 0.0;
    nextDailyReport_ = 0.0;
    nextRosterGrowth_ = 0.0;
    provinceSide_ = 0;
    provinces_.clear();
}

// ---------------------------------------------------------------- notable soldiers

std::string LogisticsSim::newSoldierName() {
    const auto& first = balance_.firstNames;
    const auto& last = balance_.lastNames;
    if (first.empty() || last.empty()) return "Soldier " + std::to_string(nextSoldierId_);
    std::string name;
    for (int tries = 0; tries < 12; ++tries) {
        name = first[static_cast<std::size_t>(rng_.uniform() * first.size()) % first.size()] + " " +
               last[static_cast<std::size_t>(rng_.uniform() * last.size()) % last.size()];
        const bool taken = std::any_of(roster_.begin(), roster_.end(),
                                       [&](const Soldier& s) { return s.status == 0 && s.name == name; });
        if (!taken) break;
    }
    return name;
}

std::uint32_t LogisticsSim::enlist(Rank rank) {
    Soldier s;
    s.id = nextSoldierId_++;
    s.name = newSoldierName();
    s.rank = std::min(rank, Rank::Captain);
    const auto r = static_cast<std::size_t>(s.rank);
    s.xp = r > 0 ? balance_.rankXp[r - 1] : 0.0;
    s.enlistedAt = now_;
    roster_.push_back(s);
    noteSoldier(roster_.back(), std::string("enlisted as ") + rankName(s.rank));  // "Pvt." has its own full stop
    if (!ownedSettlements_.empty()) {
        const auto home = ownedSettlements_[(s.id - 1) % ownedSettlements_.size()];
        if (!isOccupied(home)) learnNearby(graph_.node(home).pos, balance_.homeRange, balance_.knowledgeReportCount,
                                          KnowledgeLevel::Heard, "Heard from " + s.name);
    }
    return s.id;
}

const Soldier* LogisticsSim::soldier(std::uint32_t id) const {
    for (const auto& s : roster_)
        if (s.id == id) return &s;
    return nullptr;
}

std::vector<std::uint32_t> LogisticsSim::soldiersIn(std::uint32_t battle) const {
    std::vector<std::uint32_t> out;
    for (const auto& s : roster_)
        if (s.role == 0 && s.status == 0 && s.posting == battle && battle != 0) out.push_back(s.id);
    return out;
}

void LogisticsSim::releaseBattlePostings(std::uint32_t battleId) {
    if (battleId == 0) return;
    for (auto& s : roster_) {
        if (s.role == 0 && s.status == 0 && s.posting == battleId) s.posting = 0;
    }
}

void LogisticsSim::battleStartedV18(Battle& b) {
    // The enemy's plan against one of our defenses (picked when it was announced).
    if (defendingKind(b.kind)) {
        int key = b.zone;
        if (b.kind == BattleKind::SettlementDefense) key = kSettlementKey + static_cast<int>(b.node);
        if (b.kind == BattleKind::CheckpointDefense) key = kCheckpointKey + static_cast<int>(b.node);
        std::uint8_t plan = 0;
        bool found = false;
        for (auto it = pendingEnemyPlans_.begin(); it != pendingEnemyPlans_.end(); ++it) {
            if (it->first != key) continue;
            plan = it->second;
            pendingEnemyPlans_.erase(it);
            found = true;
            break;
        }
        if (!found) {
            std::string ignored;
            rollEnemyPlan(b.faction, key, b.pos, ignored);
            plan = pendingEnemyPlan(key);
            pendingEnemyPlans_.erase(std::remove_if(pendingEnemyPlans_.begin(), pendingEnemyPlans_.end(),
                                                    [&](const auto& p) { return p.first == key; }),
                                     pendingEnemyPlans_.end());
        }
        b.enemyPlan = plan & static_cast<std::uint8_t>(~kKnownBit);
        b.enemyKnown = (plan & kKnownBit) != 0;
    }
    if (ourAttackKind(b.kind) && factionHasSpies(b.faction, balance_) && !factionDestroyed(b.faction)) {
        // Their spies among our settlers: sometimes they knew we were coming.
        if (rng_.chance(enemySpies_ * 0.5 * weatherVisibilityFactor())) {
            b.planFactor *= 0.85;
            b.note = "They knew we were coming.";
        }
    } else if (ourAttackKind(b.kind) && balance_.doctrine(b.faction).aerialRecon && !factionDestroyed(b.faction)) {
        // No spies among us: their vertibirds and recon squads may see us on the way.
        if (rng_.chance(effectiveAerialReconChance())) {
            b.planFactor *= 0.85;
            b.note = "Their vertibirds saw us coming.";
        }
    }
    // How they defend, by doctrine (2026-11-22: before, they always just stood). An ambush
    // only if they knew we were coming (their spies, their vertibirds, an earlier warning).
    if (ourAttackKind(b.kind)) {
        const bool knew = b.note.find("knew we were coming") != std::string::npos ||
                          b.note.find("saw us coming") != std::string::npos;
        auto w = balance_.doctrine(b.faction).defense;
        if (!knew) w[static_cast<std::size_t>(DefensePlan::Ambush)] = 0.0;
        double total = 0.0;
        for (const double x : w) total += std::max(0.0, x);
        std::uint8_t pick = 0;
        if (total > 0.0) {
            double r = rng_.uniform() * total;
            for (std::size_t i = 0; i < w.size(); ++i) {
                r -= std::max(0.0, w[i]);
                if (r <= 0.0) {
                    pick = static_cast<std::uint8_t>(i);
                    break;
                }
            }
        }
        b.enemyPlan = pick;
    }
    // One of our agents in the sector: in a feint he makes it look real from inside (more
    // of them drawn, see the Diversion end); in a real attack he opens the way (their
    // familiarity with our plan counts for nothing, and a little more), unless told to
    // stay hidden: then he keeps his cover and takes no part.
    if (ourAttackKind(b.kind) && b.zone >= 0) {
        if (const SpyJob* j = agentIn(b.zone)) {
            if (const Soldier* s = soldier(j->agent)) {
                const std::string who = std::string(rankName(s->rank)) + " " + s->name;
                if (b.kind == BattleKind::Diversion) {
                    b.note = who + ", our agent inside, sells the feint.";
                } else if (j->hidden) {
                    b.note = who + ", our agent inside, stays hidden.";
                } else {
                    b.planFactor = std::max(b.planFactor, 1.0) * 1.1;
                    b.backfire = false;
                    b.note = who + ", our agent inside, opens the way.";
                    if (b.enemyPlan == static_cast<std::uint8_t>(DefensePlan::Ambush)) {  // the ambush given away
                        b.enemyPlan = static_cast<std::uint8_t>(DefensePlan::Stand);
                        b.note += " Their ambush is given away.";
                    }
                }
            }
        }
    }
    // Up to three named soldiers go with a real force; their ranks steady the men. The
    // ones the player picked for this order go (else the free ones); in a defense, the
    // commander of that sector's garrison or of that post leads it, his rank steadying
    // the men and sharpening the defense.
    if (b.minutemen >= 5.0 && (ourAttackKind(b.kind) || defendingKind(b.kind))) {
        int posted = 0;
        double ranks = 0.0;
        auto post = [&](Soldier& s) {
            s.role = 0;
            s.posting = b.id;
            ranks += static_cast<double>(s.rank);
            ++posted;
        };
        const Soldier* holder = nullptr;
        if (b.kind == BattleKind::ZoneDefense && b.zone >= 0)
            holder = onDuty(Duty::Garrison, threat_.zones()[static_cast<std::size_t>(b.zone)].id);
        else if (b.kind == BattleKind::CheckpointDefense && b.node != kInvalidNode && b.node < graph_.nodeCount())
            holder = onDuty(Duty::Post, graph_.node(b.node).id);
        Soldier* lead = holder ? soldierMut(holder->id) : nullptr;
        if (lead && lead->posting == 0) {
            post(*lead);
            b.planFactor *= 1.0 + 0.05 * (static_cast<double>(lead->rank) + 1.0);
            b.note = std::string(rankName(lead->rank)) + " " + lead->name + " leads the defense.";
        }
        const bool picked = ourAttackKind(b.kind) && !pendingOfficers_.empty();
        if (picked) {
            for (const auto id : pendingOfficers_)
                if (Soldier* s = soldierMut(id); s && soldierFree(*s) && posted < 3) post(*s);
            pendingOfficers_.clear();
        } else {
            for (auto& s : roster_) {
                if (posted >= 3) break;
                if (s.role == 0 && soldierFree(s)) post(s);
            }
            for (auto& s : roster_) {
                if (posted >= 3) break;
                if (s.role == 1 && soldierFree(s)) post(s);
            }
        }
        b.morale = std::min(100.0, b.morale + ranks * 1.5);
    }
    // How we defend (2026-11-22; the player can change it in the Battles tab): the sector's
    // or post's commander reads the attack (warned: an ambush; a siege: a sally; badly
    // outnumbered: give ground; else dig in); without one the men stand, or dig in if warned.
    if (defendingKind(b.kind)) {
        const Soldier* cmd = nullptr;
        if (b.kind == BattleKind::ZoneDefense && b.zone >= 0)
            cmd = onDuty(Duty::Garrison, threat_.zones()[static_cast<std::size_t>(b.zone)].id);
        else if (b.kind == BattleKind::CheckpointDefense && b.node != kInvalidNode && b.node < graph_.nodeCount())
            cmd = onDuty(Duty::Post, graph_.node(b.node).id);
        DefensePlan d = b.enemyKnown ? DefensePlan::Hold : DefensePlan::Stand;
        if (cmd) {
            const double unit = std::max(0.1, balance_.doctrine(b.faction).unitPower);
            if (b.enemyKnown && cmd->rank >= Rank::Corporal) d = DefensePlan::Ambush;
            else if (b.enemyPlan == static_cast<std::uint8_t>(EnemyPlan::Siege)) d = DefensePlan::Sally;
            else if (b.enemy * unit > 2.0 * b.ours() + b.fixedDefense / std::max(0.1, balance_.troopPower)) d = DefensePlan::FallBack;
            else d = DefensePlan::Hold;
        }
        b.ourDefense = static_cast<std::uint8_t>(d);
    }
}

bool LogisticsSim::setOurDefense(std::uint32_t battleId, int plan) {
    if (plan < 0 || plan >= static_cast<int>(DefensePlan::Count)) return false;
    for (auto& b : battles_) {
        if (b.id != battleId || b.outcome != BattleOutcome::Ongoing || !defendingKind(b.kind)) continue;
        if (b.ourDefense != static_cast<std::uint8_t>(plan) && b.round > 0 && b.hasPeople())
            b.morale = std::max(0.0, b.morale - 3.0);  // new orders under fire: a moment of confusion
        b.ourDefense = static_cast<std::uint8_t>(plan);
        return true;
    }
    return false;
}

void LogisticsSim::battleEndedV18(const Battle& b) {
    // After a real attack on his sector our agent's cover is gone: he comes home (won, or
    // he fell back with our men and slipped away; lost, he may be caught on the way). One
    // told to stay hidden kept his cover and stays.
    if (ourAttackKind(b.kind) && b.kind != BattleKind::Diversion && b.zone >= 0) {
        for (std::size_t i = 0; i < spyJobs_.size();) {
            if (spyJobs_[i].zone != b.zone || spyJobs_[i].hidden || !agentArrived(spyJobs_[i])) {
                ++i;
                continue;
            }
            for (auto& s : roster_) {
                if (s.id != spyJobs_[i].agent || s.status != 0) continue;
                s.posting = 0;
                const bool caught = b.outcome != BattleOutcome::Won && rng_.chance(0.3);
                SimEvent e;
                e.type = caught ? EventType::SpyCaught : EventType::SpyReport;
                e.time = now_;
                e.zone = b.zone;
                e.flag = !caught;
                if (caught) {
                    s.status = 2;
                    s.capturedIn = threat_.zones()[static_cast<std::size_t>(b.zone)].id;
                    ++s.captured;
                    noteSoldier(s, "caught at " + zoneName(b.zone) + " after our attack failed.");
                    e.note = std::string(rankName(s.rank)) + " " + s.name;
                } else {
                    s.xp += 1.0;
                    noteSoldier(s, "turned on them at " + zoneName(b.zone) + "; home, " + hisOf(s) + " cover gone.");
                    e.note = std::string(rankName(s.rank)) + " " + s.name + " is home from " + zoneName(b.zone) +
                             ", the cover gone.";
                }
                emit(std::move(e));
            }
            spyJobs_.erase(spyJobs_.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }
    const bool won = b.outcome == BattleOutcome::Won;
    const bool realFight = b.outcome != BattleOutcome::Withdrew && b.outcome != BattleOutcome::Routed;
    const double start = std::max(1.0, b.startMinutemen);
    const double lost = std::clamp(1.0 - b.minutemen / start, 0.0, 1.0);
    const bool outnumbered = b.startEnemy > b.startMinutemen + b.startSynths;
    const std::string place = battlePlace(b);
    for (auto& s : roster_) {
        if (s.role != 0 || s.status != 0 || s.posting != b.id) continue;
        s.posting = 0;
        const double death = std::clamp(lost * 0.8 * (1.0 - 0.12 * static_cast<double>(s.rank)), 0.0, 0.9);
        if (rng_.chance(death)) {
            s.status = 1;
            ++s.battles;
            noteSoldier(s, "fell at " + place + ".");
            SimEvent e;
            e.type = EventType::SoldierFell;
            e.time = now_;
            e.pos = b.pos;
            e.battle = b.id;
            e.note = std::string(rankName(s.rank)) + " " + s.name;
            emit(std::move(e));
            continue;
        }
        if (realFight) {
            ++s.battles;
            s.wins += won ? 1 : 0;
            noteSoldier(s, std::string(won ? "won" : "lost") + " at " + place + (outnumbered ? ", outnumbered." : "."));
            s.xp += 1.0 + (won ? 1.0 : 0.0) + (outnumbered ? 1.0 : 0.0);
            promote(s, b.id);
        } else {
            noteSoldier(s, std::string(b.outcome == BattleOutcome::Withdrew ? "withdrew from " : "fell back from ") + place +
                               ".");
        }
    }
}

// ---------------------------------------------------------------- enemy plans

std::uint8_t LogisticsSim::rollEnemyPlan(const std::string& faction, int key, Vec2 pos, std::string& warning) {
    const Doctrine& d = balance_.doctrine(faction);
    auto w = d.planWeights;
    if (d.spies) w[4] += enemySpies_ * 0.5;  // organized armies use their spies
    double total = 0.0;
    for (double v : w) total += v;
    std::uint8_t plan = 0;
    if (total > 0.0) {
        double pick = rng_.uniform() * total;
        for (std::size_t i = 0; i < w.size(); ++i) {
            if (pick < w[i]) {
                plan = static_cast<std::uint8_t>(i);
                break;
            }
            pick -= w[i];
        }
    }
    // Known in advance: a manned checkpoint or foothold of ours near, or recon on its sector.
    bool known = footholdNear(pos, balance_.intelRange);
    for (const auto& cp : threat_.checkpoints())
        if (cp.manned() && cp.node < graph_.nodeCount() && distance(graph_.node(cp.node).pos, pos) <= balance_.intelRange)
            known = true;
    if (key >= 0 && key < kSettlementKey && intelOn(key)) known = true;
    if (known && plan != 0) warning = std::string("Scouts: they mean ") + enemyPlanName(static_cast<EnemyPlan>(plan)) + ".";
    pendingEnemyPlans_.erase(std::remove_if(pendingEnemyPlans_.begin(), pendingEnemyPlans_.end(),
                                            [&](const auto& p) { return p.first == key; }),
                             pendingEnemyPlans_.end());
    pendingEnemyPlans_.emplace_back(key, static_cast<std::uint8_t>(plan | (known ? kKnownBit : 0)));
    return plan;
}

std::uint8_t LogisticsSim::pendingEnemyPlan(int key) const {
    for (const auto& p : pendingEnemyPlans_)
        if (p.first == key) return p.second;
    return 0;
}

// ---------------------------------------------------------------- spies

bool LogisticsSim::intelOn(int zone) const {
    return zone >= 0 && placeKnowledge(PlaceKind::Sector, static_cast<std::size_t>(zone)).level == KnowledgeLevel::Scouted;
}

double LogisticsSim::spyChance(SpyMission mission, std::uint32_t agent) const {
    const Soldier* s = soldier(agent);
    const auto m = static_cast<std::size_t>(mission);
    const double base = m < balance_.spyBase.size() ? balance_.spyBase[m] : 0.5;
    return std::clamp(base + (s ? static_cast<double>(s->rank) * balance_.spyPerRank : 0.0) + weatherSpyBonus(mission),
                      0.05, 0.95);
}

std::vector<std::string> LogisticsSim::spyTargets(SpyMission mission) const {
    std::vector<std::string> out;
    const auto& zones = threat_.zones();
    const auto minimum = mission == SpyMission::Recon ? KnowledgeLevel::Heard : KnowledgeLevel::Found;
    for (std::size_t z = 0; z < zones.size(); ++z) {
        if (spyMissionFits(mission, static_cast<int>(z)) && spyEligibleZone(zones[z], balance_) &&
            placeKnowledge(PlaceKind::Sector, z).level >= minimum) out.push_back(zones[z].id);
    }
    if (mission == SpyMission::Recon) {
        for (std::size_t s = 0; s < sites_.size(); ++s) {
            if (sites_[s].off() || placeKnowledge(PlaceKind::Site, s).level != KnowledgeLevel::Heard) continue;
            bool onSector = false;
            for (std::size_t z = 0; z < zones.size() && !onSector; ++z)
                onSector = spyEligibleZone(zones[z], balance_) && matchesPlace(PlaceKind::Sector, z, s, placeLocation(PlaceKind::Sector, z));
            if (!onSector) out.push_back("site/" + sites_[s].id);
        }
    }
    return out;
}

std::string LogisticsSim::spyTargetName(const std::string& target) const {
    if (!target.starts_with("site/")) return zoneName(findZone(target));
    for (std::size_t i = 0; i < sites_.size(); ++i)
        if (sameId(sites_[i].id, std::string_view(target).substr(5))) return siteDisplayName(i);
    return "an unknown place";
}

void LogisticsSim::freeCapturedSpiesIn(int zone) {
    const auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size()) return;
    const std::string& zid = zones[static_cast<std::size_t>(zone)].id;
    bool freed = false;
    for (auto& s : roster_) {
        if (s.status == 2 && !s.capturedIn.empty() && sameId(s.capturedIn, zid)) {
            s.status = 0;
            s.posting = 0;
            s.capturedIn.clear();
            freed = true;
            noteSoldier(s, "rescued from " + zoneName(zone) + ".");
            SimEvent e;
            e.type = EventType::SpyReport;
            e.time = now_;
            e.zone = zone;
            e.flag = true;
            e.note = std::string(rankName(s.rank)) + " " + s.name + " rescued from " + zoneName(zone) + ".";
            emit(std::move(e));
        }
    }
    if (freed) rebalanceAgentRoles(roster_);
}

bool LogisticsSim::spiesAvailable() const {
    const NodeIndex home = graph_.find(balance_.spyHome);
    return home != kInvalidNode && !isOccupied(home) &&
           std::find(ownedSettlements_.begin(), ownedSettlements_.end(), home) != ownedSettlements_.end();
}

bool LogisticsSim::spyMissionFits(SpyMission mission, int zone) const {
    if (mission == SpyMission::Disinform || mission >= SpyMission::Count) return false;
    if (mission == SpyMission::CounterIntel || mission == SpyMission::Agitate) return true;
    const auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size()) return false;
    const auto& z = zones[static_cast<std::size_t>(zone)];
    if (!spyEligibleZone(z, balance_)) return false;
    if (mission == SpyMission::Sabotage) return balance_.doctrine(z.faction).stores;  // only where they keep stores
    return true;
}

bool LogisticsSim::leaderKilled(int zone) {
    auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size()) return false;
    // The agent who stayed with him is done there: he comes home.
    for (std::size_t i = 0; i < spyJobs_.size(); ++i) {
        if (spyJobs_[i].zone != zone || !spyJobs_[i].staying) continue;
        for (auto& s : roster_)
            if (s.id == spyJobs_[i].agent) s.xp += 1.0;
        recallAgent(zone, "their leader is dead");
        break;
    }
    auto& z = zones[static_cast<std::size_t>(zone)];
    if (z.playerHeld || z.skipped || z.vacant) return false;
    z.modifier *= 0.75;
    markTight(z.faction);
    threat_.rebuild();
    return true;
}

bool LogisticsSim::agentFell(const std::string& name) {
    for (auto& s : roster_) {
        if (s.status != 0 || s.name != name) continue;
        s.status = 1;
        s.posting = 0;
        noteSoldier(s, "killed in a fight we saw.");
        spyJobs_.erase(std::remove_if(spyJobs_.begin(), spyJobs_.end(), [&](const SpyJob& j) { return j.agent == s.id; }),
                       spyJobs_.end());
        SimEvent e;
        e.type = EventType::SoldierFell;
        e.time = now_;
        e.note = std::string(rankName(s.rank)) + " " + s.name;
        emit(std::move(e));
        rebalanceAgentRoles(roster_);
        return true;
    }
    return false;
}

bool LogisticsSim::agentFellByFriendlyFire(const std::string& name, std::uint32_t battleId) {
    for (auto& s : roster_) {
        if (s.status != 0 || s.name != name) continue;
        s.status = 1;
        s.posting = 0;
        s.duty = Duty::None;
        s.dutyRef.clear();
        std::erase(orderPicks_, s.id);
        std::erase(pendingOfficers_, s.id);
        spyJobs_.erase(std::remove_if(spyJobs_.begin(), spyJobs_.end(), [&](const SpyJob& j) { return j.agent == s.id; }),
                       spyJobs_.end());
        noteSoldier(s, "killed by friendly fire.");
        SimEvent e;
        e.type = EventType::SoldierFell;
        e.time = now_;
        e.flag = true;
        e.note = std::string(rankName(s.rank)) + " " + s.name;
        if (battleId > 0) {
            for (auto& b : battles_) {
                if (b.id != battleId || b.outcome != BattleOutcome::Ongoing) continue;
                b.morale = std::max(0.0, b.morale - 10.0);
                e.battle = b.id;
                e.pos = b.pos;
                break;
            }
        }
        emit(std::move(e));
        rebalanceAgentRoles(roster_);
        return true;
    }
    return false;
}

bool LogisticsSim::recordArsenalDeposit(CargoCategory cat, std::uint32_t count) {
    if (count == 0) return false;
    const std::uint32_t n = std::min<std::uint32_t>(count, 10000u);
    switch (cat) {
        case CargoCategory::Weapons:
            addToArsenal(static_cast<double>(n), 0.0);
            return true;
        case CargoCategory::Ammo:
            addToArsenal(0.0, static_cast<double>(n) / std::max(1.0, balance_.ammoPerSupply));
            return true;
        case CargoCategory::Aid:
            addToArsenal(0.0, static_cast<double>(n) * std::max(0.0, balance_.aidSupply));
            return true;
        case CargoCategory::Armor:
        case CargoCategory::Materials:
        case CargoCategory::Count:
            return false;
    }
    return false;
}

const SpyJob* LogisticsSim::agentIn(int zone) const {
    if (zone < 0) return nullptr;
    for (const auto& j : spyJobs_)
        if (j.zone == zone && agentArrived(j) && soldier(j.agent)) return &j;
    return nullptr;
}

double LogisticsSim::agentTravelHours(int zone) const {
    const auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size()) return 0.0;
    const NodeIndex home = graph_.find(balance_.spyHome);
    if (home == kInvalidNode) return 0.0;
    return distance(graph_.node(home).pos, zones[static_cast<std::size_t>(zone)].center) /
           std::max(100.0, balance_.agentSpeed);
}

bool LogisticsSim::setSpyHidden(std::size_t index, bool hidden) {
    if (index >= spyJobs_.size() || spyJobs_[index].zone < 0) return false;
    spyJobs_[index].hidden = hidden;
    return true;
}

bool LogisticsSim::recallAgent(int zone, const std::string& why) {
    for (std::size_t i = 0; i < spyJobs_.size(); ++i) {
        if (spyJobs_[i].zone != zone || zone < 0) continue;
        const SpyJob job = spyJobs_[i];
        spyJobs_.erase(spyJobs_.begin() + static_cast<std::ptrdiff_t>(i));
        for (auto& s : roster_) {
            if (s.id != job.agent) continue;
            s.posting = 0;
            SimEvent e;
            e.type = EventType::SpyReport;
            e.time = now_;
            e.zone = zone;
            e.flag = true;
            e.note = std::string(rankName(s.rank)) + " " + s.name + " is home from " + zoneName(zone) + ": " + why + ".";
            emit(std::move(e));
            noteSoldier(s, "home from " + zoneName(zone) + ": " + why + ".");
            rebalanceAgentRoles(roster_, &s);
            break;
        }
        return true;
    }
    return false;
}

Vec2 LogisticsSim::agentWaitPoint(int zone, Vec2 heart, Vec2 from, double minOut, double maxOut) const {
    double dx = from.x - heart.x, dy = from.y - heart.y;
    const double len = std::sqrt(dx * dx + dy * dy);
    if (len < 1.0) {
        dx = 0.0;
        dy = 1.0;
    } else {
        dx /= len;
        dy /= len;
    }
    maxOut = std::max(minOut, maxOut);
    const auto& zones = threat_.zones();
    std::vector<Vec2> places, people;
    if (zone >= 0 && static_cast<std::size_t>(zone) < zones.size()) {
        const auto& z = zones[static_cast<std::size_t>(zone)];
        const double within = z.radius + maxOut;
        for (const auto& s : sites_) {
            if (s.skipped || s.cleared() || !sameId(s.native, z.faction) || distance(s.pos, heart) > within) continue;
            places.push_back(s.pos);
            for (const auto& p : s.people) people.push_back(p);
        }
    }
    auto clear = [&](Vec2 p) {
        for (const auto& q : places)
            if (distance(p, q) < balance_.nativeReach) return false;
        for (const auto& q : people)
            if (distance(p, q) < balance_.peopleReach) return false;
        return true;
    };
    double t = minOut;
    for (; t < maxOut; t += 250.0)
        if (clear({heart.x + dx * t, heart.y + dy * t})) break;
    t = std::min(t, maxOut);
    return {heart.x + dx * t, heart.y + dy * t};
}

// He spoke up for the feint from inside: what they did, and whether they believe it.
void LogisticsSim::agentInFeint(const Battle& b, bool seenThrough, double share, double known) {
    const SpyJob* j = agentIn(b.zone);
    const Soldier* s = j ? soldier(j->agent) : nullptr;
    if (!s) return;
    SimEvent e;
    e.type = EventType::SpyReport;
    e.time = now_;
    e.zone = b.zone;
    e.faction = b.faction;
    e.flag = !seenThrough;
    const std::string who = std::string(rankName(s->rank)) + " " + s->name;
    if (seenThrough) {
        e.note = who + ": our men ran too soon at " + zoneName(b.zone) + "; they saw it was a feint.";
    } else {
        const int pct = static_cast<int>(std::lround(share * 100.0));
        e.note = who + ": at " + zoneName(b.zone) + " they pulled about " + std::to_string(pct) +
                 "% of their men from their other sectors for " +
                 std::to_string(static_cast<int>(std::lround(balance_.diversionHours))) + " h; " +
                 (known >= 0.5 ? "they begin to see through our feints." : "they think it was real.");
    }
    emit(std::move(e));
}

std::vector<std::uint32_t> LogisticsSim::zoneLeaders(int zone) const {
    std::vector<std::uint32_t> out;
    const auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size()) return out;
    const auto& z = zones[static_cast<std::size_t>(zone)];
    std::vector<const Site*> here;
    for (const auto& s : sites_)
        if (!s.boss.empty() && !s.skipped && !s.cleared() && sameId(s.native, z.faction) &&
            distance(s.pos, z.center) <= z.radius)
            here.push_back(&s);
    std::sort(here.begin(), here.end(),
              [&](const Site* a, const Site* b) { return distance(a->pos, z.center) < distance(b->pos, z.center); });
    for (const Site* s : here)
        for (std::uint32_t id : s->boss) out.push_back(id);
    return out;
}

std::uint32_t LogisticsSim::sendSpy(SpyMission mission, int zone, const std::string& nodeId, std::uint32_t chosen) {
    if (mission >= SpyMission::Count || mission == SpyMission::Disinform || !spiesAvailable()) return 0;
    NodeIndex node = kInvalidNode;
    if (mission == SpyMission::Agitate) {
        node = graph_.find(nodeId);
        if (node == kInvalidNode || !isOccupied(node)) return 0;
    } else if (mission != SpyMission::CounterIntel) {
        if (!spyMissionFits(mission, zone)) return 0;
    }
    return startSpy(mission, zone, node, sites_.size(), chosen);
}

std::uint32_t LogisticsSim::sendSpyTo(SpyMission mission, const std::string& target, std::uint32_t chosen) {
    if (mission == SpyMission::CounterIntel) return sendSpy(mission, -1, {}, chosen);
    if (mission == SpyMission::Agitate) {
        return knowsOrderTarget(OrderKind::Liberation, target) ? sendSpy(mission, -1, target, chosen) : 0;
    }
    if (target.starts_with("site/")) {
        if (mission != SpyMission::Recon || !spiesAvailable()) return 0;
        for (std::size_t i = 0; i < sites_.size(); ++i) {
            if (sameId(sites_[i].id, std::string_view(target).substr(5)) && !sites_[i].off() &&
                placeKnowledge(PlaceKind::Site, i).level >= KnowledgeLevel::Heard)
                return startSpy(mission, -1, kInvalidNode, i, chosen);
        }
        return 0;
    }
    const int zone = findZone(target);
    const auto minimum = mission == SpyMission::Recon ? KnowledgeLevel::Heard : KnowledgeLevel::Found;
    return zone >= 0 && placeKnowledge(PlaceKind::Sector, zone).level >= minimum ? sendSpy(mission, zone, {}, chosen) : 0;
}

std::uint32_t LogisticsSim::startSpy(SpyMission mission, int zone, NodeIndex node, std::size_t site, std::uint32_t chosen) {
    // The one the player chose, else the free soldier of the highest rank (agents first).
    Soldier* best = nullptr;
    if (chosen != 0) {
        best = soldierMut(chosen);
        if (!best || !soldierFree(*best)) return 0;
    } else {
        for (auto& s : roster_) {
            if (!soldierFree(s)) continue;
            if (!best || (s.role > best->role) || (s.role == best->role && s.rank > best->rank)) best = &s;
        }
    }
    if (!best) return 0;
    std::erase(orderPicks_, best->id);
    best->role = 1;
    best->posting = 1;
    SpyJob job;
    job.agent = best->id;
    job.mission = mission;
    job.zone = mission == SpyMission::CounterIntel || mission == SpyMission::Agitate ? -1 : zone;
    job.node = node;
    // He walks there from the Castle first, then does the work.
    double travel = agentTravelHours(job.zone);
    if (site < sites_.size()) {
        job.site = sites_[site].id;
        const auto home = graph_.find(balance_.spyHome);
        if (home != kInvalidNode) travel = distance(graph_.node(home).pos, sites_[site].pos) / std::max(1.0, balance_.agentSpeed);
    }
    job.arriveAt = now_ + travel;
    job.due = job.arriveAt + balance_.spyHours * (mission == SpyMission::FindLeader ? 1.5 : 1.0);
    spyJobs_.push_back(job);
    return best->id;
}

void LogisticsSim::stepSpies() {
    auto& zones = threat_.zones();
    if (disinfoUntil_.size() < zones.size()) disinfoUntil_.resize(zones.size(), 0.0);
    auto markPendingPlansKnown = [&](int reconZone) {
        const auto& sourceZ = zones[static_cast<std::size_t>(reconZone)];
        for (auto& p : pendingEnemyPlans_) {
            if (p.first == reconZone) {
                p.second |= kKnownBit;
            } else if (p.first >= kSettlementKey && p.first < kCheckpointKey) {
                const auto node = static_cast<NodeIndex>(p.first - kSettlementKey);
                for (const auto& s : settlements_) {
                    if (s.node == node && s.underAttack && s.attackerZone == reconZone) p.second |= kKnownBit;
                }
            } else if (p.first >= 0 && static_cast<std::size_t>(p.first) < zones.size()) {
                const auto& targetZ = zones[static_cast<std::size_t>(p.first)];
                if (!targetZ.playerHeld || !targetZ.underAttack || !sameId(targetZ.faction, sourceZ.faction)) continue;
                int nearest = -1;
                double bestDist = 0.0;
                for (std::size_t k = 0; k < zones.size(); ++k) {
                    const auto& o = zones[k];
                    if (o.playerHeld || o.skipped || o.vacant || o.activity <= 0.0 || !sameId(o.faction, targetZ.faction))
                        continue;
                    const double d = distance(o.center, targetZ.center);
                    if (nearest < 0 || d < bestDist) {
                        nearest = static_cast<int>(k);
                        bestDist = d;
                    }
                }
                if (nearest == reconZone) p.second |= kKnownBit;
            }
        }
    };
    // The Castle lost: the agents out come home, their missions unfinished.
    if (!spyJobs_.empty() && !spiesAvailable()) {
        for (const auto& job : spyJobs_) {
            for (auto& s : roster_) {
                if (s.id != job.agent) continue;
                s.posting = 0;
                SimEvent e;
                e.type = EventType::SpyReport;
                e.time = now_;
                e.zone = job.zone;
                e.node = job.node;
                e.flag = false;
                e.note = std::string(rankName(s.rank)) + " " + s.name + ": called home, " + balance_.spyHome +
                         " is not ours.";
                emit(std::move(e));
            }
        }
        spyJobs_.clear();
        rebalanceAgentRoles(roster_);
    }
    for (std::size_t i = 0; i < spyJobs_.size();) {
        const SpyJob job = spyJobs_[i];
        // One staying with a leader he found stays while the sector is still theirs; when it
        // is not he comes home below ("no longer held by the enemy").
        const bool stayOn = job.staying && job.zone >= 0 && static_cast<std::size_t>(job.zone) < zones.size() &&
                            spyEligibleZone(zones[static_cast<std::size_t>(job.zone)], balance_);
        if (stayOn || (!job.staying && job.due > now_)) {
            ++i;
            continue;
        }
        spyJobs_.erase(spyJobs_.begin() + static_cast<std::ptrdiff_t>(i));
        Soldier* agent = nullptr;
        for (auto& s : roster_)
            if (s.id == job.agent) agent = &s;
        if (!agent) continue;
        agent->posting = 0;
        const bool zoneOk = job.zone >= 0 && static_cast<std::size_t>(job.zone) < zones.size();
        const auto site = std::find_if(sites_.begin(), sites_.end(), [&](const Site& s) { return !job.site.empty() && sameId(s.id, job.site); });
        const bool siteOk = site != sites_.end() && !site->skipped && !site->off();
        const std::string where = !job.site.empty() ? spyTargetName("site/" + job.site) : zoneOk ? zoneName(job.zone)
                                  : job.node != kInvalidNode ? nodeDisplayName(job.node)
                                                             : std::string("our settlements");
        const std::string who = std::string(rankName(agent->rank)) + " " + agent->name;
        const bool targetValid =
            job.mission == SpyMission::CounterIntel
                ? true
                : job.mission == SpyMission::Agitate
                      ? (job.node != kInvalidNode && job.node < graph_.nodeCount() && isOccupied(job.node))
                      : !job.site.empty() ? siteOk : (zoneOk && spyEligibleZone(zones[static_cast<std::size_t>(job.zone)], balance_));
        if (!targetValid) {
            SimEvent e;
            e.type = EventType::SpyReport;
            e.time = now_;
            e.zone = job.zone;
            e.node = job.node;
            e.flag = false;
            e.note = who + ": " + where + " is no longer held by the enemy; returned safely.";
            emit(std::move(e));
            noteSoldier(*agent, "came home from " + where + ": no longer theirs.");
            rebalanceAgentRoles(roster_, agent);
            continue;
        }
        const bool ok = rng_.chance(spyChance(job.mission, job.agent));
        SimEvent e;
        e.type = EventType::SpyReport;
        e.time = now_;
        e.zone = job.zone;
        e.node = job.node;
        e.flag = ok;
        if (ok) {
            agent->xp += 1.0;
            switch (job.mission) {
                case SpyMission::Recon:
                    if (siteOk) {
                        learnSite(job.site, KnowledgeLevel::Scouted, "Scouted by " + who);
                        learnNearby(site->pos, balance_.knowledgeReportRange, balance_.knowledgeReportCount,
                                    KnowledgeLevel::Found, "Scouted by " + who);
                    }
                    if (zoneOk) {
                        scoutSector(job.zone, "Scouted by " + who);
                        learnNearby(zones[job.zone].center, balance_.knowledgeReportRange,
                                    balance_.knowledgeReportCount, KnowledgeLevel::Found, "Scouted by " + who);
                        markPendingPlansKnown(job.zone);
                    }
                    e.note = who + ": " + where + " scouted. Numbers and plans known.";
                    break;
                case SpyMission::Sabotage:
                    if (zoneOk) {
                        auto& z = zones[static_cast<std::size_t>(job.zone)];
                        z.suppression = std::max(z.suppression, balance_.raidSuppression * 0.7);
                        z.suppressedUntil = std::max(z.suppressedUntil, now_ + balance_.raidDays * 24.0);
                        threat_.rebuild();
                    }
                    e.note = who + ": their stores at " + where + " burn.";
                    break;
                case SpyMission::Agitate: {
                    const GameHours until = now_ + balance_.intelDays * 24.0;
                    bool updated = false;
                    for (auto& a : agitated_)
                        if (a.first == job.node) {
                            a.second = std::max(a.second, until);
                            updated = true;
                        }
                    if (!updated) agitated_.emplace_back(job.node, until);
                    e.note = who + ": " + where + " is ready to rise.";
                    break;
                }
                case SpyMission::FindLeader: {
                    // Found, not killed: the game marks him and the General deals with him
                    // (leaderKilled when he dies).
                    e.note = who + ": the leader at " + where + " is found.";
                    SimEvent found;
                    found.type = EventType::LeaderFound;
                    found.time = now_;
                    found.zone = job.zone;
                    if (zoneOk) {
                        found.pos = zones[static_cast<std::size_t>(job.zone)].center;
                        found.faction = zones[static_cast<std::size_t>(job.zone)].faction;
                    }
                    found.note = agent->name;  // the agent who stays with him (named in 3D)
                    emit(std::move(found));
                    // He stays there, still ours to count on, until the leader dies.
                    SpyJob stay = job;
                    stay.staying = true;
                    spyJobs_.push_back(stay);
                    agent->posting = 1;
                    break;
                }
                case SpyMission::CounterIntel: {
                    enemySpies_ = std::max(0.0, enemySpies_ - 0.15);
                    e.note = who + ": one of their spies caught.";
                    SimEvent caught;
                    caught.type = EventType::EnemySpyCaught;
                    caught.time = now_;
                    caught.note = e.note;
                    emit(std::move(caught));
                    break;
                }
                default: break;
            }
        } else if (job.mission == SpyMission::CounterIntel) {
            e.note = who + ": counter-intelligence sweep found nothing.";
        } else {
            const double captureChance = 0.4;
            if (job.site.empty() && rng_.chance(captureChance)) {
                agent->status = 2;
                int caughtZone = job.zone;
                if (zoneOk) {
                    agent->capturedIn = zones[static_cast<std::size_t>(job.zone)].id;
                    markTight(zones[static_cast<std::size_t>(job.zone)].faction);
                } else if (job.mission == SpyMission::Agitate && job.node < graph_.nodeCount()) {
                    const SettlementState* st = settlement(graph_.node(job.node).id);
                    if (st && st->attackerZone >= 0 && static_cast<std::size_t>(st->attackerZone) < zones.size()) {
                        agent->capturedIn = zones[static_cast<std::size_t>(st->attackerZone)].id;
                        caughtZone = st->attackerZone;
                        markTight(zones[static_cast<std::size_t>(st->attackerZone)].faction);
                    } else {
                        agent->capturedIn = graph_.node(job.node).id;
                        if (st && !st->attacker.empty()) markTight(st->attacker);
                    }
                }
                SimEvent c;
                c.type = EventType::SpyCaught;
                c.time = now_;
                c.zone = caughtZone;
                c.note = who;
                emit(std::move(c));
                e.note = who + " was caught at " + where + ".";
            } else {
                e.note = who + " came back from " + where + " with nothing.";
            }
        }
        emit(std::move(e));
        ++agent->missions;
        agent->missionsOk += ok ? 1 : 0;
        noteSoldier(*agent, std::string(spyMissionName(job.mission)) + " at " + where + ": " +
                                (ok ? "done." : agent->status == 2 ? "caught." : "failed."));
        if (agent->status == 2) ++agent->captured;
        promote(*agent, 0);
        if (agent->status == 0) rebalanceAgentRoles(roster_, agent);
    }
    agitated_.erase(std::remove_if(agitated_.begin(), agitated_.end(), [&](const auto& a) { return a.second <= now_; }),
                    agitated_.end());
    // Also rescue captured agents if their holding zone became held/vacant/inactive or settlement was freed.
    for (std::size_t zi = 0; zi < zones.size(); ++zi) {
        const auto& z = zones[zi];
        if (z.playerHeld || z.vacant || z.skipped || z.activity <= 0.0) freeCapturedSpiesIn(static_cast<int>(zi));
    }
    const bool noSpyEnemies =
        std::none_of(zones.begin(), zones.end(), [&](const InfluenceZone& z) { return spyEligibleZone(z, balance_); });
    bool anyOccupied = false;
    for (const auto& s : settlements_) anyOccupied |= s.occupied;
    for (auto& s : roster_) {
        if (s.status != 2) continue;
        bool release = false;
        if (s.capturedIn.empty()) {
            release = noSpyEnemies && !anyOccupied;
        } else if (findZone(s.capturedIn) < 0) {
            const NodeIndex n = graph_.find(s.capturedIn);
            release = (n == kInvalidNode || !isOccupied(n)) && noSpyEnemies;
            if (n != kInvalidNode && !isOccupied(n)) release = true;
        }
        if (release) {
            s.status = 0;
            s.posting = 0;
            s.capturedIn.clear();
            noteSoldier(s, "returned from captivity.");
            SimEvent e;
            e.type = EventType::SpyReport;
            e.time = now_;
            e.flag = true;
            e.note = std::string(rankName(s.rank)) + " " + s.name + " returned from captivity.";
            emit(std::move(e));
        }
    }
    rebalanceAgentRoles(roster_);
}

// ---------------------------------------------------------------- delegation

void LogisticsSim::stepFronts(double dt) {
    (void)dt;
    auto& zones = threat_.zones();
    // Automatic garrisons: the frontline gets garrisonFront, the rear keeps 2.
    if (autoGarrison_) {
        for (std::size_t i = 0; i < zones.size(); ++i) {
            auto& z = zones[i];
            const int zi = static_cast<int>(i);
            bool feintBaitPending = false;
            for (const auto& f : feints_) {
                if (f.realKey >= 0 && f.baited && (f.realKey == zi || f.fakeKey == zi)) {
                    feintBaitPending = true;
                    break;
                }
            }
            if (!z.playerHeld || z.skipped || z.underAttack || cutOff(zi) || feintBaitPending || leftToOtherWar(zi)) continue;
            const bool front = isFrontline(zi);
            const double target = front ? balance_.garrisonFront : 2.0;
            double moved = 0.0;
            if (z.garrison < target && manpower_ >= 1.0) {
                const double move = std::min(target - z.garrison, std::floor(manpower_ * 0.5));
                if (move >= 1.0) moved = assignGarrison(zi, move);
            } else if (z.garrison > target + 1.0 && now_ >= z.assaultGarrisonUntil) {
                moved = assignGarrison(zi, -(z.garrison - target));
            }
            if (moved != 0.0) {
                SimEvent e;
                e.type = EventType::GarrisonMoved;
                e.time = now_;
                e.zone = zi;
                e.pos = z.center;
                e.faction = z.faction;
                e.ours = moved;
                e.holdHours = z.garrison;
                e.flag = front;
                e.note = std::string(front ? "frontline" : "rear") + ", keeps " +
                         std::to_string(static_cast<int>(target)) + ", reserve " +
                         std::to_string(static_cast<int>(manpower_));
                emit(std::move(e));
            }
        }
    }
    // The front commander is a named soldier (v31): nobody appointed, nothing happens here.
    const FrontStance stance = activeFront();
    if (stance == FrontStance::FallBack) {
        // Pull the garrison out of a sector it cannot hold (it lives to fight again).
        for (std::size_t i = 0; i < zones.size(); ++i) {
            auto& z = zones[i];
            const int zi = static_cast<int>(i);
            if (!z.playerHeld || !z.underAttack || z.playerDefending || zoneInBattle(zi)) continue;
            if (zoneDefense(zi) >= z.attackPower * 0.6) continue;
            if (cutOff(zi)) {
                // Encircled garrison must break out under fire (~50% loss), not teleport intact.
                const double back = std::floor(z.garrison * 0.5);
                z.garrison = 0.0;
                returnTroops(back);
                if (i < encircledSince_.size()) encircledSince_[i] = -1.0;
                SimEvent e;
                e.type = EventType::Encirclement;
                e.time = now_;
                e.zone = zi;
                e.pos = z.center;
                e.faction = z.faction;
                e.flag = true;
                e.note = "Our men at " + zoneName(zi) + " broke out under attack: " +
                         std::to_string(static_cast<int>(back)) + " made it home.";
                emit(std::move(e));
                loseZone(zi, true);
            } else {
                withdrawZone(zi);
            }
        }
    }
    if (stance != FrontStance::Attack || now_ < nextFrontOrder_) return;
    for (const auto& c : caravans_)
        if (c.march) return;  // one army at a time
    for (const auto& b : battles_)
        if (b.outcome == BattleOutcome::Ongoing && b.kind == BattleKind::Assault) return;
    const double troops = std::floor(manpower_ * balance_.frontShare);
    if (troops < 8.0) return;
    if (armedShare() < 0.25 || supplies_ < std::max(1.0, troops * balance_.supplyPerSoldierHour * 2.0)) return;

    struct Candidate {
        int zone;
        double score;
    };
    std::vector<Candidate> candidates;
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const auto& z = zones[i];
        const int zi = static_cast<int>(i);
        if (z.playerHeld || z.skipped || z.vacant || z.activity <= 0.0 || zoneInBattle(zi) ||
            balance_.doctrine(z.faction).roaming > 0.0)
            continue;
        double near = 1e18;
        for (const auto& o : zones)
            if (o.playerHeld && !o.skipped) near = std::min(near, distance(o.center, z.center));
        for (const NodeIndex n : ownedSettlements_)
            if (n < graph_.nodeCount()) near = std::min(near, distance(graph_.node(n).pos, z.center));
        if (near - z.radius > 30000.0) continue;  // not next to our ground
        const auto probe = assaultBattle(zi, troops, 0.0, BattlePlan::Frontal);
        if (!probe) continue;
        const double combatPower = probe->enemy * std::max(0.1, balance_.doctrine(z.faction).unitPower);
        candidates.push_back({zi, combatPower + near / 20000.0});
    }
    if (candidates.empty()) return;
    std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) { return a.score < b.score; });

    const auto plans = orderPlans(OrderKind::Assault);
    int best = -1;
    BattlePlan bestPlan = BattlePlan::Frontal;
    double bestOdds = -1.0;
    for (const Candidate& cand : candidates) {
        const auto& z = zones[static_cast<std::size_t>(cand.zone)];
        const bool gunReady = gunStatus(z.center) == GunStatus::Ready;
        BattlePlan candPlan = BattlePlan::Frontal;
        double candOdds = -1.0;
        for (BattlePlan plan : plans) {
            if (plan == BattlePlan::Barrage && !gunReady) continue;
            if (!orderProblem(OrderKind::Assault, z.id, troops, 0.0, plan).empty()) continue;
            bool backfire = false;
            planEffect(plan, planFamiliarity(z.faction, plan), backfire);
            if (backfire) continue;
            const double odds = forecastOrder(OrderKind::Assault, z.id, troops, 0.0, plan);
            if (odds < 0.0) continue;
            const bool better = odds > candOdds + 1e-9 ||
                                (std::abs(odds - candOdds) <= 1e-9 &&
                                 ((plan == BattlePlan::Barrage && gunReady && candPlan != BattlePlan::Barrage) ||
                                  (candPlan == BattlePlan::Siege && plan != BattlePlan::Siege)));
            if (candOdds < 0.0 || better) {
                candOdds = odds;
                candPlan = plan;
            }
        }
        if (candOdds >= 0.55) {
            best = cand.zone;
            bestPlan = candPlan;
            bestOdds = candOdds;
            break;
        }
    }
    if (best < 0 || bestOdds < 0.55) return;
    const auto march = startMarch(OrderKind::Assault, zones[static_cast<std::size_t>(best)].id, troops, 0.0, bestPlan, nullptr, OrderIssuer::Simulation);
    if (!march) return;
    // A higher rank knows when to strike again: Sgt. x1.1 the wait, Lt. x0.95, Capt. x0.8.
    const Soldier* fc = frontCommander();
    const double rankWait = fc ? 1.4 - 0.15 * static_cast<double>(fc->rank) : 1.0;
    nextFrontOrder_ = now_ + balance_.frontOrderHours * rankWait;
    SimEvent e;
    e.type = EventType::FrontOrder;
    e.time = now_;
    e.caravan = *march;
    e.zone = best;
    e.pos = zones[static_cast<std::size_t>(best)].center;
    e.ours = troops;
    const std::string who = fc ? std::string(rankName(fc->rank)) + " " + fc->name : std::string("The front commander");
    e.note = who + " sends " + std::to_string(static_cast<int>(troops)) + " men against " + zoneName(best) + ".";
    emit(std::move(e));
    if (fc) noteSoldier(*soldierMut(fc->id), "sent " + std::to_string(static_cast<int>(troops)) + " men against " +
                                                  zoneName(best) + ".");
}

// ---------------------------------------------------------------- provinces

void LogisticsSim::initProvinces() {
    provinceSide_ = std::clamp(balance_.provinceSide, 4, 128);
    provinceSitesKey_ = 0;
    provinces_.assign(static_cast<std::size_t>(provinceSide_ * provinceSide_), -1);
    provincesFresh_ = true;
    if (graph_.nodeCount() == 0) return;
    // Over every road node and every place (seen 2026-11-21: the map stopped short of the
    // Crater of Atom and the Nuka-World Transit Center, out west past Fort Hagen).
    Vec2 lo = graph_.node(0).pos, hi = lo;
    auto take = [&](Vec2 p) {
        lo.x = std::min(lo.x, p.x);
        lo.y = std::min(lo.y, p.y);
        hi.x = std::max(hi.x, p.x);
        hi.y = std::max(hi.y, p.y);
    };
    for (NodeIndex n = 0; n < graph_.nodeCount(); ++n) take(graph_.node(n).pos);
    for (const auto& s : sites_)
        if (!s.skipped) take(s.pos);
    const double mx = (hi.x - lo.x) * 0.08 + 1.0, my = (hi.y - lo.y) * 0.08 + 1.0;
    provinceMin_ = {lo.x - mx, lo.y - my};
    provinceMax_ = {hi.x + mx, hi.y + my};
}

int LogisticsSim::provinceAt(Vec2 p) const {
    if (provinceSide_ <= 0) return -1;
    const double fx = (p.x - provinceMin_.x) / (provinceMax_.x - provinceMin_.x);
    const double fy = (p.y - provinceMin_.y) / (provinceMax_.y - provinceMin_.y);
    if (fx < 0.0 || fx >= 1.0 || fy < 0.0 || fy >= 1.0) return -1;
    return static_cast<int>(fy * provinceSide_) * provinceSide_ + static_cast<int>(fx * provinceSide_);
}

std::string LogisticsSim::provinceOwnerName(int owner) const {
    if (owner == 0) return "minutemen";
    if (owner >= kNativeBase) {
        const auto k = static_cast<std::size_t>(owner - kNativeBase);
        return k < nativeNames_.size() ? nativeNames_[k] : std::string();
    }
    const auto& zones = threat_.zones();
    if (owner >= 1 && static_cast<std::size_t>(owner - 1) < zones.size()) return zones[static_cast<std::size_t>(owner - 1)].faction;
    return std::string();
}

bool LogisticsSim::friendlyNative(const std::string& faction) {
    static const char* const kFriendly[] = {"brotherhood", "railroad", "diamondcity", "goodneighbor", "settlers",
                                            "vault81",     "covenant", "atomcats",    "bunkerhill",   "minutemen",
                                            "ironsides", "robots", "craterofatom", "virgil", "cpd", "nightingales", "nltc"};
    for (const char* f : kFriendly)
        if (sameId(faction, f)) return true;
    return false;
}

bool LogisticsSim::friendHoldsZone(const InfluenceZone& z) const {
    if (z.vacant || z.skipped || z.playerHeld) return false;
    if (!sameId(z.faction, "brotherhood") && !sameId(z.faction, "railroad") && !sameId(z.faction, "institute")) return false;
    const FactionStanding st = standingOf(z.faction);
    return st == FactionStanding::Friendly || st == FactionStanding::Neutral;
}

bool LogisticsSim::nativeGone(const std::string& native) const {
    if (native.empty()) return false;
    if (std::any_of(nativesGone_.begin(), nativesGone_.end(), [&](const std::string& n) { return sameId(n, native); }))
        return true;
    const bool quest = sameId(native, "brotherhood") || sameId(native, "railroad") || sameId(native, "institute");
    return quest && standingOf(native) == FactionStanding::Destroyed;
}

bool LogisticsSim::isFriendlyNative(const std::string& faction) const {
    if (std::any_of(peaceful_.begin(), peaceful_.end(), [&](const std::string& p) { return sameId(p, faction); }))
        return true;
    if (sameId(faction, "brotherhood") || sameId(faction, "railroad")) {
        const FactionState* fs = this->faction(faction);
        const FactionStanding st = fs ? fs->standing : FactionStanding::Absent;
        if (st == FactionStanding::Hostile) return false;
        if (st == FactionStanding::Destroyed) return fs && fs->remnant <= 0.0;
        return true;
    }
    if (sameId(faction, "synths") || sameId(faction, "institute")) {
        if (sameId(faction, "synths") &&
            std::any_of(peaceful_.begin(), peaceful_.end(), [&](const std::string& p) { return sameId(p, "institute"); }))
            return true;
        return standingOf("institute") == FactionStanding::Friendly;
    }
    return friendlyNative(faction);
}

// Each cell's nearest site (within provinceSiteReach): worked out once, again only when
// the grid or the sites change (a plugin that leaves some out).
void LogisticsSim::mapProvinceSites() {
    const std::size_t cells = static_cast<std::size_t>(provinceSide_ * provinceSide_);
    const auto& zones = threat_.zones();
    std::size_t key = sites_.size() * 131 + cells + zones.size() * 7919 + wild_.size() * 104729;
    for (const auto& s : sites_) key = key * 31 + (s.skipped ? 1 : 0) + (s.off() ? 2 : 0) + (s.guests ? 7 : 0) + s.people.size() * 4 + s.grounds.size() * 1024;
    if (key == provinceSitesKey_ && provinceSites_.size() == cells) return;
    provinceSitesKey_ = key;
    provinceSites_.assign(cells, -1);
    // Each site's own people, and the sector it is the place of (the same Location or
    // name, else a sector centred on it): that place goes with the sector in the war.
    nativeNames_.clear();
    siteNative_.assign(sites_.size(), -1);
    siteZone_.assign(sites_.size(), -1);
    auto plain = [](const std::string& s) {
        std::string out;
        for (const char c : s)
            if (std::isalnum(static_cast<unsigned char>(c))) out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return out;
    };
    for (std::size_t s = 0; s < sites_.size(); ++s) {
        const Site& site = sites_[s];
        if (!site.native.empty()) {
            auto it = std::find(nativeNames_.begin(), nativeNames_.end(), site.native);
            if (it == nativeNames_.end()) {
                nativeNames_.push_back(site.native);
                it = nativeNames_.end() - 1;
            }
            siteNative_[s] = static_cast<int>(it - nativeNames_.begin());
        }
        const std::string name = plain(site.name);
        double nearest = 1e18;
        for (std::size_t z = 0; z < zones.size(); ++z) {
            const auto& zone = zones[z];
            if (zone.skipped) continue;
            const bool same = (!site.location.empty() && sameId(site.location, zone.location)) ||
                              (!name.empty() && (plain(zone.name) == name || plain(zone.id) == name));
            const double d = distance(zone.center, site.pos);
            if (same || d <= std::min(3000.0, zone.radius * 0.5)) {
                const double rank = same ? -1.0 / (1.0 + d) : d;  // a name or Location match first
                if (rank < nearest) {
                    nearest = rank;
                    siteZone_[s] = static_cast<int>(z);
                }
            }
        }
    }
    if (sites_.empty() || provinceSide_ <= 0) return;
    const int side = provinceSide_;
    const double cw = (provinceMax_.x - provinceMin_.x) / side, ch = (provinceMax_.y - provinceMin_.y) / side;
    const double reach2 = balance_.provinceSiteReach * balance_.provinceSiteReach;
    for (std::size_t cell = 0; cell < cells; ++cell) {
        const double cx = provinceMin_.x + (static_cast<double>(cell % static_cast<std::size_t>(side)) + 0.5) * cw;
        const double cy = provinceMin_.y + (static_cast<double>(cell / static_cast<std::size_t>(side)) + 0.5) * ch;
        double best = reach2;
        int pick = -1;
        for (std::size_t s = 0; s < sites_.size(); ++s) {
            if (sites_[s].skipped || sites_[s].off()) continue;  // gone: its marker is off (moved on, destroyed)
            const double dx = sites_[s].pos.x - cx, dy = sites_[s].pos.y - cy;
            const double d2 = dx * dx + dy * dy;
            if (d2 < best) {
                best = d2;
                pick = static_cast<int>(s);
            }
        }
        provinceSites_[cell] = pick;
    }
    // Where each place's people stand outdoors: a cell is the ground of the place with
    // the most of them within peopleReach of it (seen 2026-11-15: a circle round each
    // place left downtown Boston's streets, full of raiders, mutants and ghouls, empty).
    provincePeople_.assign(cells, -1);
    std::vector<int> count(cells, 0);
    const double pr = balance_.peopleReach;
    for (std::size_t s = 0; s < sites_.size(); ++s) {
        if (sites_[s].skipped || sites_[s].off() || sites_[s].people.empty()) continue;
        std::vector<int> here;  // cells this place's people stand in, counted
        for (const Vec2& p : sites_[s].people) {
            const int x0 = std::max(0, static_cast<int>((p.x - pr - provinceMin_.x) / cw));
            const int x1 = std::min(side - 1, static_cast<int>((p.x + pr - provinceMin_.x) / cw));
            const int y0 = std::max(0, static_cast<int>((p.y - pr - provinceMin_.y) / ch));
            const int y1 = std::min(side - 1, static_cast<int>((p.y + pr - provinceMin_.y) / ch));
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) {
                    const double cx = provinceMin_.x + (x + 0.5) * cw, cy = provinceMin_.y + (y + 0.5) * ch;
                    if (distance(Vec2{cx, cy}, p) <= pr) here.push_back(y * side + x);
                }
        }
        std::sort(here.begin(), here.end());
        for (std::size_t i = 0; i < here.size();) {
            std::size_t j = i;
            while (j < here.size() && here[j] == here[i]) ++j;
            const auto cell = static_cast<std::size_t>(here[i]);
            const int n = static_cast<int>(j - i);
            if (n > count[cell]) {
                count[cell] = n;
                provincePeople_[cell] = static_cast<int>(s);
            }
            i = j;
        }
    }
    // The ground between a place's people near it is theirs too: one area round the place
    // and them, not a circle round each with holes between (seen 2026-11-22: Diamond City's
    // guards made a ragged patchwork). Their outline (convex hull) of those within
    // townHullReach of the place, over cells no place's people hold already.
    for (std::size_t s = 0; s < sites_.size(); ++s) {
        if (sites_[s].skipped || sites_[s].off() || sites_[s].people.size() < 2) continue;
        std::vector<Vec2> pts{sites_[s].pos};
        for (const Vec2& p : sites_[s].people)
            if (distance(p, sites_[s].pos) <= balance_.townHullReach) pts.push_back(p);
        if (pts.size() < 3) continue;
        std::sort(pts.begin(), pts.end(), [](const Vec2& a, const Vec2& b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
        auto cross = [](const Vec2& o, const Vec2& a, const Vec2& b) {
            return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
        };
        std::vector<Vec2> hull(2 * pts.size());
        std::size_t k = 0;
        for (std::size_t i = 0; i < pts.size(); ++i) {
            while (k >= 2 && cross(hull[k - 2], hull[k - 1], pts[i]) <= 0.0) --k;
            hull[k++] = pts[i];
        }
        for (std::size_t i = pts.size() - 1, t = k + 1; i > 0; --i) {
            while (k >= t && cross(hull[k - 2], hull[k - 1], pts[i - 1]) <= 0.0) --k;
            hull[k++] = pts[i - 1];
        }
        hull.resize(k > 1 ? k - 1 : k);
        if (hull.size() < 3) continue;
        double minX = 1e18, minY = 1e18, maxX = -1e18, maxY = -1e18;
        for (const Vec2& h : hull) {
            minX = std::min(minX, h.x);
            minY = std::min(minY, h.y);
            maxX = std::max(maxX, h.x);
            maxY = std::max(maxY, h.y);
        }
        const int x0 = std::max(0, static_cast<int>((minX - provinceMin_.x) / cw));
        const int x1 = std::min(side - 1, static_cast<int>((maxX - provinceMin_.x) / cw));
        const int y0 = std::max(0, static_cast<int>((minY - provinceMin_.y) / ch));
        const int y1 = std::min(side - 1, static_cast<int>((maxY - provinceMin_.y) / ch));
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const Vec2 c{provinceMin_.x + (x + 0.5) * cw, provinceMin_.y + (y + 0.5) * ch};
                bool inside = true;
                for (std::size_t i = 0; i < hull.size() && inside; ++i)
                    inside = cross(hull[i], hull[(i + 1) % hull.size()], c) >= 0.0;
                const auto cell = static_cast<std::size_t>(y * side + x);
                if (inside && provincePeople_[cell] < 0) provincePeople_[cell] = static_cast<int>(s);
            }
    }
    // Each place's grounds as the game draws them (its Location's exterior cells): a cell
    // lying in two places' grounds goes to the nearer place.
    provinceGround_.assign(cells, -1);
    constexpr double kGameCell = 4096.0;
    for (std::size_t s = 0; s < sites_.size(); ++s) {
        if (sites_[s].skipped || sites_[s].off()) continue;
        for (const auto& [gx, gy] : sites_[s].grounds) {
            const double ax = gx * kGameCell, ay = gy * kGameCell;
            const int x0 = std::max(0, static_cast<int>((ax - provinceMin_.x) / cw));
            const int x1 = std::min(side - 1, static_cast<int>((ax + kGameCell - provinceMin_.x) / cw));
            const int y0 = std::max(0, static_cast<int>((ay - provinceMin_.y) / ch));
            const int y1 = std::min(side - 1, static_cast<int>((ay + kGameCell - provinceMin_.y) / ch));
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) {
                    const Vec2 c{provinceMin_.x + (x + 0.5) * cw, provinceMin_.y + (y + 0.5) * ch};
                    if (c.x < ax || c.x >= ax + kGameCell || c.y < ay || c.y >= ay + kGameCell) continue;
                    int& at = provinceGround_[static_cast<std::size_t>(y * side + x)];
                    if (at < 0 || distance(c, sites_[s].pos) < distance(c, sites_[static_cast<std::size_t>(at)].pos))
                        at = static_cast<int>(s);
                }
        }
    }
    // Stray creatures (no place of their kind near): wild ground where they stand.
    provinceWild_.assign(cells, -1);
    for (const WildPoint& w : wild_) {
        const int code = ownerCode(w.side);
        if (code < kNativeBase) continue;  // a kind no place has: nothing to colour it by
        const int x0 = std::max(0, static_cast<int>((w.pos.x - pr - provinceMin_.x) / cw));
        const int x1 = std::min(side - 1, static_cast<int>((w.pos.x + pr - provinceMin_.x) / cw));
        const int y0 = std::max(0, static_cast<int>((w.pos.y - pr - provinceMin_.y) / ch));
        const int y1 = std::min(side - 1, static_cast<int>((w.pos.y + pr - provinceMin_.y) / ch));
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const double cx = provinceMin_.x + (x + 0.5) * cw, cy = provinceMin_.y + (y + 0.5) * ch;
                if (distance(Vec2{cx, cy}, w.pos) <= pr) provinceWild_[static_cast<std::size_t>(y * side + x)] = static_cast<std::int16_t>(code);
            }
    }
}

void LogisticsSim::ensureProvinces() {
    if (provinceSide_ <= 0 || provinces_.size() != static_cast<std::size_t>(provinceSide_ * provinceSide_)) initProvinces();
    if (provincesFresh_) stepProvinces(0.0);
}

double LogisticsSim::provinceShareOurs() const {
    int ours = 0, claimed = 0;
    for (const auto o : provinces_) {
        if (o < 0) continue;
        ++claimed;
        ours += o == 0 ? 1 : 0;
    }
    return claimed > 0 ? static_cast<double>(ours) / claimed : 0.0;
}

void LogisticsSim::stepProvinces(double dt) {
    if (provinceSide_ <= 0 || provinces_.size() != static_cast<std::size_t>(provinceSide_ * provinceSide_)) {
        initProvinces();
        if (provinceSide_ <= 0) return;
    }
    mapProvinceSites();
    const auto& zones = threat_.zones();
    const int side = provinceSide_;
    const double cw = (provinceMax_.x - provinceMin_.x) / side, ch = (provinceMax_.y - provinceMin_.y) / side;
    // Who holds each site's ground (seen in game 2026-11-15: places took the faction of
    // the nearest sector, and our settlements pulled in everything 6000 round, so a raider
    // gallery showed as ours, mirelurks as Gunners, cleared places still held):
    //   ours: in a sector we hold, or one of our settlements (within kOwnSettlement);
    //   nobody: cleared in the game, or the sector it is the place of is cleared;
    //   the sector's holder: the place of a sector (it goes with the sector in the war);
    //   its own people (natives, from Fallout4.esm: who the game puts there);
    //   -2: none of these (the old reach of the sectors decides).
    constexpr double kOwnSettlement = 2500.0;
    std::vector<std::int16_t> siteHolder(sites_.size(), -2);
    // held by its own people (or taken while empty): only round the place itself, as
    // they stay home (seen in game 2026-11-15: a raider brewery coloured the roads round it)
    std::vector<double> siteLocal(sites_.size(), 0.0);  // how far round it, 0 all its ground
    // round itself: nativeReach, or less for a small place (a ship: Site::reach)
    auto ownReach = [&](std::size_t s) { return siteOwnReach(s); };
    // per sector, worked out once a pass (by name it cost the grid ~20 ms a pass)
    std::vector<char> rabbleZone(zones.size(), 0);
    for (std::size_t i = 0; i < zones.size(); ++i) rabbleZone[i] = balance_.doctrine(zones[i].faction).encircles <= 0.0;
    auto rabble = [&](const InfluenceZone& z) { return rabbleZone[static_cast<std::size_t>(&z - zones.data())] != 0; };
    // a manned post of ours holds the ground round it, as a camp does (seen 2026-11-15:
    // the owner wanted our posts to look like You and What Army 2's camps)
    auto postNear = [&](Vec2 p) {
        for (const auto& cp : threat_.checkpoints())
            if (cp.manned() && cp.node < graph_.nodeCount() && distance(graph_.node(cp.node).pos, p) <= balance_.postReach) return true;
        return false;
    };
    // Held by its own people (not taken since by someone else): it also holds where they
    // stand outdoors (provincePeople_). One rule for every place (seen 2026-11-15: a raider
    // brewery whose people stay inside was drawn as a wide camp, downtown left empty).
    std::vector<char> ownPeople(sites_.size(), 0);
    std::vector<char> friendGround(sites_.size(), 0);  // a friendly people's home: its grounds before our camps
    std::vector<char> zoneHasSite(zones.size(), 0);
    for (std::size_t s = 0; s < sites_.size() && s < siteZone_.size(); ++s)
        if (siteZone_[s] >= 0 && static_cast<std::size_t>(siteZone_[s]) < zones.size()) zoneHasSite[static_cast<std::size_t>(siteZone_[s])] = 1;
    for (std::size_t s = 0; s < sites_.size(); ++s) {
        const Site& site = sites_[s];
        if (site.skipped || site.off()) continue;
        bool ours = false;
        for (const NodeIndex n : ownedSettlements_)  // close by, or the same place (seen 2026-11-15: Jamaica
            ours |= n < graph_.nodeCount() &&     // Plain's marker stands 3082 from its workbench)
                    (distance(graph_.node(n).pos, site.pos) <= kOwnSettlement ||
                     (!site.location.empty() && sameId(site.location, graph_.node(n).location)));
        // a camp of ours (war5.cpp) or a post: ours round it only (seen 2026-11-15: the camp
        // at Peabody House took all of Peabody's ground and stood ringed by the front); not
        // the home of a friendly people (seen 2026-11-21: Peabody House became ours)
        // (a quest faction only once it is here and at peace: not the Brotherhood before it came)
        const bool questFaction = sameId(site.native, "brotherhood") || sameId(site.native, "railroad") || sameId(site.native, "institute");
        const bool friendlyPeople = !site.native.empty() && !site.cleared() && isFriendlyNative(site.native) &&
                                    !nativeGone(site.native) && s < siteNative_.size() && siteNative_[s] >= 0 &&
                                    (!questFaction || standingOf(site.native) == FactionStanding::Friendly ||
                                     standingOf(site.native) == FactionStanding::Neutral);
        // A sector we take does not take the homes of a friendly people in it: they are still
        // there (seen 2026-11-22: taking Faneuil Hall made the USS Constitution ours).
        if (!friendlyPeople)
            for (const auto& z : zones)
                ours |= z.playerHeld && !z.skipped && distance(z.center, site.pos) <= z.radius;
        const bool camp = !ours && !friendlyPeople && (footholdNear(site.pos, balance_.footholdReach) || postNear(site.pos));
        int zi = s < siteZone_.size() ? siteZone_[s] : -1;
        if (zi >= 0 && friendlyPeople && static_cast<std::size_t>(zi) < zones.size() &&
            !sameId(site.native, zones[static_cast<std::size_t>(zi)].faction))
            zi = -1;  // its own people, not the sector's holder
        if (ours || camp) {
            siteHolder[s] = 0;
            if (camp) {
                siteLocal[s] = balance_.footholdReach;
                for (const auto& f : footholds_)
                    if (f.ours() && f.cut && distance(site.pos, f.pos) <= f.reach(balance_.footholdReach))
                        siteLocal[s] = f.reach(balance_.footholdReach);
            }
        } else if (site.cleared()) {
            siteHolder[s] = -1;
        } else if (zi >= 0) {
            const auto& z = zones[static_cast<std::size_t>(zi)];
            const bool friendHome = friendHoldsZone(z);
            siteHolder[s] = z.playerHeld ? 0
                            : friendHome || (!z.vacant && z.activity > 0.0) ? static_cast<std::int16_t>(1 + zi)
                                                                            : -1;
            // a place holds round itself and where its people stand, not the land: raiders
            // their camp, a faction at peace with us its place, and an army its places too
            // (seen 2026-11-21: the Gunners' Quincy sector, 24000 round, coloured the whole
            // south shore; the synths' 9000 round Malden, where super mutants are more):
            // the rest of an army's sector is its claim (the pale wash), not its ground
            if (siteHolder[s] > 0) siteLocal[s] = ownReach(s);
            ownPeople[s] = siteHolder[s] > 0;
        } else if (s < siteNative_.size() && siteNative_[s] >= 0 && !nativeGone(site.native)) {
            siteHolder[s] = static_cast<std::int16_t>(kNativeBase + siteNative_[s]);
            siteLocal[s] = ownReach(s);
            ownPeople[s] = 1;
            friendGround[s] = friendlyPeople;
        }
        // an empty place someone took since (war5.cpp)
        if (siteHolder[s] == -1 && s < siteHold_.size() && !siteHold_[s].takenBy.empty()) {
            const int code = ownerCode(siteHold_[s].takenBy);
            if (code >= 0) {
                siteHolder[s] = static_cast<std::int16_t>(code);
                siteLocal[s] = code != 0 ? ownReach(s) : 0.0;
            }
        }
        // an empty place (cleared, its sector emptied) is nobody's round itself only, not
        // all the land nearer to it than to any other place (seen 2026-11-15: a cleared
        // place left the Charles shore's mirelurks and a raider camp beside it uncoloured)
        if (siteHolder[s] == -1) siteLocal[s] = ownReach(s);
    }
    // Who should hold each cell now: a sector we hold covering it, else its site's
    // holder (all the land, as the sites cover it), else the strongest enemy sector
    // covering it, else ours near one of our settlements, else nobody.
    auto heldRaw = [&](int cell) -> std::int16_t {
        const Vec2 c{provinceMin_.x + (cell % side + 0.5) * cw, provinceMin_.y + (cell / side + 0.5) * ch};
        if (const auto* camp = occupiedCampNear(c, balance_.footholdReach))
            return static_cast<std::int16_t>(ownerCode(camp->occupier));
        // A friendly people's grounds stay theirs though our camp is near or our sector
        // covers them (seen 2026-11-22: the USS Constitution in our Faneuil Hall sector).
        const int site = static_cast<std::size_t>(cell) < provinceSites_.size() ? provinceSites_[static_cast<std::size_t>(cell)] : -1;
        if (site >= 0 && friendGround[static_cast<std::size_t>(site)] &&
            distance(sites_[static_cast<std::size_t>(site)].pos, c) <= siteLocal[static_cast<std::size_t>(site)])
            return siteHolder[static_cast<std::size_t>(site)];
        {
            const int yard = static_cast<std::size_t>(cell) < provinceGround_.size() ? provinceGround_[static_cast<std::size_t>(cell)] : -1;
            if (yard >= 0 && friendGround[static_cast<std::size_t>(yard)]) return siteHolder[static_cast<std::size_t>(yard)];
        }
        for (const auto& z : zones)
            if (z.playerHeld && !z.skipped && distance(z.center, c) <= z.radius) return 0;

        if (footholdNear(c, balance_.footholdReach) || postNear(c)) return 0;  // round a camp or post of ours
        if (site >= 0 && siteHolder[static_cast<std::size_t>(site)] != -2) {
            const auto si = static_cast<std::size_t>(site);
            if (siteLocal[si] <= 0.0 || distance(sites_[si].pos, c) <= siteLocal[si]) return siteHolder[si];
            // beyond: where some place's people stand, else ground no place holds
        }
        const int folk = static_cast<std::size_t>(cell) < provincePeople_.size() ? provincePeople_[static_cast<std::size_t>(cell)] : -1;
        if (folk >= 0 && ownPeople[static_cast<std::size_t>(folk)]) return siteHolder[static_cast<std::size_t>(folk)];
        // A friendly people's grounds as the game draws them (its Location's exterior cells),
        // though an army's sector covers them (seen 2026-11-21: the Gunners' Quincy sector
        // took part of the Atom Cats' yard); not where another place's people stand.
        const int yard = static_cast<std::size_t>(cell) < provinceGround_.size() ? provinceGround_[static_cast<std::size_t>(cell)] : -1;
        if (yard >= 0 && friendGround[static_cast<std::size_t>(yard)]) return siteHolder[static_cast<std::size_t>(yard)];
        int best = -1;
        for (std::size_t i = 0; i < zones.size(); ++i) {
            const auto& z = zones[i];
            if (z.skipped || (!z.playerHeld && z.activity <= 0.0)) continue;
            // a rabble holds only round its camp (seen 2026-11-15: Poseidon Energy's raiders
            // coloured a whole district)
            // (and one with places of its own, a rabble or an army, holds only theirs: their
            // ground is set above; an army's sector with no place, a field camp, holds it)
            if (!z.playerHeld && zoneHasSite[i]) continue;
            const double reach = !z.playerHeld && rabble(z) ? std::min(z.radius, balance_.rabbleReach) : z.radius;
            if (distance(z.center, c) > reach) continue;
            const auto* b = best < 0 ? nullptr : &zones[static_cast<std::size_t>(best)];
            if (!b || (z.playerHeld && !b->playerHeld) || (z.playerHeld == b->playerHeld && z.strength > b->strength))
                best = static_cast<int>(i);
        }
        if (best >= 0) return zones[static_cast<std::size_t>(best)].playerHeld ? 0 : static_cast<std::int16_t>(1 + best);
        for (const NodeIndex n : ownedSettlements_)
            if (n < graph_.nodeCount() && distance(graph_.node(n).pos, c) <= 8000.0) return 0;
        // stray creatures where they stand (seen 2026-11-15: the Charles River's mirelurks)
        if (static_cast<std::size_t>(cell) < provinceWild_.size() && provinceWild_[static_cast<std::size_t>(cell)] >= 0)
            return provinceWild_[static_cast<std::size_t>(cell)];
        return -1;
    };
    // The land round a place's ground that nobody else holds is its people's too, as far
    // as their numbers carry (Balance::landPerHead): spread from the place and from where
    // they stand, over nobody's cells only, the strongest reach first (as influence).
    const int cellCount = side * side;
    std::vector<std::int16_t> ground(static_cast<std::size_t>(cellCount));
    for (int cell = 0; cell < cellCount; ++cell) ground[static_cast<std::size_t>(cell)] = heldRaw(cell);
    // which place gives each cell its holder (its grounds, or where its people stand)
    provinceFrom_.assign(static_cast<std::size_t>(cellCount), -1);
    for (int cell = 0; cell < cellCount; ++cell) {
        const auto c = static_cast<std::size_t>(cell);
        if (ground[c] < 0) continue;
        const int nearSite = c < provinceSites_.size() ? provinceSites_[c] : -1;
        const int folk = c < provincePeople_.size() ? provincePeople_[c] : -1;
        const Vec2 at{provinceMin_.x + (cell % side + 0.5) * cw, provinceMin_.y + (cell / side + 0.5) * ch};
        if (nearSite >= 0) {
            const auto ns = static_cast<std::size_t>(nearSite);
            if (siteHolder[ns] == ground[c] && (siteLocal[ns] <= 0.0 || distance(sites_[ns].pos, at) <= siteLocal[ns])) {
                provinceFrom_[c] = nearSite;
                continue;
            }
        }
        const int yard = c < provinceGround_.size() ? provinceGround_[c] : -1;
        if (yard >= 0 && friendGround[static_cast<std::size_t>(yard)] && siteHolder[static_cast<std::size_t>(yard)] == ground[c]) {
            provinceFrom_[c] = yard;
            continue;
        }
        if (folk >= 0 && ownPeople[static_cast<std::size_t>(folk)] && siteHolder[static_cast<std::size_t>(folk)] == ground[c])
            provinceFrom_[c] = folk;
    }
    {
        struct Reach {
            double left;
            int cell;
            std::int16_t who;
            int from;  // the site
            bool operator<(const Reach& o) const { return left < o.left; }
        };
        std::priority_queue<Reach> todo;
        for (std::size_t s = 0; s < sites_.size(); ++s) {
            if (!ownPeople[s] || siteHolder[s] <= 0) continue;
            const Site& site = sites_[s];
            // creatures hold nothing beyond where they stand (owner's rule, 2026-11-15)
            const Doctrine& cd = balance_.doctrine(site.native);
            if (cd.infestation > 0.0 || cd.roaming > 0.0) continue;
            // a town holds where its guards stand, not the land round it (seen 2026-11-15:
            // Diamond City's green spread over the Mass Pike Tunnel)
            if (isFriendlyNative(site.native)) continue;
            const double heads = site.folkOut + balance_.landInsideWeight * site.folkIn;
            if (heads <= 0.0) continue;
            const double land = std::min(balance_.landMax, balance_.landPerHead * std::sqrt(heads));
            auto seed = [&](Vec2 p, double left) {
                const int c = provinceAt(p);
                if (c >= 0) todo.push({left, c, siteHolder[s], static_cast<int>(s)});
            };
            seed(site.pos, (siteLocal[s] > 0.0 ? siteLocal[s] : ownReach(s)) + land);
            for (const Vec2& p : site.people) seed(p, balance_.peopleReach + land);
        }
        std::vector<double> best(static_cast<std::size_t>(cellCount), 0.0);
        std::vector<char> cleared(static_cast<std::size_t>(cellCount), 0);  // a place just cleared stays nobody's
        // noMansLand(cell) for each cell nobody holds. Whether a place is empty and untaken
        // depends on the place alone, so it is worked out once per place in this pass, not
        // once per cell (it was ~20 ms a step on a 120 x 120 grid).
        std::vector<signed char> placeEmpty(sites_.size(), -1);
        for (int cell = 0; cell < cellCount; ++cell) {
            const auto c = static_cast<std::size_t>(cell);
            if (ground[c] >= 0 || c >= provinceSites_.size()) continue;
            const int s = provinceSites_[c];
            if (s < 0) continue;
            const auto si = static_cast<std::size_t>(s);
            const Vec2 at{provinceMin_.x + (cell % side + 0.5) * cw, provinceMin_.y + (cell / side + 0.5) * ch};
            if (distance(at, sites_[si].pos) > ownReach(si)) continue;
            if (placeEmpty[si] < 0) placeEmpty[si] = siteEmpty(si) && siteTakenBy(si).empty() ? 1 : 0;
            cleared[c] = placeEmpty[si] != 0;
        }
        std::vector<std::int16_t> land(static_cast<std::size_t>(cellCount), -1);
        std::vector<int> landFrom(static_cast<std::size_t>(cellCount), -1);
        const double diag = std::sqrt(cw * cw + ch * ch);
        while (!todo.empty()) {
            const Reach r = todo.top();
            todo.pop();
            const auto c = static_cast<std::size_t>(r.cell);
            if (r.left <= best[c]) continue;
            best[c] = r.left;
            if (ground[c] >= 0 && ground[c] != r.who) continue;  // another's ground: no further
            if (cleared[c]) continue;
            if (ground[c] < 0 && land[c] < 0) {
                land[c] = r.who;
                landFrom[c] = r.from;
            }
            const int x = r.cell % side, y = r.cell / side;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    const int nx = x + dx, ny = y + dy;
                    if ((!dx && !dy) || nx < 0 || ny < 0 || nx >= side || ny >= side) continue;
                    const double left = r.left - (dx && dy ? diag : (dx ? cw : ch));
                    const auto n = static_cast<std::size_t>(ny * side + nx);
                    if (left > best[n]) todo.push({left, ny * side + nx, r.who, r.from});
                }
        }
        for (std::size_t c = 0; c < ground.size(); ++c)
            if (ground[c] < 0 && land[c] >= 0) {
                ground[c] = land[c];
                provinceFrom_[c] = landFrom[c];
            }
    }
    auto held = [&](int cell) -> std::int16_t { return ground[static_cast<std::size_t>(cell)]; };
    // The front moves while a sector is fought for (seen in game 2026-11-15: an assault
    // showed nothing until it was over): the share of the other side beaten so far is
    // the share of its ground lost, from the side the attack comes from.
    struct Push {
        int zone;
        Vec2 dir;      // unit vector from the sector's centre toward the attackers
        double share;  // 0..1
        bool ours;     // we attack (else they attack our sector)
    };
    std::vector<Push> pushes;
    for (const auto& b : battles_) {
        if (b.outcome != BattleOutcome::Ongoing || b.zone < 0 || static_cast<std::size_t>(b.zone) >= zones.size()) continue;
        const auto& z = zones[static_cast<std::size_t>(b.zone)];
        Vec2 from = z.center;
        double best = -1.0, share = 0.0;
        const bool ours = b.kind == BattleKind::Assault && !z.playerHeld;
        if (ours) {
            share = b.startEnemy > 0.0 ? (b.startEnemy - b.enemy) / b.startEnemy : 0.0;
            for (const NodeIndex n : ownedSettlements_)
                if (n < graph_.nodeCount() && (best < 0.0 || distance(graph_.node(n).pos, z.center) < best)) {
                    best = distance(graph_.node(n).pos, z.center);
                    from = graph_.node(n).pos;
                }
            for (const auto& o : zones)
                if (o.playerHeld && &o != &z && (best < 0.0 || distance(o.center, z.center) < best)) {
                    best = distance(o.center, z.center);
                    from = o.center;
                }
        } else if (b.kind == BattleKind::ZoneDefense && z.playerHeld) {
            const double start = b.startMinutemen + b.startSynths;
            share = start > 0.0 ? (start - b.ours()) / start : 0.0;
            for (const auto& o : zones)
                if (!o.playerHeld && !o.vacant && o.activity > 0.0 && sameId(o.faction, z.faction) &&
                    (best < 0.0 || distance(o.center, z.center) < best)) {
                    best = distance(o.center, z.center);
                    from = o.center;
                }
        } else {
            continue;
        }
        const double len = distance(from, z.center);
        if (len < 1.0 || share <= 0.0) continue;
        pushes.push_back({b.zone, {(from.x - z.center.x) / len, (from.y - z.center.y) / len}, std::clamp(share, 0.0, 1.0), ours});
    }
    // Protect cells containing active sites inside player-held sectors so ZoneDefense
    // push visuals never flip siteOwnerAt() away from "us" while the sector is still held.
    std::vector<char> siteCell(static_cast<std::size_t>(cellCount), 0);
    for (const Site& site : sites_) {
        if (site.skipped || site.off()) continue;
        const int c = provinceAt(site.pos);
        if (c >= 0 && static_cast<std::size_t>(c) < siteCell.size()) siteCell[static_cast<std::size_t>(c)] = 1;
    }
    auto pushOf = [&](int cell, std::int16_t r) -> std::int16_t {
        for (const auto& p : pushes) {
            const auto& z = zones[static_cast<std::size_t>(p.zone)];
            const Vec2 c{provinceMin_.x + (cell % side + 0.5) * cw, provinceMin_.y + (cell / side + 0.5) * ch};
            if (p.ours ? r != 1 + p.zone
                       : (r != 0 || siteCell[static_cast<std::size_t>(cell)] != 0 || distance(c, z.center) > z.radius))
                continue;
            const double s = ((c.x - z.center.x) * p.dir.x + (c.y - z.center.y) * p.dir.y) / std::max(1.0, z.radius);
            if (s > 1.0 - 2.0 * p.share) return p.ours ? 0 : static_cast<std::int16_t>(1 + p.zone);
        }
        return r;
    };
    // Armies in the field hold the ground round them and their supply lines (war7.cpp):
    // where they go the colour goes at once; what they leave creeps back.
    const std::vector<std::int16_t> armies = armyGround();
    auto armyOf = [&](int cell, std::int16_t r) -> std::int16_t {
        const auto c = static_cast<std::size_t>(cell);
        if (c >= armies.size() || armies[c] <= -9998 || siteCell[c] != 0) return r;
        return armies[c];
    };
    auto gapAt = [&](int cell) {
        const auto c = static_cast<std::size_t>(cell);
        return c < armies.size() && armies[c] == -9998;  // a cut line: its holder shows at once
    };
    auto wantOf = [&](int cell, std::int16_t r) { return armyOf(cell, pushOf(cell, r)); };
    auto desired = [&](int cell) { return wantOf(cell, held(cell)); };
    // A new grid (new game, or its size changed) is drawn at once.
    if (provincesFresh_) {
        provincesFresh_ = false;
        for (int cell = 0; cell < side * side; ++cell) provinces_[static_cast<std::size_t>(cell)] = desired(cell);
        return;
    }
    // A cell changes hands only next to one already held by the new owner (the line
    // creeps), or where nobody stands; a few cells an hour.
    int budget = std::max(1, static_cast<int>(dt * side * 2.0));
    for (int cell = 0; cell < side * side && budget > 0; ++cell) {
        const std::int16_t base = held(cell);
        const std::int16_t want = wantOf(cell, base);
        std::int16_t& now = provinces_[static_cast<std::size_t>(cell)];
        if (now == want) continue;
        bool next = now < 0 || want < 0 || want != base || gapAt(cell);  // the fight's front goes where it is fought
        const int x = cell % side, y = cell / side;
        for (int dy = -1; dy <= 1 && !next; ++dy)
            for (int dx = -1; dx <= 1 && !next; ++dx) {
                const int nx = x + dx, ny = y + dy;
                if ((dx || dy) && nx >= 0 && ny >= 0 && nx < side && ny < side)
                    next = provinces_[static_cast<std::size_t>(ny * side + nx)] == want;
            }
        if (!next) {  // seed the change at the sector's own centre
            for (std::size_t i = 0; i < zones.size() && !next; ++i)
                next = provinceAt(zones[i].center) == cell && want == (zones[i].playerHeld ? 0 : 1 + static_cast<int>(i));
        }
        if (next) {
            now = want;
            if (want == base) --budget;  // the fight's front shows at once, the rest creeps
        }
    }
}

// ---------------------------------------------------------------- the step

void LogisticsSim::stepV18(double dt) {
    if (now_ >= nextRosterGrowth_) {
        const bool first = nextRosterGrowth_ <= 0.0;
        nextRosterGrowth_ = now_ + 24.0;
        int active = 0;
        for (const auto& s : roster_) active += s.status == 0 ? 1 : 0;
        const int target = std::clamp(static_cast<int>(armySize() / balance_.rosterPer), balance_.rosterMin,
                                      balance_.rosterMax);
        // A new campaign starts with a few named men; then one a day at most.
        int add = first ? std::max(0, target - active) : (active < target ? 1 : 0);
        while (add-- > 0) enlist(Rank::Private);
        // Gently prune oldest fallen memorials near cap so dead entries don't bloat saves.
        const std::size_t softCap = static_cast<std::size_t>(std::max(balance_.rosterMax * 4, 200));
        if (roster_.size() > softCap) {
            std::size_t excess = roster_.size() - softCap;
            roster_.erase(std::remove_if(roster_.begin(), roster_.end(),
                                         [&](const Soldier& s) {
                                             if (excess > 0 && s.status == 1) {
                                                 --excess;
                                                 return true;
                                             }
                                             return false;
                                         }),
                          roster_.end());
        }
        const bool hasSpyEnemy = std::any_of(threat_.zones().begin(), threat_.zones().end(), [&](const InfluenceZone& z) {
            return spyEligibleZone(z, balance_) && factionHasSpies(z.faction, balance_);
        });
        if (!first && hasSpyEnemy) enemySpies_ = std::min(0.5, enemySpies_ + 0.01);  // they keep trying
    }
    stepSpies();
    stepDuties();    // war6.cpp
    stepRetreats();  // war7.cpp
    stepRegroups();  // war7.cpp
    stepClaims();    // war8.cpp: posts taken empty
    stepFronts(dt);
    stepProvinces(dt);
    if (nextDailyReport_ <= 0.0) {
        nextDailyReport_ = (std::floor(now_ / 24.0) + 1.0) * 24.0 + 7.0;
    } else if (now_ >= nextDailyReport_) {
        nextDailyReport_ = (std::floor(now_ / 24.0) + 1.0) * 24.0 + 7.0;
        SimEvent e;
        e.type = EventType::DailyReport;
        e.time = now_;
        emit(std::move(e));
    }
}

// ---------------------------------------------------------------- save v18

void LogisticsSim::saveV18(ByteWriter& w) const {
    w.u32(static_cast<std::uint32_t>(roster_.size()));
    for (const auto& s : roster_) {
        w.u32(s.id);
        w.str(s.name);
        w.u8(static_cast<std::uint8_t>(s.rank));
        w.f64(s.xp);
        w.u8(s.role);
        w.u8(s.status);
        w.u32(s.posting);
    }
    w.u32(nextSoldierId_);
    w.u32(static_cast<std::uint32_t>(spyJobs_.size()));
    for (const auto& j : spyJobs_) {
        w.u32(j.agent);
        w.u8(static_cast<std::uint8_t>(j.mission));
        w.u32(static_cast<std::uint32_t>(j.zone + 1));
        w.u32(j.node == kInvalidNode ? 0u : static_cast<std::uint32_t>(j.node) + 1u);
        w.f64(j.due);
    }
    w.u32(0);  // v18 sector recon, superseded by v45
    w.u32(static_cast<std::uint32_t>(disinfoUntil_.size()));
    for (const double t : disinfoUntil_) w.f64(t);
    w.f64(enemySpies_);
    w.u32(static_cast<std::uint32_t>(pendingEnemyPlans_.size()));
    for (const auto& p : pendingEnemyPlans_) {
        w.u32(static_cast<std::uint32_t>(p.first));
        w.u8(p.second);
    }
    w.u32(static_cast<std::uint32_t>(agitated_.size()));
    for (const auto& a : agitated_) {
        w.u32(static_cast<std::uint32_t>(a.first));
        w.f64(a.second);
    }
    w.u8(static_cast<std::uint8_t>(frontStance_));
    w.u8(autoGarrison_ ? 1 : 0);
    w.f64(nextFrontOrder_);
    w.f64(nextDailyReport_);
    w.f64(nextRosterGrowth_);
    std::uint32_t defended = 0;
    for (const auto& b : battles_) defended += b.enemyPlan || b.enemyKnown ? 1u : 0u;
    w.u32(defended);
    for (const auto& b : battles_) {
        if (!b.enemyPlan && !b.enemyKnown) continue;
        w.u32(b.id);
        w.u8(b.enemyPlan);
        w.u8(b.enemyKnown ? 1 : 0);
    }
    w.u32(static_cast<std::uint32_t>(provinceSide_));
    w.u32(static_cast<std::uint32_t>(provinces_.size()));
    for (const auto o : provinces_) w.u8(static_cast<std::uint8_t>(o + 1));  // -1..254
}

bool LogisticsSim::loadV18(ByteReader& r) {
    std::uint32_t n = 0;
    if (!r.count(n, 10000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        Soldier s;
        std::uint8_t rank = 0;
        if (!r.u32(s.id) || !r.str(s.name, 128) || !r.u8(rank) || !r.f64(s.xp) || !r.u8(s.role) || !r.u8(s.status) ||
            !r.u32(s.posting))
            return false;
        s.rank = static_cast<Rank>(std::min<std::uint8_t>(rank, static_cast<std::uint8_t>(Rank::Captain)));
        roster_.push_back(s);
    }
    if (!r.u32(nextSoldierId_) || !r.count(n, 10000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        SpyJob j;
        std::uint8_t m = 0;
        std::uint32_t zone = 0, node = 0;
        if (!r.u32(j.agent) || !r.u8(m) || !r.u32(zone) || !r.u32(node) || !r.f64(j.due)) return false;
        j.mission = static_cast<SpyMission>(std::min<std::uint8_t>(m, static_cast<std::uint8_t>(SpyMission::CounterIntel)));
        j.zone = static_cast<int>(zone) - 1;
        j.node = node == 0 || node > graph_.nodeCount() ? kInvalidNode : static_cast<NodeIndex>(node - 1);
        spyJobs_.push_back(j);
    }
    // Clear any stale battle/mission postings whose battle or spy job no longer exists.
    for (auto& s : roster_) {
        if (s.status != 0 || s.posting == 0) continue;
        if (s.role == 0) {
            const Battle* b = battle(s.posting);
            if (!b || b->outcome != BattleOutcome::Ongoing) s.posting = 0;
        } else {
            const bool onJob = std::any_of(spyJobs_.begin(), spyJobs_.end(),
                                           [&](const SpyJob& j) { return j.agent == s.id; });
            if (!onJob) s.posting = 0;
        }
    }
    for (auto* list : {&legacyIntelUntil_, &disinfoUntil_}) {
        if (!r.count(n, 10000)) return false;
        list->assign(n, 0.0);
        for (auto& t : *list)
            if (!r.f64(t)) return false;
    }
    if (!r.f64(enemySpies_) || !r.count(n, 10000)) return false;
    enemySpies_ = std::clamp(enemySpies_, 0.0, 1.0);
    for (std::uint32_t i = 0; i < n; ++i) {
        std::uint32_t key = 0;
        std::uint8_t plan = 0;
        if (!r.u32(key) || !r.u8(plan)) return false;
        pendingEnemyPlans_.emplace_back(static_cast<int>(key), plan);
    }
    if (!r.count(n, 10000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::uint32_t node = 0;
        double until = 0.0;
        if (!r.u32(node) || !r.f64(until)) return false;
        if (node < graph_.nodeCount()) agitated_.emplace_back(static_cast<NodeIndex>(node), until);
    }
    std::uint8_t stance = 0, autoG = 0;
    if (!r.u8(stance) || !r.u8(autoG) || !r.f64(nextFrontOrder_) || !r.f64(nextDailyReport_) || !r.f64(nextRosterGrowth_))
        return false;
    frontStance_ = static_cast<FrontStance>(std::min<std::uint8_t>(stance, 3));
    autoGarrison_ = autoG != 0;
    if (!r.count(n, 10000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::uint32_t id = 0;
        std::uint8_t plan = 0, known = 0;
        if (!r.u32(id) || !r.u8(plan) || !r.u8(known)) return false;
        for (auto& b : battles_)
            if (b.id == id) {
                b.enemyPlan = std::min<std::uint8_t>(plan, 5);  // EnemyPlan 0..4, DefensePlan 0..5
                b.enemyKnown = known != 0;
            }
    }
    std::uint32_t side = 0;
    if (!r.u32(side) || !r.count(n, 128 * 128)) return false;
    std::vector<std::int16_t> cells(n);
    for (auto& c : cells) {
        std::uint8_t v = 0;
        if (!r.u8(v)) return false;
        c = static_cast<std::int16_t>(static_cast<int>(v) - 1);
    }
    // The grid is rebuilt when its size changed (balance.json provinceSide).
    if (static_cast<int>(side) == std::clamp(balance_.provinceSide, 4, 128) && n == side * side) {
        initProvinces();
        provinces_ = std::move(cells);
        // drawn afresh at the first step: the rules of who holds a place may have changed
        // since the save, and what the game says of the places comes after the load
        provincesFresh_ = true;
    }
    return true;
}

// ---------------------------------------------------------------- who sees an attack coming

bool LogisticsSim::attackSeen(int fromZone, Vec2 target, double nearTarget) const {
    const auto& zones = threat_.zones();
    const bool fromOk = fromZone >= 0 && static_cast<std::size_t>(fromZone) < zones.size();
    const Vec2 from = fromOk ? zones[static_cast<std::size_t>(fromZone)].center : target;
    for (const auto& cp : threat_.checkpoints()) {
        if (!cp.manned() || cp.node >= graph_.nodeCount()) continue;
        const Vec2 p = graph_.node(cp.node).pos;
        if (distance(p, target) <= nearTarget) return true;  // a post by the target
        if (fromOk && distance(p, from) <= balance_.intelRange) return true;  // a post watching their road out
    }
    return fromOk && intelOn(fromZone);  // a foothold or lookout on them, or our scouting
}

// ---------------------------------------------------------------- relief we send

double LogisticsSim::reliefHours(int fromZone, Vec2 to) const {
    Vec2 from = to;
    const auto& zones = threat_.zones();
    if (fromZone >= 0 && static_cast<std::size_t>(fromZone) < zones.size()) {
        from = zones[static_cast<std::size_t>(fromZone)].center;
    } else {
        double best = -1.0;
        for (NodeIndex n : ownedSettlements_) {
            if (n >= graph_.nodeCount() || isOccupied(n)) continue;
            const double d = distance(graph_.node(n).pos, to);
            if (best < 0.0 || d < best) {
                best = d;
                from = graph_.node(n).pos;
            }
        }
    }
    return std::max(0.25, distance(from, to) * 1.3 / std::max(100.0, balance_.ourReliefSpeed));
}

LogisticsSim::ReliefAdvice LogisticsSim::reliefAdvice(int kind, const std::string& target, int fromZone, int men) const {
    ReliefAdvice a;
    const auto& zones = threat_.zones();
    Vec2 to;
    double defense = 0.0, attack = 0.0;  // before the fight (power)
    double ours = 0.0, theirs = 0.0;     // a battle under way (troops)
    const Battle* fight = nullptr;
    if (kind == 0) {
        const Caravan* c = nullptr;
        try {
            c = caravan(static_cast<CaravanId>(std::stoul(target)));
        } catch (...) {
            return a;
        }
        if (!c || c->state != CaravanState::UnderAttack) return a;
        to = caravanPos(*c);
        a.where = graph_.node(c->origin).name + " -> " + graph_.node(c->destination).name;
        a.enemy = c->attackerFaction;
        a.hoursLeft = std::max(0.0, c->attackDeadline - now_);
        const CarrierSpec& spec = balance_.carrier(c->carrier);
        defense = c->escortPower + spec.armor * c->carrierCount;
        attack = std::max(0.1, c->attackPower);
    } else if (kind == 1) {
        const SettlementState* s = settlement(target);
        if (!s || s->occupied) return a;
        to = graph_.node(s->node).pos;
        a.where = graph_.node(s->node).name;
        a.enemy = s->attacker;
        for (const auto& b : battles_)
            if (b.node == s->node && b.kind == BattleKind::SettlementDefense && b.outcome == BattleOutcome::Ongoing) fight = &b;
        if (!fight) {
            if (!s->underAttack) return a;
            a.hoursLeft = std::max(0.0, s->attackDeadline - now_);
            defense = settlementDefense(*s);
            attack = std::max(0.1, s->attackPower);
        }
    } else {
        const int zi = findZone(target);
        if (zi < 0 || !zones[static_cast<std::size_t>(zi)].playerHeld || zi == fromZone) return a;
        const auto& z = zones[static_cast<std::size_t>(zi)];
        to = z.center;
        a.where = zoneName(zi);
        a.enemy = z.faction;
        for (const auto& b : battles_)
            if (b.zone == zi && b.kind == BattleKind::ZoneDefense && b.outcome == BattleOutcome::Ongoing) fight = &b;
        if (!fight) {
            if (!z.underAttack) return a;
            a.hoursLeft = std::max(0.0, z.attackDeadline - now_);
            defense = zoneDefense(zi);
            attack = std::max(0.1, z.attackPower);
        }
    }
    if (fight) {
        a.fighting = true;
        a.hoursLeft = -1.0;
        a.enemy = fight->faction;
        ours = fight->ours();
        theirs = fight->enemy;
    }
    // Where they leave from (as sendRelief) and what the way costs them (as arriveRelief).
    Vec2 from = to;
    if (fromZone >= 0) {
        if (static_cast<std::size_t>(fromZone) >= zones.size()) return a;
        const auto& src = zones[static_cast<std::size_t>(fromZone)];
        if (!src.playerHeld || src.underAttack || zoneInBattle(fromZone)) return a;
        a.available = std::floor(src.garrison);
        from = src.center;
    } else {
        a.available = std::floor(manpower_);
        double best = -1.0;
        for (NodeIndex n : ownedSettlements_) {
            if (n >= graph_.nodeCount() || isOccupied(n)) continue;
            const double d = distance(graph_.node(n).pos, to);
            if (best < 0.0 || d < best) {
                best = d;
                from = graph_.node(n).pos;
            }
        }
    }
    double lossShare = 0.0;
    for (const auto& z : zones) {
        if (z.playerHeld || z.skipped || z.vacant || z.activity <= 0.0) continue;
        const Vec2 ab{to.x - from.x, to.y - from.y};
        const double len2 = ab.x * ab.x + ab.y * ab.y;
        double t = len2 > 0.0 ? ((z.center.x - from.x) * ab.x + (z.center.y - from.y) * ab.y) / len2 : 0.0;
        t = std::clamp(t, 0.0, 1.0);
        const Vec2 nearest{from.x + ab.x * t, from.y + ab.y * t};
        if (distance(nearest, z.center) > z.radius) continue;
        lossShare += balance_.reliefWayLoss * z.strength * z.activity * (1.0 - z.suppression);
    }
    const double reach = 1.0 - std::clamp(lossShare, 0.0, 0.5);  // share of them that get there
    a.hoursThere = reliefHours(fromZone, to);
    a.inTime = a.hoursLeft < 0.0 || a.hoursThere <= a.hoursLeft;
    auto chance = [&](double sent) {
        const double got = std::floor(sent * reach);
        if (fight) {
            const double o = ours + got;
            return o + theirs > 0.0 ? o / (o + theirs) : 0.0;
        }
        const double d = defense + got * balance_.troopPower;
        return d + attack > 0.0 ? d / (d + attack) : 0.0;
    };
    a.winAlone = chance(0.0);
    a.ok = true;
    const int most = static_cast<int>(std::max(0.0, a.available));
    a.advised = most;
    for (int m = 1; m <= most; ++m) {
        if (chance(m) >= balance_.reliefAdviceWin) {
            a.advised = m;
            break;
        }
    }
    a.winWith = chance(men >= 0 ? std::min(men, most) : a.advised);
    return a;
}

std::uint32_t LogisticsSim::sendRelief(int kind, const std::string& target, double men, int fromZone,
                                       std::uint32_t officer) {
    men = std::floor(men);
    if (men < 1.0 || kind < 0 || kind > 2) return 0;
    Soldier* leader = officer ? soldierMut(officer) : nullptr;
    if (officer && (!leader || !soldierFree(*leader))) return 0;
    auto& zones = threat_.zones();
    Vec2 to;
    GameHours lastUseful = -1.0;  // after this it is pointless (a convoy's fight is over)
    if (kind == 0) {
        const Caravan* c = nullptr;
        try {
            c = caravan(static_cast<CaravanId>(std::stoul(target)));
        } catch (...) {
            return 0;
        }
        if (!c || c->state != CaravanState::UnderAttack) return 0;
        to = caravanPos(*c);
        lastUseful = c->attackDeadline;
    } else if (kind == 1) {
        const SettlementState* s = settlement(target);
        if (!s || s->occupied || (!s->underAttack && !settlementInBattle(s->node))) return 0;
        to = graph_.node(s->node).pos;
    } else {
        const int zi = findZone(target);
        if (zi < 0 || !zones[static_cast<std::size_t>(zi)].playerHeld) return 0;
        if (!zones[static_cast<std::size_t>(zi)].underAttack && !zoneInBattle(zi)) return 0;
        to = zones[static_cast<std::size_t>(zi)].center;
        if (zi == fromZone) return 0;
    }
    // Where the men come from: the reserve, or a sector of ours that is not itself fighting.
    if (fromZone >= 0) {
        if (static_cast<std::size_t>(fromZone) >= zones.size()) return 0;
        auto& src = zones[static_cast<std::size_t>(fromZone)];
        if (!src.playerHeld || src.underAttack || zoneInBattle(fromZone)) return 0;
        men = std::min(men, std::floor(src.garrison));
    } else {
        men = std::min(men, std::floor(manpower_));
    }
    if (men < 1.0) return 0;
    const double hours = reliefHours(fromZone, to);
    if (lastUseful >= 0.0 && now_ + hours > lastUseful) return 0;  // they would come too late
    if (fromZone >= 0) zones[static_cast<std::size_t>(fromZone)].garrison -= men;
    else manpower_ -= men;
    OurReliefInfo r;
    r.id = nextReliefId_++;
    r.kind = kind;
    r.target = target;
    r.men = men;
    r.fromZone = fromZone;
    r.to = to;
    r.from = fromZone >= 0 ? zones[static_cast<std::size_t>(fromZone)].center : to;
    if (fromZone < 0) {
        double best = -1.0;
        for (NodeIndex n : ownedSettlements_) {
            if (n >= graph_.nodeCount() || isOccupied(n)) continue;
            const double d = distance(graph_.node(n).pos, to);
            if (best < 0.0 || d < best) {
                best = d;
                r.from = graph_.node(n).pos;
            }
        }
    }
    r.arrive = now_ + hours;
    ourReliefs_.push_back(r);
    if (leader) {
        leader->duty = Duty::Relief;
        leader->dutyRef = std::to_string(r.id);
        leader->role = 0;
        std::erase(orderPicks_, leader->id);
        noteSoldier(*leader, "leads " + std::to_string(static_cast<int>(men)) + " men to relieve " +
                                 (kind == 0 ? std::string("a convoy") : kind == 1 ? graph_.node(graph_.find(target)).name
                                                                                  : zoneName(findZone(target))) +
                                 ".");
    }
    return r.id;
}

void LogisticsSim::giveBack(const OurReliefInfo& r, double men) {
    men = std::max(0.0, std::floor(men));
    if (men <= 0.0) return;
    auto& zones = threat_.zones();
    if (r.fromZone >= 0 && static_cast<std::size_t>(r.fromZone) < zones.size() &&
        zones[static_cast<std::size_t>(r.fromZone)].playerHeld)
        zones[static_cast<std::size_t>(r.fromZone)].garrison += men;
    else
        manpower_ += men;  // their sector is gone: to the reserve
}

void LogisticsSim::arriveRelief(OurReliefInfo& r) {
    auto& zones = threat_.zones();
    // Losses on the way: each enemy sector the straight way crosses.
    double lossShare = 0.0;
    for (const auto& z : zones) {
        if (z.playerHeld || z.skipped || z.vacant || z.activity <= 0.0) continue;
        const Vec2 ab{r.to.x - r.from.x, r.to.y - r.from.y};
        const double len2 = ab.x * ab.x + ab.y * ab.y;
        double t = len2 > 0.0 ? ((z.center.x - r.from.x) * ab.x + (z.center.y - r.from.y) * ab.y) / len2 : 0.0;
        t = std::clamp(t, 0.0, 1.0);
        const Vec2 nearest{r.from.x + ab.x * t, r.from.y + ab.y * t};
        if (distance(nearest, z.center) > z.radius) continue;
        lossShare += balance_.reliefWayLoss * z.strength * z.activity * (1.0 - z.suppression);
    }
    // A named soldier leading them loses fewer on the way (x0.9 a rank: a Captain x0.6).
    const Soldier* leading = onDuty(Duty::Relief, std::to_string(r.id));
    if (leading) lossShare *= 1.0 - 0.1 * static_cast<double>(leading->rank);
    const double men = std::floor(r.men * (1.0 - std::clamp(lossShare, 0.0, 0.5)));
    // He joins the fight they reach (or steadies the men of the place they reach).
    auto officerJoins = [&](Battle* fight) {
        if (!leading || !fight) return;
        Soldier* s = soldierMut(leading->id);
        if (!s || s->posting != 0) return;
        s->posting = fight->id;
        fight->morale = std::min(100.0, fight->morale + static_cast<double>(s->rank) * 1.5);
    };
    SimEvent e;
    e.type = EventType::OurRelief;
    e.time = now_;
    e.pos = r.to;
    e.ours = men;
    e.flag = true;
    if (men < 1.0) {
        e.flag = false;
        e.note = "Our relief was cut to pieces on the way.";
        emit(std::move(e));
        return;
    }
    bool joined = false;
    if (r.kind == 0) {
        Caravan* c = nullptr;
        try {
            c = findCaravan(static_cast<CaravanId>(std::stoul(r.target)));
        } catch (...) {
        }
        if (c) {
            e.caravan = c->id;
            e.pos = caravanPos(*c);
        }
        if (c && c->state == CaravanState::Relieved) {  // the player is there: they join in 3D
            joined = true;
            e.note = std::to_string(static_cast<int>(men)) + " of our men reach the convoy.";
            giveBack(r, men);  // they go home after the fight the game shows
        } else if (c && c->state == CaravanState::UnderAttack) {
            joined = true;
            const CarrierSpec& spec = balance_.carrier(c->carrier);
            c->escortPower += men * balance_.troopPower;
            const double defense = c->escortPower + spec.armor * c->carrierCount;
            c->winChance = defense / (defense + std::max(0.1, c->attackPower));
            const bool won = rng_.chance(c->winChance);
            e.note = std::to_string(static_cast<int>(men)) + " of our men reach the convoy" +
                     (won ? ": the ambush is broken." : ", too late to save it.");
            emit(e);
            resolveAmbush(*c, won, 1.0 - balance_.cargoLossOnWin, now_);
            giveBack(r, won ? men * (1.0 - balance_.garrisonLossOnWin) : men * balance_.garrisonSurviveOnLoss);
            return;
        }
    } else if (r.kind == 1) {
        SettlementState* s = findSettlement(r.target);
        if (s) e.node = s->node;
        Battle* fight = nullptr;
        for (auto& b : battles_)
            if (s && b.node == s->node && b.kind == BattleKind::SettlementDefense && b.outcome == BattleOutcome::Ongoing)
                fight = &b;
        if (fight) {
            joined = true;
            e.battle = fight->id;
            fight->minutemen += men;
            fight->morale = std::min(100.0, fight->morale + balance_.reinforceMorale);
            officerJoins(fight);
            e.note = std::to_string(static_cast<int>(men)) + " of our men join the fight at " +
                     graph_.node(s->node).name + ".";
        } else if (s && s->underAttack && !s->occupied) {
            joined = true;
            s->garrison += men;  // they stay to hold it (the Garrisons page moves them)
            e.note = std::to_string(static_cast<int>(men)) + " of our men reach " + graph_.node(s->node).name +
                     " before the attack.";
        }
    } else {
        const int zi = findZone(r.target);
        e.zone = zi;
        Battle* fight = nullptr;
        for (auto& b : battles_)
            if (zi >= 0 && b.zone == zi && b.kind == BattleKind::ZoneDefense && b.outcome == BattleOutcome::Ongoing)
                fight = &b;
        if (fight) {
            joined = true;
            e.battle = fight->id;
            fight->minutemen += men;
            fight->morale = std::min(100.0, fight->morale + balance_.reinforceMorale);
            officerJoins(fight);
            e.note = std::to_string(static_cast<int>(men)) + " of our men join the fight at " + zoneName(zi) + ".";
        } else if (zi >= 0 && zones[static_cast<std::size_t>(zi)].playerHeld &&
                   zones[static_cast<std::size_t>(zi)].underAttack) {
            joined = true;
            zones[static_cast<std::size_t>(zi)].garrison += men;
            e.note = std::to_string(static_cast<int>(men)) + " of our men reach " + zoneName(zi) + " before the attack.";
        }
    }
    if (!joined) {  // nothing left to fight for: they go home
        giveBack(r, men);
        e.flag = false;
        e.note = "Our relief found the fight over and went home.";
    }
    emit(std::move(e));
}

void LogisticsSim::stepOurReliefs() {
    for (std::size_t i = 0; i < ourReliefs_.size();) {
        if (ourReliefs_[i].arrive > now_) {
            ++i;
            continue;
        }
        OurReliefInfo r = ourReliefs_[i];
        ourReliefs_.erase(ourReliefs_.begin() + static_cast<std::ptrdiff_t>(i));
        arriveRelief(r);
    }
}

// ---------------------------------------------------------------- save v29

void LogisticsSim::saveV29(ByteWriter& w) const {
    const auto& zones = threat_.zones();
    std::uint32_t n = 0;
    for (const auto& z : zones) n += z.underAttack && z.warnAt > 0.0 ? 1 : 0;
    w.u32(n);
    for (std::size_t i = 0; i < zones.size(); ++i)
        if (zones[i].underAttack && zones[i].warnAt > 0.0) {
            w.str(zones[i].id);
            w.f64(zones[i].warnAt);
        }
    n = 0;
    for (const auto& s : settlements_) n += s.underAttack && s.warnAt > 0.0 ? 1 : 0;
    w.u32(n);
    for (const auto& s : settlements_)
        if (s.underAttack && s.warnAt > 0.0) {
            w.str(graph_.node(s.node).id);
            w.f64(s.warnAt);
        }
    w.u32(nextReliefId_);
    w.u32(static_cast<std::uint32_t>(ourReliefs_.size()));
    for (const auto& r : ourReliefs_) {
        w.u32(r.id);
        w.u8(static_cast<std::uint8_t>(r.kind));
        w.str(r.target);
        w.f64(r.men);
        w.u32(static_cast<std::uint32_t>(r.fromZone + 1));
        w.f64(r.from.x);
        w.f64(r.from.y);
        w.f64(r.to.x);
        w.f64(r.to.y);
        w.f64(r.arrive);
    }
}

bool LogisticsSim::loadV29(ByteReader& r) {
    std::uint32_t n = 0;
    if (!r.count(n, 10000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::string id;
        double at = 0.0;
        if (!r.str(id, 256) || !r.f64(at)) return false;
        const int zi = findZone(id);
        if (zi >= 0 && threat_.zones()[static_cast<std::size_t>(zi)].underAttack)
            threat_.zones()[static_cast<std::size_t>(zi)].warnAt = at;
    }
    if (!r.count(n, 10000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::string id;
        double at = 0.0;
        if (!r.str(id, 256) || !r.f64(at)) return false;
        if (SettlementState* s = findSettlement(id); s && s->underAttack) s->warnAt = at;
    }
    if (!r.u32(nextReliefId_)) return false;
    if (!r.count(n, 10000)) return false;
    ourReliefs_.clear();
    for (std::uint32_t i = 0; i < n; ++i) {
        OurReliefInfo o;
        std::uint8_t kind = 0;
        std::uint32_t from = 0;
        if (!r.u32(o.id) || !r.u8(kind) || !r.str(o.target, 256) || !r.f64(o.men) || !r.u32(from) ||
            !r.f64(o.from.x) || !r.f64(o.from.y) || !r.f64(o.to.x) || !r.f64(o.to.y) || !r.f64(o.arrive))
            return false;
        o.kind = std::min<int>(kind, 2);
        o.fromZone = static_cast<int>(from) - 1;
        ourReliefs_.push_back(o);
    }
    if (nextReliefId_ == 0) nextReliefId_ = 1;
    return true;
}

// ---------------------------------------------------------------- save v30

// The spy jobs' flags, in the order saveV18 wrote the jobs: bit 0 staying, bit 1 hidden.
void LogisticsSim::saveV30(ByteWriter& w) const {
    w.u32(static_cast<std::uint32_t>(spyJobs_.size()));
    for (const auto& j : spyJobs_) w.u8(static_cast<std::uint8_t>((j.staying ? 1 : 0) | (j.hidden ? 2 : 0)));
}

bool LogisticsSim::loadV30(ByteReader& r) {
    std::uint32_t n = 0;
    if (!r.count(n, 10000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::uint8_t f = 0;
        if (!r.u8(f)) return false;
        if (i < spyJobs_.size()) {
            spyJobs_[i].staying = (f & 1) != 0;
            spyJobs_[i].hidden = (f & 2) != 0;
        }
    }
    return true;
}

// Saves from before the Institute and its synths were one side hold "synths" here and
// there: they read as "institute".
void LogisticsSim::oneInstitute() {
    const auto fix = [](std::string& f) {
        if (sameId(f, "synths")) f = "institute";
    };
    for (auto& s : settlements_) fix(s.attacker);
    for (auto& s : sites_) fix(s.owner);
    for (auto& cp : threat_.checkpoints()) fix(cp.faction);
    for (auto& p : threat_.enemyPosts()) fix(p.faction);
    for (auto& b : battles_) fix(b.faction);
    for (auto& c : caravans_) fix(c.attackerFaction);
    for (auto& t : tightUntil_) fix(t.first);
}

}  // namespace dplc

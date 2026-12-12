#include "dplc/report.hpp"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <vector>

namespace dplc {

namespace {

std::string fmt(const char* f, double v) {
    char buf[64];
    std::snprintf(buf, sizeof buf, f, v);
    return buf;
}

std::string titleCase(std::string s) {
    bool up = true;
    for (auto& ch : s) {
        if (ch == '_' || ch == '-') {
            ch = ' ';
            up = true;
        } else if (up) {
            ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
            up = false;
        }
    }
    return s;
}

std::string niceFaction(const std::string& f) {
    struct FactionLabel {
        const char* id;
        const char* label;
    };
    static constexpr FactionLabel kNames[] = {
        {"supermutants", "Super mutants"},  {"cultists", "The Children of Atom"},
        {"forged", "The Forged"},           {"brotherhood", "The Brotherhood"},
        {"railroad", "The Railroad"},       {"institute", "The Institute"},
        {"diamondcity", "Diamond City"},    {"machines", "Hostile robots"},
    };
    for (const auto& n : kNames)
        if (sameId(f, n.id)) return n.label;
    return titleCase(f);
}

const char* stateName(CaravanState s) {
    switch (s) {
        case CaravanState::EnRoute: return "EN ROUTE";
        case CaravanState::UnderAttack: return "UNDER FIRE";
        case CaravanState::Relieved: return "ENGAGED";
    }
    return "?";
}

const char* chaseQuip(int level) {
    static const char* quips[] = {
        "A parade ground. Try not to get lost.",
        "Pacified road. Complacency kills.",
        "Light contact. Keep rifles off safe.",
        "Contested grade. Double the escorts.",
        "Ambush corridor. Put armor on point.",
        "Kill zone. Even I would hesitate.",
    };
    return quips[std::clamp(level, 0, kMaxThreat)];
}

}  // namespace

std::string fit(const std::string& s, std::size_t width) {
    if (s.size() <= width) return s;
    if (width == 0) return {};
    return s.substr(0, width - 1) + ".";
}

std::string threatReport(const LogisticsSim& sim, const RoadGraph& graph, std::size_t maxLines) {
    struct Row {
        int level;
        double value;
        EdgeIndex edge;
    };
    std::vector<Row> rows;
    for (EdgeIndex e = 0; e < graph.edgeCount(); ++e) {
        const int level = sim.threat().edgeIndex(e);
        if (level > 0) rows.push_back({level, sim.threat().edgeThreat(e), e});
    }
    std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
        return a.value != b.value ? a.value > b.value : a.edge < b.edge;
    });

    std::string out = "C.H.A.S.E. THREAT INDEX\n";
    if (rows.empty()) return out + chaseQuip(0) + "\n";

    std::size_t shown = 0;
    for (const auto& r : rows) {
        if (shown++ >= maxLines) {
            out += fit("...and " + std::to_string(rows.size() - maxLines) + " more roads", kTerminalWidth) + "\n";
            break;
        }
        const RoadEdge& edge = graph.edge(r.edge);
        std::string line = "[" + std::to_string(r.level) + "] " + sim.nodeDisplayName(edge.a) + " - " +
                           sim.nodeDisplayName(edge.b);
        out += fit(line, kTerminalWidth) + "\n";
        const ThreatSample& sample = sim.threat().edgeSample(r.edge);
        std::string faction = sample.faction;
        if (faction.empty() && sample.zoneIndex >= 0 &&
            static_cast<std::size_t>(sample.zoneIndex) < sim.threat().zones().size())
            faction = sim.threat().zones()[sample.zoneIndex].faction;
        if (!faction.empty()) out += fit("    " + niceFaction(faction), kTerminalWidth) + "\n";
    }
    out += "\nWorst road:\n" + std::string(chaseQuip(rows.front().level)) + "\n";
    return out;
}

std::string convoyReport(const LogisticsSim& sim, const RoadGraph& graph, std::size_t maxLines) {
    std::string out = "CONVOY STATUS\n";
    if (sim.caravans().empty()) return out + "No convoys on the road.\nIdle mules win no wars.\n";
    std::size_t shown = 0;
    for (const auto& c : sim.caravans()) {
        if (shown++ >= maxLines) {
            out += "...\n";
            break;
        }
        double done = 0.0;
        for (std::size_t i = 0; i < c.route.steps.size() && i < c.stepIndex; ++i)
            done += graph.edge(c.route.steps[i].edge).length;
        done += c.progress;
        const double pct = c.route.totalLength > 0 ? 100.0 * done / c.route.totalLength : 100.0;

        out += fit("#" + std::to_string(c.id) + " " + sim.nodeDisplayName(c.origin) + " > " +
                       sim.nodeDisplayName(c.destination),
                   kTerminalWidth) + "\n";
        std::string status = std::string("    ") + stateName(c.state) + " " + fmt("%.0f%%", pct);
        if (c.state == CaravanState::UnderAttack)
            status += " HOLD " + fmt("%.1fh", std::max(0.0, c.attackDeadline - sim.now()));
        out += fit(status, kTerminalWidth) + "\n";
        out += fit("    AMMO " + std::to_string(c.cargo.countOf(CargoCategory::Ammo)) + " WPN " +
                       std::to_string(c.cargo.countOf(CargoCategory::Weapons)) + " AID " +
                       std::to_string(c.cargo.countOf(CargoCategory::Aid)),
                   kTerminalWidth) + "\n";
    }
    return out;
}

std::string statsReport(const LogisticsSim& sim) {
    const SimStats& s = sim.stats();
    std::string out = "LOGISTICS SUMMARY\n";
    out += "Convoys dispatched ... " + std::to_string(s.dispatched) + "\n";
    out += "Delivered ............ " + std::to_string(s.delivered) + "\n";
    out += "Ambushed ............. " + std::to_string(s.ambushes) + "\n";
    out += "Lost to raiders ...... " + std::to_string(s.raided) + "\n";
    out += "Weight delivered ..... " + fmt("%.0f", s.weightDelivered) + "\n";
    out += "Lost in transit ...... " + fmt("%.0f", s.weightLostAttrition) + "\n";
    out += "Lost to raids ........ " + fmt("%.0f", s.weightLostRaids) + "\n";
    const double total = s.weightDelivered + s.weightLostAttrition + s.weightLostRaids;
    if (total > 0) {
        const double eff = 100.0 * s.weightDelivered / total;
        out += "Efficiency ........... " + fmt("%.0f%%", eff) + "\n\n";
        if (eff >= 95) out += "Adequate. Worthy of my eighth revision.\n";
        else if (eff >= 75) out += "Sloppy math. Tighten your escorts.\n";
        else out += "Every lost rifle points back at you.\n";
    }
    return out;
}

// Plain status lines (no Chase voice: the writer's war reports come later).
std::string warReport(const LogisticsSim& sim, std::size_t maxLines) {
    std::string out = "SECTOR STATUS\n";
    out += "Minutemen in reserve . " + fmt("%.0f", sim.manpower()) + "\n";
    out += fit("Kits " + fmt("%.0f", sim.weapons()) + ", supplies " + fmt("%.0f", sim.supplies()) +
                   (sim.armedShare() < 1.0 ? ", some unarmed" : ""),
               kTerminalWidth) + "\n";
    if (sim.synths() >= 1.0) out += "Synths in reserve .... " + fmt("%.0f", sim.synths()) + "\n";
    const std::string guns = gunsLine(sim);
    if (!guns.empty()) out += fit(guns, kTerminalWidth) + "\n";
    out += "\n";
    const auto& zones = sim.threat().zones();
    std::size_t lines = 0;
    for (std::size_t i = 0; i < zones.size() && lines < maxLines; ++i) {
        const auto& z = zones[i];
        const int zi = static_cast<int>(i);
        if ((z.activity <= 0.0 && !z.playerHeld && !z.vacant) || z.skipped) continue;  // not at war with us, or another mod's place
        const auto known = sim.placeKnowledge(PlaceKind::Sector, i);
        if (known.level == KnowledgeLevel::Unknown) continue;
        if (known.level == KnowledgeLevel::Heard) {
            const auto holder = known.reportedHolder.empty() ? "?" : niceFaction(known.reportedHolder);
            out += fit(holder + ": " + sim.zoneName(zi), kTerminalWidth) + "\n";
            ++lines;
            continue;
        }
        const std::string owner = z.playerHeld ? std::string("OURS: ") : z.vacant ? std::string("NO MAN'S LAND: ")
                                                                                  : niceFaction(z.faction) + ": ";
        out += fit(owner + sim.zoneName(zi), kTerminalWidth) + "\n";
        ++lines;
        const bool cut = sim.encircledDays(zi) > 0.0;
        if (z.playerHeld && lines < maxLines) {
            out += fit("  garrison " + fmt("%.0f", z.garrison) + (sim.isFrontline(zi) ? ", frontline" : ", rear") +
                           (cut ? ", cut off" : ""),
                       kTerminalWidth) + "\n";
            ++lines;
        }
        const int powsHere = z.playerHeld ? static_cast<int>(std::lround(sim.captivesIn(zi))) : 0;
        if (powsHere > 0 && lines < maxLines) {
            out += fit("  POWs held: " + std::to_string(powsHere), kTerminalWidth) + "\n";
            ++lines;
        }
        if (!z.playerHeld && !z.vacant && lines < maxLines) {
            const int prisonersHere = static_cast<int>(std::lround(sim.prisonersAt(zi)));
            if (cut && prisonersHere > 0) {
                out += fit("  cut off, " + std::to_string(prisonersHere) + " prisoners", kTerminalWidth) + "\n";
                ++lines;
            } else if (cut) {
                out += fit("  cut off", kTerminalWidth) + "\n";
                ++lines;
            } else if (prisonersHere > 0) {
                out += fit("  " + std::to_string(prisonersHere) + " of ours held prisoner", kTerminalWidth) + "\n";
                ++lines;
            }
        }
        if (z.underAttack && lines < maxLines) {
            const double h = std::max(0.0, z.attackDeadline - sim.now());
            out += fit(z.playerDefending ? std::string("  UNDER ATTACK: you defend")
                                         : "  UNDER ATTACK in " + fmt("%.1f", h) + " hours",
                       kTerminalWidth) + "\n";
            ++lines;
        }
    }
    for (const auto& s : sim.settlements()) {
        if (lines >= maxLines) break;
        const std::string name = sim.nodeDisplayName(s.node);
        if (s.occupied) {
            out += fit("LOST: " + name + " (" + niceFaction(s.attacker) + ", ~" + fmt("%.0f", s.occupiers) + ")",
                       kTerminalWidth) + "\n";
            ++lines;
        } else if (s.underAttack) {
            const double h = std::max(0.0, s.attackDeadline - sim.now());
            out += fit("ATTACK on " + name + " in " + fmt("%.1f", h) + " h", kTerminalWidth) + "\n";
            ++lines;
        } else if (s.garrison >= 0.5) {
            out += fit("OURS: " + name + ", garrison " + fmt("%.0f", s.garrison), kTerminalWidth) + "\n";
            ++lines;
        }
    }
    return out;
}

// Battles under way: what the radio says (estimates under fog of war come from
// the BattleReport events; this page shows our side, which we know).
std::string dailyReport(const LogisticsSim& sim) {
    const auto& zones = sim.threat().zones();
    int held = 0, total = 0, front = 0;
    double pows = 0.0;
    double prisoners = 0.0;
    int cutOurs = 0, cutTheirs = 0;
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const int zi = static_cast<int>(i);
        pows += sim.captivesIn(zi);
        prisoners += sim.prisonersAt(zi);
        if (!zones[i].skipped && sim.encircledDays(zi) > 0.0) {
            if (zones[i].playerHeld) ++cutOurs;
            else if (zones[i].activity > 0.0) ++cutTheirs;
        }
        if (zones[i].skipped || (zones[i].activity <= 0.0 && !zones[i].playerHeld && !zones[i].vacant)) continue;
        ++total;
        if (zones[i].playerHeld) {
            ++held;
            front += sim.isFrontline(zi) ? 1 : 0;
        }
    }
    int battles = 0;
    for (const auto& b : sim.battles()) battles += b.outcome == BattleOutcome::Ongoing ? 1 : 0;
    int agents = 0, named = 0, capturedNamed = 0;
    for (const auto& s : sim.roster()) {
        if (s.status == 0) ++named;
        else if (s.status == 2) ++capturedNamed;
    }
    agents = static_cast<int>(sim.spyJobs().size());
    std::string out = "C.H.A.S.E. MORNING REPORT\n";
    out += fit("Army " + fmt("%.0f", sim.armySize()) + ", reserve " + fmt("%.0f", sim.manpower()) + " of " +
                   fmt("%.0f", sim.manpowerLimit()),
               kTerminalWidth) + "\n";
    out += fit("Kits " + fmt("%.0f", sim.weapons()) + ", supplies " + fmt("%.0f", sim.supplies()), kTerminalWidth) +
           "\n";
    out += fit("Sectors held " + std::to_string(held) + " of " + std::to_string(total) + ", " + std::to_string(front) +
                   " on the front",
               kTerminalWidth) + "\n";
    out += fit("Land " + fmt("%.0f", sim.provinceShareOurs() * 100.0) + "% ours, battles " + std::to_string(battles),
               kTerminalWidth) + "\n";
    out += fit("Named men " + std::to_string(named) + ", agents out " + std::to_string(agents), kTerminalWidth) + "\n";
    int places = 0, working = 0, theirs = 0;  // sites (2026-11-12)
    for (const auto& s : sim.sites()) {
        if (s.skipped || s.role == SiteRole::None) continue;
        if (s.owner == "us") {
            ++places;
            working += s.stage >= 1.0 ? 1 : 0;
        } else if (!s.owner.empty() && s.stage >= 1.0) {
            ++theirs;
        }
    }
    out += fit("Places " + std::to_string(places) + ", " + std::to_string(working) + " working, " +
                   std::to_string(theirs) + " theirs",
               kTerminalWidth) + "\n";
    const int powCount = static_cast<int>(std::lround(pows));
    if (powCount > 0)
        out += fit("Enemy POWs held: " + std::to_string(powCount), kTerminalWidth) + "\n";
    const int prisonerCount = static_cast<int>(std::lround(prisoners));
    if (prisonerCount > 0 && capturedNamed > 0)
        out += fit("Our prisoners: " + std::to_string(prisonerCount) + " (" + std::to_string(capturedNamed) + " named)",
                   kTerminalWidth) + "\n";
    else if (prisonerCount > 0)
        out += fit("Our prisoners: " + std::to_string(prisonerCount), kTerminalWidth) + "\n";
    else if (capturedNamed > 0)
        out += fit("Captured agents: " + std::to_string(capturedNamed), kTerminalWidth) + "\n";
    if (cutOurs > 0 && cutTheirs > 0)
        out += fit("Cut off: " + std::to_string(cutOurs) + " ours, " + std::to_string(cutTheirs) + " theirs",
                   kTerminalWidth) + "\n";
    else if (cutOurs > 0)
        out += fit("Sectors cut off (ours): " + std::to_string(cutOurs), kTerminalWidth) + "\n";
    else if (cutTheirs > 0)
        out += fit("Enemy sectors cut off: " + std::to_string(cutTheirs), kTerminalWidth) + "\n";
    const double leak = sim.enemySpies();
    out += std::string("Enemy spies: ") + (leak < 0.15 ? "few" : leak < 0.3 ? "some" : "many") + "\n";
    std::string needs;
    if (sim.armedShare() < 0.9) needs += "\n- Weapons: men without kits";
    if (sim.supplies() < sim.armySize() * 0.5) needs += "\n- Supplies running low";
    if (sim.manpower() < 5.0) needs += "\n- Reserve nearly empty";
    if (leak >= 0.3) needs += "\n- Hunt their spies";
    if (cutOurs > 0)
        needs += "\n" + fit("- Relieve " + std::to_string(cutOurs) +
                                (cutOurs == 1 ? " cut-off sector" : " cut-off sectors"),
                            kTerminalWidth);
    if (prisonerCount > 0 && capturedNamed > 0)
        needs += "\n" + fit("- Free " + std::to_string(prisonerCount) + " men, " +
                                std::to_string(capturedNamed) + " agents",
                            kTerminalWidth);
    else if (prisonerCount > 0)
        needs += "\n" + fit("- Free " + std::to_string(prisonerCount) +
                                (prisonerCount == 1 ? " prisoner" : " prisoners"),
                            kTerminalWidth);
    else if (capturedNamed > 0)
        needs += "\n" + fit("- Rescue " + std::to_string(capturedNamed) +
                                (capturedNamed == 1 ? " captured agent" : " captured agents"),
                            kTerminalWidth);
    out += needs.empty() ? "Nothing needs you this morning." : "NEEDS THE GENERAL:" + needs;
    return out;
}

std::string soldierDoing(const LogisticsSim& sim, const Soldier& s) {
    if (s.status == 1) return "fallen";
    if (s.status == 2) {
        if (s.capturedIn.empty()) return "captured";
        const int zi = sim.findZone(s.capturedIn);
        return "captured in " + (zi >= 0 ? sim.zoneName(zi) : s.capturedIn);
    }
    std::string what;
    switch (s.duty) {
        case Duty::Front: what = "front commander"; break;
        case Duty::Garrison: {
            const int zi = sim.findZone(s.dutyRef);
            what = "commands " + (zi >= 0 ? sim.zoneName(zi) : s.dutyRef);
            break;
        }
        case Duty::Post: {
            const NodeIndex n = sim.graph().find(s.dutyRef);
            what = "commands the post at " + (n != kInvalidNode ? sim.graph().node(n).name : s.dutyRef);
            break;
        }
        case Duty::March: what = "on the march"; break;
        case Duty::Relief: what = "leading relief"; break;
        default: break;
    }
    if (s.posting != 0) {
        const std::string now = s.role == 1 ? "on a mission" : "in battle";
        what = what.empty() ? now : what + ", " + now;
    }
    if (what.empty()) what = "ready";
    return s.role == 1 && s.duty == Duty::None ? "agent, " + what : what;
}

std::string soldierProfile(const LogisticsSim& sim, std::uint32_t id, std::size_t skip, std::size_t lines) {
    const Soldier* s = sim.soldier(id);
    if (!s) return "";
    std::string out = std::string(rankName(s->rank)) + " " + s->name + "\n";
    out += "Now: " + soldierDoing(sim, *s) + "\n";
    const auto r = static_cast<std::size_t>(s->rank);
    if (s->status == 0 && s->rank < Rank::Captain && r < sim.balance().rankXp.size())
        out += "Experience: " + fmt("%.0f", s->xp) + " of " + fmt("%.0f", sim.balance().rankXp[r]) + " for " +
               rankName(static_cast<Rank>(r + 1)) + "\n";
    out += "Served since day " + std::to_string(static_cast<int>(s->enlistedAt / 24.0) + 1) + "\n";
    out += "Battles " + std::to_string(s->battles) + ", won " + std::to_string(s->wins) + "; missions " +
           std::to_string(s->missions) + ", done " + std::to_string(s->missionsOk);
    if (s->captured > 0) out += "; captured " + std::to_string(s->captured) + (s->captured == 1 ? " time" : " times");
    out += "\n";
    if (s->record.empty()) return out;
    out += "\nRecord (newest first):\n";
    const std::size_t total = s->record.size();
    for (std::size_t k = skip; k < total && k < skip + lines; ++k) out += s->record[total - 1 - k].text + "\n";
    if (total > lines) {
        const std::size_t shown = std::min(total, skip + lines);
        out += "(" + std::to_string(skip + 1) + "-" + std::to_string(shown) + " of " + std::to_string(total) + ")\n";
    }
    return out;
}

std::string rosterReport(const LogisticsSim& sim, std::size_t maxLines) {
    std::string out = "NAMED SOLDIERS\n";
    std::vector<const Soldier*> activeList;
    std::vector<const Soldier*> caughtList;
    int fallen = 0, caught = 0;
    for (const auto& s : sim.roster()) {
        if (s.status == 0) activeList.push_back(&s);
        else if (s.status == 1) ++fallen;
        else if (s.status == 2) {
            ++caught;
            caughtList.push_back(&s);
        }
    }
    auto byRank = [](const Soldier* a, const Soldier* b) { return a->rank > b->rank; };
    std::stable_sort(activeList.begin(), activeList.end(), byRank);
    std::stable_sort(caughtList.begin(), caughtList.end(), byRank);

    const std::size_t capturedReserve =
        caughtList.empty() || maxLines < 2 ? 0
                                           : std::min(caughtList.size(), std::max<std::size_t>(1, maxLines / 4));
    const std::size_t activeCap = maxLines > capturedReserve ? maxLines - capturedReserve : 0;
    std::size_t lines = 0;
    for (const Soldier* s : activeList) {
        if (lines >= activeCap) break;
        out += fit(std::string(rankName(s->rank)) + " " + s->name + ", " + soldierDoing(sim, *s), kTerminalWidth) + "\n";
        ++lines;
    }
    for (const Soldier* s : caughtList) {
        if (lines >= maxLines) break;
        std::string where = s->role == 1 ? "agent, captured" : "captured";
        if (!s->capturedIn.empty()) {
            const int zi = sim.findZone(s->capturedIn);
            const std::string place = zi >= 0 ? sim.zoneName(zi) : s->capturedIn;
            where = "captured in " + place;
        }
        out += fit(std::string(rankName(s->rank)) + " " + s->name + ", " + where, kTerminalWidth) + "\n";
        ++lines;
    }
    out += fit("Fallen " + std::to_string(fallen) + ", captured " + std::to_string(caught), kTerminalWidth);
    return out;
}

std::string battleReport(const LogisticsSim& sim, std::size_t maxLines) {
    static const char* kinds[] = {"Defense of", "Assault on",  "Raid on",       "Checkpoint near",
                                  "Spoiling attack,", "Defense of", "Liberation of", "Uprising at",
                                  "Attack on post", "Feint at"};
    static_assert(std::size(kinds) == static_cast<std::size_t>(kLastBattleKind) + 1);
    std::string out = "FIELD REPORTS\n";
    std::size_t lines = 0;
    for (const auto& b : sim.battles()) {
        if (b.outcome != BattleOutcome::Ongoing || lines + 3 > maxLines) continue;
        const bool atSettlement = b.kind == BattleKind::SettlementDefense || b.kind == BattleKind::Liberation ||
                                  b.kind == BattleKind::Uprising || b.kind == BattleKind::PostAssault;
        const std::string where = atSettlement && b.node < sim.graph().nodeCount() ? sim.nodeDisplayName(b.node)
                                                                                   : sim.zoneName(b.zone);
        out += fit("#" + std::to_string(b.id) + " " + kinds[static_cast<int>(b.kind)] + " " + where,
                   kTerminalWidth) + "\n";
        out += fit("  Hour " + std::to_string(b.round) + ", plan: " + planName(b.plan), kTerminalWidth) + "\n";
        out += fit("  " + fmt("%.0f", b.ours()) + " men, morale " + fmt("%.0f", b.hasPeople() ? b.morale : 100.0),
                   kTerminalWidth) + "\n";
        lines += 3;
    }
    if (lines == 0) out += "No battles under way.\n";
    return out;
}

std::string gunsLine(const LogisticsSim& sim, const Vec2* target) {
    using S = LogisticsSim::GunStatus;
    const S s = target ? sim.gunStatus(*target) : sim.gunStatus();
    const std::string enemyWarn =
        (target && sim.enemyCastleCovers(*target)) ? "Enemy guns at The Castle cover this target." : std::string();
    if (s == S::None) return enemyWarn;

    const NodeIndex n = sim.graph().find(sim.balance().artilleryNode);
    const std::string castleName = n != kInvalidNode ? sim.graph().node(n).name : std::string("the guns");

    int builtBatteries = 0;
    int coveringBatteries = 0;
    int coveringShells = 0;
    std::string firstBuiltWhere;
    std::string coverWhere;
    double bestDist = 1e18;
    double minReload = 1e18;
    for (const auto& bat : sim.artilleryBatteries()) {
        if (!bat.built) continue;
        ++builtBatteries;
        const NodeIndex bn = sim.graph().find(bat.node);
        if (bn == kInvalidNode) continue;
        if (firstBuiltWhere.empty()) firstBuiltWhere = sim.graph().node(bn).name;
        const int batShells = static_cast<int>(std::floor(bat.shells));
        const double d = target ? distance(sim.graph().node(bn).pos, *target) : 0.0;
        if (!target || (d <= sim.balance().artilleryRange && d >= sim.balance().artilleryMinRange)) {
            ++coveringBatteries;
            coveringShells += batShells;
            if (batShells >= 1 && sim.now() < bat.nextReadyAt)
                minReload = std::min(minReload, bat.nextReadyAt - sim.now());
            if (d < bestDist) {
                bestDist = d;
                coverWhere = sim.graph().node(bn).name;
            }
        }
    }

    const int totalShells = std::max(sim.totalArtilleryShells(), sim.artilleryShells());
    const int arsenal = static_cast<int>(std::floor(sim.arsenalShells()));
    const std::string where = !coverWhere.empty() ? coverWhere
                              : !firstBuiltWhere.empty() ? firstBuiltWhere
                                                         : castleName;

    auto shellWord = [](int count) {
        return std::to_string(count) + (count == 1 ? " shell" : " shells");
    };
    std::string shells = shellWord(totalShells);
    if (!target && (builtBatteries > 1 || arsenal > 0)) {
        if (builtBatteries > 1 && arsenal > 0)
            shells += " (" + std::to_string(builtBatteries) + " bat, " + std::to_string(arsenal) + " ars)";
        else if (builtBatteries > 1)
            shells += " (" + std::to_string(builtBatteries) + " bat)";
        else
            shells += " (" + std::to_string(arsenal) + " arsenal)";
    } else if (target && coveringBatteries > 1) {
        const int inRange = std::max(coveringShells, sim.artilleryShells());
        shells = shellWord(inRange) + " across " + std::to_string(coveringBatteries) + " batteries";
    }

    std::string line;
    switch (s) {
        case S::None: break;
        case S::OutOfRange:
            line = builtBatteries > 1
                       ? "Guns: target out of range of all " + std::to_string(builtBatteries) + " batteries."
                       : "Guns: target out of range of " + where + ".";
            break;
        case S::NoShells:
            line = arsenal > 0 && target
                       ? "Guns: no shells in range (" + std::to_string(arsenal) + " at arsenal)."
                       : "Guns: no shells at " + where + ".";
            break;
        case S::Reloading: {
            const double h = sim.gunReloadHours() > 0.0 ? sim.gunReloadHours()
                                                        : (minReload < 1e17 ? minReload : 0.0);
            line = "Guns: reloading, " + fmt("%.0f", std::ceil(h)) + " h. " + shells + ".";
            break;
        }
        case S::Ready:
            if (target && !sim.spotted(*target))
                line = "Guns: ready, " + shells + ". No spotter: half effect.";
            else
                line = "Guns: ready, " + shells + ".";
            break;
    }
    if (!enemyWarn.empty()) line += " " + enemyWarn;
    return line;
}

// Our checkpoints (with their men), then enemy posts (with their own display budget),
// then unheld dangerous chokepoints (matching checkpointSites()), bridges first on ties.
std::string chokepointReport(const LogisticsSim& sim, const RoadGraph& graph, std::size_t maxLines) {
    std::string out = "CHECKPOINTS\n";
    const auto& held = sim.threat().checkpoints();
    std::vector<const Checkpoint*> heldRows;
    for (const auto& cp : held)
        if (cp.node < graph.nodeCount()) heldRows.push_back(&cp);
    std::vector<const Checkpoint*> enemyRows;
    for (const auto& p : sim.threat().enemyPosts())
        if (p.node < graph.nodeCount() && sim.placeKnowledge(PlaceKind::Node, p.node).level >= KnowledgeLevel::Found)
            enemyRows.push_back(&p);

    const std::size_t topBudget =
        enemyRows.empty() ? std::max<std::size_t>(1, maxLines / 2)
                          : std::max<std::size_t>(2, (maxLines * 2) / 3);
    const std::size_t enemyReserve =
        enemyRows.empty() ? 0 : std::min(enemyRows.size(), std::max<std::size_t>(2, maxLines / 4));
    const std::size_t heldCap =
        heldRows.empty() ? 1 : std::max<std::size_t>(1, topBudget > enemyReserve ? topBudget - enemyReserve : 1);

    std::size_t lines = 0;
    if (heldRows.empty()) {
        out += "None established.\n";
        ++lines;
    } else {
        const bool truncHeld = heldRows.size() > heldCap && heldCap > 1;
        const std::size_t showHeld = truncHeld ? heldCap - 1 : std::min(heldRows.size(), heldCap);
        for (std::size_t i = 0; i < showHeld; ++i) {
            const Checkpoint& cp = *heldRows[i];
            const char* tag = cp.building ? "[BUILD] " : cp.mothballed ? "[IDLE] "
                              : cp.automatic ? "[AUTO] " : "[HELD] ";
            out += fit(std::string(tag) + graph.node(cp.node).name + ", " + fmt("%.0f", cp.troops) + " men",
                       kTerminalWidth) + "\n";
            ++lines;
        }
        if (heldRows.size() > showHeld) {
            out += "...and more\n";
            ++lines;
        }
    }

    if (!enemyRows.empty()) {
        const std::size_t enemyCap = std::max<std::size_t>(enemyReserve, topBudget > lines ? topBudget - lines : 0);
        const bool truncEnemy = enemyRows.size() > enemyCap && enemyCap > 1;
        const std::size_t showEnemy = truncEnemy ? enemyCap - 1 : std::min(enemyRows.size(), enemyCap);
        for (std::size_t i = 0; i < showEnemy; ++i) {
            const Checkpoint& p = *enemyRows[i];
            out += fit("[ENEMY] " + graph.node(p.node).name + " (" + p.faction + ")", kTerminalWidth) + "\n";
            ++lines;
        }
        if (enemyRows.size() > showEnemy) {
            out += "...and more\n";
            ++lines;
        }
    }

    struct Row {
        NodeIndex node;
        int level;
    };
    std::vector<Row> open;
    bool unknown = false;
    for (NodeIndex n : graph.articulationPoints()) {
        const RoadNode& node = graph.node(n);
        if (node.kind == NodeKind::Settlement || node.kind == NodeKind::Lair || sim.isOccupied(n)) continue;
        bool taken = sim.postAt(node.id) != nullptr || sim.threat().enemyPostAt(n) != nullptr;
        for (const auto& cp : held) taken |= cp.node == n;
        for (const auto& c : sim.caravans()) taken |= c.build && c.destination == n;
        if (taken) continue;
        int level = 0;
        for (EdgeIndex e : graph.edgesAt(n)) level = std::max(level, sim.threat().edgeIndex(e));
        if (level <= 0) continue;
        if (sim.placeKnowledge(PlaceKind::Node, n).level >= KnowledgeLevel::Heard) open.push_back({n, level});
        else unknown = true;
    }
    std::stable_sort(open.begin(), open.end(), [&](const Row& a, const Row& b) {
        if (a.level != b.level) return a.level > b.level;
        return (graph.node(a.node).kind == NodeKind::Bridge) > (graph.node(b.node).kind == NodeKind::Bridge);
    });
    out += "\nCHOKEPOINTS TO HOLD\n";
    if (open.empty()) out += unknown ? "None known yet.\n" : "None. Every chokepoint is held.\n";
    for (const auto& r : open) {
        if (lines++ >= maxLines) break;
        const RoadNode& node = graph.node(r.node);
        out += fit(std::string(node.kind == NodeKind::Bridge ? "[BRIDGE] " : "[ROAD]   ") + node.name + " [" +
                       std::to_string(r.level) + "]",
                   kTerminalWidth) + "\n";
    }
    out += "\nFour men on the right bridge are\nworth a battalion in the wrong valley.\n";
    return out;
}

std::string sosMessage(const SimEvent& e, const RoadGraph& graph, const LogisticsSim* sim) {
    std::string where = e.node != kInvalidNode && e.node < graph.nodeCount() ? graph.node(e.node).name
                                                                            : std::string("the road");
    std::string who = e.faction.empty() ? std::string("Hostiles") : niceFaction(e.faction);
    if (sim && e.node != kInvalidNode) where = sim->nodeDisplayName(e.node);
    return "MAYDAY: Convoy #" + std::to_string(e.caravan) + " under heavy attack near " + where + ". Enemy: " + who +
           ". Holding for about " + fmt("%.1f", e.holdHours) + " hours. Requesting backup!";
}

}  // namespace dplc

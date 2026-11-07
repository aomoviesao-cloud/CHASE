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
        std::string line = "[" + std::to_string(r.level) + "] " + graph.node(edge.a).name + " - " +
                           graph.node(edge.b).name;
        out += fit(line, kTerminalWidth) + "\n";
        const int zone = sim.threat().edgeSample(r.edge).zoneIndex;
        if (zone >= 0) out += fit("    " + titleCase(sim.threat().zones()[zone].faction), kTerminalWidth) + "\n";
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

        out += fit("#" + std::to_string(c.id) + " " + graph.node(c.origin).name + " > " +
                       graph.node(c.destination).name,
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
    if (sim.synths() >= 1.0) out += "Synths in reserve .... " + fmt("%.0f", sim.synths()) + "\n";
    const std::string guns = gunsLine(sim);
    if (!guns.empty()) out += fit(guns, kTerminalWidth) + "\n";
    out += "\n";
    const auto& zones = sim.threat().zones();
    std::size_t lines = 0;
    for (std::size_t i = 0; i < zones.size() && lines < maxLines; ++i) {
        const auto& z = zones[i];
        const int zi = static_cast<int>(i);
        if ((z.activity <= 0.0 && !z.playerHeld) || z.skipped) continue;  // not at war with us, or another mod's place
        out += fit((z.playerHeld ? std::string("OURS: ") : titleCase(z.faction) + ": ") + sim.zoneName(zi),
                   kTerminalWidth) + "\n";
        ++lines;
        if (z.playerHeld && lines < maxLines) {
            out += fit("  garrison " + fmt("%.0f", z.garrison) + (sim.isFrontline(zi) ? ", frontline" : ", rear"),
                       kTerminalWidth) + "\n";
            ++lines;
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
        const std::string name = sim.graph().node(s.node).name;
        if (s.occupied) {
            out += fit("LOST: " + name + " (" + s.attacker + ", ~" + fmt("%.0f", s.occupiers) + ")", kTerminalWidth) + "\n";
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
        const std::string where = atSettlement && b.node < sim.graph().nodeCount() ? sim.graph().node(b.node).name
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
    const NodeIndex n = sim.graph().find(sim.balance().artilleryNode);
    const std::string where = n != kInvalidNode ? sim.graph().node(n).name : std::string("the guns");
    const std::string shells = std::to_string(sim.artilleryShells()) + (sim.artilleryShells() == 1 ? " shell" : " shells");
    switch (s) {
        case S::None: return {};
        case S::OutOfRange: return "Guns: target out of range of " + where + ".";
        case S::NoShells: return "Guns: no shells (steel at " + where + ").";
        case S::Reloading: return "Guns: reloading, " + fmt("%.0f", std::ceil(sim.gunReloadHours())) + " h. " + shells + ".";
        case S::Ready: break;
    }
    if (target && !sim.spotted(*target)) return "Guns: ready, " + shells + ". No spotter: half effect.";
    return "Guns: ready, " + shells + ".";
}

// Our checkpoints (with their men), then the chokepoints nobody holds yet, the most
// dangerous first (worst Threat Index of the roads meeting there), bridges first on ties.
std::string chokepointReport(const LogisticsSim& sim, const RoadGraph& graph, std::size_t maxLines) {
    std::string out = "CHECKPOINTS\n";
    const auto& held = sim.threat().checkpoints();
    std::size_t lines = 0;
    if (held.empty()) {
        out += "None established.\n";
        ++lines;
    }
    for (const auto& cp : held) {
        if (cp.node >= graph.nodeCount()) continue;
        if (lines >= maxLines / 2) {
            out += "...and more\n";
            ++lines;
            break;
        }
        out += fit(std::string(cp.building ? "[BUILD] " : cp.mothballed ? "[IDLE] " : cp.automatic ? "[AUTO] " : "[HELD] ") + graph.node(cp.node).name + ", " + fmt("%.0f", cp.troops) + " men", kTerminalWidth) + "\n";
        ++lines;
    }
    for (const auto& p : sim.threat().enemyPosts()) {  // theirs: targets for an order
        if (p.node >= graph.nodeCount() || lines >= maxLines / 2) continue;
        out += fit("[ENEMY] " + graph.node(p.node).name + " (" + p.faction + ")", kTerminalWidth) + "\n";
        ++lines;
    }

    struct Row {
        NodeIndex node;
        int level;
    };
    std::vector<Row> open;
    for (NodeIndex n : graph.articulationPoints()) {
        bool taken = sim.threat().enemyPostAt(n) != nullptr;
        for (const auto& cp : held) taken |= cp.node == n;
        if (taken) continue;
        int level = 0;
        for (EdgeIndex e : graph.edgesAt(n)) level = std::max(level, sim.threat().edgeIndex(e));
        open.push_back({n, level});
    }
    std::stable_sort(open.begin(), open.end(), [&](const Row& a, const Row& b) {
        if (a.level != b.level) return a.level > b.level;
        return (graph.node(a.node).kind == NodeKind::Bridge) > (graph.node(b.node).kind == NodeKind::Bridge);
    });
    out += "\nCHOKEPOINTS TO HOLD\n";
    if (open.empty()) out += "None. Every chokepoint is held.\n";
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

std::string sosMessage(const SimEvent& e, const RoadGraph& graph) {
    std::string where = e.node != kInvalidNode && e.node < graph.nodeCount() ? graph.node(e.node).name
                                                                            : std::string("the road");
    std::string who = e.faction.empty() ? std::string("Hostiles") : titleCase(e.faction);
    return "SOS: Convoy #" + std::to_string(e.caravan) + " ambushed near " + where + " by " + who +
           ". Can hold about " + fmt("%.1f", e.holdHours) + " hours.";
}

}  // namespace dplc

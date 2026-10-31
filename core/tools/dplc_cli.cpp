// dplc_cli: validates Data/DPLC/*.json and runs a quick simulation outside the game.
//
//   dplc_cli <data-dir>                         validate + print terminal reports
//   dplc_cli <data-dir> <from> <to> [hours]     also send a test convoy and simulate

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

#include "dplc/config.hpp"
#include "dplc/report.hpp"
#include "dplc/sim.hpp"

using namespace dplc;

static bool readFile(const std::string& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

static int printReport(const char* name, const ConfigReport& r) {
    for (const auto& e : r.errors) std::printf("  ERROR   %s: %s\n", name, e.c_str());
    for (const auto& w : r.warnings) std::printf("  warning %s: %s\n", name, w.c_str());
    return static_cast<int>(r.errors.size());
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: dplc_cli <data-dir> [from to [hours]]\n");
        return 2;
    }
    const std::string dir = argv[1];
    RoadGraph graph;
    Balance balance;
    std::vector<InfluenceZone> zones;
    int errors = 0;
    std::string text;

    ConfigReport rr, zr, br;
    if (!readFile(dir + "/roads.json", text)) {
        std::printf("cannot read %s/roads.json\n", dir.c_str());
        return 1;
    }
    loadRoads(text, graph, rr);
    errors += printReport("roads.json", rr);
    if (readFile(dir + "/zones.json", text)) {
        loadZones(text, zones, zr);
        errors += printReport("zones.json", zr);
    }
    if (readFile(dir + "/balance.json", text)) {
        loadBalance(text, balance, br);
        errors += printReport("balance.json", br);
    }
    std::printf("%zu nodes, %zu roads, %zu zones, %d errors\n\n", graph.nodeCount(), graph.edgeCount(),
                zones.size(), errors);

    LogisticsSim sim(graph, balance, 2077);
    sim.threat().zones() = zones;
    sim.threat().rebuild();

    std::printf("%s\n%s\n", threatReport(sim, graph).c_str(), chokepointReport(sim, graph).c_str());

    if (argc >= 4) {
        DispatchOrder o;
        o.label = "cli";
        o.originId = argv[2];
        o.destinationId = argv[3];
        o.escortPower = 10.0;
        o.cargo.add({1, CargoCategory::Ammo, 0.1f, 600});
        o.cargo.add({2, CargoCategory::Weapons, 10.0f, 6});
        o.cargo.add({3, CargoCategory::Aid, 1.0f, 20});
        const auto r = sim.dispatch(o);
        if (!r) {
            std::printf("dispatch failed (error %d)\n", static_cast<int>(r.error));
            return 1;
        }
        std::printf("Convoy #%u planned: %.1f game hours via", r.id, r.plannedHours);
        for (const auto& s : sim.caravan(r.id)->route.steps) std::printf(" > %s", graph.node(s.to).name.c_str());
        std::printf("\n\n");

        const double hours = argc >= 5 ? std::atof(argv[4]) : 48.0;
        for (double t = 0; t < hours; t += 1.0) {
            sim.advance(1.0);
            for (const auto& e : sim.drainEvents()) {
                if (e.type == EventType::AmbushStarted)
                    std::printf("[%6.2fh] %s\n", e.time, sosMessage(e, graph).c_str());
                else if (e.type == EventType::Raided)
                    std::printf("[%6.2fh] RAIDED. Cargo taken to %s\n", e.time,
                                e.node != kInvalidNode ? graph.node(e.node).name.c_str() : "the wastes");
                else if (e.type == EventType::AmbushRepelled)
                    std::printf("[%6.2fh] Ambush repelled\n", e.time);
                else if (e.type == EventType::Delivered)
                    std::printf("[%6.2fh] Delivered: %u ammo, %u weapons, %u aid\n", e.time,
                                e.cargo.countOf(CargoCategory::Ammo), e.cargo.countOf(CargoCategory::Weapons),
                                e.cargo.countOf(CargoCategory::Aid));
            }
        }
        std::printf("\n%s", statsReport(sim).c_str());
    }
    return errors ? 1 : 0;
}

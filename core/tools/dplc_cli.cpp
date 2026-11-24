// dplc_cli: validates Data/DPLC/*.json and runs a quick simulation outside the game.
//
//   dplc_cli <data-dir>                         validate + print terminal reports
//   dplc_cli <data-dir> <from> <to> [hours]     also send a test convoy and simulate
//   dplc_cli <data-dir> --set <node> <tier> [building] > set.svg   draw a checkpoint set

#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

#include <unordered_map>

#include "dplc/config.hpp"
#include "dplc/placement.hpp"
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

// Bounds (OBND) of the vanilla set pieces, as the game gives them to the DLL.
static PieceShape shapeOf(std::uint32_t form) {
    struct Known { std::uint32_t form; int x0, y0, z0, x1, y1, z1; };
    static const Known known[] = {
        {0x1AE17A, -151, -215, -152, 156, 190, 88}, {0x726CF, -145, -125, -1, 144, 8, 171},
        {0x16BD74, -23, -17, 0, 24, 26, 217},      {0xC3884, -62, -64, 0, 67, 64, 16},
        {0x1E02, -64, -24, 0, 64, 24, 64},          {0x1D8F6, -118, -109, 0, 125, 130, 20},
        {0x72A0C, -76, -27, -2, 68, 27, 65},        {0x2FC43, -22, -26, 0, 19, 20, 27},
        {0x1A90C4, -154, -87, -27, 152, 60, 88},    {0x1E03, -64, -24, 0, 64, 24, 64},
        {0x1E07, -66, -24, 0, 51, 24, 64},          {0x1E08, -64, -24, 0, 64, 24, 64},
        {0x1DF0, -128, -4, 0, 4, 4, 76},            {0x1DF1, -128, -4, 0, 4, 4, 77},
        {0x1DF3, -128, -4, 0, 4, 10, 76},           {0x1DED, -128, -4, 0, 5, 6, 76},
        {0x184533, -225, -8, 0, -30, -3, 118},     {0x184538, -227, -8, 0, -29, -4, 164},
        {0x18453C, -240, -35, 0, -7, 5, 172},      {0x184554, -226, -9, 0, -27, -4, 135},
        {0x1077, -120, -107, 0, 120, 90, 803},     {0x64130, -219, -135, 0, 201, 141, 258},
        {0x21C948, -112, -40, 0, 112, 40, 88},     {0x1AEF13, -799, -84, 0, 852, 396, 352},
        {0x192E0, -151, -215, 0, 156, 190, 240},   {0x726D0, -136, -45, 0, 134, 45, 86}};
    for (const auto& k : known)
        if (k.form == form)
            return {(k.x1 - k.x0) / 2.0, (k.y1 - k.y0) / 2.0, (k.x0 + k.x1) / 2.0, (k.y0 + k.y1) / 2.0,
                    static_cast<double>(k.z1 - k.z0)};
    return {};
}

static void box(const Footprint& f, const char* style, double cx, double cy) {
    std::printf("<polygon style='%s' points='", style);
    const Vec2 r = headingRight(f.heading), u = headingForward(f.heading);
    for (auto [sx, sy] : {std::pair{-1, -1}, {1, -1}, {1, 1}, {-1, 1}}) {
        const double x = f.center.x + r.x * f.halfX * sx + u.x * f.halfY * sy;
        const double y = f.center.y + r.y * f.halfX * sx + u.y * f.halfY * sy;
        std::printf("%.0f,%.0f ", x - cx, cy - y);
    }
    std::printf("'/>\n");
}

static int drawSet(const std::string& dir, RoadGraph& graph, const Balance& balance,
                   const std::vector<InfluenceZone>& zones, const std::string& nodeId, int tier, bool building) {
    std::string text;
    std::unordered_map<std::string, SiteRefs> sites;
    ConfigReport rep;
    const NodeIndex n = graph.find(nodeId);
    if (n == kInvalidNode || tier < 0 || tier >= static_cast<int>(balance.checkpointTiers.size()) ||
        !readFile(dir + "/site_refs.json", text) || !loadSiteRefs(text, sites, rep) || !sites.contains(nodeId)) {
        std::fprintf(stderr, "unknown node or tier, or no site_refs.json entry\n");
        return 1;
    }
    const auto& node = graph.node(n);
    LogisticsSim sim(graph, balance, 1);  // the same road heading as in game
    sim.threat().zones() = zones;
    sim.threat().rebuild();
    const SiteRefs& site = sites[nodeId];
    RoadSpot spot = roadSpotNear(node.pos, node.z, site.roads, sim.siteHeading(n), 1500.0);
    if (!spot.found) spot = {true, node.pos, sim.siteHeading(n), balance.checkpointLayoutHalfWidth};
    std::vector<Footprint> obstacles = site.obstacles;
    std::erase_if(obstacles, [&](const Footprint& f) { return contains(f, spot.pos) || contains(f, node.pos); });
    std::vector<SetPiece> layout = building ? balance.checkpointTiers[tier].building : balance.checkpointTiers[tier].built;
    for (std::size_t i = 0; i < layout.size(); ++i) layout[i].form = layout[i].formAt(nodeId, i);
    std::vector<PieceShape> shapes;
    for (const auto& p : layout) shapes.push_back(shapeOf(p.form));
    std::vector<Vec2> spots = balance.checkpointGuardSpots;
    spots.push_back(balance.checkpointBrahminSpot);
    const SetPlan plan = planCheckpointSet(spot, node.z, layout, shapes, obstacles, spots, balance.checkpointLayoutHalfWidth);

    const double cx = spot.pos.x, cy = spot.pos.y, r = 1600.0;
    std::printf("<svg xmlns='http://www.w3.org/2000/svg' viewBox='%.0f %.0f %.0f %.0f' width='800' height='800'>\n", -r, -r,
                2 * r, 2 * r);
    std::printf("<rect x='%.0f' y='%.0f' width='%.0f' height='%.0f' fill='#e8e4d8'/>\n", -r, -r, 2 * r, 2 * r);
    for (const auto& s : site.roads) {
        std::printf("<line x1='%.0f' y1='%.0f' x2='%.0f' y2='%.0f' stroke='#999' stroke-width='%.0f'/>\n", s.a.x - cx,
                    cy - s.a.y, s.b.x - cx, cy - s.b.y, 2 * s.halfWidth);
        std::printf("<line x1='%.0f' y1='%.0f' x2='%.0f' y2='%.0f' stroke='#fff' stroke-width='6' stroke-dasharray='40 30'/>\n",
                    s.a.x - cx, cy - s.a.y, s.b.x - cx, cy - s.b.y);
    }
    for (const auto& o : obstacles) {
        if (o.zMin > node.z + 400.0 || o.zMax < node.z - 100.0) continue;
        box(o, "fill:#8a6;fill-opacity:0.35;stroke:#575", cx, cy);
    }
    int left = 0;
    std::string leftOut;
    for (std::size_t i = 0; i < plan.pieces.size(); ++i) {
        const auto& p = plan.pieces[i];
        if (!p.placed) {
            ++left;
            char id[16];
            std::snprintf(id, sizeof id, " %X", layout[i].form);
            leftOut += id;
            continue;
        }
        const PieceShape s = shapes[i];
        Footprint f;
        f.center = {p.pos.x + headingRight(p.heading).x * s.offX + headingForward(p.heading).x * s.offY,
                    p.pos.y + headingRight(p.heading).y * s.offX + headingForward(p.heading).y * s.offY};
        f.halfX = s.halfX;
        f.halfY = s.halfY;
        f.heading = p.heading;
        box(f, "fill:#c33;stroke:#600", cx, cy);
    }
    for (std::size_t i = 0; i < plan.guards.size(); ++i)
        std::printf("<circle cx='%.0f' cy='%.0f' r='30' fill='%s'/>\n", plan.guards[i].x - cx, cy - plan.guards[i].y,
                    i + 1 == plan.guards.size() ? "#a70" : "#24c");
    std::printf("<circle cx='%.0f' cy='%.0f' r='25' fill='none' stroke='#000' stroke-width='8'/>\n", node.pos.x - cx,
                cy - node.pos.y);
    const Vec2 f = headingForward(spot.heading);
    std::printf("<line x1='0' y1='0' x2='%.0f' y2='%.0f' stroke='#000' stroke-width='10'/>\n", f.x * 300, -f.y * 300);
    std::printf("<text x='%.0f' y='%.0f' font-size='60'>%s tier %d: heading %.0f, half width %.0f, %s side, %d left out</text>\n",
                -r + 30, -r + 80, nodeId.c_str(), tier, spot.heading, spot.halfWidth, plan.mirrored ? "left" : "right", left);
    std::printf("<text x='%.0f' y='%.0f' font-size='50'>left out:%s</text>\n", -r + 30, r - 40, leftOut.c_str());
    std::printf("</svg>\n");
    return 0;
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
    std::vector<Site> sites;
    if (readFile(dir + "/sites.json", text)) {  // 2026-11-12
        ConfigReport sr;
        loadSites(text, sites, sr);
        errors += printReport("sites.json", sr);
        if (argc < 3 || std::string(argv[2]) != "--provinces") std::printf("%zu sites\n", sites.size());
    }
    std::vector<WildPoint> wild;
    if (readFile(dir + "/wild.json", text)) {
        ConfigReport wr;
        loadWild(text, wild, wr);
        errors += printReport("wild.json", wr);
    }
    // dplc_cli <data-dir> --world: reads world.bin and checks its landscape against
    // ground.json's grids (the same land from the same Fallout4.esm, two tools).
    if (argc >= 3 && std::string(argv[2]) == "--world") {
        WorldMap world;
        GroundMap ground;
        ConfigReport wr, gr;
        const auto t0 = std::chrono::steady_clock::now();
        if (!readFile(dir + "/world.bin", text) || !loadWorld(text, world, wr)) {
            printReport("world.bin", wr);
            std::printf("no world.bin (xmake dplc-world)\n");
            return 1;
        }
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        std::printf("world.bin: %zu cells, %zu floors, %zu obstacles, %zu road lines, read in %.0f ms\n",
                    world.cellCount(), world.floorCount(), world.obstacleCount(), world.roadCount(), ms);
        if (!readFile(dir + "/ground.json", text) || !loadGround(text, ground, gr)) return 0;
        double worst = 0.0, sum = 0.0;
        int count = 0, off = 0;
        for (const auto& g : ground.grids) {
            for (int j = 0; j < ground.n; j += 4) {
                for (int i = 0; i < ground.n; i += 4) {
                    const Vec2 p{g.x0 + i * ground.step, g.y0 + j * ground.step};
                    const auto w = world.landAt(p);
                    if (!w) {
                        ++off;
                        continue;
                    }
                    const double d = std::abs(*w - g.h[static_cast<std::size_t>(j * ground.n + i)]);
                    worst = std::max(worst, d);
                    sum += d;
                    ++count;
                }
            }
        }
        std::printf("landscape vs ground.json: %d points, mean diff %.2f, worst %.2f, %d off world.bin\n", count,
                    count ? sum / count : 0.0, worst, off);
        return 0;
    }
    // dplc_cli <data-dir> --provinces > grid.txt: the war map's province grid as the
    // DLL's MapProvinces gives it to the window (a fresh game: no sector held).
    if (argc >= 3 && std::string(argv[2]) == "--provinces") {
        LogisticsSim sim(graph, balance, 2077);
        sim.threat().zones() = zones;
        sim.threat().rebuild();
        sim.sites() = sites;
        sim.wild() = wild;
        sim.ensureProvinces();
        const auto t0 = std::chrono::steady_clock::now();
        const auto& infl = sim.influence();
        const auto t1 = std::chrono::steady_clock::now();
        sim.advance(1.0);  // one encirclement check
        const auto t2 = std::chrono::steady_clock::now();
        sim.markProvincesStale();
        const auto t3 = std::chrono::steady_clock::now();
        sim.ensureProvinces();  // the whole grid afresh
        const auto t4 = std::chrono::steady_clock::now();
        int roads = 0;
        for (EdgeIndex e = 0; e < graph.edgeCount(); ++e) roads += sim.roadState(e) >= 0 ? 1 : 0;
        const auto t5 = std::chrono::steady_clock::now();
        sim.advance(1.0);
        const auto t6 = std::chrono::steady_clock::now();
        auto ms = [](auto a, auto b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
        std::fprintf(stderr, "influence %.1f ms, first hour %.1f ms, grid afresh %.1f ms, road states %.1f ms (%d shown), next hour %.1f ms\n",
                     ms(t0, t1), ms(t1, t2), ms(t3, t4), ms(t4, t5), roads, ms(t5, t6));
        const auto& cells = sim.provinces();
        const auto& cs = sim.provinceSites();
        const int side = sim.provinceSide();
        std::vector<std::string> factions{"minutemen"};
        auto fi = [&](const std::string& name) {  // creatures are "wild" on the map, as MapProvinces
            const Doctrine& d = sim.balance().doctrine(name);
            const std::string f = d.infestation > 0.0 || d.roaming > 0.0 ? std::string("wild") : name;
            for (std::size_t k = 0; k < factions.size(); ++k)
                if (factions[k] == f) return static_cast<int>(k);
            factions.push_back(f);
            return static_cast<int>(factions.size() - 1);
        };
        std::vector<std::string> rows;
        for (int y = 0; y < side; ++y) {
            std::string row;
            for (int x = 0; x < side; ++x) {
                const auto c = static_cast<std::size_t>(y * side + x);
                int o = cells[c];
                const auto& roads = sim.ourRoadCells();
                if (c < roads.size() && roads[c] && (o < 0 || o >= LogisticsSim::kNativeBase)) o = -1;
                int s = c < cs.size() ? cs[c] : -1;
                if (o < 0 && !sim.noMansLand(static_cast<int>(c))) s = -1;  // as MapProvinces
                if (x > 0) row += ' ';
                if (o < 0) {  // nobody's: whose influence it is under, if anyone's
                    const int in = c < infl.size() ? infl[c] : -1;
                    const int inf = in < 0 ? -1 : in == 0 ? 0 : fi(sim.provinceOwnerName(in));
                    if (s < 0 && inf < 0)
                        row += "-";
                    else
                        row += "-1.-1." + std::to_string(s) + (inf >= 0 ? "." + std::to_string(inf) : std::string());
                    continue;
                }
                const bool sector = o > 0 && o < LogisticsSim::kNativeBase;
                const int f = o > 0 ? fi(sim.provinceOwnerName(o)) : 0;
                row += std::to_string(f) + "." + std::to_string(sector ? o - 1 : -1) + "." + std::to_string(s);
            }
            rows.push_back(row);
        }
        const Vec2 lo = sim.provinceMin(), hi = sim.provinceMax();
        std::printf("%d|%.0f|%.0f|%.0f|%.0f\n", side, lo.x, lo.y, hi.x, hi.y);
        std::string names;
        for (std::size_t k = 0; k < factions.size(); ++k) names += (k ? "," : "") + factions[k];
        std::printf("%s\n", names.c_str());
        for (const auto& r : rows) std::printf("%s\n", r.c_str());
        return 0;
    }
    // dplc_cli <data-dir> --set <node> <tier> [building] > set.svg: the 3D checkpoint
    // set planned from Fallout4.esm alone (site_refs.json), drawn from above.
    if (argc >= 5 && std::string(argv[2]) == "--set") return drawSet(dir, graph, balance, zones, argv[3], std::atoi(argv[4]), argc >= 6);
    std::printf("%zu nodes, %zu roads, %zu zones, %d errors\n\n", graph.nodeCount(), graph.edgeCount(),
                zones.size(), errors);

    LogisticsSim sim(graph, balance, 2077);
    sim.threat().zones() = zones;
    sim.threat().rebuild();

    std::printf("%s\n%s\n%s\n", threatReport(sim, graph).c_str(), chokepointReport(sim, graph).c_str(),
                warReport(sim).c_str());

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

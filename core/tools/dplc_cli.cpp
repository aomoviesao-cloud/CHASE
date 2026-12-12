// dplc_cli: validates Data/DPLC/*.json and runs a quick simulation outside the game.
//
//   dplc_cli <data-dir>                         validate + print terminal reports
//   dplc_cli <data-dir> <from> <to> [hours]     also send a test convoy and simulate
//   dplc_cli <data-dir> --set <node> <tier> [building] > set.svg   draw a checkpoint set
//   dplc_cli <data-dir> --set2 <node> <tier> > set.svg              the same, by the search on the navmesh's cuts
//   dplc_cli <data-dir> --camp <zone> [men] [captives] > camp.svg  draw a held sector's camp
//   dplc_cli <data-dir> --world                                    check world.bin

#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

#include <unordered_map>

#include "dplc/camp.hpp"
#include "dplc/config.hpp"
#include "dplc/placement.hpp"
#include "dplc/post_search.hpp"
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
        {0x1077, -120, -107, 0, 120, 90, 803},     {0x64130, -219, -135, -33, 201, 141, 225},
        {0x21C948, -112, -40, -8, 112, 40, 80},    {0x21C962, -112, -40, -8, 112, 40, 80},
        {0x1AEF13, -799, -84, 0, 852, 396, 352},   {0x192E0, -151, -215, 0, 156, 190, 240},
        {0x726D0, -136, -45, 0, 134, 45, 86},      {0xC3885, -62, -64, 0, 66, 64, 18},
        {0x211F5, -25, -28, 0, 25, 27, 51},        {0x211F6, -25, -36, 0, 25, 36, 38},
        {0x211F7, -25, -52, 0, 25, 52, 29},        {0x211F4, -27, -26, 0, 27, 26, 66},
        {0x18CD4, -26, -25, 0, 26, 25, 77},        {0x18CD9, -27, -26, 0, 27, 26, 77},
        {0x1820C, -52, -24, 0, 52, 24, 56},        {0xBD53C, -66, -33, 0, 66, 34, 56},
        {0x18C1D8, -27, -12, 0, 27, 10, 21},       {0x1F93B, -15, -17, 0, 15, 17, 54},
        {0x8E7C5, -14, -8, -13, 14, 10, 37},       {0x15A0A7, -14, -8, -13, 14, 8, 45},
        {0x1D2C7, -6, -6, 0, 6, 6, 26},            {0x60CB4, -8, -20, 0, 8, 19, 28},
        {0x106F6D, -7, -7, 0, 7, 7, 34},           {0x10C3B6, -46, -46, -4, 0, 136, 153},
        {0x1865B9, -13, 20, 0, 73, 93, 147},       {0xC79B4, -15, 20, -11, 45, 80, 35},
        {0x1E04, -39, -24, 0, 54, 24, 64},         {0x226CB, -40, -18, 0, 40, 18, 94},
        {0x24843, -15, -15, -1, 15, 15, 44},       {0x18AF95, -65, -45, 0, 65, 47, 200},
        {0x10FCB2, -65, -45, 0, 65, 47, 200},      {0x6462B, -65, -45, 0, 65, 47, 200},
        {0x19B595, -90, -44, 0, 88, 44, 64},       {0x19B605, -56, -28, 0, 52, 25, 62},
        {0xD75BC, -40, -67, 0, 29, 68, 14},        {0x16BD71, -96, -15, -54, 95, 0, 50},
        {0xF15C4, -23, -17, 0, 24, 26, 217}};
    for (const auto& k : known)
        if (k.form == form)
            return {(k.x1 - k.x0) / 2.0, (k.y1 - k.y0) / 2.0, (k.x0 + k.x1) / 2.0, (k.y0 + k.y1) / 2.0,
                    static_cast<double>(k.z1 - k.z0), static_cast<double>(k.z0), static_cast<double>(k.z1)};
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

static std::unordered_map<std::uint32_t, PieceShape> readBounds(const std::string& dir);

static const char* roleStyle(CampRole role) {
    switch (role) {
        case CampRole::Flag: return "fill:#fd0;stroke:#000";
        case CampRole::Fire: return "fill:#f60;stroke:#000";
        case CampRole::Tent: return "fill:#c8b088;stroke:#000";
        case CampRole::Bed: return "fill:#69c;stroke:#000";
        case CampRole::Crate: return "fill:#a63;stroke:#000";
        case CampRole::Watch: return "fill:#c00;stroke:#000";
        case CampRole::Barrier: return "fill:#ddd;stroke:#000";
        case CampRole::Work: return "fill:#909;stroke:#000";
        case CampRole::Block: return "fill:#555;stroke:#000";
        case CampRole::Light: return "fill:#ff8;stroke:#000";
        case CampRole::Seat: return "fill:#0aa;stroke:#000";
        case CampRole::Decor: return "fill:#c3c;stroke:#000";
        case CampRole::WallFlag: return "fill:#36f;stroke:#000";
        case CampRole::Table: return "fill:#852;stroke:#000";
        case CampRole::Dressing: return "fill:#6a4;stroke:#000";
    }
    return "fill:#fff";
}

static int drawSet(const std::string& dir, RoadGraph& graph, const Balance& balance,
                   const std::vector<InfluenceZone>& zones, const std::vector<Site>& siteList, const std::string& nodeId,
                   int tier, bool building, bool search = false) {
    std::string text;
    std::unordered_map<std::string, SiteRefs> sites;
    ConfigReport rep;
    const NodeIndex n = graph.find(nodeId);
    if (n == kInvalidNode || tier < 0 || tier >= static_cast<int>(balance.checkpointTiers.size())) {
        std::fprintf(stderr, "unknown node or tier\n");
        return 1;
    }
    const auto& node = graph.node(n);
    LogisticsSim sim(graph, balance, 1);  // the same road heading as in game
    sim.threat().zones() = zones;
    sim.threat().rebuild();
    // the whole map (world.bin) as the DLL uses it; else site_refs.json round the node
    SiteRefs site;
    GroundMap ground;
    auto world = std::make_shared<WorldMap>();
    if (!std::getenv("DPLC_NOWORLD") && readFile(dir + "/world.bin", text) && loadWorld(text, *world, rep)) {
        for (const auto* o : world->obstaclesNear(node.pos, 3000.0)) site.obstacles.push_back(o->shape);
        site.roads = world->roadsNear(node.pos, 3000.0);
        ground.world = world;
    } else if (readFile(dir + "/site_refs.json", text) && loadSiteRefs(text, sites, rep) && sites.contains(nodeId)) {
        site = sites[nodeId];
    } else {
        std::fprintf(stderr, "no world.bin or site_refs.json entry\n");
        return 1;
    }
    if (readFile(dir + "/ground.json", text)) {
        ConfigReport gr;
        const auto keep = ground.world;
        loadGround(text, ground, gr);  // the pads; the land from world.bin first
        ground.world = keep;
    }
    RoadSpot spot = roadSpotNear(node.pos, node.z, site.roads, sim.siteHeading(n), 1500.0);
    double planZ = node.z;
    if (spot.found) {
        if (const auto g = ground.at(spot.pos, node.z)) planZ = *g;
    } else if (const auto* grid = ground.nodeGrid(nodeId); grid && grid->hasPad) {
        // as the DLL: no road piece near, the flat clear pad
        spot = {true, grid->pad, grid->padHeading, balance.checkpointLayoutHalfWidth};
        planZ = grid->padZ;
    } else {
        spot = {true, node.pos, sim.siteHeading(n), balance.checkpointLayoutHalfWidth};
        // from just above the land: a marker often floats over a roof
        if (const auto g = ground.at(node.pos, ground.landAt(node.pos).value_or(node.z - 100.0) + 100.0)) planZ = *g;
    }
    std::vector<Footprint> obstacles = site.obstacles;
    std::erase_if(obstacles, [&](const Footprint& f) { return contains(f, spot.pos) || contains(f, node.pos); });
    std::vector<SetPiece> layout = building ? balance.checkpointTiers[tier].building : balance.checkpointTiers[tier].built;
    for (std::size_t i = 0; i < layout.size(); ++i) layout[i].form = layout[i].formAt(nodeId, i);
    if (!building)  // as the DLL: its sleeping by its men (the tier's number here)
        layout = postLayoutForMen(balance, layout, static_cast<int>(balance.checkpointTiers[tier].troops), 0xD75BC, 0x64130);
    const auto bounds = readBounds(dir);
    std::vector<PieceShape> shapes;
    for (const auto& p : layout) {
        const auto it = bounds.find(p.form);
        shapes.push_back(it != bounds.end() ? it->second : shapeOf(p.form));
    }
    std::vector<Vec2> spots = balance.checkpointGuardSpots;
    spots.push_back(balance.checkpointBrahminSpot);
    // as the DLL: by roles with the whole map (DPLC_OLD=1: the stretched layout, to compare)
    std::vector<Footprint> yards;
    std::vector<CampRole> roles(layout.size(), CampRole::Decor);
    std::vector<std::uint32_t> forms;
    for (const auto& p : layout) forms.push_back(p.form);
    SetPlan plan;
    double facing = spot.heading;
    VignetteLibrary vignettes;
    std::unordered_map<std::string, DoorAnchor> anchors;
    ChokeLibrary chokes;
    StyleLibrary style;
    SiteFeatures feat;
    SearchReport searchReport;
    bool searched = false;
    Vec2 gate;
    auto lookupShape = [&](std::uint32_t f) {
        const auto it = bounds.find(f);
        return it != bounds.end() ? it->second : shapeOf(f);
    };
    if (readFile(dir + "/vignettes.json", text)) {
        ConfigReport vr;
        if (loadVignettes(text, vignettes, vr)) populateVignetteShapes(vignettes, lookupShape);
    }
    if (readFile(dir + "/anchors.json", text)) {
        ConfigReport ar;
        loadSiteAnchors(text, anchors, ar);
    }
    if (!ground.empty() && ground.world && !std::getenv("DPLC_OLD")) {
        for (const auto* o : ground.world->obstaclesNear(node.pos, 3000.0))
            if (o->kind == ObstacleKind::Furniture || o->kind == ObstacleKind::Container) yards.push_back(o->shape);
        sim.sites() = siteList;
        const auto friendly = sim.yardsNear(spot.pos, 3000.0);
        yards.insert(yards.end(), friendly.begin(), friendly.end());
        PostOrder po;
        po.road = spot;
        po.z = planZ;
        po.enemyHeading = sim.frontHeadingOf(spot.pos);
        po.pieces = postItemsOf(balance, layout, lookupShape);
        po.biome = biomeName(node.biome);
        po.stage = static_cast<double>(tier);
        if (const auto it = anchors.find(nodeId); it != anchors.end()) po.entrance = it->second;
        if (!vignettes.empty()) po.vignettes = &vignettes;
        for (std::size_t i = 0; i < roles.size(); ++i) roles[i] = po.pieces[i].role;
        PostPlan pp;
        if (search) {
            // the navmesh's cuts (chokes.json) and the game's barrier style (style.json)
            if (readFile(dir + "/chokes.json", text)) {
                ConfigReport cr;
                loadChokes(text, chokes, cr);
            }
            if (readFile(dir + "/style.json", text)) {
                ConfigReport sr;
                loadStyle(text, style, sr);
            }
            if (!std::getenv("DPLC_NOFEAT") && readFile(dir + "/features.json", text)) {
                ConfigReport fr;
                loadFeatures(text, feat, fr);
            }
            SearchOrder so;
            so.post = po;
            so.features = feat.empty() ? nullptr : &feat;
            so.shapeOf = [&](std::uint32_t f) {
                if (const auto it = bounds.find(f); it != bounds.end()) return it->second;
                if (feat.shapes.contains(f)) return feat.shapeOf(f);
                return shapeOf(f);
            };
            so.tiltSignX = balance.pieceTiltSignX;
            so.tiltSignY = balance.pieceTiltSignY;
            std::uint64_t seed = 1469598103934665603ull;
            for (char c : nodeId) seed = (seed ^ static_cast<unsigned char>(c)) * 1099511628211ull;
            so.post.seed = seed;
            so.chokes = chokes.find(nodeId);
            so.style = &style;
            so.lineBudget = 16 + 10 * tier;
            // walls and wrecks close a line; trees (their crowns' bounds) and furniture do not
            std::vector<Footprint> solid;
            for (const auto* o : ground.world->obstaclesNear(node.pos, 3000.0))
                if (o->kind == ObstacleKind::Thing && !contains(o->shape, spot.pos)) solid.push_back(o->shape);
            pp = planPostSearch(ground, solid, site.roads, so, yards, &searchReport);
            searched = true;
            gate = pp.gatePos;
        } else {
            pp = planPost(ground, obstacles, site.roads, po, yards);
        }
        if (pp.ok && balance.checkpointHut && !building && !std::getenv("DPLC_NOHUT")) {
            std::vector<Footprint> hutWalls = feat.empty() ? std::vector<Footprint>{} : feat.wallShapesNear(pp.gatePos, 1500.0);
            PostOrder ho = po;
            ho.walls = hutWalls.empty() ? nullptr : &hutWalls;
            HutReport hr;
            addGuardHut(pp, ground, obstacles, site.roads, ho, hutKitFor(tier, true), lookupShape, &hr);
            std::fprintf(stderr, "hut: %s\n",
                         hr.ok ? (std::to_string(static_cast<int>(hr.center.x)) + ", " + std::to_string(static_cast<int>(hr.center.y)) +
                                  " facing " + std::to_string(static_cast<int>(hr.facing)) + (hr.backWall ? ", back to a real wall" : "") +
                                  ", " + std::to_string(hr.tentsDropped) + " tents not pitched").c_str()
                               : hr.why.c_str());
        }
        plan.grounded = true;
        plan.slide = pp.slide;
        plan.passage = pp.passage;
        plan.pieces = pp.pieces;
        plan.guards = pp.guards;
        facing = pp.facing;
        if (pp.pieceForms.size() == pp.pieces.size() && !pp.pieceForms.empty()) {
            forms = pp.pieceForms;
            shapes.clear();
            roles.clear();
            for (std::uint32_t f : forms) {
                const PieceShape s = lookupShape(f);
                shapes.push_back(s);
                roles.push_back(postRoleOf(balance, f, s));
            }
        }
    } else {
        const bool flat = std::getenv("DPLC_FLAT") != nullptr;  // compare: without the ground
        plan = planCheckpointSet(spot, planZ, layout, shapes, obstacles, spots, balance.checkpointLayoutHalfWidth,
                                 ground.empty() || flat ? nullptr : &ground);
    }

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
        if (o.zMin > planZ + 400.0 || o.zMax < planZ - 100.0) continue;
        box(o, "fill:#8a6;fill-opacity:0.35;stroke:#575", cx, cy);
    }
    for (const auto& y : yards) box(y, "fill:#f9c;fill-opacity:0.25;stroke:#c36;stroke-dasharray:15 10", cx, cy);
    if (searched)  // the line the post closes (a navmesh cut, a line across the road, a ring)
        for (const auto& l : searchReport.lines)
            std::printf("<line x1='%.0f' y1='%.0f' x2='%.0f' y2='%.0f' stroke='#e23' stroke-width='9' "
                        "stroke-dasharray='36 24'/>\n",
                        l.a.x - cx, cy - l.a.y, l.b.x - cx, cy - l.b.y);
    int left = 0;
    std::string leftOut;
    for (std::size_t i = 0; i < plan.pieces.size(); ++i) {
        const auto& p = plan.pieces[i];
        if (!p.placed) {
            ++left;
            char id[16];
            std::snprintf(id, sizeof id, " %X", i < forms.size() ? forms[i] : 0u);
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
        box(f, plan.grounded && !std::getenv("DPLC_OLD") ? roleStyle(roles[i]) : "fill:#c33;stroke:#600", cx, cy);
    }
    for (std::size_t i = 0; i < plan.guards.size(); ++i)
        std::printf("<circle cx='%.0f' cy='%.0f' r='30' fill='%s'/>\n", plan.guards[i].x - cx, cy - plan.guards[i].y,
                    i + 1 == plan.guards.size() ? "#a70" : "#24c");
    std::printf("<circle cx='%.0f' cy='%.0f' r='25' fill='none' stroke='#000' stroke-width='8'/>\n", node.pos.x - cx,
                cy - node.pos.y);
    const Vec2 f = headingForward(facing);  // toward the enemy
    std::printf("<line x1='0' y1='0' x2='%.0f' y2='%.0f' stroke='#000' stroke-width='10'/>\n", f.x * 300, -f.y * 300);
    std::printf("<text x='%.0f' y='%.0f' font-size='60'>%s tier %d: heading %.0f, half width %.0f, %s side, slid %.0f, "
                "way across %.0f, %d left out%s</text>\n",
                -r + 30, -r + 80, nodeId.c_str(), tier, spot.heading, spot.halfWidth, plan.mirrored ? "left" : "right",
                plan.slide, plan.passage, left, plan.grounded ? ", on the ground" : "");
    std::string byRole;
    for (std::size_t i = 0; i < plan.pieces.size(); ++i)
        if (!plan.pieces[i].placed) byRole += std::string(" ") + campRoleName(roles[i]);
    std::fprintf(stderr, "%s tier %d: slid %.0f, way across %.0f, %d of %zu left out%s:%s\n", nodeId.c_str(), tier, plan.slide,
                 plan.passage, left, plan.pieces.size(), plan.grounded ? ", on the ground" : "", byRole.c_str());
    std::printf("<text x='%.0f' y='%.0f' font-size='50'>left out:%s</text>\n", -r + 30, r - 40, leftOut.c_str());
    if (searched) {
        std::printf("<circle cx='%.0f' cy='%.0f' r='40' fill='none' stroke='#0a0' stroke-width='14'/>\n", gate.x - cx, cy - gate.y);
        std::string terms;
        char buf[64];
        for (const auto& t : searchReport.terms) {
            std::snprintf(buf, sizeof buf, "%s%s %+.1f", terms.empty() ? "" : ", ", t.name.c_str(), t.value);
            terms += buf;
        }
        std::printf("<text x='%.0f' y='%.0f' font-size='50'>new: %s, line %.0f, closed %.0f%%, %d line pieces, score %.1f, "
                    "%d layouts tried</text>\n",
                    -r + 30, -r + 150, searchReport.mode.c_str(), searchReport.lineLength, searchReport.closed * 100.0,
                    searchReport.linePieces, searchReport.score, searchReport.candidates);
        std::printf("<desc id='terms'>%s</desc>\n", terms.c_str());
        std::fprintf(stderr, "  new: %s, line %.0f, closed %.0f%%, %d line pieces (%d of wood/junk), %d boards on ruins, score %.1f, %d layouts: %s\n",
                     searchReport.mode.c_str(), searchReport.lineLength, searchReport.closed * 100.0, searchReport.linePieces,
                     searchReport.boards, searchReport.repairs, searchReport.score, searchReport.candidates, terms.c_str());
        if (std::getenv("DPLC_RANK")) {
            for (const auto& t : searchReport.ranking) std::fprintf(stderr, "    %6.1f  %s\n", t.value, t.name.c_str());
            std::fprintf(stderr, "    spot %.0f %.0f z %.0f heading %.0f, %zu roads\n", spot.pos.x, spot.pos.y, planZ, spot.heading,
                         site.roads.size());
            for (const auto& s : site.roads)
                if (distance(s.a, spot.pos) < 1200 || distance(s.b, spot.pos) < 1200)
                    std::fprintf(stderr, "      road %.0f %.0f -> %.0f %.0f hw %.0f z %.0f..%.0f\n", s.a.x, s.a.y, s.b.x, s.b.y,
                                 s.halfWidth, s.zMin, s.zMax);
        }
    }
    std::printf("</svg>\n");
    return 0;
}

// bounds.json (tools/esm/bounds.py): the pieces' bounds, for pictures.
static std::unordered_map<std::uint32_t, PieceShape> readBounds(const std::string& dir) {
    std::unordered_map<std::uint32_t, PieceShape> out;
    std::ifstream f(dir + "/bounds.json");
    std::string line;
    while (std::getline(f, line)) {
        unsigned form = 0;
        int x0, y0, z0, x1, y1, z1;
        if (std::sscanf(line.c_str(), " \"%x\": [%d, %d, %d, %d, %d, %d", &form, &x0, &y0, &z0, &x1, &y1, &z1) == 7)
            out[form] = {(x1 - x0) / 2.0, (y1 - y0) / 2.0, (x0 + x1) / 2.0, (y0 + y1) / 2.0,
                         static_cast<double>(z1 - z0), static_cast<double>(z0), static_cast<double>(z1)};
    }
    return out;
}

// dplc_cli <data-dir> --camp <zone> [men] [captives] > camp.svg: the camp our men would pitch
// in that sector, from world.bin (the land, the water, what stands there).
static int drawCamp(const std::string& dir, RoadGraph& graph, const Balance& balance,
                    const std::vector<InfluenceZone>& zones, const std::vector<Site>& sites, const std::string& zoneId,
                    int men, int captives) {
    std::string text;
    auto world = std::make_shared<WorldMap>();
    ConfigReport rep;
    if (!readFile(dir + "/world.bin", text) || !loadWorld(text, *world, rep)) {
        std::fprintf(stderr, "no world.bin (xmake dplc-world)\n");
        return 1;
    }
    int zi = -1;
    for (std::size_t i = 0; i < zones.size(); ++i)
        if (zones[i].id == zoneId) zi = static_cast<int>(i);
    if (zi < 0) {
        std::fprintf(stderr, "no zone %s\n", zoneId.c_str());
        return 1;
    }
    LogisticsSim sim(graph, balance, 1);
    sim.threat().zones() = zones;
    sim.sites() = sites;
    sim.threat().zones()[static_cast<std::size_t>(zi)].playerHeld = true;
    sim.threat().zones()[static_cast<std::size_t>(zi)].garrison = men;
    sim.threat().rebuild();
    sim.updateZoneActivity();
    CampOrder order = sim.campOrderFor(zi, men);
    order.workers = std::min(captives, 4);
    const Vec2 c = order.center;
    order.z = world->landAt(c).value_or(0.0);
    GroundMap ground;
    ground.world = world;
    std::vector<Footprint> obstacles;
    for (const auto* o : world->obstaclesNear(c, order.reach + 1600.0)) obstacles.push_back(o->shape);
    const auto roads = world->roadsNear(c, order.reach + 1600.0);
    auto bounds = readBounds(dir);
    // what the game says of the place (place_lore.json): its tags, where its people slept,
    // their things (whose bounds join bounds.json's); DPLC_NOLORE=1: none, to compare
    PlaceLoreLibrary placeLore;
    if (!std::getenv("DPLC_NOLORE") && readFile(dir + "/place_lore.json", text)) {
        ConfigReport lr;
        if (loadPlaceLore(text, placeLore, lr))
            for (const auto& [f, b] : placeLore.bounds)
                bounds.emplace(f, PieceShape{(b[3] - b[0]) / 2.0, (b[4] - b[1]) / 2.0, (b[0] + b[3]) / 2.0,
                                             (b[1] + b[4]) / 2.0, b[5] - b[2], b[2], b[5]});
    }
    auto lookupShape = [&](std::uint32_t f) {
        const auto it = bounds.find(f);
        return it != bounds.end() ? it->second : shapeOf(f);
    };
    VignetteLibrary vignettes;
    if (readFile(dir + "/vignettes.json", text)) {
        ConfigReport vr;
        if (loadVignettes(text, vignettes, vr)) populateVignetteShapes(vignettes, lookupShape);
    }
    std::unordered_map<std::string, DoorAnchor> anchors;
    if (readFile(dir + "/anchors.json", text)) {
        ConfigReport ar;
        loadSiteAnchors(text, anchors, ar);
    }
    if (const auto it = anchors.find(zoneId); it != anchors.end()) order.entrance = it->second;
    // how Bethesda pitched its own camps (camp_style.json, tools/esm/camp_style.py); the
    // camp's brief is thought out from it (DPLC_NOMIND=1: no brief, as before, to compare)
    CampStyle campStyle;
    if (readFile(dir + "/camp_style.json", text)) {
        ConfigReport cr;
        loadCampStyle(text, campStyle, cr);
    }
    order.style = &campStyle;
    order.think = !std::getenv("DPLC_NOMIND");
    if (const PlaceLore* pl = placeLore.find(order.siteId)) {
        order.lore = pl;
        order.insideShare = placeLore.insideShare(*pl);
    }
    if (!vignettes.empty()) order.vignettes = &vignettes;
    const auto* kit = balance.campKit("minutemen");
    const auto items = kit ? campItemsForPlace(*kit, order.lore, lookupShape) : std::vector<CampItem>{};
    // what stands there read the way a soldier would (features.json): the camp's back to a
    // real wall, off the streets, banners on real walls; a wreck's deck to stand on
    // (DPLC_NOFEAT=1: as before, to compare)
    SiteFeatures site;
    std::vector<Footprint> siteWalls, siteStreets, siteDecks;
    if (!std::getenv("DPLC_NOFEAT") && readFile(dir + "/features.json", text)) {
        ConfigReport fr;
        if (loadFeatures(text, site, fr)) {
            siteWalls = site.wallShapesNear(c, order.reach + 1600.0);
            siteStreets = site.streetsNear(c, order.reach + 1600.0);
            siteDecks = site.decksNear(c, order.reach + 1600.0);
            ground.setDecks(siteDecks);
            dropHulls(obstacles, siteDecks);
            order.walls = &siteWalls;
            order.streets = &siteStreets;
        }
    }
    const auto t0 = std::chrono::steady_clock::now();
    const CampPlan plan = planCamp(ground, obstacles, roads, items, order);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();

    const double r = order.reach + 700.0;
    if (std::getenv("DPLC_ZOOM") && plan.ok) {  // framed on the camp's middle, 1000 round it
        std::printf("<svg xmlns='http://www.w3.org/2000/svg' viewBox='%.0f %.0f %.0f %.0f' width='900' height='900'>\n",
                    plan.core.x - c.x - 1000.0, c.y - plan.core.y - 1000.0, 2000.0, 2000.0);
    } else {
        std::printf("<svg xmlns='http://www.w3.org/2000/svg' viewBox='%.0f %.0f %.0f %.0f' width='900' height='900'>\n", -r,
                    -r, 2 * r, 2 * r);
    }
    // the land: lighter higher, blue under water, grey off the data
    const double base = plan.ok ? plan.coreZ : order.z;
    for (double y = -r; y < r; y += 128.0) {
        for (double x = -r; x < r; x += 128.0) {
            const Vec2 p{c.x + x + 64, c.y + y + 64};
            const auto h = world->landAt(p);
            const auto w = world->waterAt(p);
            int R = 150, G = 150, B = 150;
            if (h && w && *h < *w) {
                R = 120, G = 160, B = 220;
            } else if (h) {
                const int s = std::clamp(static_cast<int>(200 + (*h - base) / 6.0), 90, 250);
                R = s, G = s - 10, B = s - 40;
            }
            std::printf("<rect x='%.0f' y='%.0f' width='129' height='129' fill='rgb(%d,%d,%d)'/>\n", x, -y - 128, R, G, B);
        }
    }
    for (const auto& s : roads)
        std::printf("<line x1='%.0f' y1='%.0f' x2='%.0f' y2='%.0f' stroke='#777' stroke-opacity='0.7' stroke-width='%.0f'/>\n",
                    s.a.x - c.x, c.y - s.a.y, s.b.x - c.x, c.y - s.b.y, 2 * s.halfWidth);
    // what stands at the camp's level filled (tall dark), what is overhead (a deck, an
    // overpass) only outlined
    for (const auto& o : obstacles) {
        if (o.zMax < base - 150.0 || o.zMin > base + 900.0) continue;
        const bool overhead = o.zMin > base + 220.0;
        box(o, overhead                     ? "fill:none;stroke:#346;stroke-dasharray:20 20;stroke-width:4"
               : o.zMax - o.zMin >= 150.0 ? "fill:#353;fill-opacity:0.6;stroke:#121"
                                          : "fill:#8a6;fill-opacity:0.5;stroke:#575",
            c.x, c.y);
    }
    // the real walls (brown: wood or junk, red: brick, grey: concrete or metal, else dark
    // outline), the streets (pale) and the decks (cyan)
    for (const auto& s : siteStreets) box(s, "fill:#ddd;fill-opacity:0.35;stroke:#aaa;stroke-width:4", c.x, c.y);
    for (const auto& d : siteDecks) box(d, "fill:#6cf;fill-opacity:0.5;stroke:#39c;stroke-width:3", c.x, c.y);
    for (const auto* w : site.wallsNear(c, order.reach + 700.0)) {
        if (w->shape.zMax < base - 150.0 || w->shape.zMin > base + 400.0) continue;
        const char* st = w->material == WallMaterial::Wood || w->material == WallMaterial::Junk ? "fill:none;stroke:#963;stroke-width:12"
                       : w->material == WallMaterial::Brick                                     ? "fill:none;stroke:#b33;stroke-width:12"
                       : w->material == WallMaterial::Other                                     ? "fill:none;stroke:#222;stroke-width:8"
                                                                                                : "fill:none;stroke:#777;stroke-width:12";
        box(w->shape, st, c.x, c.y);
    }
    std::printf("<circle cx='0' cy='0' r='%.0f' fill='none' stroke='#000' stroke-dasharray='40 40' stroke-width='6'/>\n",
                order.reach);
    for (const auto& p : plan.pieces) {
        Footprint f;
        const PieceShape s = lookupShape(p.form);
        f.center = {p.at.pos.x + headingRight(p.at.heading).x * s.offX + headingForward(p.at.heading).x * s.offY,
                    p.at.pos.y + headingRight(p.at.heading).y * s.offX + headingForward(p.at.heading).y * s.offY};
        f.halfX = s.halfX;
        f.halfY = s.halfY;
        f.heading = p.at.heading;
        box(f, roleStyle(p.role), c.x, c.y);
    }
    for (const auto& w : plan.watches) {
        const Vec2 a = headingForward(w.heading);
        std::printf("<line x1='%.0f' y1='%.0f' x2='%.0f' y2='%.0f' stroke='#c00' stroke-width='10'/>\n", w.pos.x - c.x,
                    c.y - w.pos.y, w.pos.x - c.x + a.x * 400, c.y - w.pos.y - a.y * 400);
    }
    if (plan.ok) {
        const Vec2 a = headingForward(plan.facing);
        std::printf("<line x1='%.0f' y1='%.0f' x2='%.0f' y2='%.0f' stroke='#000' stroke-width='14'/>\n", plan.core.x - c.x,
                    c.y - plan.core.y, plan.core.x - c.x + a.x * 500, c.y - plan.core.y - a.y * 500);
    }
    std::printf("<circle cx='0' cy='0' r='30' fill='#000'/>\n");
    std::printf("<text x='%.0f' y='%.0f' font-size='70'>%s: %d men, %zu pieces, %d left out, %zu obstacles, %.0f ms%s</text>\n",
                -r + 30, -r + 90, zoneId.c_str(), men, plan.pieces.size(), plan.missing, obstacles.size(), ms,
                plan.ok ? "" : (" - " + plan.why).c_str());
    std::printf("</svg>\n");
    if (!plan.brief.reasons.empty()) {
        std::fprintf(stderr, "%s brief: %s, %s, fire %s%s (lore '%s')\n", zoneId.c_str(), campPostureName(plan.brief.posture),
                     bedLayoutName(plan.brief.beds), fireSpotName(plan.brief.fire), plan.brief.barrelFire ? " (barrel)" : "",
                     plan.brief.lore.c_str());
        for (const auto& line : plan.brief.reasons) std::fprintf(stderr, "  - %s\n", line.c_str());
        if (plan.bedsInside > 0) std::fprintf(stderr, "  - %d men sleep inside\n", plan.bedsInside);
    }
    std::fprintf(stderr, "%s: %s, core %.0f %.0f z %.0f facing %.0f, %zu pieces, %d of %d left out, %zu other walls for a banner, %.0f ms\n", zoneId.c_str(),
                 plan.ok ? "ok" : plan.why.c_str(), plan.core.x, plan.core.y, plan.coreZ, plan.facing, plan.pieces.size(),
                 plan.missing, plan.wanted, plan.wallSpares.size(), ms);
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
    if (readFile(dir + "/road_paths.json", text)) {
        std::vector<RoadPath> paths;
        ConfigReport pr;
        if (loadRoadPaths(text, paths, pr))
            for (const auto& path : paths) graph.setPath(path);
        errors += printReport("road_paths.json", pr);
    }
    if (readFile(dir + "/walk_routes.json", text)) {
        ConfigReport wr;
        if (!loadWalkRoutes(text, graph, wr) && wr.errors.empty())
            wr.errors.push_back("Invalid road geometry or approaches");
        errors += printReport("walk_routes.json", wr);
    }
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
        if (argc < 3 || std::string(argv[2]).rfind("--", 0) != 0) std::printf("%zu sites\n", sites.size());
    }
    if (readFile(dir + "/guest_bases.json", text)) {
        ConfigReport gr;
        std::vector<GuestBase> bases;
        loadSites(text, sites, gr);
        loadGuestBases(text, bases, gr);
        std::set<std::string> ids;
        for (const auto& site : sites)
            if (!ids.insert(idKey(site.id)).second) gr.errors.push_back("guest_bases.json: site id used twice: " + site.id);
        for (const auto& base : bases)
            if (!ids.contains(idKey(base.site))) gr.errors.push_back("guest_bases.json: unknown site " + base.site);
        errors += printReport("guest_bases.json", gr);
    }
    if (readFile(dir + "/place_mentions.json", text)) {
        ConfigReport mr;
        PlaceMentions mentions;
        if (loadPlaceMentions(text, mentions, mr)) {
            std::set<std::string> siteIds;
            for (const auto& site : sites) siteIds.insert(idKey(site.id));
            for (const auto& table : mentions) for (const auto& [form, entries] : table) {
                for (const auto& mention : entries) if (!siteIds.contains(idKey(mention.site)))
                    mr.errors.push_back("place_mentions.json: unknown site " + mention.site + " in " + std::to_string(form >> 16));
            }
        }
        errors += printReport("place_mentions.json", mr);
    }
    std::vector<WildPoint> wild;
    if (readFile(dir + "/wild.json", text)) {
        ConfigReport wr;
        loadWild(text, wild, wr);
        errors += printReport("wild.json", wr);
    }
    if (readFile(dir + "/vignettes.json", text)) {
        VignetteLibrary vl;
        ConfigReport vr;
        loadVignettes(text, vl, vr);
        errors += printReport("vignettes.json", vr);
    }
    if (readFile(dir + "/anchors.json", text)) {
        std::unordered_map<std::string, DoorAnchor> al;
        ConfigReport ar;
        loadSiteAnchors(text, al, ar);
        errors += printReport("anchors.json", ar);
    }
    if (readFile(dir + "/flags.json", text)) {
        std::vector<FlagSwapEntry> fl;
        ConfigReport fr;
        loadFlags(text, fl, fr);
        errors += printReport("flags.json", fr);
    }
    if (readFile(dir + "/interior_anchors.json", text)) {
        std::vector<InteriorCampAnchor> ial;
        ConfigReport iar;
        loadInteriorAnchors(text, ial, iar);
        errors += printReport("interior_anchors.json", iar);
    }
    if (readFile(dir + "/restore.json", text)) {
        std::vector<FlagSwapEntry> restored;
        std::vector<std::pair<std::string, std::string>> remaps;
        ConfigReport rr;
        loadFlags(text, restored, rr);
        loadRestoreRemaps(text, remaps, rr);
        errors += printReport("restore.json", rr);
    }
    if (readFile(dir + "/place_lore.json", text)) {
        PlaceLoreLibrary pl;
        ConfigReport plr;
        loadPlaceLore(text, pl, plr);
        errors += printReport("place_lore.json", plr);
    }
    if (readFile(dir + "/camp_style.json", text)) {
        CampStyle cs;
        ConfigReport csr;
        loadCampStyle(text, cs, csr);
        errors += printReport("camp_style.json", csr);
    }
    if (argc >= 4 && std::string(argv[2]) == "--camp")
        return drawCamp(dir, graph, balance, zones, sites, argv[3], argc >= 5 ? std::atoi(argv[4]) : 10,
                        argc >= 6 ? std::atoi(argv[5]) : 2);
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
        std::printf("world.bin: %zu cells, %zu floors, %zu obstacles, %zu road lines, %zu rooftops, read in %.0f ms\n",
                    world.cellCount(), world.floorCount(), world.obstacleCount(), world.roadCount(),
                    world.rooftopCount(), ms);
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
    if (argc >= 5 && std::string(argv[2]) == "--set") return drawSet(dir, graph, balance, zones, sites, argv[3], std::atoi(argv[4]), argc >= 6);
    // dplc_cli <data-dir> --set2 <node> <tier> > set.svg: the same post chosen by the search on
    // the navmesh's cuts (chokes.json, style.json), the line it closes in red, the gate in green.
    if (argc >= 5 && std::string(argv[2]) == "--set2")
        return drawSet(dir, graph, balance, zones, sites, argv[3], std::atoi(argv[4]), false, true);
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

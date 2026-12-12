// Checkpoints laid on the navmesh's cuts (post_search.hpp).

#include <algorithm>
#include <cmath>

#include "dplc/config.hpp"
#include "dplc/post_search.hpp"
#include "test_main.hpp"

using namespace dplc;

namespace {

PieceShape box(double hx, double hy, double h) {
    PieceShape s;
    s.halfX = hx;
    s.halfY = hy;
    s.height = h;
    s.minZ = 0.0;
    s.maxZ = h;
    return s;
}

Footprint wall(double cx, double cy, double hx, double hy) {
    Footprint f;
    f.center = {cx, cy};
    f.halfX = hx;
    f.halfY = hy;
    f.zMin = -10.0;
    f.zMax = 600.0;
    return f;
}

BarrierStyle sandbagStyle() {
    BarrierStyle s;
    s.family = "sandbag_wall";
    s.pitch = 0.83;
    s.stagger = 0.2;
    s.jitter = 8.0;
    s.runMedian = 2;
    s.runP90 = 4;
    s.runMax = 6;
    return s;
}

std::vector<CampItem> postKit() {
    std::vector<CampItem> kit;
    for (int i = 0; i < 4; ++i) kit.push_back({CampRole::Block, 0x1E02, 10.0, box(64, 24, 64), 0.0});
    for (int i = 0; i < 4; ++i) kit.push_back({CampRole::Barrier, 0x72A0C, 12.0, box(72, 27, 65), 0.0});
    kit.push_back({CampRole::Watch, 0x1A90C4, 5.0, box(150, 80, 88), 0.0});
    kit.push_back({CampRole::Fire, 0x10C3B6, 0.0, box(46, 46, 150), 0.0});
    kit.push_back({CampRole::Flag, 0x16BD74, 0.0, box(24, 24, 217), 0.0});
    return kit;
}

}  // namespace

// A line between two walls is closed end to end: no gap between the runs, runs broken by a
// sideways step that overlaps.
TEST(post_search_runs_close_a_gap) {
    CampItem sandbag{CampRole::Barrier, 0x72A0C, 12.0, box(72, 27, 65), 0.0};
    std::vector<Footprint> walls{wall(-800, 0, 300, 300), wall(800, 0, 300, 300)};
    std::vector<LaidPiece> out;
    const double covered = layRuns(nullptr, {-500, 0}, {500, 0}, 0.0, 0.0, 0.0, sandbag, sandbagStyle(), 7, walls, 40, out);
    CHECK(covered >= 980.0);
    CHECK(out.size() >= 7 && out.size() <= 14);
    std::vector<std::pair<double, double>> spans;
    for (const auto& p : out) {
        CHECK(std::abs(p.at.pos.y) <= 70.0);  // runs step aside at most about a piece's width
        spans.push_back({p.at.pos.x - 70.0, p.at.pos.x + 70.0});
    }
    std::sort(spans.begin(), spans.end());
    for (std::size_t i = 1; i < spans.size(); ++i) CHECK(spans[i].first <= spans[i - 1].second + 10.0);
    CHECK(spans.front().first <= -490.0);
    CHECK(spans.back().second >= 490.0);
}

// A wall standing on the line closes its bit: no piece is put inside it.
TEST(post_search_runs_use_standing_walls) {
    CampItem sandbag{CampRole::Barrier, 0x72A0C, 12.0, box(72, 27, 65), 0.0};
    const Footprint middle = wall(0, 0, 120, 60);
    std::vector<LaidPiece> out;
    const double covered = layRuns(nullptr, {-500, 0}, {500, 0}, 0.0, 0.0, 0.0, sandbag, sandbagStyle(), 3, {middle}, 40, out);
    CHECK(covered >= 950.0);
    for (const auto& p : out) CHECK(std::abs(p.at.pos.x) > 100.0);
    std::vector<LaidPiece> few;
    const double part = layRuns(nullptr, {-500, 0}, {500, 0}, 0.0, 0.0, 0.0, sandbag, sandbagStyle(), 3, {}, 3, few);
    CHECK(few.size() == 3);
    CHECK(part < 500.0);
}

TEST(post_search_loads_chokes_and_style) {
    ChokeLibrary chokes;
    StyleLibrary style;
    ConfigReport rep;
    CHECK(loadChokes(R"({"nodes": {"n1": {"pos": [1, 2, 3], "triangles": 9, "cuts": [
        {"axis": 22.5, "r": 900, "width": 400, "spans": [[0, 0, 10, 400, 0, 12, 400]]}]}}})", chokes, rep));
    CHECK(loadStyle(R"({"families": {"jersey": {"pitch": [0.7, 1.0, 1.3], "stagger": [0.15, 0.9],
        "jitter": [8.7, 28.6], "run": [1, 2, 6], "gaps": [93, 143, 180], "forms": ["0x00001E02"]}}})", style, rep));
    CHECK(rep.ok());
    const NodeChokes* n = chokes.find("n1");
    CHECK(n != nullptr);
    if (n) {
        CHECK(n->cuts.size() == 1);
        CHECK_NEAR(n->cuts[0].spans[0].b.x, 400.0, 1e-9);
        CHECK_NEAR(n->cuts[0].spans[0].zb, 12.0, 1e-9);
    }
    CHECK_NEAR(style.forForm(0x1E02).pitch, 1.0, 1e-9);
    CHECK_NEAR(style.forForm(0x1E02).jitter, 8.7, 1e-9);
    CHECK(style.forForm(0x1234).family.empty());
}

// The post goes where the way is narrow: a 700-wide street between two buildings beats a
// wide open line, the gate stays on the road, and the same order gives the same post.
TEST(post_search_takes_the_narrow_cut) {
    std::vector<Footprint> buildings{wall(-1400, 800, 1050, 200), wall(1400, 800, 1050, 200)};
    std::vector<RoadSegment> roads{{{0, -3000}, {0, 3000}, 300.0, -50.0, 50.0}};
    NodeChokes nc;
    ChokeCut narrow;
    narrow.axis = 0.0;
    narrow.r = 1300.0;
    narrow.width = 700.0;
    narrow.spans.push_back({{-350, 800}, {350, 800}, 0.0, 0.0, 700.0});
    ChokeCut wide;
    wide.axis = 0.0;
    wide.r = 1700.0;
    wide.width = 3200.0;
    wide.spans.push_back({{-1600, -600}, {1600, -600}, 0.0, 0.0, 3200.0});
    nc.cuts = {wide, narrow};
    SearchOrder so;
    so.post.road = {true, {0, 0}, 0.0, 300.0, {0.0}};
    so.post.z = 0.0;
    so.post.enemyHeading = 0.0;
    so.post.pieces = postKit();
    so.post.seed = 42;
    so.chokes = &nc;
    so.lineBudget = 30;
    GroundMap ground;
    SearchReport rep;
    const PostPlan plan = planPostSearch(ground, buildings, roads, so, {}, &rep);
    CHECK(plan.ok);
    CHECK(rep.mode == "cut");
    CHECK(rep.candidates > 4);
    CHECK_NEAR(plan.gatePos.y, 800.0, 60.0);
    CHECK(std::abs(plan.gatePos.x) < 60.0);
    CHECK(rep.closed >= 0.9);
    int line = 0;
    for (std::size_t i = 0; i < plan.pieces.size(); ++i) {
        const std::uint32_t f = plan.pieceForms[i];
        if ((f == 0x1E02 || f == 0x72A0C) && plan.pieces[i].placed) {
            ++line;
            if (std::abs(plan.pieces[i].pos.y - 800.0) >= 120.0)
                std::printf("    piece %zu form %X at %.0f %.0f (mode %s, closed %.2f, len %.0f)\n", i, f, plan.pieces[i].pos.x,
                            plan.pieces[i].pos.y, rep.mode.c_str(), rep.closed, rep.lineLength);
            CHECK(std::abs(plan.pieces[i].pos.y - 800.0) < 120.0);
            CHECK(std::abs(plan.pieces[i].pos.x) > 100.0);  // the gate stays open
        }
    }
    CHECK(line >= 3);
    const PostPlan again = planPostSearch(ground, buildings, roads, so, {});
    CHECK(again.pieces.size() == plan.pieces.size());
    for (std::size_t i = 0; i < std::min(again.pieces.size(), plan.pieces.size()); ++i)
        CHECK_NEAR(again.pieces[i].pos.x, plan.pieces[i].pos.x, 1e-9);
}

// A road's own cut closes that road only: with the enemy coming from the north, the post
// holds the northern street even though the southern one is narrower.
TEST(post_search_road_cut_is_one_way) {
    std::vector<Footprint> buildings{wall(-1400, 800, 1050, 200), wall(1400, 800, 1050, 200),
                                     wall(-1250, -800, 1100, 200), wall(1250, -800, 1100, 200)};
    std::vector<RoadSegment> roads{{{0, -3000}, {0, 3000}, 300.0, -50.0, 50.0}};
    NodeChokes nc;
    ChokeCut north;
    north.axis = 0.0;
    north.r = 1300.0;
    north.width = 700.0;
    north.road = "north_town";
    north.spans.push_back({{-350, 800}, {350, 800}, 0.0, 0.0, 700.0});
    ChokeCut south = north;
    south.axis = 180.0;
    south.width = 300.0;
    south.road = "south_town";
    south.spans = {{{-150, -800}, {150, -800}, 0.0, 0.0, 300.0}};
    nc.cuts = {south, north};
    SearchOrder so;
    so.post.road = {true, {0, 0}, 0.0, 300.0, {0.0}};
    so.post.enemyHeading = 0.0;
    so.post.pieces = postKit();
    so.post.seed = 9;
    so.chokes = &nc;
    GroundMap ground;
    SearchReport rep;
    const PostPlan plan = planPostSearch(ground, buildings, roads, so, {}, &rep);
    CHECK(plan.ok);
    CHECK(rep.mode == "road cut");
    CHECK_NEAR(plan.gatePos.y, 800.0, 60.0);
}

// The bigger the post, the heavier its line: a strongpoint builds the block of its military
// barricades and doubles it on the asphalt; a small post of jersey barriers.
TEST(post_search_heavier_line_for_bigger_posts) {
    std::vector<RoadSegment> roads{{{0, -3000}, {0, 3000}, 300.0, -50.0, 50.0}};
    std::vector<Footprint> sides{wall(-900, 0, 400, 400), wall(900, 0, 400, 400)};
    auto count = [&](double stage, int& jersey, int& military, int& onRoad) {
        SearchOrder so;
        so.post.road = {true, {0, 0}, 0.0, 300.0, {0.0}};
        so.post.enemyHeading = 0.0;
        so.post.pieces = postKit();
        for (int i = 0; i < 4; ++i) so.post.pieces.push_back({CampRole::Block, 0x21C948, 10.0, box(112, 40, 80), 0.0});
        so.post.seed = 3;
        so.post.stage = stage;
        so.lineBudget = 40;
        GroundMap ground;
        const PostPlan plan = planPostSearch(ground, sides, roads, so, {});
        jersey = military = onRoad = 0;
        for (std::size_t i = 0; i < plan.pieces.size(); ++i) {
            if (!plan.pieces[i].placed) continue;
            const std::uint32_t f = plan.pieceForms[i];
            if (f == 0x1E02) ++jersey;
            if (f == 0x21C948) ++military;
            if ((f == 0x1E02 || f == 0x21C948) && std::abs(plan.pieces[i].pos.x) < 300.0) ++onRoad;
        }
    };
    int j0, m0, r0, j2, m2, r2;
    count(0.0, j0, m0, r0);
    count(2.0, j2, m2, r2);
    CHECK(m2 > j2);       // a strongpoint: mostly military barricades
    CHECK(m2 >= m0);
    CHECK(r2 > r0);       // and a second row on the road
}

TEST(post_search_balance_switches) {
    Balance b;
    CHECK(b.checkpointSearch);
    CHECK(!b.checkpointDynamicNavmesh);
    ConfigReport rep;
    CHECK(loadBalance(R"({"checkpointSearch": false, "checkpointDynamicNavmesh": true,
        "checkpointLineBudget": 99, "checkpointLineBudgetPerTier": 4})", b, rep));
    CHECK(!b.checkpointSearch);
    CHECK(b.checkpointDynamicNavmesh);
    CHECK(b.checkpointLineBudget == 60);  // clamped: a set holds at most 128 pieces
    CHECK(b.checkpointLineBudgetPerTier == 4);
}

// Each faction's own look is read from style.json "factions": the share of each family round
// its people; a faction not measured answers -1 (any family).
TEST(style_knows_each_factions_look) {
    StyleLibrary lib;
    ConfigReport rep;
    CHECK(loadStyle(R"({"families": {"junk_wall": {"forms": ["0x1"]}},
        "factions": {"raiders": {"shack_wall": 0.4, "junk_wall": 0.22}, "gunners": {"sandbag_wall": 0.32}}})", lib, rep));
    CHECK_NEAR(lib.share("raiders", "junk_wall"), 0.22, 1e-9);
    CHECK_NEAR(lib.share("gunners", "junk_wall"), 0.0, 1e-9);
    CHECK_NEAR(lib.share("minutemen", "junk_wall"), -1.0, 1e-9);
}

// A wreck's deck (from the navmesh) is ground to stand on, above the water and the river bed.
TEST(site_deck_is_ground) {
    GroundMap g;
    Footprint deck;
    deck.center = {0, 0};
    deck.halfX = deck.halfY = 200.0;
    deck.zMin = deck.zMax = 300.0;
    g.setDecks({deck});
    CHECK(g.at({0, 0}, -400.0).has_value());  // asked from the river bed: still the deck
    CHECK_NEAR(g.at({0, 0}, -400.0).value_or(0.0), 300.0, 1e-9);
    CHECK(!g.at({500, 0}, 0.0).has_value());
    CHECK(g.onSurface({0, 0}, 300.0, 20.0).value_or(false));
}

TEST(site_features_load) {
    SiteFeatures f;
    ConfigReport rep;
    CHECK(loadFeatures(R"({"bases": [["0x00000AAA", 200, 20, 0, 0, 300, 0, 300], ["0x00000BBB", 84, 8, 0, 0, 4, 0, 4]],
        "walls": [[100, 200, 0, 90, 0, 1, 1]], "streets": [], "decks": [[0, 0, 50, 100, 100]],
        "templates": {"0x00000AAA": [[[1, 10, -30, 120, 5, 1.0, 90, 0]]]}, "palette": ["0x00000BBB"]})", f, rep));
    CHECK(rep.ok());
    CHECK(f.walls.size() == 1);
    if (!f.walls.empty()) {
        CHECK(f.walls[0].material == WallMaterial::Wood);
        CHECK(f.walls[0].ruined);
        CHECK_NEAR(f.walls[0].shape.halfX, 200.0, 1e-9);
    }
    CHECK(f.wallsNear({100, 200}, 50.0).size() == 1);
    CHECK(f.wallsNear({5000, 200}, 50.0).empty());
    CHECK(f.templates.contains(0xAAA));
    if (f.templates.contains(0xAAA)) {
        const auto& p = f.templates.at(0xAAA)[0][0];
        CHECK(p.form == 0xBBB);
        CHECK_NEAR(p.angleX, 90.0, 1e-9);
    }
    CHECK(f.decks.size() == 1);
}

// A wall by the post that Bethesda boarded up elsewhere is boarded the same way here (its
// boards in the wall's own frame), and a line between wooden walls is built of the wooden
// barricades.
TEST(post_search_boards_and_wood_lines) {
    std::vector<Footprint> buildings{wall(-1400, 800, 1050, 200), wall(1400, 800, 1050, 200)};
    std::vector<RoadSegment> roads{{{0, -3000}, {0, 3000}, 300.0, -50.0, 50.0}};
    NodeChokes nc;
    ChokeCut cut;
    cut.axis = 0.0;
    cut.r = 1300.0;
    cut.width = 1300.0;
    cut.spans.push_back({{-650, 800}, {650, 800}, 0.0, 0.0, 1300.0});  // wider than the asphalt: sides off it
    nc.cuts = {cut};
    SiteFeatures site;
    site.shapes[0xAAA] = box(300, 200, 300);
    for (double x : {-1000.0, 1000.0}) {
        SiteWall w;
        w.origin = {x, 800};
        w.rot = 0.0;
        w.base = 0xAAA;
        w.material = WallMaterial::Wood;
        w.shape.center = w.origin;
        w.shape.halfX = 330.0;
        w.shape.halfY = 200.0;
        w.shape.zMin = 0.0;
        w.shape.zMax = 300.0;
        site.walls.push_back(w);
    }
    site.templates[0xAAA] = {{{0xBBB, 50.0, -210.0, 120.0, 0.0, 1.0, 90.0, 0.0}}};
    site.index();
    StyleLibrary style;
    style.formsOf["barricade_wall"] = {0x726CF};
    SearchOrder so;
    so.post.road = {true, {0, 0}, 0.0, 300.0, {0.0}};
    so.post.enemyHeading = 0.0;
    so.post.pieces = postKit();
    so.post.seed = 11;
    so.chokes = &nc;
    so.style = &style;
    so.features = &site;
    so.lineBudget = 30;
    so.shapeOf = [](std::uint32_t f) { return f == 0x726CF ? box(145, 66, 171) : box(32, 32, 64); };
    GroundMap ground;
    SearchReport rep;
    const PostPlan plan = planPostSearch(ground, buildings, roads, so, {}, &rep);
    CHECK(plan.ok);
    CHECK(rep.boards > 0);
    CHECK(rep.repairs >= 1);
    bool board = false, wood = false;
    for (std::size_t i = 0; i < plan.pieces.size(); ++i) {
        if (plan.pieceForms[i] == 0xBBB && plan.pieces[i].placed) {
            board = true;
            // the board where Bethesda put it on that model: origin + (50, -210), 120 up
            const bool atLeft = std::abs(plan.pieces[i].pos.x - (-950.0)) < 1.0, atRight = std::abs(plan.pieces[i].pos.x - 1050.0) < 1.0;
            CHECK(atLeft || atRight);
            CHECK_NEAR(plan.pieces[i].pos.y, 590.0, 1.0);
            CHECK_NEAR(plan.pieces[i].z, 120.0, 1.0);
        }
        if (plan.pieceForms[i] == 0x726CF && plan.pieces[i].placed) wood = true;
    }
    CHECK(board);
    CHECK(wood);
}

// A camp's banner hangs on a real wall, never on a lamp post's rough box standing in the open.
TEST(camp_banner_on_real_wall_only) {
    GroundMap ground;
    GroundGrid grid;
    grid.id = "flat";
    grid.x0 = grid.y0 = -1536.0;
    grid.water = -1000.0;
    grid.h.assign(static_cast<std::size_t>(ground.n * ground.n), 0.0f);
    ground.grids.push_back(grid);
    Footprint building = wall(0, 700, 600, 150);
    Footprint lamp = wall(-400, -200, 40, 40);  // a tall thin box in the open (world.bin's lamp post)
    lamp.zMax = 400.0;
    std::vector<Footprint> realWalls{building};
    CampOrder order;
    order.center = {0, 0};
    order.z = 0.0;
    order.reach = 500.0;
    order.flag = false;
    order.fire = true;
    order.seed = 4;
    order.walls = &realWalls;
    std::vector<CampItem> kit{{CampRole::Fire, 0x10C3B6, 0.0, box(46, 46, 150), 0.0},
                              {CampRole::WallFlag, 0x16BD71, 0.0, [] {
                                   PieceShape s = box(95, 8, 104);
                                   s.offY = -8.0;
                                   return s;
                               }(), 0.0}};
    const CampPlan plan = planCamp(ground, {building, lamp}, {}, kit, order);
    CHECK(plan.ok);
    int banners = 0;
    for (const auto& p : plan.pieces)
        if (p.role == CampRole::WallFlag && p.at.placed) {
            ++banners;
            CHECK(std::abs(p.at.pos.y - (700.0 - 150.0)) < 60.0 || std::abs(p.at.pos.y - (700.0 + 150.0)) < 60.0 ||
                  std::abs(std::abs(p.at.pos.x) - 600.0) < 60.0);  // on the building's face
            CHECK(distance(p.at.pos, lamp.center) > 100.0);
        }
    CHECK(banners >= 1);
    // the game has the last word on that wall: the plan says which banners to check, and where else
    // one could hang, each on the same building, clear of the banner already up
    for (const auto& p : plan.pieces)
        if (p.role == CampRole::WallFlag) CHECK(p.at.onWall);
    CHECK(plan.wallSpares.size() >= 2);
    for (const auto& s : plan.wallSpares) {
        CHECK(s.placed && s.onWall);
        CHECK(std::abs(s.pos.y - 550.0) < 60.0 || std::abs(s.pos.y - 850.0) < 60.0 || std::abs(std::abs(s.pos.x) - 600.0) < 60.0);
        for (const auto& p : plan.pieces)
            if (p.role == CampRole::WallFlag) CHECK(distance(p.at.pos, s.pos) > 150.0);
    }
}

// A banner hangs only with one flat surface behind the whole of it.
TEST(banner_needs_a_flat_wall) {
    const double across = 87.0, up = 47.0;
    const WallFit flat = fitOnWall({50, 50, 50, 50, 51, 50, 50, 50, 49}, across, up);
    CHECK(flat.ok);
    CHECK_NEAR(flat.depth, 50.0, 0.5);
    CHECK_NEAR(flat.turn, 0.0, 0.5);
    CHECK(!fitOnWall({50, -1, 50, 50, 50, 50, 50, 50, 50}, across, up).ok);      // a hole behind it
    CHECK(!fitOnWall({90, 50, 90, 90, 50, 90, 90, 50, 90}, across, up).ok);      // a pillar
    CHECK(!fitOnWall({50, 50, 70, 50, 50, 70, 50, 50, 70}, across, up).ok);      // a door frame beside a recess
    CHECK(!fitOnWall({20, 20, 20, 50, 50, 50, 50, 50, 50}, across, up).ok);      // steps before it
    CHECK(!fitOnWall({50, 50, 50, 50, 50, 50, 30, 30, 30}, across, up).ok);      // a lintel over it
    CHECK(!fitOnWall({30, 30, 30, 50, 50, 50, 70, 70, 70}, across, up).ok);      // a bank, not upright
    // a wall a few degrees off its box: turned onto it (the right side further: turned left)
    const double k = std::tan(6.0 * 3.14159265358979 / 180.0) * across;
    const WallFit turned = fitOnWall({50 - k, 50, 50 + k, 50 - k, 50, 50 + k, 50 - k, 50, 50 + k}, across, up);
    CHECK(turned.ok);
    CHECK_NEAR(turned.turn, -6.0, 0.1);
    const double far = std::tan(25.0 * 3.14159265358979 / 180.0) * across;
    CHECK(!fitOnWall({90 - far, 90, 90 + far, 90 - far, 90, 90 + far, 90 - far, 90, 90 + far}, across, up).ok);
}

// No cut known (open ground or a node with no navmesh): the post still stands, by a line
// across the road or a ring round itself.
TEST(post_search_without_chokes) {
    std::vector<RoadSegment> roads{{{0, -3000}, {0, 3000}, 300.0, -50.0, 50.0}};
    SearchOrder so;
    so.post.road = {true, {0, 0}, 0.0, 300.0, {0.0}};
    so.post.pieces = postKit();
    so.post.seed = 5;
    GroundMap ground;
    SearchReport rep;
    const PostPlan plan = planPostSearch(ground, {}, roads, so, {}, &rep);
    CHECK(plan.ok);
    CHECK(rep.mode == "road line" || rep.mode == "ring");
    CHECK(rep.linePieces > 0);
}

// ---- the camp's brief (camp_mind.hpp)

namespace {

GroundMap flatGround() {
    GroundMap ground;
    GroundGrid grid;
    grid.id = "flat";
    grid.x0 = grid.y0 = -1536.0;
    grid.water = -1000.0;
    grid.h.assign(static_cast<std::size_t>(ground.n * ground.n), 0.0f);
    ground.grids.push_back(grid);
    return ground;
}

std::vector<CampItem> sleepKit() {
    return {{CampRole::Fire, 0x10C3B6, 0.0, box(46, 46, 150), 0.0},
            {CampRole::Fire, 0x48281, 0.0, box(30, 30, 90), 0.0, "barrel"},
            {CampRole::Bed, 0xD75BC, 8.0, box(35, 68, 14), 0.0},
            {CampRole::Tent, 0x64130, 0.0, box(160, 110, 240), 0.0}};
}

}  // namespace

// The place's lore read from its name, then its role; the brief follows it.
TEST(camp_mind_reads_the_place) {
    CHECK(placeLore("Cambridge Police Station", "") == "police");
    CHECK(placeLore("Mass Bay Medical Center", "hospital") == "hospital");
    CHECK(placeLore("Wreck of the USS Riptide", "") == "ship");
    CHECK(placeLore("Corvega Assembly Plant", "factory") == "industry");
    CHECK(placeLore("Abernathy Farm", "town") == "farm");
    CHECK(placeLore("Somewhere", "base") == "military");
    CampStyle s;
    CampFacts f;
    f.placeName = "Mass Bay Medical Center";
    f.beds = 6;
    f.wallsNear = 3;
    f.openAround = false;
    CHECK(thinkCamp(f, s).beds == BedLayout::Ward);
    f.placeName = "Cambridge Police Station";
    CHECK(thinkCamp(f, s).beds == BedLayout::Barracks);
    f.placeName = "Sunshine Tidings Co-op";
    f.wallsNear = 0;
    f.openAround = true;
    f.beds = 2;
    CampBrief ring = thinkCamp(f, s);
    CHECK(ring.beds == BedLayout::Ring && ring.fire == FireSpot::Middle);
    f.beds = 6;
    CHECK(thinkCamp(f, s).beds == BedLayout::TentLine);
    // a front on new ground digs in; with walls the fire goes against one away from the enemy
    f.front = true;
    f.wallsNear = 2;
    f.openAround = false;
    CampBrief dug = thinkCamp(f, s);
    CHECK(dug.posture == CampPosture::DugIn && dug.beds == BedLayout::WallRow && dug.fire == FireSpot::Lee);
    CHECK(!dug.reasons.empty());
    // camp_style.json numbers are read (clamped)
    CampStyle loaded;
    ConfigReport rep;
    CHECK(loadCampStyle(R"({"wallRow": {"gap": 12, "headToWallShare": 0.5, "spacing": 200, "samples": 9},
        "ring": {"radius": 240, "radiusLow": 200, "radiusHigh": 280, "angleToFire": 70},
        "rows": {"spacing": 150}, "fire": {"samples": 3, "byWallShare": 0.8, "toBeds": 380,
        "kindsByWall": {"fire": 1, "barrelfire": 3}, "kindsInTheOpen": {"fire": 1, "barrelfire": 1}}})",
                        loaded, rep));
    CHECK(std::abs(loaded.wallSpacing - 200.0) < 1e-9 && std::abs(loaded.rowSpacing - 150.0) < 1e-9);
    CHECK(std::abs(loaded.barrelByWall - 0.75) < 1e-9 && loaded.samples == 12);
}

// A few men in the open lie round the fire at Bethesda's distance, side on to it; with a long
// wall by the camp they lie in one row against it, evenly spaced.
TEST(camp_beds_ring_in_the_open_row_by_a_wall) {
    const GroundMap ground = flatGround();
    const auto kit = sleepKit();
    CampStyle style;
    CampOrder order;
    order.center = {0, 0};
    order.reach = 500.0;
    order.flag = false;
    order.fire = true;
    order.beds = 3;
    order.seed = 11;
    order.placeName = "Open Field";
    order.style = &style;
    const CampPlan ring = planCamp(ground, {}, {}, kit, order);
    CHECK(ring.ok && ring.brief.beds == BedLayout::Ring);
    const CampPiece* fire = nullptr;
    for (const auto& p : ring.pieces)
        if (p.role == CampRole::Fire) fire = &p;
    CHECK(fire != nullptr);
    int beds = 0;
    for (const auto& p : ring.pieces) {
        if (p.role != CampRole::Bed || !fire) continue;
        ++beds;
        const double d = distance(p.at.pos, fire->at.pos);
        CHECK(d >= style.ringLow - 5.0 && d <= style.ringHigh + 80.0);
        const double a = std::fmod(std::abs(p.at.heading - std::atan2(fire->at.pos.x - p.at.pos.x, fire->at.pos.y - p.at.pos.y) *
                                                                   180.0 / 3.14159265358979323846) + 720.0, 180.0);
        const double axis = std::min(a, 180.0 - a);
        CHECK(std::abs(axis - style.ringAngle) < 3.0);  // side on, not head to the fire
    }
    CHECK(beds == 3);

    // a long wall north of the camp: four bedrolls in one row against it
    Footprint w = wall(0, 420, 900, 40);
    order.beds = 4;
    order.placeName = "Back Street Apparel";
    const CampPlan row = planCamp(ground, {w}, {}, kit, order);
    CHECK(row.ok && row.brief.beds == BedLayout::WallRow);
    std::vector<Vec2> on;
    for (const auto& p : row.pieces)
        if (p.role == CampRole::Bed) on.push_back(p.at.pos);
    CHECK(on.size() == 4);
    if (on.size() == 4) {
        std::sort(on.begin(), on.end(), [](Vec2 a, Vec2 b) { return a.x < b.x; });
        for (std::size_t i = 0; i < on.size(); ++i) {
            CHECK(std::abs(on[i].y - on[0].y) < 1.0);  // one row
            CHECK(on[i].y < 380.0 && on[i].y > 380.0 - 130.0);  // against the wall's south face
            // evenly spaced; the fire against the same wall may stand in a slot between them
            if (i > 0) {
                const double gap = on[i].x - on[i - 1].x;
                CHECK(std::abs(gap - style.wallSpacing) < 1.0 || std::abs(gap - 2.0 * style.wallSpacing) < 1.0);
            }
        }
    }
    // hard ground by a wall: the fire may be the burning barrel; never both kinds at once
    int fires = 0;
    for (const auto& p : row.pieces) fires += p.role == CampRole::Fire ? 1 : 0;
    CHECK(fires == 1);
}

// The game's own words for a place (place_lore.json): its LocSet tags before its name, its
// people sleeping inside take our men inside (the watch's bedroll stays out), a settlement of
// ours shares its roofs, the place's own things stand in for the kit's, and the Minutemen grow
// from a militia into an army.
TEST(camp_follows_the_place_lore) {
    PlaceLoreLibrary lib;
    ConfigReport rep;
    CHECK(loadPlaceLore(R"({"places": {
        "corvega": {"set": ["Factory"], "enc": ["Raiders"], "type": ["Dungeon"], "interior": true,
                    "bedsIn": 13, "bedsOut": 0, "bedsCovered": 0,
                    "kit": {"table": [["0x0001820C", 4]], "crate": [["0x000211F5", 9]]},
                    "interiorBeds": [["0x00012345", 10.0, 20.0, 30.0, 90.0, "0x000D75BC"]]},
        "yard": {"set": ["Military"], "enc": ["Ghouls"], "type": [], "interior": false,
                 "bedsIn": 0, "bedsOut": 5, "bedsCovered": 3, "kit": {}},
        "farm": {"set": [], "enc": [], "type": ["WorkshopSettlement"], "interior": false,
                 "bedsIn": 0, "bedsOut": 0, "bedsCovered": 0, "kit": {}},
        "lot": {"set": ["Factory"], "enc": ["Raiders"], "interior": true, "bedsIn": 0, "bedsOut": 1}},
        "groups": {"Factory+Raiders": {"inside": 0.88, "beds": 25}},
        "bounds": {"0x0001820C": [-60, -30, 0, 60, 30, 80, "MetalTable01"]}})",
                      lib, rep));
    CHECK(rep.errors.empty() && lib.places.size() == 4);
    const PlaceLore* corvega = lib.find("corvega");
    CHECK(corvega && corvega->interiorBeds.size() == 1 && corvega->interiorBeds[0].cell == 0x12345u);
    CHECK(corvega && std::abs(lib.insideShare(*corvega) - 1.0) < 1e-9);
    // too few beds of its own: the kind of place says
    CHECK(std::abs(lib.insideShare(*lib.find("lot")) - 0.88) < 1e-9);
    CHECK(lib.nameOf(0x1820C) == "MetalTable01");
    CHECK(loreFromTags(*corvega) == "industry");

    CampStyle s;
    CampFacts f;
    f.placeName = "Some Building";  // the name says office; the tags say factory
    f.beds = 6;
    f.lore = corvega;
    f.insideShare = lib.insideShare(*corvega);
    CampBrief b = thinkCamp(f, s);
    CHECK(b.lore == "industry" && b.sleepInside && b.tentShare == 0.0 && b.before == "Raiders" && b.ownKit);
    CHECK(b.clearing == 1);  // new ground: their junk cleared
    // police stations have no tag: the name still says it
    f.placeName = "Cambridge Police Station";
    CHECK(thinkCamp(f, s).lore == "police");
    // people who slept outdoors under a roof: beds under cover, not inside
    f.placeName = "Yard";
    f.lore = lib.find("yard");
    f.insideShare = lib.insideShare(*f.lore);
    b = thinkCamp(f, s);
    CHECK(!b.sleepInside && b.underCover && b.lore == "military");
    // a settlement of ours: with the settlers
    f.lore = lib.find("farm");
    f.insideShare = -1.0;
    CHECK(thinkCamp(f, s).sleepInside);
    // standing: a militia, organised, an army
    f.lore = nullptr;
    CHECK(thinkCamp(f, s).standing == 0);
    f.settlements = 3;
    CHECK(thinkCamp(f, s).standing == 1);
    f.castleHeld = true;
    f.settlements = 6;
    CHECK(thinkCamp(f, s).standing == 2);

    // laid out: the men inside, one bedroll (the watch's) outside, no tents
    const GroundMap ground = flatGround();
    CampOrder order;
    order.center = {0, 0};
    order.reach = 500.0;
    order.flag = false;
    order.beds = 5;
    order.tents = 2;
    order.seed = 5;
    order.style = &s;
    order.lore = corvega;
    order.insideShare = 1.0;
    const CampPlan plan = planCamp(ground, {}, {}, sleepKit(), order);
    int beds = 0, tents = 0;
    for (const auto& p : plan.pieces) {
        beds += p.role == CampRole::Bed ? 1 : 0;
        tents += p.role == CampRole::Tent ? 1 : 0;
    }
    CHECK(plan.ok && plan.bedsInside == 4 && beds == 1 && tents == 0);

    // the place's own tables stand in for the kit's; the tagged barrel stays
    Balance::CampKit kit;
    kit.items = {{"table", 0xBD53C, 3.0}, {"fire", 0x48281, 0.0, "barrel"}, {"fire", 0x10C3B6, 0.0}, {"crate", 0x211F6, 5.0}};
    const auto items = campItemsForPlace(kit, corvega, [](std::uint32_t f) {
        return f == 0x211F5u ? PieceShape{0.0, 0.0} : box(40, 40, 60);  // the crate has no bounds: kit kept
    });
    bool ownTable = false, kitTable = false, barrel = false, kitCrate = false;
    for (const auto& it : items) {
        ownTable |= it.role == CampRole::Table && it.form == 0x1820Cu;
        kitTable |= it.role == CampRole::Table && it.form == 0xBD53Cu;
        barrel |= it.tag == "barrel";
        kitCrate |= it.role == CampRole::Crate && it.form == 0x211F6u;
    }
    CHECK(ownTable && !kitTable && barrel && kitCrate);
}

// restore.json: what a place held a while gets back, in flags.json's form with the stage it
// waits for, and the cleaned materials the scripts add to the clean material swap.
TEST(restore_waits_for_the_place_to_settle) {
    const std::string text = R"({"cleanBase": "0x000F15C4", "flags": [
        {"ref": "0x00000000", "cleanForm": "0x00017A03", "x": 1, "y": 2, "z": 3, "siteId": "a",
         "swap": false, "cover": false, "dress": false, "minStage": 1.0, "kind": "lamp"},
        {"ref": "0x00000000", "cleanForm": "0x0001CC68", "x": 1, "y": 2, "z": 3, "siteId": "a", "interior": true,
         "cellForm": "0x00001234", "swap": false, "cover": true, "coverOf": "0x00005678", "dress": true,
         "minStage": 1.5}],
        "remaps": [["Interiors\\Building\\FaneuilMural03.BGSM", "DPLC\\Restored\\FaneuilMural03.BGSM"], ["bad"]]})";
    std::vector<FlagSwapEntry> flags;
    ConfigReport rep;
    CHECK(loadFlags(text, flags, rep));
    CHECK(flags.size() == 2 && std::abs(flags[0].minStage - 1.0) < 1e-9 && std::abs(flags[1].minStage - 1.5) < 1e-9);
    CHECK(flags[1].cover && flags[1].dress && flags[1].ref == 0u);
    std::vector<std::pair<std::string, std::string>> remaps;
    ConfigReport rr;
    CHECK(loadRestoreRemaps(text, remaps, rr));
    CHECK(remaps.size() == 1 && remaps[0].second == "DPLC\\Restored\\FaneuilMural03.BGSM");
    CHECK(rr.errors.size() == 1);  // the malformed remap is reported, not kept
}

// A post's guard hut: the shack pieces on their grid by the gate, off the road, behind the
// line; the post's tents then not pitched.
TEST(post_guard_hut_by_the_gate) {
    const GroundMap ground = flatGround();
    PostOrder order;
    order.enemyHeading = 0.0;  // the enemy north
    order.pieces = {{CampRole::Tent, 0x64130, 0.0, box(160, 110, 240), 0.0},
                    {CampRole::Bed, 0xD75BC, 8.0, box(35, 68, 14), 0.0}};
    PostPlan plan;
    plan.ok = true;
    plan.gatePos = {0, 0};
    plan.gateZ = 0.0;
    plan.pieces.resize(2);
    plan.pieces[0] = {true, {800, -400}, 0.0, 0.0};
    plan.pieces[1] = {true, {800, -500}, 0.0, 0.0};
    const std::vector<RoadSegment> roads{{{-2000, 0}, {2000, 0}, 200.0, 0.0, 0.0}};  // east-west through the gate
    HutReport rep;
    const HutKit kit = hutKitFor(2, true);
    CHECK(addGuardHut(plan, ground, {}, roads, order, kit, [](std::uint32_t) { return box(60, 30, 80); }, &rep));
    CHECK(rep.ok && !rep.backWall && rep.tentsDropped == 1);
    CHECK(!plan.pieces[0].placed && plan.pieces[1].placed);  // the tent left out, the bedroll kept
    CHECK(plan.pieces.size() == plan.pieceForms.size() && plan.pieces.size() == 2 + 9);
    // off the asphalt and on our side (south of the road, away from the enemy)
    CHECK(std::abs(rep.center.y) >= 200.0 + 96.0 - 1e-6 && rep.center.y < 0.0);
    int walls = 0;
    for (std::size_t i = 2; i < plan.pieceForms.size(); ++i) walls += plan.pieceForms[i] == kit.wall ? 1 : 0;
    CHECK(walls == 3);
    // its open side faces the gate
    const double toGate = std::atan2(-rep.center.x, -rep.center.y) * 180.0 / 3.14159265358979323846;
    const double off = std::fmod(std::abs(toGate - rep.facing) + 720.0, 360.0);
    CHECK(std::min(off, 360.0 - off) < 1.0);
}

// ---- few flags, never two in one spot (kFlagSpacing)

namespace {

CampItem bannerItem() {
    PieceShape s = box(95, 8, 104);
    s.offY = -8.0;
    return {CampRole::WallFlag, 0x16BD71, 0.0, s, 0.0};
}
CampItem poleItem() { return {CampRole::Flag, 0x16BD74, 0.0, box(24, 24, 217), 0.0}; }

// A camp at 0, 0 with the enemy north, its pole on the north side, these real walls round it.
CampPlan flaggedCamp(const GroundMap& ground, const std::vector<Footprint>& walls) {
    CampOrder order;
    order.center = {0, 0};
    order.reach = 300.0;
    order.enemyHeading = 0.0;
    order.seed = 4;
    order.walls = &walls;
    const std::vector<CampItem> kit{{CampRole::Fire, 0x10C3B6, 0.0, box(46, 46, 150), 0.0}, poleItem(), bannerItem()};
    return planCamp(ground, walls, {}, kit, order);
}

std::vector<Vec2> flagsOf(const CampPlan& plan, CampRole role) {
    std::vector<Vec2> out;
    for (const auto& p : plan.pieces)
        if (p.role == role && p.at.placed) out.push_back(p.at.pos);
    return out;
}

}  // namespace

// A wall by the pole gets no banner (the two would fly side by side); a wall on another side of
// the place, far enough from the pole, gets the one banner a camp hangs, and so are all the other
// walls the game may have to move it to.
TEST(camp_flags_never_in_one_spot) {
    const GroundMap ground = flatGround();
    const Footprint byThePole = wall(0, 700, 500, 100), farSide = wall(0, -1300, 500, 100);

    const CampPlan one = flaggedCamp(ground, {byThePole});
    CHECK(one.ok && flagsOf(one, CampRole::Flag).size() == 1);
    CHECK(flagsOf(one, CampRole::WallFlag).empty());
    CHECK(one.flagsSpaced == 1 && one.missing == 0);  // left out by the rule, not for want of a wall

    const CampPlan two = flaggedCamp(ground, {byThePole, farSide});
    const auto poles = flagsOf(two, CampRole::Flag), banners = flagsOf(two, CampRole::WallFlag);
    CHECK(two.ok && poles.size() == 1 && banners.size() == 1);
    CHECK(two.flagsSpaced == 0 && two.missing == 0);
    if (poles.size() == 1 && banners.size() == 1) {
        CHECK(distance(poles[0], banners[0]) >= kFlagSpacing);
        CHECK(std::abs(banners[0].y - farSide.center.y) < 130.0);
        CHECK(!two.wallSpares.empty());
        for (const auto& s : two.wallSpares) CHECK(distance(poles[0], s.pos) >= kFlagSpacing + kBannerShift);
    }
    // a wall far enough from the pole but out of the place's reach is not the place's
    const CampPlan beyond = flaggedCamp(ground, {wall(0, -2600, 500, 100)});
    CHECK(flagsOf(beyond, CampRole::WallFlag).empty());
}

// The game has the last word on each wall, and the spacing still holds after it: two banners
// never end on neighbouring spares, nor near the pole, nor moved too near it onto their wall.
TEST(banners_keep_apart_when_moved_to_spares) {
    auto spot = [](double x) {
        PlannedPiece p;
        p.placed = p.onWall = true;
        p.pos = {x, 0.0};
        return p;
    };
    const std::vector<PlannedPiece> planned{spot(2000), spot(4000)};
    const std::vector<PlannedPiece> spares{spot(1100), spot(1300), spot(1500), spot(2400), spot(2600), spot(2900)};
    const std::vector<Vec2> pole{{0, 0}};
    std::size_t tried = 0;
    // no real wall where they were planned: the first spare far from the pole, then the first
    // far from that banner too
    auto onSpares = [&](std::size_t, PlannedPiece& at) {
        return at.pos.x == 2000.0 || at.pos.x == 4000.0 ? BannerSpot::NoWall : BannerSpot::Hangs;
    };
    auto hung = hangBanners(planned, spares, pole, onSpares, &tried);
    CHECK(hung.size() == 2 && tried == 5);
    CHECK(hung[0].spot == BannerSpot::Hangs && !hung[0].asPlanned && hung[0].at.pos.x == 1300.0);
    CHECK(hung[1].spot == BannerSpot::Hangs && !hung[1].asPlanned && hung[1].at.pos.x == 2600.0);
    // a banner that hangs as planned is kept clear of before any spare is taken
    auto secondHolds = [&](std::size_t i, PlannedPiece&) { return i == 1 ? BannerSpot::Hangs : BannerSpot::NoWall; };
    hung = hangBanners(planned, {spot(3500)}, pole, secondHolds, &tried);
    CHECK(hung[0].spot == BannerSpot::NoWall && hung[1].asPlanned);
    // moved onto its wall, too near the pole now: the next spare
    auto shifts = [&](std::size_t, PlannedPiece& at) {
        if (at.pos.x == 1300.0) at.pos.x -= 120.0;
        return at.pos.x == 2000.0 ? BannerSpot::NoWall : BannerSpot::Hangs;
    };
    hung = hangBanners({spot(2000)}, spares, pole, shifts, &tried);
    CHECK(hung[0].spot == BannerSpot::Hangs && hung[0].at.pos.x == 1500.0);
    // the game cannot tell: left out, no spare tried
    hung = hangBanners(planned, spares, pole, [](std::size_t, PlannedPiece&) { return BannerSpot::CannotTell; }, &tried);
    CHECK(hung[0].spot == BannerSpot::CannotTell && hung[1].spot == BannerSpot::CannotTell && tried == 0);
}

// A checkpoint keeps what its kit asks for under the same rule: its banner is not hung by its
// pole, which is no piece missing, by either planner.
TEST(post_flags_never_in_one_spot) {
    const GroundMap ground = flatGround();
    const std::vector<Footprint> houses{wall(800, 0, 200, 300)};
    const std::vector<RoadSegment> roads{{{0, -3000}, {0, 3000}, 300.0, -50.0, 50.0}};
    PostOrder po;
    po.road = {true, {0, 0}, 0.0, 300.0, {0.0}};
    po.enemyHeading = 0.0;
    po.pieces = {bannerItem(), poleItem(), bannerItem(), poleItem()};
    const PostPlan plan = planPost(ground, houses, roads, po);
    std::vector<Vec2> flags;
    for (const auto& p : plan.pieces)
        if (p.placed) flags.push_back(p.pos);
    CHECK(plan.ok && !flags.empty());
    for (std::size_t i = 0; i < flags.size(); ++i)
        for (std::size_t j = i + 1; j < flags.size(); ++j) CHECK(distance(flags[i], flags[j]) >= kFlagSpacing);
    CHECK(plan.pieces[1].placed);  // the pole stays
    CHECK(plan.missing == 0);

    SearchOrder so;
    so.post = po;
    so.post.pieces = {bannerItem(), poleItem(), {CampRole::Block, 0x1E02, 10.0, box(64, 24, 64), 0.0}};
    const PostPlan searched = planPostSearch(ground, houses, roads, so, {});
    CHECK(searched.ok && searched.pieces[1].placed);
    if (searched.pieces[0].placed) CHECK(distance(searched.pieces[0].pos, searched.pieces[1].pos) >= kFlagSpacing);
    CHECK(searched.missing == 0);
}

// The guard hut's banner is one of the post's flags: none by the pole. It hangs for certain (on
// our own hut), so a wall banner near it gives way: to another wall, else it is left out.
TEST(guard_hut_banner_keeps_the_spacing) {
    const GroundMap ground = flatGround();
    const std::vector<RoadSegment> roads{{{-2000, 0}, {2000, 0}, 200.0, 0.0, 0.0}};
    const HutKit kit = hutKitFor(2, true);
    auto withHut = [&](const CampItem& flag, Vec2 where, bool onWall, std::vector<Vec2> spares) {
        PostOrder order;
        order.enemyHeading = 0.0;
        order.pieces = {flag};
        PostPlan plan;
        plan.ok = true;
        plan.pieces.resize(1);
        plan.pieces[0].placed = true;
        plan.pieces[0].pos = where;
        plan.pieces[0].onWall = onWall;
        for (const Vec2 s : spares) {
            PlannedPiece at;
            at.placed = at.onWall = true;
            at.pos = s;
            plan.wallSpares.push_back(at);
        }
        CHECK(addGuardHut(plan, ground, {}, roads, order, kit, [](std::uint32_t) { return box(60, 30, 80); }));
        return plan;
    };
    auto hutBanners = [&](const PostPlan& plan) {
        std::vector<Vec2> out;
        for (std::size_t i = 1; i < plan.pieces.size(); ++i)
            if (plan.pieceForms[i] == kit.banner && plan.pieces[i].placed) out.push_back(plan.pieces[i].pos);
        return out;
    };
    const PostPlan byPole = withHut(poleItem(), {500, -500}, false, {});
    CHECK(byPole.pieces[0].placed && hutBanners(byPole).empty() && byPole.pieces.size() == 1 + 8);
    const PostPlan farPole = withHut(poleItem(), {3000, -500}, false, {});
    CHECK(farPole.pieces[0].placed && hutBanners(farPole).size() == 1);
    const PostPlan noWall = withHut(bannerItem(), {700, -500}, true, {{900, -500}});
    CHECK(!noWall.pieces[0].placed && hutBanners(noWall).size() == 1 && noWall.wallSpares.empty());
    const PostPlan otherWall = withHut(bannerItem(), {700, -500}, true, {{900, -500}, {2500, -500}});
    CHECK(otherWall.pieces[0].placed && otherWall.pieces[0].pos.x == 2500.0 && hutBanners(otherWall).size() == 1);
    CHECK(otherWall.wallSpares.empty());
}

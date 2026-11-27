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
